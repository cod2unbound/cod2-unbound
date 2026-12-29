using System.Collections.Immutable;
using System.Runtime.InteropServices;
using System.Text;
using CoD2Unbound.Core;
using Microsoft.Win32.SafeHandles;
using static CoD2Unbound.Linux.LinuxTrash;

namespace CoD2Unbound.Linux;

// Core owns download eligibility. Linux also checks the exact file reviewed, including
// same-size replacements, and moves between pinned directories without overwriting.
internal sealed class LinuxServerDownloads(string homePath, Func<string> dataPath, Func<bool> running)
{
    internal LinuxServerDownloads(LinuxLauncherSession app) : this(app.Home, () => app.Setup.DataPath,
        () => app.Game.State.Running || !app.Processes.FindRunning(EngineRole.Client, default).IsEmpty) { }

    private const string Record = "server-downloads.txt", Bin = ".server-trash";
    private const string Changed = "The server downloads have changed. Review them again.";
    private readonly string home = LinuxGameFiles.NormalizeFolder(homePath);
    private readonly ServerDownloads downloads = new(path => LinuxGameFiles.OpenDirectory(path));
    private readonly SemaphoreSlim serial = new(1, 1);
    private readonly Dictionary<ServerDownloadItem, Stamp> files = new(ReferenceEqualityComparer.Instance);
    private ServerDownloadsReview? latest;
    private string data = "";
    internal ImmutableArray<ServerDownloadItem> Trash { get; private set; } = [];

    internal Task<ServerDownloadsReview> ReviewAsync(CancellationToken token = default) =>
        RunAsync(() => Refresh(), false, token);

    internal Task<ServerDownloadsRemoval> RemoveAsync(ServerDownloadsReview review, IEnumerable<ServerDownloadItem> items,
        CancellationToken token = default)
    {
        var selected = items.ToArray();
        return RunAsync(() =>
        {
            if (!ReferenceEquals(review, latest) || data != dataPath() ||
                selected.Any(item => !review.Items.Any(row => ReferenceEquals(row, item))))
                return new ServerDownloadsRemoval(Refresh(), Changed);
            if (review.GameRunning || running())
                return new ServerDownloadsRemoval(Refresh(), "Close the game before moving downloads to Trash.");

            // Reject non-regular records (including pipes) before Core opens its path.
            if (!HasRecord(home)) return new ServerDownloadsRemoval(Refresh(), Changed);
            var requested = selected.DistinctBy(item => item.Path).ToDictionary(item => item.Path, StringComparer.Ordinal);
            var result = downloads.Remove(review, requested.Values, home, data, running, path =>
            {
                if (!requested.TryGetValue(path, out var item)) throw new IOException(Changed);
                Recycle(item);
            });
            return new ServerDownloadsRemoval(Refresh(), result.Notice?.Replace("Recycle Bin", "Trash", StringComparison.Ordinal));
        }, true, token);
    }

    internal Task RestoreAsync(ServerDownloadItem item, CancellationToken token = default) =>
        ChangeTrashAsync(item, restore: true, token);

    internal Task DeleteAsync(ServerDownloadItem item, CancellationToken token = default) =>
        ChangeTrashAsync(item, restore: false, token);

    private Task ChangeTrashAsync(ServerDownloadItem item, bool restore, CancellationToken token) => RunAsync(() =>
    {
        if (!Trash.Any(entry => ReferenceEquals(entry, item)) || data != dataPath())
            throw new IOException(Changed);
        CheckIdle();
        if (UnderData(item.Path)) throw new IOException("The download now belongs to the game data folder.");
        string root = item.Path[..^(item.Id.Length + 1)];
        using var bin = Private(Path.Join(home, Bin));
        using var receipt = Private(root);
        var record = Inspect(receipt, Record);
        if (downloads.List(root, "", limit: 2) is not [var checkedItem] ||
            checkedItem.Path != item.Path || checkedItem.Bytes != item.Bytes || record != Inspect(receipt, Record))
            throw new IOException(Changed);
        using var source = LinuxGameFiles.OpenDirectory(root, LinuxGameFiles.RelativeNames(item.Folder));
        if (restore)
        {
            string destination = Path.Join(home, item.Folder);
            if (UnderData(destination)) throw new IOException("The original folder now contains game data.");
            using var parent = LinuxGameFiles.CreatePrivateDirectory(destination);
            if (Directory.EnumerateFileSystemEntries(LinuxGameFiles.Descriptor(parent)).Any(path =>
                item.Name.Equals(Path.GetFileName(path), StringComparison.OrdinalIgnoreCase)))
                throw new IOException("A file with this name is already in the game home. The download stays in Trash.");
            Move(source, parent, item);
        }
        else
        {
            CheckIdle();
            DeleteReviewed(source, item.Name, files[item], Changed);
        }
        Trash = Trash.Remove(item);
        files.Remove(item);
        latest = null;
        CleanReceipt(bin, receipt, root, record, item);
        return true;
    }, true, token);

