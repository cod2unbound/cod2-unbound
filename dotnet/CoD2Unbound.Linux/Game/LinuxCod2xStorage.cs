using CoD2Unbound.Core;

namespace CoD2Unbound.Linux;

internal sealed class LinuxCod2xStorage(string root, string game) : Cod2xStorage(root, game)
{
    protected override IDisposable Lock() =>
        LinuxGameSession.OpenLeaseAsync(Home, LockName, default).AsTask().GetAwaiter().GetResult();

    protected override FileStream Open(string folder, string name) =>
        name == "mss32.dll" ? LinuxGameFiles.OpenDll(folder) : LinuxGameFiles.Open(folder, name);

    protected override IDisposable Pin(string directory, out string path, out Func<string, FileStream> open)
    {
        var handle = LinuxGameFiles.CreatePrivateDirectory(directory);
        path = LinuxGameFiles.Descriptor(handle);
        open = name => LinuxGameFiles.Open(handle, name);
        return handle;
    }

    protected override FileStream Create(string path) => LinuxGameFiles.CreatePrivateFile(path, FileShare.None);
    public override bool GameDataContains(string folder, string name) => new LinuxGameFiles().IsRegularFile(folder, name);
    public override bool SharesMainDirectory(string folder) =>
        LinuxGameFiles.NormalizeFolder(Home) == LinuxGameFiles.NormalizeFolder(folder);
}
