using System.Runtime.InteropServices;
using CoD2Unbound.Core;
using Microsoft.Win32.SafeHandles;

namespace CoD2Unbound.Linux;

internal sealed class LinuxMatchHistory(LinuxSettingsFolder home, Func<bool> enabled, Func<bool> running)
{
    internal LinuxMatchHistory(LinuxLauncherSession app) : this(app.Folders.Data, () => app.Settings.MatchSummariesEnabled,
        () => app.Game.State.Running || !app.Processes.FindRunning(EngineRole.Client, default).IsEmpty) { }

    private const string Name = "matches.jsonl";
    private const string Changed = "The saved match summaries changed. Review them again.";
    private readonly SemaphoreSlim serial = new(1, 1);
    private MatchLibrary? latest;
    private Stamp reviewed;

    internal async Task<MatchLibrary> ReviewAsync(CancellationToken token = default)
    {
        await serial.WaitAsync(token).ConfigureAwait(false);
        try
        {
            latest = null;
            bool recording = enabled();
            return latest = await Task.Run(() => MatchLibrary.Load(recording, () =>
            {
                try
                {
                    using var file = LinuxGameFiles.Open(home.Root, "main/stats/" + Name);
                    var before = Inspect(file);
                    var matches = MatchSummaries.Read(file);
                    if (before != Inspect(file)) throw new IOException(Changed);
                    reviewed = before;
                    return matches;
                }
                catch (FileNotFoundException) { return []; }
            }), token).ConfigureAwait(false);
        }
        finally { serial.Release(); }
    }

    internal async Task<bool> DeleteAsync(MatchLibrary review, bool confirmed, CancellationToken token = default)
    {
        if (!confirmed || !review.CanDelete(gameRunning: false)) return false;
        await serial.WaitAsync(token).ConfigureAwait(false);
        try
        {
            if (!ReferenceEquals(review, latest)) throw new IOException(Changed);
            latest = null;
            RequireIdle();
            await using var launch = await LinuxGameSession.OpenLeaseAsync(home.Root, ".launcher-start.lock", token)
                .ConfigureAwait(false);
            RequireIdle();
            // The native writer locks this separate inode across history rotation.
            // Taking both leases excludes launches and an in-flight MatchSummary_Finish.
            await using var writer = await LinuxGameSession.OpenLeaseAsync(home.Root, "main/stats/.matches.lock", token)
                .ConfigureAwait(false);
            using var folder = LinuxGameFiles.OpenDirectory(home.Root, "main", "stats");
            using var file = LinuxGameFiles.Open(folder, Name);
            if (Inspect(file) != reviewed) throw new IOException(Changed);
            RequireIdle();
            token.ThrowIfCancellationRequested();
            DeleteReviewed(folder, file);
            return true;
        }
        finally { serial.Release(); }
    }

    private void RequireIdle()
    {
        if (running()) throw new IOException("Quit the game before deleting match summaries.");
    }

    private void DeleteReviewed(SafeFileHandle folder, FileStream file)
    {
        // Detach just this name and compare the detached inode to the open file
        // before unlinking. A later publication at matches.jsonl must survive.
        string pending = $".delete-matches-{Guid.NewGuid():N}";
        const uint noReplace = 1;
        if (RenameAt(folder, Name, folder, pending, noReplace) != 0)
            throw new IOException("Could not move the reviewed match summaries for deletion.");
        try
        {
            using var moved = LinuxGameFiles.Open(folder, pending);
            var after = Inspect(moved);
            // Renaming updates ctime. Size and the content timestamp must still match.
            var prior = after with { ChangedAt = reviewed.ChangedAt, ChangedNanos = reviewed.ChangedNanos };
            if (after != Inspect(file) || prior != reviewed) throw new IOException(Changed);
            File.Delete(Path.Join(LinuxGameFiles.Descriptor(folder), pending));
        }
        catch
        {
            if (RenameAt(folder, pending, folder, Name, noReplace) != 0)
                throw new IOException($"Could not restore the previous history. It remains in main/stats/{pending}.");
            throw;
        }
    }

    private readonly record struct Stamp(ulong Device, ulong Inode, long Bytes, long Modified, uint Nanos,
        long ChangedAt, uint ChangedNanos);

    private static Stamp Inspect(FileStream file)
    {
        const int emptyPath = 0x1000;
        const uint fields = 4 | 8 | 0x40 | 0x80 | 0x100 | 0x200;
        // LinuxGameFiles.Open already requires a regular file and rejects links
        // in the entire path. Also reject hard links and files owned by others.
        if (StatxAt(file.SafeFileHandle, "", emptyPath, fields, out var value) != 0 ||
            (value.Mask & fields) != fields || value.Links != 1 || value.Uid != EffectiveUser())
            throw new IOException("Could not verify the private match history.");
        return new(value.Device, value.Inode, value.Bytes, value.Modified, value.Nanos, value.ChangedAt, value.ChangedNanos);
    }

    [StructLayout(LayoutKind.Explicit, Size = 256)]
    private struct Statx
    {
        [FieldOffset(0)] internal uint Mask;
        [FieldOffset(16)] internal uint Links;
        [FieldOffset(20)] internal uint Uid;
        [FieldOffset(32)] internal ulong Inode;
        [FieldOffset(40)] internal long Bytes;
        [FieldOffset(96)] internal long ChangedAt;
        [FieldOffset(104)] internal uint ChangedNanos;
        [FieldOffset(112)] internal long Modified;
        [FieldOffset(120)] internal uint Nanos;
        [FieldOffset(136)] internal ulong Device;
    }

    [DllImport("libc", EntryPoint = "statx")]
    private static extern int StatxAt(SafeFileHandle directory, string name, int flags, uint mask, out Statx entry);

    [DllImport("libc", EntryPoint = "renameat2")]
    private static extern int RenameAt(SafeFileHandle source, string name, SafeFileHandle destination, string target, uint flags);

    [DllImport("libc", EntryPoint = "geteuid")]
    private static extern uint EffectiveUser();
}
