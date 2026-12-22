using System.Collections.Immutable;
using System.Diagnostics;
using System.Text.Json;

namespace CoD2Unbound.Core;

internal sealed record RecordingHeaderEntry
{
    public required MediaFile File { get; init; }
    public RecordingHeader? Header { get; init; }
}
internal sealed record RecordingHeaderRecord { public required int Format { get; init; } public required RecordingHeaderEntry[] Entries { get; init; } }

/// <summary>What the first message of each recording says, for the rows of Library › Demos. Each file is read once and
/// remembered by name, size and date in the launcher's own folder; a file that has gone is forgotten. Every member is
/// called on the presentation thread.</summary>
public sealed class RecordingHeaders(IRecordingReader reader, ISettingsFolder records, Func<string, string> path)
{
    public const string RecordFile = "recording-headers.json";
    private Dictionary<string, RecordingHeaderEntry>? known;
    // Files the program didn't answer about. They are left alone until the launcher starts again.
    private readonly HashSet<MediaFile> unanswered = [];
    private ImmutableArray<MediaFile> files = [];
    private Task? reading;

    /// <summary>Rows learned something new.</summary>
    public event Action? Changed;

    /// <summary>Null for a file that isn't read yet and for one that can't be: its row reads as it always did.</summary>
    public RecordingHeader? Of(MediaFile file) => known?.GetValueOrDefault(file.Name) is { } entry && entry.File == file ? entry.Header : null;

    /// <summary>The list was read again from disk. Files that aren't known are read one after the other, newest first,
    /// while the list is already there.</summary>
    public Task UpdateAsync(ImmutableArray<MediaFile> current)
    {
        files = current;
        return reading is { IsCompleted: false } ? reading : reading = ReadAsync();
    }

    private async Task ReadAsync()
    {
        var known = this.known;
        if (known is null)
        {
            this.known = known = await LoadAsync();
            if (files.Any(file => Of(file) is not null))
                Changed?.Invoke();
        }
        int unsaved = Forget();
        bool waiting = false;
        long shown = Stopwatch.GetTimestamp();
        while (reader.Available && files.FirstOrDefault(file => !unanswered.Contains(file) && known.GetValueOrDefault(file.Name)?.File != file) is { } file)
        {
            RecordingAnswer? answer = null;
            try { answer = await reader.ReadAsync(path(file.Name), header: true, CancellationToken.None); }
            catch (Exception error) when (error is IOException or UnauthorizedAccessException) { }
            if (answer is { Status: 0 or 1 })
            {
                known[file.Name] = new() { File = file, Header = RecordingHeader.From(answer) };
                waiting = true;
                unsaved++;
            }
            else
                unanswered.Add(file);
            // A long list changes a few times a second, not once for each file.
            if (waiting && Stopwatch.GetElapsedTime(shown) > TimeSpan.FromMilliseconds(200))
            {
                Changed?.Invoke();
                (shown, waiting) = (Stopwatch.GetTimestamp(), false);
            }
            if (unsaved >= 50)
            {
                await SaveAsync();
                unsaved = 0;
            }
        }
        if (waiting)
            Changed?.Invoke();
        if (unsaved + Forget() > 0)
            await SaveAsync();
    }

    private int Forget()
    {
        var there = files.ToHashSet();
        string[] gone = [.. known!.Where(entry => !there.Contains(entry.Value.File)).Select(entry => entry.Key)];
        foreach (string name in gone)
            known!.Remove(name);
        return gone.Length;
    }

    private async Task<Dictionary<string, RecordingHeaderEntry>> LoadAsync()
    {
        var result = new Dictionary<string, RecordingHeaderEntry>(StringComparer.Ordinal);
        try
        {
            if (await records.ReadAsync(RecordFile, default) is { } data &&
                RecordingReading.Decode([.. data], RecordingJson.Default.RecordingHeaderRecord) is { Format: 1 } record)
                foreach (var entry in record.Entries.Where(entry => entry is { File.Name: not null }))
                    result[entry.File.Name] = entry;
        }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException) { }
        return result;
    }

    private async Task SaveAsync()
    {
        // Rows that can't be remembered are read again at the next start.
        try
        {
            await records.WriteAsync(RecordFile, [.. JsonSerializer.SerializeToUtf8Bytes(
                new RecordingHeaderRecord { Format = 1, Entries = [.. known!.Values] }, RecordingJson.Default.RecordingHeaderRecord)], default);
        }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException) { }
    }
}
