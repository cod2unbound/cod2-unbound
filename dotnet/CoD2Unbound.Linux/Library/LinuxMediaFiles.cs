using System.Collections.Immutable;
using System.Runtime.InteropServices;
using CoD2Unbound.Core;
using Microsoft.Win32.SafeHandles;

namespace CoD2Unbound.Linux;

internal sealed class LinuxMediaFiles(string homePath) : IMediaFiles
{
    private readonly string home = LinuxGameFiles.NormalizeFolder(homePath);
    private const string Lease = ".media.lock";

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
                    files.Add(new(name, File.GetLastWriteTimeUtc(file.SafeFileHandle), file.Length));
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
        using var verified = LinuxGameFiles.Open(parent, file.Name);
        if (file.Name != target && (Collides(parent, target, except: file.Name) || !Move(parent, file.Name, parent, target)))
            throw new MediaNameInUseException();
    }

    // Retain the original name in a private, same-filesystem folder for undo.
    private string Trash(MediaKind kind) => Path.Join(home, ".media-trash", kind.ToString());

    internal string Recycle(MediaKind kind, string name)
    {
        CheckName(kind, name);
        using var parent = LinuxGameFiles.OpenDirectory(Location(kind));
        using var verified = LinuxGameFiles.Open(parent, name);
        string token = Guid.NewGuid().ToString("N");
        using var trash = LinuxGameFiles.CreatePrivateDirectory(Path.Join(Trash(kind), token));
        if (!Move(parent, name, trash, name))
            throw new MediaNameInUseException();
        return token;
    }

    internal void Restore(MediaKind kind, string name, string token)
    {
        CheckName(kind, name);
        if (!Guid.TryParseExact(token, "N", out _))
            throw new IOException("Invalid media restore token.");
        using var lease = LinuxGameSession.OpenLeaseAsync(home, Lease, default).AsTask().GetAwaiter().GetResult();
        using var bin = LinuxGameFiles.OpenDirectory(Trash(kind));
        using var trash = LinuxGameFiles.OpenDirectory(Trash(kind), token);
        using var verified = LinuxGameFiles.Open(trash, name);
        using var parent = LinuxGameFiles.CreatePrivateDirectory(Location(kind));
        if (Collides(parent, name) || !Move(trash, name, parent, name))
            throw new MediaNameInUseException();
        try { Directory.Delete(Path.Join(LinuxGameFiles.Descriptor(bin), token)); }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException) { } // Already restored.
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
