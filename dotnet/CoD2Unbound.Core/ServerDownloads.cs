using System.Collections.Immutable;
using System.Globalization;
using System.Text;

namespace CoD2Unbound.Core;

public sealed record ServerDownloadItem(string Folder, string Name, long Bytes, DateTimeOffset Date, string Path)
{
    public string Id => $"{Folder}/{Name}";
    public string Size => HostingCustom.Size(Bytes);
    public string Downloaded => Date.LocalDateTime.ToString("d MMM", CultureInfo.InvariantCulture);
    public string RemoveLabel => $"Move {Id} to the Recycle Bin";
}

public sealed record ServerDownloadsReview(ImmutableArray<ServerDownloadItem> Items, bool GameRunning)
{
    public string Summary => Items.IsEmpty ? "None yet. Maps and mods the game downloads from servers you join show up here."
        : $"{HostingCustom.FileCount(Items.Length)} · {HostingCustom.Size(Items.Sum(item => item.Bytes))}, from servers you joined";
    public string Footer => $"{HostingCustom.FileCount(Items.Length)}, {HostingCustom.Size(Items.Sum(item => item.Bytes))}. " +
        "Removed files go to the Recycle Bin. Stock game files and your own files are never listed.";
    public string? RunningMessage => GameRunning ? "The game is running and may be using these files. Quit the game to remove them." : null;
    public bool CanReview => !Items.IsEmpty;
    public bool CanRemove => !GameRunning && !Items.IsEmpty;
    public string RemoveAllTitle => $"Move all {Items.Length} server downloads to the Recycle Bin?";
    public string RemoveAllMessage => $"{HostingCustom.Size(Items.Sum(item => item.Bytes))}. " +
        "The game downloads a file again when a server you join needs it. Your own files and the game’s files aren’t touched.";
    public const string RemoveAllAction = "Move to Recycle Bin";
}

public sealed record ServerDownloadsRemoval(ServerDownloadsReview Review, string? Notice);

public sealed class ServerDownloads(Func<string, IDisposable?>? holdDirectory = null)
{
    private const string RecordName = "server-downloads.txt";
    private static ReadOnlySpan<byte> Header => "cod2-unbound-downloads 1"u8;

    public ServerDownloadsReview Review(string home, string dataPath, bool gameRunning, int limit = 2_000) =>
        new(List(home, dataPath, limit), gameRunning);

    public ImmutableArray<ServerDownloadItem> List(string home, string dataPath, int limit = 2_000)
    {
        string root = FullPath(home);
        string? data = dataPath.Length == 0 ? null : FullPath(dataPath);
        var records = ReadRecords(root);
        if (records.Count == 0)
            return [];
        var items = new List<ServerDownloadItem>();
        Visit(root, "", depth: 0);
        return [.. items.OrderBy(item => !item.Folder.Equals("main", StringComparison.OrdinalIgnoreCase))
            .ThenBy(item => item.Folder, StringComparer.Ordinal).ThenBy(item => item.Name, StringComparer.OrdinalIgnoreCase)];

        void Visit(string directory, string relative, int depth)
        {
            if (depth > 3 || items.Count >= limit || IsWithin(directory, data))
                return;
            try
            {
                if (HostingContentStore.Attributes(directory) is not { } attributes || attributes.HasFlag(FileAttributes.ReparsePoint))
                    return;
                using var handle = holdDirectory?.Invoke(directory);
                foreach (string entry in Directory.EnumerateFileSystemEntries(directory).Order(StringComparer.Ordinal))
                {
                    if (items.Count >= limit)
                        break;
                    string name = System.IO.Path.GetFileName(entry);
                    var info = HostingContentStore.Attributes(entry);
                    if (name.StartsWith('.') || info is null || info.Value.HasFlag(FileAttributes.ReparsePoint))
                        continue;
                    if (info.Value.HasFlag(FileAttributes.Directory))
                    {
                        if (depth == 0 && HostingCustom.LauncherFolders.Contains(name))
                            continue;
                        Visit(entry, depth == 0 ? name : $"{relative}/{name}", depth + 1);
                    }
                    else if (depth > 0 && HostingCustom.HasIwdExtension(name) && !HostingCustom.IsStockArchive(name) &&
                             HostingCustom.SafeComponent(name))
                    {
                        var file = new FileInfo(entry);
                        if (records.TryGetValue($"{relative}/{name}", out long bytes) && file.Length == bytes)
                            items.Add(new(relative, name, bytes, file.CreationTimeUtc, entry));
                    }
                }
            }
            catch (Exception error) when (error is IOException or UnauthorizedAccessException) { }
        }
    }

