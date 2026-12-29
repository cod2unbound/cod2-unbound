using System.Runtime.InteropServices;
using Microsoft.Win32.SafeHandles;

namespace CoD2Unbound.Linux;

// Downloads and Library both keep one regular, user-owned file per private folder.
// Check the full stamp before moving it. A rename changes ctime but preserves Identity.
internal static class LinuxTrash
{
    internal sealed class RecoveryRequired(string name) : IOException(
        $"Couldn’t restore the Trash entry. Look for {name} in the launcher’s Trash folder.");

    internal static SafeFileHandle Private(string path, bool create = false)
    {
        var directory = create ? LinuxGameFiles.CreatePrivateDirectory(path) : LinuxGameFiles.OpenDirectory(path);
        const int emptyPath = 0x1000;
        const uint modeUid = 2 | 8;
        if (StatxAt(directory, "", emptyPath, modeUid, out var entry) == 0 && (entry.Mask & modeUid) == modeUid &&
            (entry.Mode & 0x1ff) == 0x1c0 && entry.Uid == EffectiveUser()) return directory;
        directory.Dispose();
        throw new IOException("Trash needs a private folder.");
    }

    internal readonly record struct Stamp(ulong Device, ulong Inode, long Size, long Modified, uint Nanos, long ChangedAt, uint ChangedNanos)
    {
        internal string Identity => $"{Device:x}-{Inode:x}-{Size:x}-{Modified:x}-{Nanos:x}";
    }

    internal static Stamp Inspect(SafeFileHandle directory, string name, string changed)
    {
        int noFollow = name.Length == 0 ? 0x1000 : 0x100; // AT_EMPTY_PATH on an open file, otherwise AT_SYMLINK_NOFOLLOW
        const uint fields = 1 | 4 | 8 | 0x40 | 0x80 | 0x100 | 0x200;
        if (StatxAt(directory, name, noFollow, fields, out var entry) != 0 || (entry.Mask & fields) != fields ||
            (entry.Mode & 0xf000) != 0x8000 || entry.Links != 1 || entry.Uid != EffectiveUser()) throw new IOException(changed);
        return new(entry.Device, entry.Inode, entry.Size, entry.Modified, entry.Nanos, entry.ChangedAt, entry.ChangedNanos);
    }

    // The confirmation belongs to one file. Claim that entry under a fresh name
    // and verify the rename before unlinking, even in a user-owned private bin.
    internal static void DeleteReviewed(SafeFileHandle directory, string name, Stamp expected, string changed)
    {
        const uint noReplace = 1;
        if (LinuxGameFiles.RelativeNames(name).Length != 1 || Inspect(directory, name, changed) != expected)
            throw new IOException(changed);
        string temporary = ".delete-" + Guid.NewGuid().ToString("N");
        if (RenameAt(directory, name, directory, temporary, noReplace) != 0)
            throw new IOException(changed);
        try
        {
            if (Inspect(directory, temporary, changed).Identity != expected.Identity)
                throw new IOException(changed);
            if (UnlinkAt(directory, temporary, 0) != 0) throw new IOException("Couldn’t delete this file.");
        }
        catch (IOException)
        {
            if (RenameAt(directory, temporary, directory, name, noReplace) != 0)
                throw new RecoveryRequired(temporary);
            throw;
        }
    }

    [DllImport("libc", EntryPoint = "renameat2", SetLastError = true)]
    private static extern int RenameAt(SafeFileHandle from, string source, SafeFileHandle to, string target, uint flags);

    [DllImport("libc", EntryPoint = "unlinkat", SetLastError = true)]
    private static extern int UnlinkAt(SafeFileHandle directory, string name, int flags);

    [StructLayout(LayoutKind.Explicit, Size = 256)]
    private struct Statx
    {
        [FieldOffset(0)] internal uint Mask;
        [FieldOffset(16)] internal uint Links;
        [FieldOffset(20)] internal uint Uid;
        [FieldOffset(28)] internal ushort Mode;
        [FieldOffset(32)] internal ulong Inode;
        [FieldOffset(40)] internal long Size;
        [FieldOffset(96)] internal long ChangedAt;
        [FieldOffset(104)] internal uint ChangedNanos;
        [FieldOffset(112)] internal long Modified;
        [FieldOffset(120)] internal uint Nanos;
        [FieldOffset(136)] internal ulong Device;
    }

    [DllImport("libc", EntryPoint = "statx", SetLastError = true)]
    private static extern int StatxAt(SafeFileHandle directory, string name, int flags, uint mask, out Statx entry);

    [DllImport("libc", EntryPoint = "geteuid")]
    private static extern uint EffectiveUser();
}
