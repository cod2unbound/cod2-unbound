using System.Collections.Immutable;
using System.Runtime.InteropServices;
using CoD2Unbound.Core;
using Microsoft.Win32.SafeHandles;

namespace CoD2Unbound.Linux;

internal sealed class LinuxConfigProfiles(string home, FileStream? heldLease = null) : IConfigProfileFiles, IConfigProfileTrash
{
    private const string Players = "main/players";
    private const string Stage = ".studio-create-";
    internal const string Trash = Players + "/.studio-trash";
    private readonly LinuxSettingsFolder storage = new(home, allowNestedWrites: true);

    public IDisposable Acquire(CancellationToken cancellationToken)
    {
        cancellationToken.ThrowIfCancellationRequested();
        if (heldLease is null)
            return LinuxGameSession.OpenLeaseAsync(home, Players + "/.studio.lock", cancellationToken)
                .AsTask().GetAwaiter().GetResult();
        ObjectDisposedException.ThrowIf(heldLease.SafeFileHandle.IsClosed, heldLease);
        return BorrowedLease.Instance;
    }

    private sealed class BorrowedLease : IDisposable
    {
        internal static BorrowedLease Instance { get; } = new();
        public void Dispose() { }
    }

    public ImmutableArray<byte>? Read(string path)
    {
        CheckPath(path);
        try
        {
            using var input = LinuxGameFiles.Open(home, path);
            long length = input.Length;
            if (length > 16 * 1024 * 1024)
                throw new IOException("The loadout file is too large.");
            byte[] data = new byte[(int)length];
            input.ReadExactly(data);
            if (input.ReadByte() != -1)
                throw new IOException("The loadout changed while being read. Refresh before editing.");
            return ImmutableCollectionsMarshal.AsImmutableArray(data);
        }
        catch (FileNotFoundException) { return null; }
    }

    public void WriteAtomic(string path, ImmutableArray<byte> data)
    {
        CheckPath(path);
        storage.WriteAsync(path, data, default).AsTask().GetAwaiter().GetResult();
    }

    public void DeleteFile(string path)
    {
        CheckPath(path);
        storage.DeleteAsync(path, default).GetAwaiter().GetResult();
    }

    public bool DirectoryExists(string path)
    {
        try
        {
            using var directory = LinuxGameFiles.OpenDirectory(home, CheckPath(path));
            return true;
        }
        catch (FileNotFoundException) { return false; }
    }

    public ImmutableArray<string> ListDirectories(string path) => List(path, directories: true);
    public ImmutableArray<string> ListFiles(string path) => List(path, directories: false);

    private ImmutableArray<string> List(string path, bool directories)
    {
        try
        {
            using var directory = LinuxGameFiles.OpenDirectory(home, CheckPath(path));
            var root = new DirectoryInfo(LinuxGameFiles.Descriptor(directory));
            return [.. root.EnumerateFileSystemInfos().Where(item =>
                    (item.Attributes & FileAttributes.ReparsePoint) == 0 &&
                    item.Attributes.HasFlag(FileAttributes.Directory) == directories)
                .Select(item => item.Name).Order(StringComparer.Ordinal)];
        }
        catch (FileNotFoundException) { return []; }
    }

    public void PublishDirectory(string staging, string target)
    {
        if (!Owned(Player(staging), Stage))
            throw new ConfigProfileException(ConfigProfileFailure.UnsafePath);
        ValidateProfile(target);
        Rename(staging, target);
    }

    public void DeleteOwnedDirectory(string path)
    {
        // Core verifies a disposable connection copy's metadata and original selection before removal.
        string name = Player(path);
        if (!Owned(name, Stage) && !Owned(name, "csconn"))
            throw new ConfigProfileException(ConfigProfileFailure.UnsafePath);
        if (!DirectoryExists(path))
            return;
        using var parent = LinuxGameFiles.OpenDirectory(home, "main", "players");
        // Unix Directory.Delete unlinks nested symlinks as leaf entries.
        Directory.Delete(Path.Join(LinuxGameFiles.Descriptor(parent), name), recursive: true);
    }

    // Removed profiles stay in <game home>/main/players/.studio-trash/<id>-<guid>.
    // Keeping the directory on the same filesystem makes the move atomic. Nothing here expires.
    public ConfigProfileTrashHandle Move(string path)
    {
        string id = ValidateProfile(path);
        using var trash = LinuxGameFiles.CreatePrivateDirectory(Path.Join(home, Trash));
        string token = $"{id}-{Guid.NewGuid():N}";
        Rename(path, Trash + "/" + token);
        return new(token);
    }

    internal IEnumerable<(string Id, ConfigProfileTrashHandle Handle)> Trashed()
    {
        foreach (string token in ListDirectories(Trash))
            if (token.Length >= 34 && token[^33] == '-' && Guid.TryParseExact(token[^32..], "N", out _) &&
                ValidId(token[..^33]))
                yield return (token[..^33], new(token));
    }

    public void Restore(ConfigProfileTrashHandle handle, string target)
    {
        string id = ValidateProfile(target);
        if (!Owned(handle.Token, id + "-"))
            throw new ConfigProfileException(ConfigProfileFailure.UnsafePath);
        Rename(Trash + "/" + handle.Token, target);
    }

    private void Rename(string from, string to)
    {
        string[] source = CheckPath(from), target = CheckPath(to);
        using var sourceParent = LinuxGameFiles.OpenDirectory(home, source[..^1]);
        using var targetParent = LinuxGameFiles.OpenDirectory(home, target[..^1]);
        using var directory = LinuxGameFiles.OpenDirectory(home, source);
        // Even an empty directory created by another program between checking and renaming is preserved.
        const uint noReplace = 1;
        if (RenameAt(sourceParent, source[^1], targetParent, target[^1], noReplace) != 0)
            throw new ConfigProfileException(Marshal.GetLastPInvokeError() == 17
                ? ConfigProfileFailure.AlreadyExists : ConfigProfileFailure.CannotPublish);
    }

    [DllImport("libc", EntryPoint = "renameat2", SetLastError = true)]
    private static extern int RenameAt(SafeFileHandle sourceParent, string source, SafeFileHandle targetParent,
        string target, uint flags);

    private static string[] CheckPath(string path)
    {
        string[] parts = LinuxGameFiles.RelativeNames(path);
        if (parts.Length < 2 || parts[0] != "main" || (parts[1] != "players" &&
            (parts.Length != 2 || !parts[1].EndsWith(".cfg", StringComparison.Ordinal))))
            throw new ConfigProfileException(ConfigProfileFailure.UnsafePath);
        return parts;
    }

    private static string Player(string path)
    {
        var parts = CheckPath(path);
        return parts.Length == 3 ? parts[2] : throw new ConfigProfileException(ConfigProfileFailure.UnsafePath);
    }

    private static string ValidateProfile(string path)
    {
        string id = Player(path);
        return ValidId(id) ? id : throw new ConfigProfileException(ConfigProfileFailure.InvalidIdentifier);
    }

    private static bool ValidId(string id) => id.Length is >= 1 and <= 41 && char.IsAsciiLetterOrDigit(id[0]) &&
        id.All(character => char.IsAsciiLetterOrDigit(character) || character is '.' or '_' or '-');

    private static bool Owned(string name, string prefix) => name.StartsWith(prefix, StringComparison.Ordinal) &&
        name.Length == prefix.Length + 32 && name[prefix.Length..].All(char.IsAsciiHexDigitLower);
}