    private Dictionary<string, long> ReadRecords(string home)
    {
        Dictionary<string, long> records = new(StringComparer.OrdinalIgnoreCase);
        try
        {
            if (HostingContentStore.Attributes(home) is not { } attributes || (attributes & FileAttributes.ReparsePoint) != 0)
                return records;
            using var directory = holdDirectory?.Invoke(home);
            string path = Path.Combine(home, RecordName);
            if (!HostingContentStore.PlainFile(path))
                return records;
            using var input = new FileStream(path, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete, 8192);
            // The game writes at most 255 path bytes. Leave room for a decimal Int64 and a space. Lines are
            // measured and decoded in bytes, as the Mac launcher reads them; a longer or undecodable line is skipped.
            Span<byte> line = stackalloc byte[275];
            var strict = new UTF8Encoding(false, true);
            int length = 0;
            bool header = true, overlong = false;
            for (int value; (value = input.ReadByte()) != -1;)
            {
                if (value != '\n')
                {
                    if (length < line.Length)
                        line[length++] = (byte)value;
                    else
                        overlong = true;
                    continue;
                }
                if (header)
                {
                    if (overlong || !line[..length].SequenceEqual(Header))
                        return records;
                    header = false;
                }
                else if (!overlong && line[..length].IndexOf((byte)' ') is int space and > 0 &&
                         line[..space].IndexOfAnyExceptInRange((byte)'0', (byte)'9') < 0 &&
                         long.TryParse(line[..space], NumberStyles.None, CultureInfo.InvariantCulture, out long bytes) &&
                         space + 1 < length)
                {
                    try { records[strict.GetString(line[(space + 1)..length])] = bytes; }
                    catch (DecoderFallbackException) { }
                }
                length = 0;
                overlong = false;
            }
        }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException)
        {
            records.Clear();
        }
        return records;
    }

    // Only a current list entry may be removed. The caller supplies the Recycle Bin operation.
    public void Remove(ServerDownloadItem item, string home, string dataPath, Action<string> recycle) =>
        RemoveCurrent(item, List(home, dataPath), recycle);

    public ServerDownloadsRemoval Remove(ServerDownloadsReview review, IEnumerable<ServerDownloadItem> items, string home,
        string dataPath, Func<bool> gameRunning, Action<string> recycle)
    {
        if (gameRunning())
            return new(Review(home, dataPath, gameRunning: true), null);

        List<string> failed = [], tooBig = [];
        string? changed = null;
        var current = List(home, dataPath);
        var reviewed = review.Items.Select(item => item.Id).ToHashSet(StringComparer.Ordinal);
        foreach (var item in items.DistinctBy(item => item.Id).Where(item => reviewed.Contains(item.Id)))
        {
            try { RemoveCurrent(item, current, recycle); }
            catch (NoRecycleBinException error) when (error.SettingsChanged) { changed = error.Message; }
            catch (NoRecycleBinException) { tooBig.Add(item.Name); }
            catch (Exception error) when (error is IOException or UnauthorizedAccessException) { failed.Add(item.Name); }
        }
        return new(Review(home, dataPath, gameRunning()),
            failed.Count + tooBig.Count == 0 && changed is null ? null : string.Join(' ', new[]
            {
                failed.Count == 0 ? "" : $"Couldn’t move {string.Join(", ", failed)} to the Recycle Bin.",
                tooBig.Count == 0 ? "" : $"The Recycle Bin can’t hold {string.Join(", ", tooBig)}. You can delete it yourself.",
                changed ?? ""
            }.Where(line => line.Length != 0)));
    }

    private void RemoveCurrent(ServerDownloadItem item, ImmutableArray<ServerDownloadItem> current, Action<string> recycle)
    {
        var match = current.FirstOrDefault(entry => entry.Id == item.Id && entry.Bytes == item.Bytes &&
            entry.Path.Equals(item.Path, StringComparison.OrdinalIgnoreCase));
        if (match is null)
            throw new IOException($"“{item.Name}” isn’t a server download any more.");
        using var directory = holdDirectory?.Invoke(System.IO.Path.GetDirectoryName(match.Path)!);
        if (!HostingContentStore.PlainFile(match.Path) || new FileInfo(match.Path).Length != match.Bytes)
            throw new IOException($"“{item.Name}” isn’t a server download any more.");
        recycle(match.Path);
    }

    private static string FullPath(string path) => Path.TrimEndingDirectorySeparator(Path.GetFullPath(path));

    private static bool IsWithin(string path, string? parent) => parent is not null &&
        (path.Equals(parent, StringComparison.OrdinalIgnoreCase) || path.StartsWith(
            Path.EndsInDirectorySeparator(parent) ? parent : parent + Path.DirectorySeparatorChar, StringComparison.OrdinalIgnoreCase));
}
