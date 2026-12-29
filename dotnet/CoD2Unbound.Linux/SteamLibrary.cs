using System.Runtime.InteropServices;
using Microsoft.Win32.SafeHandles;

namespace CoD2Unbound.Linux;

// Steam owns the shortcut. Only the package markers and the chosen export directory are needed.
internal static class SteamLibrary
{
    internal const string Folder = "CoD2 Unbound Artwork";

    internal static string Target(string install)
    {
        var files = new LinuxGameFiles();
        if (files.IsRegularFile(install, "flatpak"))
            return "Select CoD2 Unbound from the installed applications. Steam needs the installed Flatpak entry.";
        if (files.IsRegularFile(install, "appimage"))
            return "Browse to the executable .AppImage in its permanent location. Keep it there after adding it.";
        if (files.IsRegularFile(install, "archive"))
            return "Browse to bin/cod2-unbound in the extracted folder. Keep the folder together in its permanent location.";
        return "Select CoD2 Unbound from the installed applications.";
    }

    internal readonly record struct Image(string Name, int Width, int Height);
    private static readonly Image[] Images = [
        new("Cover.png", 600, 900), new("Recent.png", 920, 430),
        new("Background.png", 3840, 1240), new("Icon.png", 256, 256)
    ];

    // Keep every write relative to a pinned directory. Only publish the folder after
    // all four renders succeed, even if another export finishes while we're drawing.
    internal static void SaveArtwork(string destination, Action<Image, FileStream> render)
    {
        if (destination != LinuxGameFiles.NormalizeFolder(destination) || destination == "/" ||
            destination.Split('/').Any(part => part.Equals("Steam", StringComparison.OrdinalIgnoreCase) ||
                part.Equals(".steam", StringComparison.OrdinalIgnoreCase) ||
                part.Equals("steamapps", StringComparison.OrdinalIgnoreCase) ||
                part.Equals("com.valvesoftware.Steam", StringComparison.OrdinalIgnoreCase)))
            throw new IOException("Choose a folder outside Steam.");

        using var parent = LinuxGameFiles.OpenDirectory(destination);
        string temporary = ".cod2-art-" + Guid.NewGuid().ToString("N");
        const uint ownerOnly = 0x1c0, noReplace = 1;
        if (MkdirAt(parent, temporary, ownerOnly) != 0)
            throw new IOException("Unable to create the artwork folder.");
        var created = new List<string>();
        try
        {
            using var staging = LinuxGameFiles.OpenChildDirectory(parent, temporary);
            try
            {
                foreach (var image in Images)
                {
                    string path = Path.Join(LinuxGameFiles.Descriptor(staging), image.Name);
                    using var file = LinuxGameFiles.CreatePrivateFile(path, FileShare.None);
                    created.Add(path);
                    render(image, file);
                    file.Flush(flushToDisk: true);
                    if (file.Length == 0) throw new IOException("Empty artwork.");
                }
                if (RenameAt(parent, temporary, parent, Folder, noReplace) != 0)
                {
                    if (Marshal.GetLastPInvokeError() == 17) throw new ArtworkExistsException();
                    throw new IOException("Unable to save the artwork folder.");
                }
            }
            catch
            {
                foreach (string path in created) File.Delete(path);
                throw;
            }
        }
        catch
        {
            Directory.Delete(Path.Join(LinuxGameFiles.Descriptor(parent), temporary));
            throw;
        }
    }

    internal sealed class ArtworkExistsException : IOException;

    [DllImport("libc", EntryPoint = "mkdirat")]
    private static extern int MkdirAt(SafeFileHandle parent, string name, uint mode);
    [DllImport("libc", EntryPoint = "renameat2", SetLastError = true)]
    private static extern int RenameAt(SafeFileHandle from, string source, SafeFileHandle to, string target, uint flags);
}
