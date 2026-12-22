using System.Collections.Immutable;
using System.Text.Json;
using System.Text.Json.Serialization;

namespace CoD2Unbound.Core;

/// <summary>Settings › Game Data › Game files, and what Home says about it: runs the full check on a thread of its own
/// and remembers its result in the launcher's own data. Every public member is called on the presentation thread;
/// <paramref name="post"/> brings the thread's news back there.</summary>
public sealed class GameFilesChecker(IGameFileSource source, ISettingsFolder records, TimeProvider clock, Action<Action> post)
{
    public const string RecordFile = "game-files-check.json";
    private const int RecordLimit = 8;

    private GameFilesControl? control;
    // Counts looks and checks, so an answer that comes back after a newer one started is dropped.
    private int turn;
    private bool previewed;

    /// <summary>The folder the row speaks about: the one the game uses.</summary>
    public string Folder { get; private set; } = "";
    public GameFilesResult? Result { get; private set; }
    public GameFilesProgress? Progress { get; private set; }
    /// <summary>Why the last check gave no answer, until the next one, another folder or a restart: never saved.</summary>
    public GameFilesStopped? Stopped { get; private set; }
    public long? Bytes { get; private set; }
    public bool GameRuns { get; private set; }
    public bool IsChecking => control is not null;
    public int Damaged => Result?.Damaged.Length ?? 0;
    public event Action? Changed;

    /// <summary>Reads what an earlier check said about the folder, and forgets it when a file has changed since. A folder
    /// that can't be read (its drive isn't connected) leaves the row as it is.</summary>
    public async Task RefreshAsync(string folder)
    {
        if (previewed)
            return;
        Leave(folder);
        if (folder.Length == 0 || IsChecking)
            return;
        int mine = ++turn;
        ImmutableArray<GameFile> files;
        GameFilesResult? known;
        try
        {
            (files, known) = await Task.Run(async () =>
            {
                var found = GameFilesCheck.Files(source, folder);
                return (found, await RememberedAsync(folder, found).ConfigureAwait(false));
            });
        }
        catch (GameFilesUnreadableException) { return; }
        if (mine != turn || files.IsEmpty)
            return;
        Show(known, files.Sum(file => file.Bytes));
    }

    /// <summary>A folder was accepted: checked now, unless a check of these same files is remembered.</summary>
    public void Accept(string folder)
    {
        Leave(folder);
        if (folder.Length != 0 && !IsChecking)
            Start(unlessRemembered: true);
    }

    /// <summary>Verify Game Files.</summary>
    public void Verify()
    {
        if (Folder.Length != 0 && !IsChecking)
            Start(unlessRemembered: false);
    }

    /// <summary>The row goes back to what it said before.</summary>
    public void Cancel()
    {
        if (control is not { } running)
            return;
        running.Cancel();
        control = null;
        turn++;
        Progress = null;
        Changed?.Invoke();
    }

    public void SetGameRuns(bool running)
    {
        if (GameRuns == running || previewed)
            return;
        GameRuns = running;
        control?.Wait(running);
        if (IsChecking)
            Changed?.Invoke();
    }

    /// <summary>The line under “Game files”.</summary>
    public string Detail => Progress is { } progress ? GameRuns ? GameFilesWords.Waiting(progress) : GameFilesWords.Checking(progress)
        : Stopped is { } stopped ? GameFilesWords.Stopped(stopped)
        : Result is { } result ? GameFilesWords.Checked(result.Damaged.Length, When(result.CheckedAt)) : GameFilesWords.NeverChecked(Bytes);

    /// <summary>“22 Dec at 14:02”, with the year when it isn't this one.</summary>
    private string When(DateTimeOffset date)
    {
        var zone = clock.LocalTimeZone;
        var local = TimeZoneInfo.ConvertTime(date, zone);
        bool thisYear = local.Year == TimeZoneInfo.ConvertTime(clock.GetUtcNow(), zone).Year;
        return local.ToString(thisYear ? "d MMM 'at' HH:mm" : "d MMM yyyy 'at' HH:mm", System.Globalization.CultureInfo.CurrentCulture);
    }

    /// <summary>The picture pass only (the Windows fixture build): shows a state without checking any files.</summary>
    public void Preview(string folder, GameFilesResult? result, GameFilesProgress? progress, long bytes, bool gameRuns,
        GameFilesStopped? stopped = null)
    {
        previewed = true;
        turn++;
        (Folder, Result, Progress, Bytes, GameRuns, Stopped) = (folder, result, progress, bytes, gameRuns, stopped);
        control = progress is null ? null : new();
        Changed?.Invoke();
    }

