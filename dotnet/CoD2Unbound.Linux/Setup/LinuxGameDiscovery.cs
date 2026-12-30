using System.Collections.Immutable;
using System.Text;
using System.Text.RegularExpressions;
using CoD2Unbound.Core;
using Microsoft.Win32.SafeHandles;

namespace CoD2Unbound.Linux;

/// <summary>Find candidate data folders. SetupDiscovery checks completeness and path length
/// before selection, so an incomplete installation can still be explained in Setup.</summary>
public sealed partial class LinuxGameDiscovery(string home, IEnumerable<string> mounts,
    ImmutableArray<GameBinary> binaries = default, string? winePrefix = null, string? dataHome = null) : IGameDiscovery
{
    private const string Manifest = "appmanifest_2630.acf";
    private const string Game = "Call of Duty 2";
    private readonly LinuxGameFiles files = new();

    public LinuxGameDiscovery(ImmutableArray<GameBinary> binaries = default)
        : this(Environment.GetFolderPath(Environment.SpecialFolder.UserProfile), MountedVolumes(), binaries,
            Environment.GetEnvironmentVariable("WINEPREFIX"), Environment.GetEnvironmentVariable("XDG_DATA_HOME")) { }

    public ValueTask<ImmutableArray<GameInstallation>> DiscoverAsync(CancellationToken cancellationToken) =>
        new(Task.Run(() => Discover(cancellationToken), cancellationToken));

    public static ImmutableArray<GameInstallation> Complete(IGameFiles files, string? preferred,
        IEnumerable<GameInstallation> installations) =>
        SetupDiscovery.Complete(files, preferred, installations, SteamDownloadUnfinished, StringComparer.Ordinal);

    // Resolve only the library root, never steamapps, a manifest, an
    // installation or an archive. All reads reopen the physical path using
    // no-link directory descriptors, including each component of the root.
    private static string SteamRoot(string path)
    {
        string root = LinuxGameFiles.NormalizeFolder(path);
        if (Path.GetDirectoryName(root) is not { } parent || !LinuxGameFiles.IsDirectory(parent))
            return root;
        try { return Directory.ResolveLinkTarget(root, true)?.FullName ?? root; }
        catch (Exception error) when (Unavailable(error)) { return root; }
    }

    public static string ResolveSelection(string folder)
    {
        if (string.IsNullOrEmpty(folder))
            return folder;
        string root = LinuxGameFiles.NormalizeFolder(folder);
        if (Directory.GetParent(root) is not { Name: "common", Parent: { Name: "steamapps" or "SteamApps", Parent: { } library } apps })
            return root;
        return Path.Join(SteamRoot(library.FullName), apps.Name, "common", Path.GetFileName(root));
    }

    private ImmutableArray<GameInstallation> Discover(CancellationToken token)
    {
        var found = ImmutableArray.CreateBuilder<GameInstallation>();
        var candidates = new HashSet<string>(StringComparer.Ordinal);
        var libraries = new HashSet<string>(StringComparer.Ordinal);
        var clients = new HashSet<string>(StringComparer.Ordinal);
        string user = LinuxGameFiles.NormalizeFolder(home);
        string data = dataHome is not null && Path.IsPathFullyQualified(dataHome) &&
            !dataHome.StartsWith("//", StringComparison.Ordinal) && !dataHome.Contains('\0')
            ? dataHome : Path.Join(user, ".local/share");

        string flatpak = Path.Join(user, ".var/app/com.valvesoftware.Steam");
        Steam(SteamRoot(Path.Join(data, "Steam")));
        foreach (string profile in new[] { user, flatpak })
            foreach (string relative in new[] { ".local/share/Steam", ".steam/debian-installation", ".steam/steam", ".steam/root" })
                Steam(SteamRoot(Path.Join(profile, relative)));
        Steam(SteamRoot(Path.Join(flatpak, "data/Steam")));
        Steam(SteamRoot(Path.Join(user, "snap/steam/common/.local/share/Steam")));

        if (winePrefix is not null && Path.IsPathFullyQualified(winePrefix))
            Prefix(winePrefix);
        Prefix(Path.Join(user, ".wine"));
        // Lutris commonly uses ~/Games/<slug> as the Wine prefix. Heroic
        // keeps game folders and prefixes separately. Probe one level only.
        GameFolders(user);
        foreach (string relative in new[] { ".cxoffice", "Whisky/Bottles",
            ".var/app/net.lutris.Lutris/data/lutris/prefixes", ".var/app/com.usebottles.bottles/data/bottles/bottles" })
            Games(Path.Join(user, relative));
        Games(Path.Join(data, "lutris/prefixes"));
        Games(Path.Join(data, "bottles/bottles"));

        foreach (string volume in mounts)
        {
            token.ThrowIfCancellationRequested();
            if (!Path.IsPathFullyQualified(volume) || !LinuxGameFiles.IsDirectory(volume))
                continue;
            Steam(volume);
            Steam(Path.Join(volume, "SteamLibrary"));
            Steam(Path.Join(volume, "Steam"));
            Add(volume, GameInstallSource.Disc);
            Drive(volume);
            GameFolders(volume);
        }
        return found.ToImmutable();

        void Add(string path, GameInstallSource source)
        {
            token.ThrowIfCancellationRequested();
            try
            {
                string root = LinuxGameFiles.NormalizeFolder(path);
                if (candidates.Add(root) && files.HasStockArchive(root))
                    found.Add(new(root, binaries.IsDefault ? [] : binaries, source));
            }
            catch (Exception error) when (Unavailable(error)) { }
        }

        void Steam(string root)
        {
            token.ThrowIfCancellationRequested();
            if (!clients.Add(root) || !LinuxGameFiles.IsDirectory(root))
                return;
            Library(root);
            string folders = ReadFields(root, "steamapps/libraryfolders.vdf", 1024 * 1024);
            if (folders.Length == 0)
                folders = ReadFields(root, "SteamApps/libraryfolders.vdf", 1024 * 1024);
            if (folders.Length == 0)
                folders = ReadFields(root, "config/libraryfolders.vdf", 1024 * 1024);
            try
            {
                foreach (string library in SetupDiscovery.SteamLibraryPaths(folders))
                    if (Path.IsPathFullyQualified(library))
                        Library(library, resolveAlias: true);
            }
            catch (RegexMatchTimeoutException) { }
        }

        void Library(string path, bool includeProton = true, bool resolveAlias = false)
        {
            token.ThrowIfCancellationRequested();
            try
            {
                string library = resolveAlias ? SteamRoot(path) : LinuxGameFiles.NormalizeFolder(path);
                if (!libraries.Add(library))
                    return;
                // Older Windows libraries use SteamApps. Don't count a single
                // installation twice on a case-insensitive mounted volume.
                string apps = Path.Join(library, "steamapps");
                if (!LinuxGameFiles.IsDirectory(apps))
                {
                    apps = Path.Join(library, "SteamApps");
                    if (!LinuxGameFiles.IsDirectory(apps))
                        return;
                }
                string common = Path.Join(apps, "common");
                string manifest = ReadFields(apps, Manifest, 64 * 1024);
                if (SetupDiscovery.SteamInstallDirectory(manifest) is { } name)
                    Add(Path.Join(common, name), GameInstallSource.Steam);
                Add(Path.Join(common, Game), GameInstallSource.Steam);
                if (includeProton)
                    Prefix(Path.Join(apps, "compatdata/2630/pfx"));
            }
            catch (Exception error) when (Unavailable(error)) { }
        }

        void Prefix(string prefix)
        {
            string drive = Path.Join(prefix, "drive_c");
            if (LinuxGameFiles.IsDirectory(drive))
                Drive(drive);
        }

        void Drive(string drive)
        {
            Add(Path.Join(drive, Game), GameInstallSource.Disc);
            Add(Path.Join(drive, "Activision", Game), GameInstallSource.Disc);
            Add(Path.Join(drive, "Games", Game), GameInstallSource.Disc);
            foreach (string name in new[] { "Program Files (x86)", "Program Files" })
            {
                string programs = Path.Join(drive, name);
                Add(Path.Join(programs, "Activision", Game), GameInstallSource.Disc);
                Add(Path.Join(programs, Game), GameInstallSource.Disc);
                Library(Path.Join(programs, "Steam"), includeProton: false);
            }
        }

        void GameFolders(string root)
        {
            foreach (string relative in new[] { "Games", "Games/Lutris", "Games/Whisky", "Games/Heroic",
                "Games/Heroic/Prefixes", "Games/Heroic/Prefixes/default" })
                Games(Path.Join(root, relative));
        }

        void Games(string root)
        {
            token.ThrowIfCancellationRequested();
            try
            {
                foreach (string game in LinuxGameFiles.ChildFolders(root, 512))
                {
                    Add(game, GameInstallSource.Disc);
                    Prefix(game);
                    Prefix(Path.Join(game, "pfx"));
                }
            }
            catch (Exception error) when (Unavailable(error)) { }
        }
    }

    public static bool SteamDownloadUnfinished(string folder)
    {
        try
        {
            string root = LinuxGameFiles.NormalizeFolder(folder);
            if (ToolDownloadUnfinished(root))
                return true;
            DirectoryInfo? common = Directory.GetParent(root);
            if (common is not { Name: "common", Parent: { Name: "steamapps" or "SteamApps" } apps })
                return false;
            string manifest = ReadFields(apps.FullName, Manifest, 64 * 1024);
            return SetupDiscovery.SteamInstallDirectory(manifest) == Path.GetFileName(root)
                && SetupDiscovery.SteamDownloadPending(manifest);
        }
        catch (Exception error) when (Unavailable(error)) { return false; }
    }

    // External downloads can leave their notes behind after success. Use Core's
    // decoder, but pin the notes directory and reject links just as for archives.
    private static bool ToolDownloadUnfinished(string root)
    {
        SafeFileHandle notes;
        try { notes = LinuxGameFiles.OpenDirectory(root, SteamToolNotes.Folder); }
        catch (FileNotFoundException) { return false; }
        // A linked or unreadable marker in a real installation is not proof of completion.
        catch (Exception error) when (Unavailable(error)) { return LinuxGameFiles.IsDirectory(root); }

        using (notes)
        {
            try
            {
                using var input = LinuxGameFiles.Open(notes, "depot.config");
                long length = input.Length;
                if (length is <= 0 or > 16 * 1024)
                    return true;
                byte[] record = new byte[length];
                input.ReadExactly(record);
                var manifests = new List<string>();
                foreach (string entry in Directory.EnumerateFileSystemEntries(LinuxGameFiles.Descriptor(notes)))
                {
                    string name = Path.GetFileName(entry);
                    // LinuxSteamFiles retires an owned marker only after full archive verification.
                    if (name.StartsWith(".owner-", StringComparison.Ordinal))
                        return true;
                    if (!name.EndsWith(".manifest", StringComparison.Ordinal))
                        continue;
                    using var manifest = LinuxGameFiles.Open(notes, name);
                    manifests.Add(name);
                }
                if (input.Length != length || !SteamToolNotes.RecordFinished(record, manifests))
                    return true;
                var game = new LinuxGameFiles();
                return !GameArchives.Survey(game, root).IsComplete ||
                    !game.List(root).Any(file => file.Name.StartsWith("main/localized_", StringComparison.OrdinalIgnoreCase));
            }
            catch (Exception error) when (Unavailable(error)) { return true; }
        }
    }

    // Core accepts one field per line. Steam also writes compact KeyValues records.
    [GeneratedRegex("""//[^\r\n]*|(?:"([^"\\\r\n]+)"\s*"((?:\\.|[^"\\\r\n])*)")""",
        RegexOptions.CultureInvariant, 250)]
    private static partial Regex Fields();

    private static string ReadFields(string library, string relative, int limit)
    {
        try
        {
            using var input = LinuxGameFiles.Open(library, relative);
            if (input.Length > limit)
                return "";
            using var reader = new StreamReader(input, Encoding.UTF8);
            char[] text = new char[limit + 1];
            int count = reader.ReadBlock(text);
            if (count > limit)
                return "";
            var result = new StringBuilder();
            foreach (Match pair in Fields().Matches(new string(text, 0, count)))
            {
                if (!pair.Groups[1].Success)
                    continue;
                if (pair.Groups[1].Value.Equals("appid", StringComparison.OrdinalIgnoreCase) && pair.Groups[2].Value != "2630")
                    return "";
                result.AppendLine(pair.Value);
            }
            return result.ToString();
        }
        catch (Exception error) when (Unavailable(error)) { return ""; }
    }

    private static IEnumerable<string> MountedVolumes()
    {
        foreach (var drive in DriveInfo.GetDrives())
            if ((drive.Name is "/media" or "/run/media" or "/mnt" ||
                 drive.Name.StartsWith("/media/", StringComparison.Ordinal) ||
                 drive.Name.StartsWith("/run/media/", StringComparison.Ordinal) ||
                 drive.Name.StartsWith("/mnt/", StringComparison.Ordinal)) &&
                drive.DriveType is DriveType.Fixed or DriveType.Removable or DriveType.CDRom)
                yield return drive.Name;
    }

    private static bool Unavailable(Exception error) =>
        error is IOException or UnauthorizedAccessException or ArgumentException or NotSupportedException or RegexMatchTimeoutException;
}
