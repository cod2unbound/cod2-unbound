using System.Collections.Immutable;
using CoD2Unbound.Core;

namespace CoD2Unbound.Linux;

internal static class LinuxInstallation
{
    internal static ImmutableArray<GameBinary> Binaries(string root)
    {
        if (!OperatingSystem.IsLinux()) throw new PlatformNotSupportedException();
        var result = ImmutableArray.CreateBuilder<GameBinary>();
        foreach (var (edition, folder) in new[] { (GameEdition.Original, "plain"), (GameEdition.Cod2x, "codx") })
        {
            string path = Path.Join(root, "engine", folder);
            foreach (var (role, file) in new[] { (EngineRole.Client, "cod2_linux"), (EngineRole.Dedicated, "cod2_lnxded") })
            {
                try
                {
                    using var executable = LinuxGameFiles.Open(path, file);
                    var execute = UnixFileMode.UserExecute | UnixFileMode.GroupExecute | UnixFileMode.OtherExecute;
                    if ((File.GetUnixFileMode(executable.SafeFileHandle) & execute) != 0)
                        result.Add(new(edition, role, Path.Join(path, file)));
                }
                catch (Exception error) when (error is IOException or UnauthorizedAccessException)
                {
                    // Report missing editions on the game data page. Another edition may still be playable.
                }
            }
        }
        return result.ToImmutable();
    }

    internal static LinuxUpdatePolicy UpdatePolicy(string root)
    {
        var files = new LinuxGameFiles();
        if (files.IsRegularFile(root, "flatpak"))
            return new("Quit and install the new verified Flatpak bundle. If you use a repository, update through your software center.");
        if (files.IsRegularFile(root, "appimage"))
            return new("Download the new AppImage and replace the old one after quitting.",
                version => $"CoD2-Unbound-{version}-x86_64.AppImage");
        if (files.IsRegularFile(root, "archive"))
            return new("Extract the new archive into an empty folder. Your settings and game files stay where they are.",
                version => $"CoD2-Unbound-{version}-linux-x86_64.tar.gz");
        return new("Use your distribution’s package manager to update CoD2 Unbound.");
    }
}
