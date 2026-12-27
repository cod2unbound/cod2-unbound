using System.Collections.Immutable;
using CoD2Unbound.Core;

namespace CoD2Unbound.Linux;

internal sealed record LinuxMediaRow(MediaFile File, MediaFacts Facts, RecordingHeader? Header)
{
    internal string Name => File.Name;
    internal string ScreenshotTitle => Facts.Map is { } map ? MapCatalog.DisplayName(map) : Path.GetFileNameWithoutExtension(Name);
    internal string DemoDetail => Header is { } header
        ? string.Join(" · ", new[] { RecordingText.Place(header.Map, header.Mode), RecordingText.Plain(header.Server) }
            .Where(text => text.Length > 0))
        : Facts.Map is { } map ? $"{MapCatalog.DisplayName(map)} · Recorded match" : "Recorded match";
}

internal sealed record LinuxRecordingDetails(RecordingState State, RecordingPage? Page = null, string Version = "",
    RecordingReading? Reading = null)
{
    internal string? Notice => State switch
    {
        RecordingState.CannotBeRead => RecordingPage.CannotBeRead,
        RecordingState.OtherVersion => RecordingPage.OtherVersion(Version),
        RecordingState.StopsEarly when Page is not null => RecordingPage.StopsEarly(Page.Length),
        RecordingState.TooLong when Page is not null => RecordingPage.TooLong(Page.Length),
        _ => null
    };
}

/// <summary>One Library page. Like RecordingHeaders, its members and Changed run on the presentation thread.</summary>
internal sealed partial class LinuxLibrarySession : IDisposable
{
    private readonly LinuxMediaFiles files;
    private readonly MediaLibrary library;
    private readonly Func<bool> gameRunning;
    private readonly Func<bool>? busy;
    private readonly IRecordingReader reader;
    private readonly RecordingHeaders headers;
    private readonly CancellationTokenSource lifetime = new();
    private readonly TimeZoneInfo zone;
    private CancellationTokenSource? reading;
    private LinuxTrashedMedia? recycled;
    internal ImmutableArray<LinuxTrashedMedia> Trash { get; private set; } = [];
    private int revision;

    internal LinuxLibrarySession(LinuxMediaFiles files, MediaLibrary library, ISettingsFolder records, Func<bool> gameRunning,
        IRecordingReader? reader = null, TimeZoneInfo? timeZone = null,
        Func<string>? dataPath = null, string? home = null, IMapDrawer? drawer = null, Func<bool>? busy = null)
    {
        this.files = files;
        this.library = library;
        this.gameRunning = gameRunning;
        this.busy = busy;
        this.dataPath = dataPath;
        this.home = home;
        this.drawer = drawer ?? new LinuxRecordingReader(LinuxRecordingReader.InstalledDrawer);
        zone = timeZone ?? TimeZoneInfo.Local;
        this.reader = reader ?? new LinuxRecordingReader(LinuxRecordingReader.InstalledTool);
        headers = new(new HeaderReader(this.reader, lifetime.Token), records, name => files.Existing(MediaKind.Demo, name));
        headers.Changed += OnHeadersChanged;
    }

    // Core's header cache has no cancellation parameter. Stop the active helper and the
    // rest of its queue when this page closes, without forgetting previously cached rows.
    private sealed class HeaderReader(IRecordingReader inner, CancellationToken lifetime) : IRecordingReader
    {
        public bool Available => !lifetime.IsCancellationRequested && inner.Available;

        public Task<RecordingAnswer?> ReadAsync(string recording, bool header, CancellationToken cancellationToken) =>
            WithLifetime(token => inner.ReadAsync(recording, header, token), cancellationToken);

        public Task<RecordingAnswer?> ReadPlacesAsync(string recording, CancellationToken cancellationToken) =>
            WithLifetime(token => inner.ReadPlacesAsync(recording, token), cancellationToken);

