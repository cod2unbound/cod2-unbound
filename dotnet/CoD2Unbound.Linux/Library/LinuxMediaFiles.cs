using System.Collections.Immutable;
using System.Runtime.CompilerServices;
using System.Runtime.InteropServices;
using CoD2Unbound.Core;
using Microsoft.Win32.SafeHandles;

namespace CoD2Unbound.Linux;

internal sealed record LinuxTrashedMedia(MediaKind Kind, MediaFile File, string Token);

internal sealed class LinuxMediaFiles(string homePath) : IMediaFiles
{
    private readonly string home = LinuxGameFiles.NormalizeFolder(homePath);
    private const string Lease = ".media.lock";
    private const string Changed = "The selected file changed. Refresh the Library and try again.";
    // Core's MediaFile deliberately contains display metadata only. Keep the Linux
    // identity for exactly as long as that row can still be acted on.
    private sealed record Version(MediaKind Kind, LinuxTrash.Stamp Stamp);
    private readonly ConditionalWeakTable<MediaFile, Version> versions = new();

    internal ValueTask<FileStream> ReserveAsync() =>
        LinuxGameSession.OpenLeaseAsync(home, ".launcher-start.lock", default);

    internal DemoPlayback Playback => new(home, path => LinuxGameFiles.OpenDirectory(path));

    private string Location(MediaKind kind) => Path.Join(home, MediaLibrary.Folder(kind));

    internal string Folder(MediaKind kind)
    {
        string path = Location(kind);
        using var directory = LinuxGameFiles.CreatePrivateDirectory(path);
        return path;
    }

    private static void CheckName(MediaKind kind, string name)
    {
        if (!MediaLibrary.Accepts(name, kind))
            throw new IOException("This file is unavailable.");
    }

    private FileStream Open(MediaKind kind, string name)
    {
        CheckName(kind, name);
        return LinuxGameFiles.Open(Location(kind), name);
    }

    internal FileStream OpenScreenshot(string name) => Open(MediaKind.Screenshot, name);
    internal FileStream OpenDemo(string name) => Open(MediaKind.Demo, name);
    internal FileStream OpenConfig(string name) => Open(MediaKind.Config, name);

    internal string Existing(MediaKind kind, string name)
    {
        using var file = Open(kind, name);
        return Path.Join(Location(kind), name);
    }

    public ImmutableArray<MediaFile> List(MediaKind kind)
    {
        var files = ImmutableArray.CreateBuilder<MediaFile>();
        try
        {
            using var directory = LinuxGameFiles.OpenDirectory(Location(kind));
            foreach (string entry in Directory.EnumerateFileSystemEntries(LinuxGameFiles.Descriptor(directory)))
            {
                string name = Path.GetFileName(entry);
                if (!MediaLibrary.Accepts(name, kind))
                    continue;
                try
                {
                    using var file = LinuxGameFiles.Open(directory, name);
                    var row = new MediaFile(name, File.GetLastWriteTimeUtc(file.SafeFileHandle), file.Length);
                    files.Add(row);
                    // Shared or hard-linked media is still readable, but can't be moved.
                    if (kind is MediaKind.Demo or MediaKind.Screenshot)
                        versions.Add(row, new(kind, LinuxTrash.Inspect(file.SafeFileHandle, "", Changed)));
                }
                catch (Exception error) when (error is IOException or UnauthorizedAccessException)
                {
                    // Not a regular file, inaccessible, or gone since enumeration.
                }
            }
        }
        catch (FileNotFoundException) { }
        return files.ToImmutable();
    }

    internal async Task<string> StageOpenedDemoAsync(string path, CancellationToken cancellationToken = default)
    {
        cancellationToken.ThrowIfCancellationRequested();
        if (!Path.IsPathFullyQualified(path) || !path.EndsWith(".dm_1", StringComparison.OrdinalIgnoreCase))
            throw new InvalidDataException(MediaName.PlaybackProblem);
        path = Path.GetFullPath(path);
        string name = Path.GetFileName(path);
        string stem = Path.GetFileNameWithoutExtension(name);
        // Core's temporary playback copy opens an exact lower-case extension.
        // On Linux a mixed-case extension and spaces together need an import alias.
        if (Path.GetDirectoryName(path) == Location(MediaKind.Demo) && MediaLibrary.Accepts(name, MediaKind.Demo) &&
            (name.EndsWith(".dm_1", StringComparison.Ordinal) || !DemoPlayback.NeedsCopy(stem)))
            return Existing(MediaKind.Demo, name);
        string alias = await new MediaLibrary(this).PrepareDemoAsync(new Uri(path),
            MediaName.Alias(stem) + ".dm_1", cancellationToken).ConfigureAwait(false);
        return Existing(MediaKind.Demo, alias + ".dm_1");
    }

    // The engine compares names case-insensitively, even on a case-sensitive filesystem.
    private static bool Collides(SafeFileHandle folder, string name, string? except = null) =>
        Directory.EnumerateFileSystemEntries(LinuxGameFiles.Descriptor(folder)).Any(path =>
            Path.GetFileName(path) is { } candidate && candidate != except &&
            candidate.Equals(name, StringComparison.OrdinalIgnoreCase));

