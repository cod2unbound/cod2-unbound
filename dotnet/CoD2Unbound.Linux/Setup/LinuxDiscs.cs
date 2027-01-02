using System.Runtime.InteropServices;
using CoD2Unbound.Core;
using Microsoft.Win32.SafeHandles;

namespace CoD2Unbound.Linux;

internal sealed class LinuxDiscs : IDisposable
{
    private readonly string? runtimeDirectory;
    private readonly DiscSelection selection;

    internal LinuxDiscs(string? runtimeDirectory, string diskTemp = "/var/tmp")
    {
        this.runtimeDirectory = runtimeDirectory;
        selection = new(StringComparer.Ordinal, TemporaryCopy, () => TemporarySpace(diskTemp));
    }

    private SafeFileHandle? storage;
    internal bool CanEject => selection.CanEject;
    public void Dispose() => selection.Dispose();

    // A portal grant hides the backing drive. Preserve an incomplete set before
    // the player ejects the disc, including when a later grant reuses its path.
    internal static bool IsMedia(string path, string? runtime) =>
        path.StartsWith("/run/media/", StringComparison.Ordinal) ||
        path.StartsWith("/media/", StringComparison.Ordinal) ||
        (!string.IsNullOrEmpty(runtime) && path.StartsWith(Path.Join(runtime, "doc") + "/", StringComparison.Ordinal)) ||
        new DriveInfo(path).DriveType == DriveType.CDRom;

    internal DiscInstall Read(string root)
    {
        string source = LinuxGameFiles.NormalizeFolder(root);
        bool media = IsMedia(source, runtimeDirectory);
        try { return selection.Add(source, () => Scan(source), media); }
        finally
        {
            storage?.Dispose();
            storage = null;
        }
    }

    // Only incomplete media need storage. TMPDIR may be a small memory
    // filesystem. Pin the disk folder for both the space check and the copy.
    private long TemporarySpace(string diskTemp)
    {
        try
        {
            storage = LinuxGameFiles.OpenDirectory(diskTemp);
            TemporaryCopy().Output.Dispose();
        }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException)
        {
            storage?.Dispose();
            string? cache = Environment.GetEnvironmentVariable("XDG_CACHE_HOME");
            if (string.IsNullOrEmpty(cache) || !Path.IsPathFullyQualified(cache))
                cache = Path.Join(Environment.GetFolderPath(Environment.SpecialFolder.UserProfile), ".cache");
            storage = LinuxGameFiles.CreatePrivateDirectory(Path.Join(cache, "cod2-unbound"));
        }
        return new DriveInfo(LinuxGameFiles.Descriptor(storage)).AvailableFreeSpace;
    }

    private (FileStream Output, Func<Stream> Open) TemporaryCopy()
    {
        string path = Path.Join(LinuxGameFiles.Descriptor(storage!), Path.GetRandomFileName());
        var file = LinuxGameFiles.CreatePrivateFile(path, FileShare.Read | FileShare.Delete);
        try
        {
            // Keep no named copy of a player's disc, even after an abrupt exit.
            File.Delete(path);
            return (file, () => File.OpenRead(LinuxGameFiles.Descriptor(file.SafeFileHandle)));
        }
        catch
        {
            file.Dispose();
            throw;
        }
    }

    private static IEnumerable<DiscFile> Scan(string root, string relative = "")
    {
        using var folder = LinuxGameFiles.OpenDirectory(Path.Join(root, relative));
        foreach (var entry in new DirectoryInfo(LinuxGameFiles.Descriptor(folder)).EnumerateFileSystemInfos())
        {
            if ((entry.Attributes & FileAttributes.ReparsePoint) != 0) continue;
            string name = Path.Join(relative, entry.Name);
            if (entry is DirectoryInfo)
            {
                if (name.ToLowerInvariant() is "main" or "data" or "data/main" or "setup" or "setup/data" or "setup/data/main")
                    foreach (var child in Scan(root, name)) yield return child;
            }
            else if (DiscInstall.IsInput(entry.Name))
            {
                using var input = LinuxGameFiles.Open(folder, entry.Name);
                yield return new(entry.Name, input.Length, () => LinuxGameFiles.Open(root, name));
            }
        }
    }

    internal static string Install(DiscInstall plan, string parent)
    {
        parent = LinuxGameFiles.NormalizeFolder(parent);
        string destination = Path.Join(parent, DiscInstall.FolderName);
        if (DiscInstall.PathProblem(destination) is { } problem) throw new IOException(problem);
        const string exists = "Choose a folder that doesn’t already contain Call of Duty 2.";
        using var directory = LinuxGameFiles.OpenDirectory(parent);
        string pinned = LinuxGameFiles.Descriptor(directory);
        if (Path.Exists(Path.Join(pinned, DiscInstall.FolderName))) throw new IOException(exists);
        long free = new DriveInfo(pinned).AvailableFreeSpace;
        plan.CheckSpace(free);
        string stage = ".cod2-install-" + Guid.NewGuid().ToString("N");
        const uint ownerOnly = 0x1c0, noReplace = 1;
        if (MkdirAt(directory, stage, ownerOnly) != 0)
            throw new IOException("Choose a folder where you can save the game.");
        using var staging = LinuxGameFiles.OpenChildDirectory(directory, stage);
        SafeFileHandle? main = null;
        List<string> created = [];
        try
        {
            if (MkdirAt(staging, "main", ownerOnly) != 0)
                throw new IOException("Couldn’t create the game folder.");
            main = LinuxGameFiles.OpenChildDirectory(staging, "main");
            plan.Copy(name =>
            {
                var output = LinuxGameFiles.CreatePrivateFile(Path.Join(LinuxGameFiles.Descriptor(main), name),
                    FileShare.None);
                created.Add(name);
                return output;
            }, free);
            var result = GameFilesCheck.Full(new LinuxGameFiles(), Path.Join(parent, stage), new(), TimeProvider.System);
            if (!result.Damaged.IsEmpty || result.Files.Length != plan.Count)
                throw new IOException("A game archive is damaged. Check the discs and try again.");
            if (RenameAt(directory, stage, directory, DiscInstall.FolderName, noReplace) != 0)
                throw new IOException(Marshal.GetLastPInvokeError() == 17 ? exists : "Couldn’t save the game folder.");
            return destination;
        }
        catch
        {
            // Remove only files created by this attempt, even if a folder
            // was moved or another entry appeared while copying.
            const int removeDirectory = 0x200;
            if (main is not null)
            {
                foreach (string name in created) UnlinkAt(main, name, 0);
                UnlinkAt(staging, "main", removeDirectory);
            }
            UnlinkAt(directory, stage, removeDirectory);
            throw;
        }
        finally { main?.Dispose(); }
    }

    [DllImport("libc", EntryPoint = "unlinkat")]
    private static extern int UnlinkAt(SafeFileHandle parent, string name, int flags);

    [DllImport("libc", EntryPoint = "mkdirat")]
    private static extern int MkdirAt(SafeFileHandle parent, string name, uint mode);
    [DllImport("libc", EntryPoint = "renameat2", SetLastError = true)]
    private static extern int RenameAt(SafeFileHandle from, string source, SafeFileHandle to, string target, uint flags);
}

internal sealed partial class LinuxLauncherSession
{
    internal string InstallDiscs(DiscInstall plan, string parent)
    {
        if (OwnFolder(Path.Join(parent, DiscInstall.FolderName)))
            throw new IOException("Choose a folder outside CoD2 Unbound.");
        return LinuxDiscs.Install(plan, parent);
    }
}