        private async Task<RecordingAnswer?> WithLifetime(Func<CancellationToken, Task<RecordingAnswer?>> read,
            CancellationToken cancellationToken)
        {
            using var stop = CancellationTokenSource.CreateLinkedTokenSource(lifetime, cancellationToken);
            try { return await read(stop.Token); }
            catch (OperationCanceledException) when (stop.IsCancellationRequested) { return null; }
        }
    }

    internal event Action? Changed;
    internal MediaKind Kind { get; private set; } = MediaKind.Demo;
    internal string Search { get; private set; } = "";
    internal bool Unavailable { get; private set; }
    internal ImmutableArray<LinuxMediaRow> Rows { get; private set; } = [];
    internal LinuxMediaRow? Selected { get; private set; }
    internal LinuxRecordingDetails? Recording { get; private set; }
    internal Task HeadersReady { get; private set; } = Task.CompletedTask;
    internal bool CanWatch => Kind == MediaKind.Demo && Selected is not null &&
        Recording?.State != RecordingState.OtherVersion && !gameRunning();
    internal bool CanUndo => recycled is not null;

    internal static MatchLibrary ReadMatches(string home, bool enabled) => MatchLibrary.Load(enabled, () =>
    {
        try
        {
            using var input = LinuxGameFiles.Open(home, "main/stats/matches.jsonl");
            return MatchSummaries.Read(input);
        }
        catch (FileNotFoundException) { return []; }
    });

    internal Task RefreshAsync(MediaKind kind, CancellationToken token = default) =>
        LoadAsync(kind, Kind == kind ? Search : "", refreshHeaders: true, token);

    internal Task FilterAsync(string search, CancellationToken token = default) =>
        LoadAsync(Kind, search, refreshHeaders: false, token);

