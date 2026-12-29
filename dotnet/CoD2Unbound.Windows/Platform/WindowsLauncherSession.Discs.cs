using CoD2Unbound.Core;

namespace CoD2Unbound.Windows.Platform;

internal sealed partial class WindowsLauncherSession
{
    internal static DiscInstall ReadDiscs(string[] roots)
    {
        if (roots.Length > 32)
            throw new IOException("Choose just the folders from one copy of the game.");
        var selected = new List<DiscFile>();
        foreach (string root in roots.Distinct(StringComparer.OrdinalIgnoreCase))
        {
            foreach (string suffix in new[] { "", "main", "Data", @"Data\main", "Setup", @"Setup\Data", @"Setup\Data\main" })
            {
                string folder = Path.Join(WindowsFiles.NormalizeFolder(root), suffix);
                if (!Directory.Exists(folder))
                    continue;
                using var held = new WindowsFiles.DirectoryHandles(folder);
                foreach (var item in new DirectoryInfo(folder).EnumerateFiles())
                {
                    if ((item.Attributes & FileAttributes.ReparsePoint) != 0)
                        continue;
                    if (GameFilesCheck.IsGameArchive(item.Name) || item.Name.Equals("data1.hdr", StringComparison.OrdinalIgnoreCase)
                        || (item.Name.StartsWith("data", StringComparison.OrdinalIgnoreCase) && item.Name.EndsWith(".cab", StringComparison.OrdinalIgnoreCase)))
                        selected.Add(new(item.Name, item.Length, () => WindowsFiles.Open(folder, item.Name, FileShare.Read)));
                }
            }
        }
        return new(selected);
    }

    internal string InstallDiscs(DiscInstall plan, string parent)
    {
        using var held = new WindowsFiles.DirectoryHandles(parent);
        string destination = WindowsFiles.Under(parent, DiscInstall.FolderName);
        if (DiscInstall.PathProblem(destination) is { } problem)
            throw new IOException(problem);
        if (InOwnFolder(parent) || !WindowsFiles.CanSave(parent, directory: true))
            throw new IOException("Choose a folder outside the app where you can save the game.");
        if (Path.Exists(destination))
            throw new IOException("Choose a folder that doesn’t already contain Call of Duty 2.");
        if (CheckThisPC(null).Problem is { } system)
            throw new IOException(system);
        long free = new DriveInfo(Path.GetPathRoot(parent)!).AvailableFreeSpace;
        plan.CheckSpace(free);
        string stage = WindowsFiles.Under(parent, ".cod2-install-" + Guid.NewGuid().ToString("N"));
        string main = Path.Join(stage, "main");
        Directory.CreateDirectory(stage);
        try
        {
            using (new WindowsFiles.DirectoryHandles(main, create: true))
                plan.Copy(name => new FileStream(WindowsFiles.Under(main, name), FileMode.CreateNew, FileAccess.Write, FileShare.None), free);
            var result = GameFilesCheck.Full(files, stage, new GameFilesControl(), TimeProvider.System);
            if (!result.Damaged.IsEmpty || result.Files.Length != plan.Count)
                throw new IOException("A game archive is damaged. Check the discs and try again.");
            Directory.Move(stage, destination);
            return destination;
        }
        finally
        {
            if (Directory.Exists(stage))
                Directory.Delete(stage, recursive: true);
        }
    }
}
