using CoD2Unbound.Core;
using System.IO.Compression;
using System.Text;
using System.Text.Json;

namespace CoD2Unbound.Linux.Tests;

internal static class GameDiscoveryCases
{
    internal static void Run()
    {
        var temp = Directory.CreateTempSubdirectory("discovery-");
        try
        {
            CheckTree(temp.FullName);
            CheckLibraries(Folder(temp.FullName, "libraries"));
            CheckToolNotes(Folder(temp.FullName, "notes"));
            CheckCase(Folder(temp.FullName, "case"));
        }
        finally { temp.Delete(recursive: true); }
        Console.WriteLine("PASS: Linux game discovery and setup choices in a synthetic tree");
    }

    private static void CheckTree(string root)
    {
        string home = Folder(root, "home");
        string volume = Path.Join(root, "mounted games");
        string prefix = Folder(root, "custom prefix");
        string data = Folder(root, "xdg");
        var binary = new GameBinary(GameEdition.Original, EngineRole.Client, Path.Join(root, "client"));
        var discovery = new LinuxGameDiscovery(home, [volume], [binary], prefix, data);
        var files = new LinuxGameFiles();
        GameInstallation[] Discover() => [.. discovery.DiscoverAsync(default).AsTask().GetAwaiter().GetResult()];
        SetupDataState Inspect(string path) =>
            SetupDiscovery.Inspect(files, path, LinuxGameDiscovery.SteamDownloadUnfinished).State;

        Check(Discover().Length == 0, "Empty home and unmounted volume");
        try
        {
            discovery.DiscoverAsync(new CancellationToken(canceled: true)).AsTask().GetAwaiter().GetResult();
            throw new InvalidOperationException("Cancellation was ignored");
        }
        catch (OperationCanceledException) { }

        string steam = Folder(home, ".local/share/Steam");
        Directory.CreateSymbolicLink(Path.Join(Folder(home, ".steam"), "steam"), steam);
        string first = Install(steam, "steamapps/common/Call of Duty 2");
        string second = Folder(root, "other library");
        string renamed = Install(second, "steamapps/common/Κύπρος");
        string manifest = Path.Join(second, "steamapps/appmanifest_2630.acf");
        File.WriteAllText(manifest, """ "AppState" { "appid" "2630" "installdir" "Κύπρος" "StateFlags" "1026" } """);
        string old = Folder(root, "older library");
        string third = Install(old, "steamapps/common/Call of Duty 2");
        string folders = Path.Join(steam, "steamapps/libraryfolders.vdf");
        File.WriteAllText(folders, $"\"libraryfolders\" {{ \"1\" {{ \"path\" \"{second}\" }} \"2\" \"{old}\" }}");
        var copies = Discover();
        Check(copies.Select(copy => copy.DataPath).SequenceEqual([first, renamed, third]),
            "Current and older libraries, manifest folder and alias deduplication");
        Check(copies.All(copy => copy.Source == GameInstallSource.Steam && copy.Binaries.Single() == binary),
            "Steam sources and engine inventory");
        Check(Inspect(renamed) == SetupDataState.UnfinishedSteam, "Pending transfer");
        Check(LinuxGameDiscovery.Complete(files, third, copies)
            .Select(copy => copy.DataPath).SequenceEqual([third, first]), "Preferred complete copy wins");
        File.WriteAllText(manifest, "\"appid\" \"2630\"\n\"installdir\" \"Κύπρος\"\n\"StateFlags\" \"4\"\n");
        Check(Inspect(renamed) == SetupDataState.Found, "Steam completed between polls");

        string other = Install(second, "steamapps/outside");
        File.WriteAllText(manifest, """ "appid" "2630" "installdir" "../outside" """);
        Check(!Discover().Any(copy => copy.DataPath == other), "Manifest traversal");
        File.WriteAllText(manifest, """ "appid" "10" "installdir" "Κύπρος" """);
        Check(!Discover().Any(copy => copy.DataPath == renamed), "Wrong game ID");
        File.Delete(manifest);
        string source = Path.Join(root, "linked manifest");
        File.WriteAllText(source, """ "appid" "2630" "installdir" "Κύπρος" """);
        File.CreateSymbolicLink(manifest, source);
        Check(!Discover().Any(copy => copy.DataPath == renamed), "Linked manifest");

        File.Move(folders, Path.Join(Folder(steam, "config"), "libraryfolders.vdf"));
        string flatpak = Install(home, ".var/app/com.valvesoftware.Steam/data/Steam/steamapps/common/Call of Duty 2");
        string proton = Install(old, "steamapps/compatdata/2630/pfx/drive_c/Program Files/Activision/Call of Duty 2");
        string wine = Install(home, ".wine/drive_c/Program Files (x86)/Activision/Call of Duty 2");
        string custom = Install(prefix, "drive_c/Program Files/Steam/steamapps/common/Juniper");
        File.WriteAllText(Path.Join(prefix, "drive_c/Program Files/Steam/steamapps/appmanifest_2630.acf"),
            "\"installdir\" \"Juniper\"");
        string heroic = Install(home, "Games/Heroic/Prefixes/default/renamed/drive_c/Games/Call of Duty 2");
        string direct = Install(home, "Games/Heroic/Renamed");
        string lutris = Install(home, "Games/call-of-duty-2/drive_c/Program Files/Call of Duty 2");
        string xdg = Install(data, "lutris/prefixes/retail/drive_c/Call of Duty 2");
        string crossover = Install(home, ".cxoffice/Retail/drive_c/Program Files/Activision/Call of Duty 2");
        string whisky = Install(home, "Whisky/Bottles/Disc/drive_c/Call of Duty 2");
        string bottle = Install(data, "bottles/bottles/Disc/drive_c/Call of Duty 2");
        string mountedHeroic = Install(volume, "Games/Heroic/Prefixes/default/Disc/pfx/drive_c/Games/Call of Duty 2");
        string mountedLutris = Install(volume, "Games/Lutris/Disc/drive_c/Activision/Call of Duty 2");
        Directory.CreateSymbolicLink(Path.Join(home, ".cxoffice/Alias"), prefix);
        Install(home, ".cxoffice/Unrelated/Deep/drive_c/Call of Duty 2");
        string mounted = Install(volume, "Program Files (x86)/Activision/Call of Duty 2");
        string card = Install(volume, "SteamLibrary/steamapps/common/Call of Duty 2");
        string partial = Install(home, "Games/partial", 1);
        string longPath = Install(home, "Games/" + new string('界', 56));
        Directory.CreateSymbolicLink(Path.Join(home, "Games/alias"), mounted);
        string unrelated = Folder(root, "unrelated");
        Install(unrelated, "another game");
        Directory.CreateSymbolicLink(Path.Join(home, "Games/Lutris"), unrelated);
        string games = Path.Join(home, "Games");
        Check(LinuxGameFiles.ChildFolders(games, 1).Length == 1, "Bounded directory listing");
        Check(LinuxGameFiles.ChildFolders(games, 512).SequenceEqual(
            new[] { Path.Join(games, "Heroic"), Path.Join(games, "call-of-duty-2"), partial, longPath }.Order(StringComparer.Ordinal)),
            "Directory listing excludes links and nested folders");
        string linked = Folder(home, "Games/links/main");
        File.CreateSymbolicLink(Path.Join(linked, "iw_00.iwd"), Path.Join(first, "main/iw_00.iwd"));

        copies = Discover();
        string[] expected = [first, third, flatpak, proton, wine, custom, heroic, direct, lutris, xdg,
            crossover, whisky, bottle, mountedHeroic, mountedLutris, mounted, card, partial, longPath];
        Check(copies.Length == expected.Length && expected.ToHashSet(StringComparer.Ordinal)
            .SetEquals(copies.Select(copy => copy.DataPath)), "Prefix, library, mount and link handling");
        Check(Inspect(partial) == SetupDataState.Damaged, "Incomplete copy");
        Check(Inspect(longPath) == SetupDataState.Found, "A game beyond the old path limit is usable");
        string parent = Path.Join(root, string.Join('/', Enumerable.Repeat(new string('p', 200), 4)));
        string leaf = "界" + new string('a', 928 - Encoding.UTF8.GetByteCount(parent + "/界"));
        string atLimit = Install(parent, leaf);
        string overLimit = Install(parent, leaf + "b");
        var mountedCopies = new LinuxGameDiscovery(home, [atLimit, overLimit])
            .DiscoverAsync(default).AsTask().GetAwaiter().GetResult();
        Check(Inspect(atLimit) == SetupDataState.Found && Inspect(overLimit) == SetupDataState.PathTooLong,
            "The path limit counts UTF-8 bytes");
        Check(SetupDiscovery.FirstCompleteOverlongCopy(files, mountedCopies)?.DataPath == overLimit, "Overlong copy recovery");
        Check(Inspect(mounted) == SetupDataState.Found, "Mounted copy");
        Folder(mounted, ".DepotDownloader");
        Check(Inspect(mounted) == SetupDataState.UnfinishedSteam, "Download marker");
        Directory.Move(volume, Path.Join(root, "detached"));
        Check(!Discover().Any(copy => copy.DataPath == mounted || copy.DataPath == card), "Unmount between polls");
        string manual = Install(root, "manually chosen");
        Check(Inspect(manual) == SetupDataState.Found && !Discover().Any(copy => copy.DataPath == manual),
            "Manual choice works outside discovery locations");
    }