    private void Leave(string folder)
    {
        if (string.Equals(folder, Folder, StringComparison.OrdinalIgnoreCase))
            return;
        Cancel();
        turn++;
        Folder = folder;
        Stopped = null;
        Show(null, null);
    }

    private void Show(GameFilesResult? result, long? bytes)
    {
        if (Equals(Result, result) && Bytes == bytes)
            return;
        Result = result;
        Bytes = bytes;
        Changed?.Invoke();
    }

    private void Start(bool unlessRemembered)
    {
        int mine = ++turn;
        string folder = Folder;
        var running = new GameFilesControl();
        running.Wait(GameRuns);
        control = running;
        Stopped = null;
        Changed?.Invoke();
        // Minutes of reading, and hours of waiting for a game, belong on no shared thread.
        new Thread(() => Check(folder, running, mine, unlessRemembered))
        {
            IsBackground = true, Priority = ThreadPriority.BelowNormal, Name = "Game files check"
        }.Start();
    }

    private void Check(string folder, GameFilesControl running, int mine, bool unlessRemembered)
    {
        GameFilesResult? result = null;
        GameFilesStopped? stopped = null;
        try
        {
            if (unlessRemembered)
                result = RememberedAsync(folder, GameFilesCheck.Files(source, folder)).AsTask().GetAwaiter().GetResult();
            if (result is null)
            {
                long shown = 0;
                string name = "";
                result = GameFilesCheck.Full(source, folder, running, clock, progress =>
                {
                    if (progress.File == name && Environment.TickCount64 - shown < 250)
                        return;
                    (shown, name) = (Environment.TickCount64, progress.File);
                    post(() => Advance(progress, mine));
                });
                // A result that can't be saved still stands until the launcher closes.
                try { RememberAsync(result).AsTask().GetAwaiter().GetResult(); }
                catch (Exception error) when (error is IOException or UnauthorizedAccessException) { }
            }
        }
        // Neither says anything about the files. Cancel needs no answer, a check that stopped by itself does.
        catch (OperationCanceledException) { }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException)
        {
            stopped = (error as GameFilesUnreadableException)?.Stopped ?? new(GameFilesStop.Folder);
        }
        post(() => Finish(result, stopped, mine));
    }

    private void Advance(GameFilesProgress progress, int mine)
    {
        if (mine != turn || !IsChecking)
            return;
        Progress = progress;
        Bytes = progress.Total;
        Changed?.Invoke();
    }

    private void Finish(GameFilesResult? result, GameFilesStopped? stopped, int mine)
    {
        if (mine != turn)
            return;
        control = null;
        Progress = null;
        Stopped = stopped;
        if (result is not null)
        {
            Result = result;
            Bytes = result.Files.Sum(file => file.Bytes);
        }
        Changed?.Invoke();
    }

    private async ValueTask<ImmutableArray<GameFilesResult>> ReadAsync()
    {
        try
        {
            return await records.ReadAsync(RecordFile, default).ConfigureAwait(false) is { } data &&
                JsonSerializer.Deserialize(data.AsSpan(), GameFilesJson.Default.GameFilesRecord) is { Version: 1, Results: { IsDefault: false } results }
                ? [.. results.Where(result => result is { Folder: not null, Files.IsDefault: false, Damaged.IsDefault: false })] : [];
        }
        catch (Exception error) when (error is JsonException or IOException or UnauthorizedAccessException) { return []; }
    }

    private async ValueTask<GameFilesResult?> RememberedAsync(string folder, ImmutableArray<GameFile> files) =>
        (await ReadAsync().ConfigureAwait(false)).FirstOrDefault(result => result.StandsFor(folder, files));

    private async ValueTask RememberAsync(GameFilesResult result)
    {
        var others = (await ReadAsync().ConfigureAwait(false))
            .Where(other => !string.Equals(other.Folder, result.Folder, StringComparison.OrdinalIgnoreCase));
        await records.WriteAsync(RecordFile, [.. JsonSerializer.SerializeToUtf8Bytes(
            new GameFilesRecord(1, [.. others.Prepend(result).Take(RecordLimit)]), GameFilesJson.Default.GameFilesRecord)], default).ConfigureAwait(false);
    }
}

internal sealed record GameFilesRecord(int Version, ImmutableArray<GameFilesResult> Results);

[JsonSourceGenerationOptions(PropertyNamingPolicy = JsonKnownNamingPolicy.CamelCase)]
[JsonSerializable(typeof(GameFilesRecord))]
internal sealed partial class GameFilesJson : JsonSerializerContext;
