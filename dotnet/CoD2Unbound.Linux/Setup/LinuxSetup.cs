using System.Collections.Immutable;
using System.Runtime.InteropServices;
using CoD2Unbound.Core;
using Microsoft.Win32.SafeHandles;

namespace CoD2Unbound.Linux;

internal static class LinuxSetup
{
    // One page can run against an explicitly supplied folder without loading the player's launcher state.
    internal static SetupSession CreateTrial(string initialData = "", SetupStep step = SetupStep.Data)
    {
        var files = new LinuxGameFiles();
        var storage = new TrialStorage();
        return new SetupSession(files, storage, storage, initialData, hasStoredKey: false, step: step,
            deferWrites: true, look: files.Look, unfinishedSteam: LinuxGameDiscovery.SteamDownloadUnfinished);
    }

    private sealed class TrialStorage : ISettingsFolder, ISecretStore
    {
        public string Root => "/trial";
        public ValueTask<ImmutableArray<byte>?> ReadAsync(string name, CancellationToken cancellationToken) =>
            ValueTask.FromResult<ImmutableArray<byte>?>(null);
        ValueTask<string?> ISecretStore.ReadAsync(string name, CancellationToken cancellationToken) =>
            ValueTask.FromResult<string?>(null);
        public ValueTask WriteAsync(string name, ImmutableArray<byte> data, CancellationToken cancellationToken) =>
            throw new NotSupportedException("The setup preview cannot save settings.");
        public ValueTask DeleteAsync(string name, CancellationToken cancellationToken) =>
            throw new NotSupportedException("The setup preview cannot delete settings.");
        public ValueTask WriteAsync(string name, string? value, CancellationToken cancellationToken) =>
            throw new NotSupportedException("The setup preview cannot save credentials.");
    }
}

internal sealed class LinuxGameFiles : IGameFiles, IGameFileSource
{
    internal GameFilesLook? Look(string root)
    {
        try { return GameFilesCheck.Look(this, root); }
        catch (GameFilesUnreadableException) { return null; }
    }

