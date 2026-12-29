using CoD2Unbound.Core;

namespace CoD2Unbound.Linux;

// Windows profiles live beside the original archives. Only the active profile marker
// is read during discovery. Opening a config requires a separate review action.
internal sealed class LinuxInstalledProfiles : IWindowsProfileFiles
{
    internal static Task<WindowsProfileCandidate?> SuggestAsync(string game, CancellationToken token = default) =>
        Task.Run(() =>
        {
            if (!Valid(game)) return null;
            try
            {
                string root = LinuxGameFiles.NormalizeFolder(game);
                string players = LinuxGameFiles.InstalledPlayers(root);
                var files = new LinuxInstalledProfiles(root + "/main/players", players);
                var found = WindowsProfiles.FindSetupProfile(files, root, token);
                return found is null ? null : found with
                {
                    PlayersPath = players,
                    ConfigPath = files.Resolve(found.ConfigPath)
                };
            }
            catch (Exception error) when (error is IOException or UnauthorizedAccessException) { return null; }
        }, token);

    internal static Task<WindowsProfileDiscovery> BrowseAsync(string folder, CancellationToken token = default) =>
        Task.Run(() => Valid(folder)
            ? WindowsProfiles.Find(new LinuxInstalledProfiles(), [], [folder], cancellationToken: token)
            : new WindowsProfileDiscovery([], false, 0), token);

    private readonly string? expected;
    private readonly string? actual;

    private LinuxInstalledProfiles(string? expected = null, string? actual = null) =>
        (this.expected, this.actual) = (expected, actual);

    private static bool Valid(string folder) => Path.IsPathFullyQualified(folder) &&
        !folder.StartsWith("//", StringComparison.Ordinal) && !folder.Contains('\\') &&
        !folder.Any(char.IsControl) && !folder.Split('/').Any(name => name is "." or "..");

    private string Resolve(string path)
    {
        if (expected is null) return path;
        if (path == expected) return actual!;
        if (!path.StartsWith(expected + "/", StringComparison.Ordinal)) throw new IOException();
        return actual + path[expected.Length..];
    }

    private string Relative(string root, string path)
    {
        string resolved = Resolve(path);
        if (!resolved.StartsWith(root + "/", StringComparison.Ordinal)) throw new IOException();
        return resolved[(root.Length + 1)..];
    }

    private Microsoft.Win32.SafeHandles.SafeFileHandle OpenDirectory(string root, string path) =>
        path == root ? LinuxGameFiles.OpenDirectory(root) :
        LinuxGameFiles.OpenDirectory(root, LinuxGameFiles.RelativeNames(Relative(root, path)));

    public bool IsDirectory(string root, string path)
    {
        try
        {
            using var dir = OpenDirectory(root, path);
            return true;
        }
        catch (Exception error) when (error is FileNotFoundException or DirectoryNotFoundException) { return false; }
    }

    public IEnumerable<string> EnumerateNames(string root, string path)
    {
        using var dir = OpenDirectory(root, path);
        foreach (var file in Directory.EnumerateFileSystemEntries(LinuxGameFiles.Descriptor(dir)))
            yield return Path.GetFileName(file);
    }

    public bool IsRegularFile(string root, string path)
    {
        try
        {
            using var file = LinuxGameFiles.Open(root, Relative(root, path));
            return true;
        }
        catch (Exception error) when (error is FileNotFoundException or DirectoryNotFoundException) { return false; }
    }

    public byte[]? ReadPrefix(string root, string path, int maximumBytes)
    {
        if (Path.GetFileName(path) != "active.txt" || maximumBytes is < 1 or > 257) throw new IOException();
        using var file = LinuxGameFiles.Open(root, Relative(root, path));
        var bytes = new byte[Math.Min(maximumBytes, file.Length)];
        file.ReadExactly(bytes);
        return bytes;
    }
}