    private static byte[] ReceiptBytes(ServerDownloadItem item) =>
        Encoding.UTF8.GetBytes(FormattableString.Invariant($"cod2-unbound-downloads 1\n{item.Bytes} {item.Id}\n"));

    private static void CleanReceipt(SafeFileHandle bin, SafeFileHandle receipt, string root, Stamp record, ServerDownloadItem item)
    {
        // The payload is already gone. Remove only our exact receipt and empty directories.
        try
        {
            byte[] expected = ReceiptBytes(item);
            if (record.Size != expected.Length) return;
            using var file = LinuxGameFiles.Open(receipt, Record);
            byte[] bytes = new byte[expected.Length];
            file.ReadExactly(bytes);
            if (!bytes.AsSpan().SequenceEqual(expected)) return;
            DeleteReviewed(receipt, Record, record, Changed);
            const int removeDir = 0x200;
            string[] names = LinuxGameFiles.RelativeNames(item.Folder);
            for (int i = names.Length - 1; i >= 0; --i)
            {
                using var parent = LinuxGameFiles.OpenDirectory(root, names[..i]);
                if (RemoveAt(parent, names[i], removeDir) != 0) return;
            }
            _ = RemoveAt(bin, Path.GetFileName(root), removeDir);
        }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException) { }
    }

    [DllImport("libc", EntryPoint = "unlinkat", SetLastError = true)]
    private static extern int RemoveAt(SafeFileHandle directory, string name, int flags);

    private async Task<T> RunAsync<T>(Func<T> work, bool writing, CancellationToken token)
    {
        await serial.WaitAsync(token).ConfigureAwait(false);
        try
        {
            using var lease = writing
                ? await LinuxGameSession.OpenLeaseAsync(home, ".launcher-start.lock", token).ConfigureAwait(false) : null;
            return await Task.Run(work, token).ConfigureAwait(false);
        }
        finally { serial.Release(); }
    }

    private static bool HasRecord(string folder)
    {
        try
        {
            using var directory = LinuxGameFiles.OpenDirectory(folder);
            _ = Inspect(directory, Record);
            return true;
        }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException) { return false; }
    }

    private ServerDownloadsReview Refresh()
    {
        latest = null;
        files.Clear();
        data = dataPath();
        var live = HasRecord(home) ? downloads.List(home, data) : [];
        // The game's ledger folds case. On a case-sensitive filesystem two matches
        // for one ledger entry do not identify which file the game installed.
        var items = live.GroupBy(item => item.Id, StringComparer.OrdinalIgnoreCase)
            .Where(group => group.Count() == 1).Select(group => group.Single())
            .Where(item => Remember(item, null)).ToImmutableArray();
        var trash = ImmutableArray.CreateBuilder<ServerDownloadItem>();
        string bin = Path.Join(home, Bin);
        try
        {
            using var folder = Private(bin);
            foreach (string path in Directory.EnumerateDirectories(LinuxGameFiles.Descriptor(folder)))
            {
                string name = Path.GetFileName(path);
                if (name.Length <= 33 || name[32] != '-' || !Guid.TryParseExact(name.AsSpan(0, 32), "N", out _)) continue;
                try
                {
                    string root = Path.Join(bin, name);
                    using var receipt = Private(root);
                    if (HasRecord(root) && downloads.List(root, "", limit: 2) is [var item] && Remember(item, name[33..]))
                        trash.Add(item);
                }
                catch (Exception error) when (error is IOException or UnauthorizedAccessException) { }
            }
        }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException)
        {
            // A missing or unusable bin must not hide the review of live files.
            // Every move independently requires a checked, private bin.
        }
        Trash = [.. trash.OrderBy(item => item.Id, StringComparer.Ordinal)];
        return latest = new(items, running());
    }

    private bool Remember(ServerDownloadItem item, string? expected)
    {
        try
        {
            _ = LinuxGameFiles.RelativeNames(item.Id);
            using var parent = LinuxGameFiles.OpenDirectory(Path.GetDirectoryName(item.Path)!);
            var stamp = Inspect(parent, item.Name);
            if (stamp.Size != item.Bytes || (expected is not null && stamp.Identity != expected)) return false;
            files.Add(item, stamp);
            return true;
        }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException) { return false; }
    }

    private bool UnderData(string folder)
    {
        if (data.Length == 0) return false;
        string root = LinuxGameFiles.NormalizeFolder(data);
        return folder.Equals(root, StringComparison.OrdinalIgnoreCase) ||
            folder.StartsWith(Path.EndsInDirectorySeparator(root) ? root : root + "/", StringComparison.OrdinalIgnoreCase);
    }

    private void CheckIdle()
    {
        if (running()) throw new IOException("Close the game before changing server downloads.");
        if (data != dataPath()) throw new IOException(Changed);
    }

    private void Recycle(ServerDownloadItem item)
    {
        CheckIdle();
        using var parent = LinuxGameFiles.OpenDirectory(home, LinuxGameFiles.RelativeNames(item.Folder));
        var stamp = files[item];
        if (Inspect(parent, item.Name) != stamp || UnderData(Path.Join(home, Bin))) throw new IOException(Changed);
        using var bin = Private(Path.Join(home, Bin), create: true);
        string root = Path.Join(home, Bin, $"{Guid.NewGuid():N}-{stamp.Identity}");
        using var receipt = Private(root, create: true);
        using var target = LinuxGameFiles.CreatePrivateDirectory(Path.Join(root, item.Folder));
        // A self-contained, one-entry receipt lets Core reapply its stock archive, size
        // and folder exclusions on restart. The game's own ledger is never rewritten.
        using (var record = LinuxGameFiles.CreatePrivateFile(Path.Join(LinuxGameFiles.Descriptor(receipt), Record), FileShare.None))
        {
            record.Write(ReceiptBytes(item));
            record.Flush(flushToDisk: true);
        }
        var saved = Inspect(receipt, Record);
        try { Move(parent, target, item); }
        catch (IOException)
        {
            // A failed rollback may have left the payload here. Keep its receipt.
            if (!Directory.EnumerateFileSystemEntries(LinuxGameFiles.Descriptor(target)).Any())
                CleanReceipt(bin, receipt, root, saved, item);
            throw;
        }
    }

    private void Move(SafeFileHandle source, SafeFileHandle target, ServerDownloadItem item)
    {
        CheckIdle();
        var stamp = files[item];
        if (Inspect(source, item.Name) != stamp) throw new IOException(Changed);
        const uint noReplace = 1;
        if (RenameAt(source, item.Name, target, item.Name, noReplace) != 0)
            throw new IOException("Could not move the download without replacing another file.");
        try
        {
            // A rename changes ctime, but not the device, inode, size or content timestamp.
            if (Inspect(target, item.Name).Identity != stamp.Identity) throw new IOException(Changed);
        }
        catch (IOException)
        {
            _ = RenameAt(target, item.Name, source, item.Name, noReplace);
            throw;
        }
    }

    private static Stamp Inspect(SafeFileHandle directory, string name) => LinuxTrash.Inspect(directory, name, Changed);

    [DllImport("libc", EntryPoint = "renameat2", SetLastError = true)]
    private static extern int RenameAt(SafeFileHandle from, string source, SafeFileHandle to, string target, uint flags);
}