    public bool IsRegularFile(string root, string relativePath)
    {
        try
        {
            using var file = OpenGameFile(root, relativePath);
            return true;
        }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException or ArgumentException)
        {
            return false;
        }
    }

    internal static bool IsDirectory(string path)
    {
        try
        {
            using var folder = OpenDirectory(path);
            return true;
        }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException or ArgumentException)
        {
            return false;
        }
    }

    // Enumerate the checked directory even if its path is replaced during discovery.
    // The returned paths are checked again before reading any files.
    internal static string[] ChildFolders(string root, int limit)
    {
        using var folder = OpenDirectory(root);
        var options = new EnumerationOptions { AttributesToSkip = FileAttributes.ReparsePoint };
        return Directory.EnumerateDirectories(Descriptor(folder), "*", options)
            .Take(limit).Select(path => Path.Join(root, Path.GetFileName(path))).Order(StringComparer.Ordinal).ToArray();
    }

    // The native Linux filesystem folds ASCII and takes the bytewise-smallest
    // equivalent name even when an exact match exists (com_fileaccess.c).
    // Apply this only to game archives. Settings, executables and Steam
    // metadata continue to use literal, no-link lookups.
    private static string Fold(string name) => string.Create(name.Length, name, static (result, source) =>
    {
        for (int i = 0; i < source.Length; i++)
            result[i] = source[i] is >= 'A' and <= 'Z' ? (char)(source[i] + 32) : source[i];
    });

    private static IEnumerable<string> Names(SafeFileHandle folder) =>
        Directory.EnumerateFileSystemEntries(Descriptor(folder)).Select(path => Path.GetFileName(path));

    private static string GameName(SafeFileHandle folder, string name)
    {
        string wanted = Fold(name);
        return Names(folder).Where(entry => entry.Length == wanted.Length && Fold(entry) == wanted).Min(StringComparer.Ordinal)
            ?? throw new FileNotFoundException();
    }

    private static SafeFileHandle OpenMain(string root)
    {
        using var folder = OpenDirectory(root);
        return Child(folder, GameName(folder, "main"), directory: true);
    }

    internal static string InstalledMain(string root)
    {
        using var folder = OpenDirectory(root);
        string name = GameName(folder, "main");
        using var main = Child(folder, name, directory: true);
        return Path.Join(root, name);
    }

    // Resolve only the two well-known directory names. Profile entries keep
    // their original spelling when the selected config is opened for review.
    internal static string InstalledPlayers(string root)
    {
        string path = InstalledMain(root);
        using var main = OpenDirectory(path);
        return Path.Join(path, GameName(main, "players"));
    }

    internal static FileStream OpenDll(string root)
    {
        using var folder = OpenDirectory(root);
        return Open(folder, GameName(folder, "mss32.dll"));
    }

    private static FileStream OpenGameFile(string root, string relative)
    {
        string[] names = RelativeNames(relative);
        if (names.Length == 2 && Fold(names[0]) == "main" && names[1].EndsWith(".iwd", StringComparison.OrdinalIgnoreCase))
        {
            using var main = OpenMain(root);
            return Open(main, GameName(main, names[1]));
        }
        return OpenExact(root, names);
    }

    internal bool HasStockArchive(string root)
    {
        using var main = OpenMain(root);
        return Names(main).Any(name => GameArchives.Required.Contains("main/" + Fold(name)) &&
            IsRegularFile(root, "main/" + name));
    }

    public ImmutableArray<GameFile> List(string root)
    {
        using var main = OpenMain(root);
        var files = ImmutableArray.CreateBuilder<GameFile>();
        var archives = Names(main).Where(name => name.EndsWith(".iwd", StringComparison.OrdinalIgnoreCase))
            .Order(StringComparer.Ordinal).DistinctBy(Fold);
        foreach (string name in archives)
        {
            using var file = Child(main, name, directory: false);
            var info = Inspect(file);
            if ((info.Mode & FileType) != Regular)
                continue;
            if (info.Seconds < DateTimeOffset.MinValue.ToUnixTimeSeconds() ||
                info.Seconds > DateTimeOffset.MaxValue.ToUnixTimeSeconds())
                throw new IOException("An archive has an invalid modification time.");
            var modified = DateTimeOffset.FromUnixTimeSeconds(info.Seconds).AddTicks(info.Nanoseconds / 100);
            files.Add(new GameFile("main/" + name, info.Size, modified));
        }
        return files.ToImmutable();
    }

    Stream IGameFileSource.Open(string root, string relativePath) => OpenGameFile(root, relativePath);

    internal static bool HasPrivateFile(string root, string name, long size)
    {
        try
        {
            using var parent = OpenDirectory(root);
            using var file = Child(parent, name, directory: false);
            var stat = Inspect(file);
            return (stat.Mode & FileType) == Regular && (stat.Mode & 0x3f) == 0 && stat.Size == size;
        }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException) { return false; }
    }

    internal static FileStream Open(string root, string relative) => OpenExact(root, RelativeNames(relative));

    private static FileStream OpenExact(string root, string[] names)
    {
        using var parent = OpenDirectory(root, names[..^1]);
        return Open(parent, names[^1]);
    }

    internal static string[] RelativeNames(string relative)
    {
        string[] names = relative.Split('/');
        if (names.Any(name => name is "" or "." or ".." || name.Contains('\\') || name.Contains('\0')))
            throw new IOException("The file name is outside the selected folder.");
        return names;
    }

    internal static FileStream Open(SafeFileHandle parent, string name)
    {
        using var file = Child(parent, name, directory: false);
        if ((Inspect(file).Mode & FileType) != Regular)
            throw new IOException("The selected file is a link or an unexpected file type.");
        // Open the inspected inode, even if its directory entry has since been replaced.
        return new FileStream(Descriptor(file), FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete);
    }

    internal static string NormalizeFolder(string path)
    {
        if (!Path.IsPathFullyQualified(path) || path.StartsWith("//", StringComparison.Ordinal) || path.Contains('\0'))
            throw new IOException("Choose a local folder using its full path.");
        return Path.TrimEndingDirectorySeparator(Path.GetFullPath(path));
    }

    // O_PATH checks the entry itself without opening a device or waiting on a pipe.
    // O_DIRECTORY and O_NOFOLLOW reject links at every step from the filesystem root.
    private const int PathOnly = 0x200000, CloseOnExec = 0x80000;

    // These flags differ between the x86-64 game target and the ARM64 build host.
    private static int EntryFlags(bool directory) => RuntimeInformation.ProcessArchitecture switch
    {
        Architecture.X64 => 0x20000 | (directory ? 0x10000 : 0),
        Architecture.Arm64 => 0x8000 | (directory ? 0x4000 : 0),
        _ => throw new PlatformNotSupportedException("Linux folder access requires x86-64 or ARM64.")
    };
    private const int FileType = 0xf000, Regular = 0x8000;
    private const int AtCurrentDirectory = -100, AtEmptyPath = 0x1000;
    private const uint StatType = 1, StatModified = 0x40, StatSize = 0x200;

    internal static SafeFileHandle OpenDirectory(string root, params string[] children) =>
        WalkDirectory(root, children, create: false);

    internal static SafeFileHandle CreatePrivateDirectory(string root) =>
        WalkDirectory(root, [], create: true);

    internal static FileStream CreatePrivateFile(string path, FileShare share)
    {
        if (!OperatingSystem.IsLinux())
            throw new PlatformNotSupportedException();
        return new(path, new FileStreamOptions
        {
            Mode = FileMode.CreateNew, Access = FileAccess.Write, Share = share,
            UnixCreateMode = UnixFileMode.UserRead | UnixFileMode.UserWrite, BufferSize = 1
        });
    }

    private static SafeFileHandle WalkDirectory(string root, string[] children, bool create)
    {
        string folder = NormalizeFolder(root);
        var current = OpenAt(AtCurrentDirectory, "/", directory: true);
        try
        {
            foreach (string name in folder.Split('/', StringSplitOptions.RemoveEmptyEntries).Concat(children))
            {
                SafeFileHandle next;
                try { next = Child(current, name, directory: true); }
                catch (FileNotFoundException) when (create)
                {
                    const int alreadyExists = 17;
                    const uint ownerOnly = 0x1c0; // 0700
                    if (MakeDirectoryAt(current, name, ownerOnly) != 0 && Marshal.GetLastPInvokeError() != alreadyExists)
                        throw FileError(Marshal.GetLastPInvokeError());
                    next = Child(current, name, directory: true);
                }
                current.Dispose();
                current = next;
            }
            return current;
        }
        catch
        {
            current.Dispose();
            throw;
        }
    }

    internal static SafeFileHandle OpenChildDirectory(SafeFileHandle parent, string name) =>
        Child(parent, name, directory: true);

    private static SafeFileHandle Child(SafeFileHandle parent, string name, bool directory)
    {
        if (name is "" or "." or ".." || name.Contains('/') || name.Contains('\0'))
            throw new IOException("A single file name is required.");
        try { return OpenAt((int)parent.DangerousGetHandle(), name, directory); }
        finally { GC.KeepAlive(parent); }
    }

    private static SafeFileHandle OpenAt(int parent, string name, bool directory)
    {
        int fd = OpenAtNative(parent, name, PathOnly | CloseOnExec | EntryFlags(directory));
        return fd < 0 ? throw FileError(Marshal.GetLastPInvokeError()) : new SafeFileHandle(fd, ownsHandle: true);
    }

    internal static string Descriptor(SafeFileHandle file) => $"/proc/self/fd/{file.DangerousGetHandle()}";

    private static Statx Inspect(SafeFileHandle file)
    {
        const uint fields = StatType | StatModified | StatSize;
        if (StatxNative(file, "", AtEmptyPath, fields, out var info) != 0)
            throw FileError(Marshal.GetLastPInvokeError());
        if ((info.Mask & fields) != fields)
            throw new IOException("The filesystem did not supply the file type, size and date.");
        return info;
    }

    private static Exception FileError(int error) => error switch
    {
        1 or 13 => new UnauthorizedAccessException(),
        2 => new FileNotFoundException(),
        20 => new DirectoryNotFoundException(),
        _ => new IOException($"Linux could not open a file in the selected folder (error {error}).")
    };

    // Linux statx has the same layout on all architectures.
    [StructLayout(LayoutKind.Explicit, Size = 256)]
    private struct Statx
    {
        [FieldOffset(0)] internal uint Mask;
        [FieldOffset(28)] internal ushort Mode;
        [FieldOffset(40)] internal long Size;
        [FieldOffset(112)] internal long Seconds;
        [FieldOffset(120)] internal uint Nanoseconds;
    }

    [DllImport("libc", EntryPoint = "mkdirat", SetLastError = true)]
    private static extern int MakeDirectoryAt(SafeFileHandle parent, [MarshalAs(UnmanagedType.LPUTF8Str)] string name, uint mode);

    [DllImport("libc", EntryPoint = "openat", SetLastError = true)]
    private static extern int OpenAtNative(int parent, [MarshalAs(UnmanagedType.LPUTF8Str)] string name, int flags);

    [DllImport("libc", EntryPoint = "statx", SetLastError = true)]
    private static extern int StatxNative(SafeFileHandle file, [MarshalAs(UnmanagedType.LPUTF8Str)] string name,
        int flags, uint mask, out Statx info);
}