    private static void CheckLibraries(string home)
    {
        const string game = "steamapps/common/Call of Duty 2";
        string flatpak = Folder(home, ".var/app/com.valvesoftware.Steam");
        string local = Folder(flatpak, ".local/share/Steam");
        string first = Install(local, game);
        string aliases = Folder(flatpak, ".steam");
        string moved = Folder(home, "moved");
        string second = Install(moved, game);
        Directory.CreateSymbolicLink(Path.Join(aliases, "steam"), moved);
        Directory.CreateSymbolicLink(Path.Join(aliases, "root"), moved);
        string card = Folder(home, "card");
        string third = Install(card, "SteamApps/common/Call of Duty 2");
        string link = Path.Join(home, "SteamLibrary");
        Directory.CreateSymbolicLink(link, card);
        File.WriteAllText(Path.Join(local, "steamapps/libraryfolders.vdf"), $"\"path\" \"{link}\"");
        string manifest = Path.Join(card, "SteamApps/appmanifest_2630.acf");
        File.WriteAllText(manifest, """ "appid" "2630" "installdir" "Call of Duty 2" "StateFlags" "1026" """);
        var discovery = new LinuxGameDiscovery(home, []);
        string[] Discover() => [.. discovery.DiscoverAsync(default).AsTask().GetAwaiter().GetResult().Select(copy => copy.DataPath)];
        Check(Discover().SequenceEqual([first, third, second]), "Flatpak layouts and redirected Steam library");
        Check(LinuxGameDiscovery.ResolveSelection(Path.Join(aliases, "steam", game)) == second &&
            LinuxGameDiscovery.ResolveSelection(Path.Join(link, "SteamApps/common/Call of Duty 2")) == third,
            "Picker uses physical library path");
        Check(LinuxGameDiscovery.SteamDownloadUnfinished(third), "Transfer in SteamApps");
        Directory.Move(Path.Join(card, "SteamApps"), Path.Join(card, "moved"));
        Directory.CreateSymbolicLink(Path.Join(card, "SteamApps"), Path.Join(card, "moved"));
        Check(!Discover().Contains(third), "No linked component below a Steam library");
    }