    public async ValueTask<DemoPublishResult> PublishDemoAsync(Uri source, string fileName, CancellationToken cancellationToken)
    {
        cancellationToken.ThrowIfCancellationRequested();
        CheckName(MediaKind.Demo, fileName);
        if (!source.IsAbsoluteUri || !source.IsFile || source.Host.Length != 0 ||
            !source.LocalPath.EndsWith(".dm_1", StringComparison.OrdinalIgnoreCase))
            throw new InvalidDataException(MediaName.PlaybackProblem);
        using var input = LinuxGameFiles.Open(Path.GetDirectoryName(source.LocalPath)!, Path.GetFileName(source.LocalPath));
        using var parent = LinuxGameFiles.CreatePrivateDirectory(Location(MediaKind.Demo));
        if (Collides(parent, fileName))
            return await CompareAsync(input, parent, fileName, cancellationToken).ConfigureAwait(false);

        string temporary = $".import-{Guid.NewGuid():N}.tmp";
        string pending = Path.Join(LinuxGameFiles.Descriptor(parent), temporary);
        bool owned = false;
        try
        {
            using (var output = LinuxGameFiles.CreatePrivateFile(pending, FileShare.None))
            {
                owned = true;
                await input.CopyToAsync(output, cancellationToken).ConfigureAwait(false);
                output.Flush(flushToDisk: true);
            }
            // Serialize just publication with other launcher writers, not the slow copy.
            using (await LinuxGameSession.OpenLeaseAsync(home, Lease, cancellationToken).ConfigureAwait(false))
            {
                cancellationToken.ThrowIfCancellationRequested();
                if (!Collides(parent, fileName) && Move(parent, temporary, parent, fileName))
                {
                    owned = false;
                    return DemoPublishResult.Created;
                }
            }
            input.Position = 0;
            return await CompareAsync(input, parent, fileName, cancellationToken).ConfigureAwait(false);
        }
        finally { if (owned) File.Delete(pending); }
    }

