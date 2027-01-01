using CoD2Unbound.Core;

namespace CoD2Unbound.Windows.Platform;

internal sealed class WindowsCod2xStorage(string root, string game) : Cod2xStorage(root, game)
{
    protected override IDisposable Lock()
    {
        using var folder = new WindowsFiles.DirectoryHandles(Home, create: true);
        return WindowsFiles.OpenExclusiveLock(WindowsFiles.Under(Home, LockName));
    }

    protected override FileStream Open(string folder, string name) => WindowsFiles.Open(folder, name);

    protected override IDisposable Pin(string directory, out string path, out Func<string, FileStream> open)
    {
        path = directory;
        open = name => WindowsFiles.Open(directory, name);
        return new WindowsFiles.DirectoryHandles(directory, create: true);
    }

    protected override FileStream Create(string path) => new(path, FileMode.CreateNew, FileAccess.Write, FileShare.None);
    public override bool GameDataContains(string folder, string name) => new WindowsFiles().IsRegularFile(folder, name);

    public override bool SharesMainDirectory(string folder)
    {
        string home = WindowsFiles.RealPath(Home) ?? WindowsFiles.NormalizeFolder(Home);
        string data = WindowsFiles.RealPath(folder) ?? WindowsFiles.NormalizeFolder(folder);
        return home.Equals(data, StringComparison.OrdinalIgnoreCase);
    }
}