    private static void CheckToolNotes(string root)
    {
        using var fixture = JsonDocument.Parse(File.ReadAllBytes(Path.Join(AppContext.BaseDirectory, "setup.json")));
        string game = Install(root, "steamapps/common/CoD2");
        string localized = Path.Join(game, "main/Localized_English_iw00.IWD");
        File.WriteAllBytes(localized, []);
        string notes = Folder(game, SteamToolNotes.Folder);
        string record = Path.Join(notes, "depot.config");
        bool Pending() => LinuxGameDiscovery.SteamDownloadUnfinished(game);

        void WriteNotes(JsonElement row)
        {
            foreach (string file in Directory.GetFiles(notes))
                File.Delete(file);
            foreach (var entry in row.GetProperty("names").EnumerateArray())
                File.WriteAllBytes(Path.Join(notes, Path.GetFileName(entry.GetString()!)), []);
            File.WriteAllBytes(record, row.GetProperty("record").GetBytesFromBase64());
        }

        // Run the same records as Core against actual Linux directory entries.
        var records = fixture.RootElement.GetProperty("steamNotes");
        foreach (var row in records.EnumerateArray())
        {
            WriteNotes(row);
            Check(Pending() != row.GetProperty("finished").GetBoolean(), $"Steam notes: {row.GetProperty("name")}");
        }

        WriteNotes(records.EnumerateArray().First(row => row.GetProperty("finished").GetBoolean()));
        Check(SetupDiscovery.Inspect(new LinuxGameFiles(), game, LinuxGameDiscovery.SteamDownloadUnfinished).State ==
            SetupDataState.Found, "A complete external download can be selected");

        string app = Path.Join(root, "steamapps/appmanifest_2630.acf");
        File.WriteAllText(app, """ "appid" "2630" "installdir" "CoD2" "StateFlags" "1026" """);
        Check(Pending(), "A matching pending Steam download still wins");
        File.Delete(app);
        string owner = Path.Join(notes, ".owner-" + Guid.NewGuid().ToString("N"));
        File.WriteAllBytes(owner, []);
        Check(Pending(), "An owned download needs full verification");
        File.Delete(owner);
        foreach (string path in new[] { localized, Path.Join(game, GameArchives.Required[0]),
            Directory.EnumerateFiles(notes, "*.manifest").First(), record })
        {
            File.Move(path, path + ".saved");
            Check(Pending(), "A required file is missing");
            File.CreateSymbolicLink(path, path + ".saved");
            Check(Pending(), "A link cannot supply a required file");
            File.Delete(path);
            File.Move(path + ".saved", path);
        }
        Check(!Pending(), "Restored files complete the download");
        Directory.Move(notes, notes + ".saved");
        Directory.CreateSymbolicLink(notes, notes + ".saved");
        Check(Pending(), "A linked notes directory cannot establish completion");
    }