    private static async ValueTask<DemoPublishResult> CompareAsync(FileStream input, SafeFileHandle parent, string name,
        CancellationToken token)
    {
        if (Collides(parent, name, except: name))
            return DemoPublishResult.Occupied;
        FileStream existing;
        try { existing = LinuxGameFiles.Open(parent, name); }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException)
        {
            return DemoPublishResult.Occupied;
        }
        using (existing)
        {
            if (input.Length != existing.Length)
                return DemoPublishResult.Occupied;
            var first = new byte[65536];
            var second = new byte[first.Length];
            while (true)
            {
                int count = await input.ReadAtLeastAsync(first, first.Length, false, token).ConfigureAwait(false);
                int other = await existing.ReadAtLeastAsync(second, second.Length, false, token).ConfigureAwait(false);
                if (count != other || !first.AsSpan(0, count).SequenceEqual(second.AsSpan(0, other)))
                    return DemoPublishResult.Occupied;
                if (count < first.Length)
                    return DemoPublishResult.Identical;
            }
        }
    }

    internal void Rename(MediaKind kind, MediaFile file, string target)
    {
        CheckName(kind, file.Name);
        CheckName(kind, target);
        if (MediaLibrary.Rename(file, Path.GetFileNameWithoutExtension(target)).FileName != target)
            throw new IOException("Choose a valid file name and keep the original extension.");
        using var lease = LinuxGameSession.OpenLeaseAsync(home, Lease, default).AsTask().GetAwaiter().GetResult();
        using var parent = LinuxGameFiles.OpenDirectory(Location(kind));
        var stamp = Reviewed(kind, file);
        if (file.Name != target)
            MoveReviewed(parent, parent, file.Name, target, stamp);
    }

    private LinuxTrash.Stamp Reviewed(MediaKind kind, MediaFile file) =>
        versions.TryGetValue(file, out var version) && version.Kind == kind ? version.Stamp : throw new IOException(Changed);

    private static LinuxTrash.Stamp MoveReviewed(SafeFileHandle source, SafeFileHandle destination,
        string name, string target, LinuxTrash.Stamp stamp)
    {
        if (Collides(destination, target, except: source == destination ? name : null))
            throw new MediaNameInUseException();
        if (LinuxTrash.Inspect(source, name, Changed) != stamp) throw new IOException(Changed);
        if (!Move(source, name, destination, target)) throw new MediaNameInUseException();
        try
        {
            var moved = LinuxTrash.Inspect(destination, target, Changed);
            if (moved.Identity != stamp.Identity) throw new IOException(Changed);
            return moved;
        }
        catch (IOException)
        {
            _ = Move(destination, target, source, name);
            throw;
        }
    }

    // One file per private folder. The original GUID-only receipts remain recoverable.
    private string Trash => Path.Join(home, ".media-trash");

    internal LinuxTrashedMedia Recycle(MediaKind kind, MediaFile file)
    {
        CheckName(kind, file.Name);
        var stamp = Reviewed(kind, file);
        using var lease = LinuxGameSession.OpenLeaseAsync(home, Lease, default).AsTask().GetAwaiter().GetResult();
        using var parent = LinuxGameFiles.OpenDirectory(Location(kind));
        using var root = LinuxTrash.Private(Trash, create: true);
        string folder = Path.Join(Trash, kind.ToString());
        using var bin = LinuxTrash.Private(folder, create: true);
        string token = $"{Guid.NewGuid():N}-{stamp.Identity}";
        using var trash = LinuxTrash.Private(Path.Join(folder, token), create: true);
        LinuxTrash.Stamp moved;
        try { moved = MoveReviewed(parent, trash, file.Name, file.Name, stamp); }
        catch
        {
            RemoveEmptyFolder(bin, token);
            throw;
        }
        var row = file with { };
        versions.Add(row, new(kind, moved));
        return new(kind, row, token);
    }

    private static bool Token(string name) =>
        (name.Length == 32 || name.Length > 33 && name[32] == '-') && Guid.TryParseExact(name.AsSpan(0, 32), "N", out _);

    internal ImmutableArray<LinuxTrashedMedia> ListTrash()
    {
        var items = ImmutableArray.CreateBuilder<LinuxTrashedMedia>();
        foreach (var kind in new[] { MediaKind.Demo, MediaKind.Screenshot })
        {
            string folder = Path.Join(Trash, kind.ToString());
            try
            {
                using var root = LinuxTrash.Private(Trash);
                using var bin = LinuxTrash.Private(folder);
                foreach (string entry in Directory.EnumerateDirectories(LinuxGameFiles.Descriptor(bin)))
                {
                    string token = Path.GetFileName(entry);
                    if (!Token(token)) continue;
                    try
                    {
                        using var receipt = LinuxTrash.Private(Path.Join(folder, token));
                        if (Directory.EnumerateFileSystemEntries(LinuxGameFiles.Descriptor(receipt)).Take(2).ToArray()
                            is not [var path]) continue;
                        string name = Path.GetFileName(path);
                        CheckName(kind, name);
                        using var file = LinuxGameFiles.Open(receipt, name);
                        var stamp = LinuxTrash.Inspect(file.SafeFileHandle, "", Changed);
                        if (token.Length != 32 && token[33..] != stamp.Identity) continue;
                        var row = new MediaFile(name, File.GetLastWriteTimeUtc(file.SafeFileHandle), stamp.Size);
                        versions.Add(row, new(kind, stamp));
                        items.Add(new(kind, row, token));
                    }
                    catch (Exception error) when (error is IOException or UnauthorizedAccessException) { }
                }
            }
            catch (FileNotFoundException) { }
        }
        return [.. items.OrderByDescending(item => item.File.Modified).ThenBy(item => item.File.Name, StringComparer.Ordinal)
            .ThenBy(item => item.Token, StringComparer.Ordinal)];
    }

    internal void Restore(LinuxTrashedMedia item) => Finish(item, delete: false);
    internal void DeleteReviewed(LinuxTrashedMedia item) => Finish(item, delete: true);

    private void Finish(LinuxTrashedMedia item, bool delete)
    {
        var (kind, file, token) = item;
        CheckName(kind, file.Name);
        var stamp = Reviewed(kind, file);
        if (!Token(token) || token.Length != 32 && token[33..] != stamp.Identity) throw new IOException(Changed);
        using var lease = LinuxGameSession.OpenLeaseAsync(home, Lease, default).AsTask().GetAwaiter().GetResult();
        using var root = LinuxTrash.Private(Trash);
        string folder = Path.Join(Trash, kind.ToString());
        using var bin = LinuxTrash.Private(folder);
        using var trash = LinuxTrash.Private(Path.Join(folder, token));
        if (delete)
            LinuxTrash.DeleteReviewed(trash, file.Name, stamp, Changed);
        else
        {
            using var parent = LinuxGameFiles.CreatePrivateDirectory(Location(kind));
            MoveReviewed(trash, parent, file.Name, file.Name, stamp);
        }
        RemoveEmptyFolder(bin, token);
    }

    private static void RemoveEmptyFolder(SafeFileHandle bin, string token)
    {
        try { Directory.Delete(Path.Join(LinuxGameFiles.Descriptor(bin), token)); }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException) { } // Never recursive.
    }

    private static bool Move(SafeFileHandle from, string source, SafeFileHandle to, string target)
    {
        const uint noReplace = 1;
        if (RenameAt(from, source, to, target, noReplace) == 0)
            return true;
        int error = Marshal.GetLastPInvokeError();
        return error == 17 ? false : throw new IOException($"Could not move the media file (Linux error {error}).");
    }

    [DllImport("libc", EntryPoint = "renameat2", SetLastError = true)]
    private static extern int RenameAt(SafeFileHandle from, string source, SafeFileHandle to, string target, uint flags);
}

internal sealed class MediaNameInUseException : IOException;