    private async Task LoadAsync(MediaKind kind, string search, bool refreshHeaders, CancellationToken token)
    {
        token.ThrowIfCancellationRequested();
        if (kind is not (MediaKind.Demo or MediaKind.Screenshot))
            throw new ArgumentOutOfRangeException(nameof(kind));
        int turn = ++revision;
        ImmutableArray<MediaFile> visible, all = [];
        bool unavailable = false;
        try
        {
            visible = await Task.Run(() => library.List(kind, search), token);
            // Never prune a header from the cache just because a search hides the row.
            if (kind == MediaKind.Demo && refreshHeaders)
                all = string.IsNullOrWhiteSpace(search) ? visible : await Task.Run(() => library.List(kind), token);
        }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException)
        {
            visible = [];
            unavailable = true;
        }
        token.ThrowIfCancellationRequested();
        if (turn != revision)
            return;
        bool switching = kind != Kind;
        if (switching)
            recycled = null;
        Kind = kind;
        Search = search;
        Unavailable = unavailable;
        Rows = [.. visible.Select(file => new LinuxMediaRow(file, MediaFacts.From(file, zone),
            kind == MediaKind.Demo ? headers.Of(file) : null))];
        var previous = Selected;
        Selected = switching ? null : Rows.FirstOrDefault(row => row.Name == previous?.Name);
        bool reopen = Selected is not null && Selected.File != previous?.File && Recording is not null;
        if (Selected?.File != previous?.File)
            StopReading();
        if (!unavailable && kind == MediaKind.Demo && refreshHeaders)
            HeadersReady = headers.UpdateAsync(all);
        Changed?.Invoke();
        if (reopen && turn == revision && Selected is not null)
            await OpenRecordingAsync(token);
    }

    private void OnHeadersChanged()
    {
        if (Kind != MediaKind.Demo)
            return;
        Rows = [.. Rows.Select(row => row with { Header = headers.Of(row.File) })];
        Selected = Rows.FirstOrDefault(row => row.Name == Selected?.Name);
        Changed?.Invoke();
    }

    internal void Select(string? name)
    {
        var next = Rows.FirstOrDefault(row => row.Name == name);
        if (Selected == next)
            return;
        StopReading();
        Selected = next;
        Changed?.Invoke();
    }

    internal bool StepScreenshot(int offset)
    {
        if (Kind != MediaKind.Screenshot || Selected is null || offset is not (-1 or 1))
            return false;
        int next = Rows.IndexOf(Selected) + offset;
        if ((uint)next >= (uint)Rows.Length)
            return false;
        Select(Rows[next].Name);
        return true;
    }

    // The host supplies its own image codec for JPEG/PNG. Core decodes the game's TGA files.
    internal Task<T> ReadScreenshotAsync<T>(string name, Func<TgaThumbnail, T> fromBgra, Func<Stream, int, T> decode,
        int longestSide = 1440, CancellationToken token = default) => Task.Run(() =>
    {
        ArgumentOutOfRangeException.ThrowIfNegativeOrZero(longestSide);
        using var input = files.OpenScreenshot(name);
        return Path.GetExtension(name).Equals(".tga", StringComparison.OrdinalIgnoreCase)
            ? fromBgra(TgaThumbnail.Read(input, longestSide)) : decode(input, longestSide);
    }, token);

    private LinuxMediaRow SelectedDemo() => Kind == MediaKind.Demo && Selected is { } row
        ? row : throw new InvalidOperationException("Choose a recording.");

    internal Task<TimeSpan?> PreviewDurationAsync(CancellationToken token = default) =>
        PreviewDurationAsync(SelectedDemo().File, token);

    internal Task<TimeSpan?> PreviewDurationAsync(MediaFile file, CancellationToken token) => Task.Run(() =>
    {
        try
        {
            using var input = files.OpenDemo(file.Name);
            if (input.Length != file.Bytes || File.GetLastWriteTimeUtc(input.SafeFileHandle) != file.Modified) return null;
            return DemoRecording.ReadDuration(input, token);
        }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException) { return null; }
    }, token);

    internal async Task OpenRecordingAsync(CancellationToken token = default)
    {
        token.ThrowIfCancellationRequested();
        var file = SelectedDemo().File;
        StopReading();
        using var stop = CancellationTokenSource.CreateLinkedTokenSource(token);
        reading = stop;
        Recording = new(RecordingState.Loading);
        Changed?.Invoke();
        try
        {
            RecordingAnswer? answer = null;
            try
            {
                if (reader.Available)
                    answer = await reader.ReadAsync(files.Existing(MediaKind.Demo, file.Name), false, stop.Token);
            }
            catch (Exception error) when (error is IOException or UnauthorizedAccessException) { }
            var details = await Task.Run(() =>
            {
                var result = RecordingReading.From(answer);
                var page = result.Facts is { } facts ? new RecordingPage(facts, result.State != RecordingState.TooLong) : null;
                return new LinuxRecordingDetails(result.State, page, result.Version, result);
            }, stop.Token);
            if (!stop.IsCancellationRequested)
                Recording = details;
        }
        catch (OperationCanceledException) when (stop.IsCancellationRequested) { }
        finally
        {
            if (reading == stop)
            {
                reading = null;
                if (stop.IsCancellationRequested)
                    Recording = null;
                Changed?.Invoke();
            }
        }
        token.ThrowIfCancellationRequested();
    }

    private void StopReading()
    {
        var old = reading;
        reading = null;
        Recording = null;
        old?.Cancel();
        var map = mapReading;
        mapReading = null;
        map?.Cancel();
        map?.Dispose();
    }

    internal void CloseRecording()
    {
        StopReading();
        Changed?.Invoke();
    }

    internal async Task<(GameEdition Edition, string Demo)> PrepareWatchAsync(CancellationToken token = default,
        long? milliseconds = null)
    {
        token.ThrowIfCancellationRequested();
        var file = SelectedDemo().File;
        var shown = Recording;
        if (gameRunning())
            throw new IOException("Close the game before watching a recording.");
        if (Recording is { State: RecordingState.OtherVersion } unsupported)
            throw new IOException(unsupported.Notice);
        if (milliseconds is { } time && (time < 0 || time > 0 &&
            (shown?.Reading?.Facts is not { } facts || time > facts.Length || time > facts.Parts[^1].End)))
            throw new IOException("Choose a time within this recording.");
        if (!Matches(file))
            throw new IOException("The selected recording changed. Choose it again.");
        string path = await files.StageOpenedDemoAsync(files.Existing(MediaKind.Demo, file.Name), token);
        using var input = files.OpenDemo(Path.GetFileName(path));
        var edition = await Task.Run(() => DemoRecording.ReadEdition(input), token);
        token.ThrowIfCancellationRequested();
        if (Selected?.File != file || lifetime.IsCancellationRequested || !Matches(file) ||
            milliseconds is > 0 && !ReferenceEquals(Recording, shown))
            throw new IOException("The selected recording changed. Choose it again.");
        if (edition is null)
            throw new IOException("This file isn’t a complete Original 1.3 or CoD2x demo.");
        if (gameRunning())
            throw new IOException("Close the game before watching a recording.");
        return (edition.Value, Path.GetFileNameWithoutExtension(path));
    }

    private async Task ChangeAsync(Action change)
    {
        await using var launch = await files.ReserveAsync();
        if (lifetime.IsCancellationRequested || gameRunning() || busy?.Invoke() == true)
            throw new IOException("Close the game before changing files in the Library.");
        change();
    }

    private void CheckSelected(LinuxMediaRow row)
    {
        if (!ReferenceEquals(Selected?.File, row.File))
            throw new IOException("The Library selection changed.");
    }

    internal async Task RenameSelectedAsync(string stem)
    {
        var row = SelectedDemo();
        var (name, problem) = MediaLibrary.Rename(row.File, stem);
        if (name is null)
            throw new IOException(problem);
        bool reopen = Recording is not null;
        await ChangeAsync(() =>
        {
            CheckSelected(row);
            files.Rename(Kind, row.File, name);
        });
        await LoadAsync(Kind, "", refreshHeaders: true, default);
        Select(name);
        if (reopen && Recording is null && Selected is not null)
            await OpenRecordingAsync();
    }

    internal async Task RecycleSelectedAsync()
    {
        if (Selected is not { } row)
            throw new InvalidOperationException("Choose a recording or screenshot.");
        await ChangeAsync(() =>
        {
            CheckSelected(row);
            recycled = files.Recycle(Kind, row.File);
            Trash = [];
        });
        await RefreshAsync(Kind);
    }

    internal async Task ReviewTrashAsync()
    {
        Trash = [];
        Trash = await Task.Run(files.ListTrash);
    }

    internal Task UndoAsync() => recycled is { } item ? RestoreAsync(item) : Task.CompletedTask;

    internal async Task RestoreAsync(LinuxTrashedMedia item)
    {
        await ChangeAsync(() =>
        {
            if (!ReferenceEquals(recycled, item) && !Trash.Any(entry => ReferenceEquals(entry, item)))
                throw new IOException("Review Trash again.");
            files.Restore(item);
            Forget(item);
        });
        await LoadAsync(item.Kind, "", refreshHeaders: true, default);
        Select(item.File.Name);
    }

    internal async Task<bool> DeleteAsync(LinuxTrashedMedia item, bool confirmed)
    {
        if (!confirmed) return false;
        await ChangeAsync(() =>
        {
            if (!Trash.Any(entry => ReferenceEquals(entry, item))) throw new IOException("Review Trash again.");
            files.DeleteReviewed(item);
            Forget(item);
        });
        return true;
    }

    private void Forget(LinuxTrashedMedia item)
    {
        if (recycled?.Token == item.Token && recycled.Kind == item.Kind) recycled = null;
        Trash = Trash.RemoveAll(row => row.Token == item.Token && row.Kind == item.Kind);
    }

    public void Dispose()
    {
        if (lifetime.IsCancellationRequested)
            return;
        revision++;
        headers.Changed -= OnHeadersChanged;
        StopReading();
        lifetime.Cancel();
        lifetime.Dispose();
    }
}