    private static void CheckCase(string home)
    {
        string root = Folder(home, "Games/retail");
        string main = Folder(root, "Main");
        foreach (string name in GameArchives.Required)
        {
            using var zip = ZipFile.Open(Path.Join(main, Path.GetFileName(name).ToUpperInvariant()), ZipArchiveMode.Create);
            using var entry = zip.CreateEntry("example.txt").Open();
            entry.Write("example"u8);
        }
        string other = Install(home, "Games/Retail");
        var files = new LinuxGameFiles();
        var copies = new LinuxGameDiscovery(home, []).DiscoverAsync(default).AsTask().GetAwaiter().GetResult();
        Check(LinuxGameDiscovery.Complete(files, root, copies).Select(copy => copy.DataPath).SequenceEqual([root, other]),
            "Case-sensitive install paths and case-insensitive archives");
        File.WriteAllBytes(Path.Join(main, "iw_00.iwd"), []);
        Check(LinuxSetup.CreateTrial().ChooseData(root, picked: true).State == SetupDataState.Found,
            "Mixed case in Setup with a damaged duplicate");
        var full = GameFilesCheck.Full(files, root, new(), TimeProvider.System);
        Check(full.Files.Length == 16 && full.Damaged.IsEmpty, "Native byte order chooses the uppercase duplicate");
        using (var file = ((IGameFileSource)files).Open(root, "main/iw_00.iwd"))
            Check(file.Length > 0, "Opening an archive uses the same winner");
        using (var file = LinuxGameFiles.Open(root, "Main/iw_00.iwd"))
            Check(file.Length == 0, "Generic reads still use literal names");
        string first = Path.Join(main, "IW_00.IWD");
        File.Delete(first);
        File.CreateSymbolicLink(first, Path.Join(other, "main/iw_00.iwd"));
        Check(!files.IsRegularFile(root, "main/iw_00.iwd") && files.List(root).Length == 15,
            "A linked winner cannot hide a disallowed archive behind a duplicate");
        File.Delete(first);
        Directory.CreateDirectory(first);
        Check(!files.IsRegularFile(root, "main/iw_00.iwd"), "A directory is not an archive");
        Directory.CreateSymbolicLink(Path.Join(root, "MAIN"), Path.Join(other, "main"));
        Check(!files.IsRegularFile(root, "main/iw_01.iwd"), "No linked main folder");
    }

    private static string Folder(string parent, string path) =>
        Directory.CreateDirectory(Path.Join(parent, path)).FullName;

    private static string Install(string parent, string path, int count = 16)
    {
        string folder = Folder(parent, path);
        Folder(folder, "main");
        foreach (string name in GameArchives.Required.Take(count))
            File.WriteAllBytes(Path.Join(folder, name), []);
        return folder;
    }

    private static void Check(bool value, string scenario)
    {
        if (!value)
            throw new InvalidOperationException($"Linux discovery failed: {scenario}");
    }
}
