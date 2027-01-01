using CoD2Unbound.Core;

namespace CoD2Unbound.Core.Tests;

internal static partial class Program
{
    /// <summary>Stands in for the Recycle Bin, Credential Manager and the running programs.</summary>
    private sealed class UninstallStandIn(string bin) : IUninstallPlatform
    {
        internal readonly List<string> Moved = [];
        internal bool KeyThere = true, PasswordsThere = true, ServerRuns, NoBin, Locked, CredentialsRefuse;

        public void Recycle(string path)
        {
            if (NoBin)
                throw new NoRecycleBinException();
            if (Locked)
                throw new IOException("in use");
            string target = Path.Combine(bin, $"{Moved.Count} {Path.GetFileName(path)}");
            Directory.CreateDirectory(bin);
            if (Directory.Exists(path) && new DirectoryInfo(path).LinkTarget is null)
                Directory.Move(path, target);
            else
                File.Move(path, target);
            Moved.Add(path);
        }

        public bool CdKeyStored() => KeyThere;
        public void DeleteCdKey() { if (CredentialsRefuse) throw new IOException("refused"); KeyThere = false; }
        public void DeleteServerPasswords() { if (CredentialsRefuse) throw new IOException("refused"); PasswordsThere = false; }
        public bool SeparateServerRuns() => ServerRuns;

        /// <summary>Other names for a folder, as a short name or a second drive letter gives it.</summary>
        internal readonly Dictionary<string, string> OtherNames = [];
        internal string? Unreadable;
        internal FileStream? Held;
        public string? RealPath(string path)
        {
            if (path == Unreadable)
                throw new UnauthorizedAccessException();
            foreach (var (other, name) in OtherNames)
                if (path == other || path.StartsWith(other + Path.DirectorySeparatorChar, StringComparison.Ordinal))
                    path = name + path[other.Length..];
            string real = Path.GetPathRoot(path)!;
            foreach (string part in path[real.Length..].Split([Path.DirectorySeparatorChar, Path.AltDirectorySeparatorChar], StringSplitOptions.RemoveEmptyEntries))
            {
                // The disk ignores upper and lower case; the answer has its own spelling.
                string? entry = Directory.EnumerateFileSystemEntries(real)
                    .FirstOrDefault(item => string.Equals(Path.GetFileName(item), part, StringComparison.OrdinalIgnoreCase));
                if (entry is null)
                    return null;
                if (new DirectoryInfo(entry).LinkTarget is { } target)
                    entry = RealPath(Path.GetFullPath(target, real));
                if (entry is null)
                    return null;
                real = entry;
            }
            return real;
        }
    }

    private static void RecycleBinCases()
    {
        const long megabyte = 1 << 20;
        var bin = new RecycleBinSettings(100, false, false, null, 1000 * megabyte);
        Check("the Recycle Bin holds what leaves some room in it", () =>
        {
            Equal((true, true, false, false), (RecycleBinRoom.Holds(bin, 0), RecycleBinRoom.Holds(bin, 94 * megabyte),
                RecycleBinRoom.Holds(bin, 94 * megabyte + 1), RecycleBinRoom.Holds(bin, 100 * megabyte)));
        });
        foreach (var (what, settings) in new (string, RecycleBinSettings)[]
        {
            ("deletes at once", bin with { DeletesAtOnce = true }), ("is switched off by a policy", bin with { OffByPolicy = true }),
            ("has no known limit", bin with { MaxMegabytes = null }), ("has no room at all", bin with { MaxMegabytes = 0 }),
            ("has a limit no drive has", bin with { MaxMegabytes = long.MaxValue }), ("is held to nothing by a policy", bin with { PolicyPercent = 0 })
        })
            Check($"a Recycle Bin that {what} holds nothing", () => Equal(false, RecycleBinRoom.Holds(settings, 1)));
        Check("a policy can only make the Recycle Bin smaller", () =>
        {
            Equal((false, true), (RecycleBinRoom.Holds(bin with { PolicyPercent = 5 }, 60 * megabyte), RecycleBinRoom.Holds(bin with { PolicyPercent = 5 }, 40 * megabyte)));
            Equal(false, RecycleBinRoom.Holds(bin with { PolicyPercent = 90 }, 100 * megabyte));
        });
        Check("the Recycle Bin counts as it was when Windows first read it", () =>
        {
            var small = bin with { MaxMegabytes = 2 };
            Equal((small, small), (RecycleBinRoom.Stricter(small, bin), RecycleBinRoom.Stricter(bin, small)));
            Equal(true, RecycleBinRoom.Stricter(bin with { DeletesAtOnce = true }, bin).DeletesAtOnce);
            Equal(bin, RecycleBinRoom.Stricter(bin with { MaxMegabytes = null }, bin));
            Equal((false, true), (new NoRecycleBinException().SettingsChanged, new NoRecycleBinException(settingsChanged: true).SettingsChanged));
        });
        Check("what goes to the Recycle Bin is measured without following links", () =>
        {
            string root = Directory.CreateTempSubdirectory("recycle-room-").FullName;
            try
            {
                Directory.CreateDirectory(Path.Combine(root, "files", "inner"));
                Directory.CreateDirectory(Path.Combine(root, "elsewhere"));
                File.WriteAllBytes(Path.Combine(root, "elsewhere", "big"), new byte[100_000]);
                File.WriteAllBytes(Path.Combine(root, "files", "inner", "small"), new byte[4097]);
                Directory.CreateSymbolicLink(Path.Combine(root, "files", "link"), Path.Combine(root, "elsewhere"));
                Equal(5L * 4096, RecycleBinRoom.Size(Path.Combine(root, "files")));
                bool found = true;
                try { RecycleBinRoom.Size(Path.Combine(root, "nothing")); }
                catch (FileNotFoundException) { found = false; }
                Equal(false, found);
            }
            finally { Directory.Delete(root, recursive: true); }
        });
    }

    private static void UninstallCases()
    {
        void Case(string name, Action<string, string, UninstallStandIn> test) => Check("uninstall " + name, () =>
        {
            string root = Directory.CreateTempSubdirectory("cod2-uninstall-").FullName;
            try
            {
                string folder = Path.Combine(root, "local", Uninstall.FolderName);
                Put(folder, "main/players/one/config_mp.cfg", "bind w +forward");
                Put(folder, "hosting/servers/one/main/unbound_server.cfg", "server");
                Put(folder, "launcher/data-path.txt", Path.Combine(root, "Games", "CoD2") + "\n");
                Put(root, "Games/CoD2/main/iw_00.iwd", "game");
                Put(root, "local/Another App/data", "theirs");
                test(root, folder, new UninstallStandIn(Path.Combine(root, "bin")));
                Equal(true, File.Exists(Path.Combine(root, "Games/CoD2/main/iw_00.iwd")));
                Equal(true, File.Exists(Path.Combine(root, "local/Another App/data")));
            }
            finally { Directory.Delete(root, recursive: true); }
        });

        Case("keeps the active campaign and slots unless player files are chosen", (root, folder, platform) =>
        {
            const string active = "campaign/window-profile/campaign-local/current.sp";
            const string slot = "campaign/window-profile/slot-4/campaign-local/current.sp";
            Put(folder, active, "checkpoint");
            Put(folder, slot, "earlier");
            Equal(0, Uninstall.Remove(folder, files: false, cdKey: false, platform).Count);
            Equal("checkpoint", File.ReadAllText(Path.Join(folder, active)));
            Equal("earlier", File.ReadAllText(Path.Join(folder, slot)));
            Equal(0, Uninstall.Remove(folder, files: true, cdKey: false, platform).Count);
            Equal(false, Directory.Exists(folder));
            string moved = Path.Join(root, "bin", "0 " + Path.GetFileName(folder));
            Equal("checkpoint", File.ReadAllText(Path.Join(moved, active)));
            Equal("earlier", File.ReadAllText(Path.Join(moved, slot)));
        });
        Case("keeps what isn't chosen", (_, folder, platform) =>
        {
            Equal(0, Uninstall.Remove(folder, files: false, cdKey: false, platform).Count);
            Equal((true, true, 0), (platform.KeyThere, platform.PasswordsThere, platform.Moved.Count));
            Equal(0, Uninstall.Remove(folder, files: false, cdKey: true, platform).Count);
            Equal((false, true, 0), (platform.KeyThere, platform.PasswordsThere, platform.Moved.Count));
        });
        Case("moves the folder whole, deletes the passwords and can run again", (_, folder, platform) =>
        {
            Equal(0, Uninstall.Remove(folder, files: true, cdKey: false, platform).Count);
            Sequence([folder], platform.Moved);
            Equal((true, false, false), (platform.KeyThere, platform.PasswordsThere, Directory.Exists(folder)));
            Equal(0, Uninstall.Remove(folder, files: true, cdKey: true, platform).Count);
            Equal(1, platform.Moved.Count);
        });
        Case("follows no link in the folder's place", (root, folder, platform) =>
        {
            string elsewhere = Path.Combine(root, "elsewhere");
            Directory.Move(folder, elsewhere);
            Directory.CreateSymbolicLink(folder, elsewhere);
            Equal(false, Uninstall.Read(folder, platform).FolderThere);
            Sequence([new UninstallFailure(folder, UninstallReason.Link)], Uninstall.Remove(folder, true, false, platform));
            Equal((0, true), (platform.Moved.Count, File.Exists(Path.Combine(elsewhere, "main/players/one/config_mp.cfg"))));
        });
        Case("moves a link inside the folder as a link", (root, folder, platform) =>
        {
            Put(root, "clips/a.avi", "mine");
            Directory.CreateSymbolicLink(Path.Combine(folder, "main", "clips"), Path.Combine(root, "clips"));
            Equal(0, Uninstall.Remove(folder, true, false, platform).Count);
            Equal(true, File.Exists(Path.Combine(root, "clips/a.avi")));
            Equal(true, new DirectoryInfo(Path.Combine(root, "bin", "0 " + Uninstall.FolderName, "main", "clips")).LinkTarget is not null);
        });
        Case("leaves and names what the Recycle Bin can't hold", (_, folder, platform) =>
        {
            platform.NoBin = true;
            Sequence([new UninstallFailure(folder, UninstallReason.NoRecycleBin)], Uninstall.Remove(folder, true, false, platform));
            Equal(true, File.Exists(Path.Combine(folder, "launcher", "data-path.txt")));
        });
        Case("leaves and names what another program uses, and finishes later", (_, folder, platform) =>
        {
            platform.Locked = true;
            Sequence([new UninstallFailure(folder, UninstallReason.Stayed)], Uninstall.Remove(folder, true, true, platform));
            Equal(false, platform.KeyThere);
            platform.Locked = false;
            Equal(0, Uninstall.Remove(folder, true, false, platform).Count);
        });
        Case("waits for a server of the player's own", (_, folder, platform) =>
        {
            platform.ServerRuns = true;
            Equal(true, Uninstall.Read(folder, platform).ServerRunning);
            Sequence([new UninstallFailure(folder, UninstallReason.ServerRunning)], Uninstall.Remove(folder, true, false, platform));
            Equal((0, true), (platform.Moved.Count, platform.PasswordsThere));
        });
        Case("names a server of the player's own by its files", (_, folder, platform) =>
        {
            Equal(0, Uninstall.Read(folder, platform).ServerFiles.Count);
            Put(folder, "servers/lan/main/server.cfg", "theirs");
            Put(folder, "main/server.cfg", "theirs");
            var facts = Uninstall.Read(folder, platform);
            Sequence(["servers", Path.Combine("main", "server.cfg")], facts.ServerFiles);
            Equal(true, Uninstall.Facts(facts).Contains($"a dedicated server you set up yourself: servers, {Path.Combine("main", "server.cfg")}.", StringComparison.Ordinal));
        });
        Case("moves everything around a game folder kept inside", (_, folder, platform) =>
        {
            Put(folder, "games/CoD2/main/iw_00.iwd", "game");
            Put(folder, "games/other.txt", "mine");
            long before = Uninstall.Read(folder, platform).Bytes;
            File.WriteAllText(Path.Combine(folder, "launcher", "data-path.txt"), Path.Combine(folder, "games", "CoD2") + "\n");
            Equal(true, Uninstall.Read(folder, platform).Bytes < before + 200);
            Equal(0, Uninstall.Remove(folder, true, false, platform).Count);
            Equal(true, File.Exists(Path.Combine(folder, "games/CoD2/main/iw_00.iwd")));
            Equal((false, false), (File.Exists(Path.Combine(folder, "games/other.txt")), Directory.Exists(Path.Combine(folder, "main"))));
            Equal(0, Uninstall.Remove(folder, true, false, platform).Count);
            Equal(true, File.Exists(Path.Combine(folder, "games/CoD2/main/iw_00.iwd")));
        });
        Case("keeps and names a copy of the game that no setting names", (_, folder, platform) =>
        {
            Put(folder, "Games/One/Main/IW_07.iwd", "game");
            Put(folder, "Games/One/miles/a.asi", "game");
            Put(folder, "Games/two/main/iw_00.iwd", "game");
            Put(folder, "main/mp_map.iwd", "from a server");
            Put(folder, "mod/iw_00.iwd", "a mod's own");
            string[] copies = [Path.Combine(folder, "Games", "One"), Path.Combine(folder, "Games", "two")];
            var facts = Uninstall.Read(folder, platform);
            Equal(false, facts.GameUnclear);
            Sequence(copies, facts.OtherGames!);
            Equal(true, Uninstall.Facts(facts).Contains($"Copy=Call of Duty 2 folders lie among these files and stay: {copies[0]}, {copies[1]}.\r\n", StringComparison.Ordinal));
            for (int run = 0; run < 2; run++)
            {
                Equal(0, Uninstall.Remove(folder, true, false, platform).Count);
                Sequence(["One", "main", "iw_00.iwd"], [Path.GetFileName(copies[0]), .. Directory.EnumerateFileSystemEntries(copies[1], "*", SearchOption.AllDirectories).Select(Path.GetFileName)!]);
                Equal(true, File.Exists(Path.Combine(copies[0], "miles/a.asi")));
                Equal((false, false), (Directory.Exists(Path.Combine(folder, "main")), Directory.Exists(Path.Combine(folder, "mod"))));
            }
        });
        Case("moves nothing when the game's archives lie among the player's own", (_, folder, platform) =>
        {
            Put(folder, "main/iw_03.iwd", "game");
            Equal(true, Uninstall.Read(folder, platform).GameUnclear);
            Sequence([new UninstallFailure(folder, UninstallReason.GameFolder)], Uninstall.Remove(folder, true, false, platform));
        });
        Case("knows a folder inside its own by a link, in another spelling and before it is there", (root, folder, platform) =>
        {
            Directory.CreateSymbolicLink(Path.Combine(root, "Shortcut"), folder);
            foreach (string path in new[] { folder, Path.Combine(folder, "main"), Path.Combine(folder.ToUpperInvariant(), "x"), Path.Combine(root, "Shortcut", "main"), Path.Combine(root, "Shortcut", "not", "there") })
                Equal((path, true), (path, Uninstall.Leads(path, [folder], platform.RealPath)));
            foreach (string path in new[] { Path.Combine(root, "Games", "CoD2"), folder + " Server", Path.Combine(root, "local"), Path.Combine(root, "nothing") })
                Equal((path, false), (path, Uninstall.Leads(path, [folder], platform.RealPath)));
        });
        foreach (string way in new[] { "another spelling", "a link", "a short name" })
            Case($"keeps a game folder inside that is remembered by {way}", (root, folder, platform) =>
            {
                Put(folder, "games/CoD2/main/iw_00.iwd", "game");
                string inside = Path.Combine(folder, "games", "CoD2"), other = Path.Combine(root, "Shortcut");
                if (way == "a link")
                    Directory.CreateSymbolicLink(other, Path.Combine(folder, "games"));
                if (way == "a short name")
                    platform.OtherNames[other] = Path.Combine(folder, "games");
                File.WriteAllText(Path.Combine(folder, "launcher", "data-path.txt"),
                    (way == "another spelling" ? Path.Combine(folder, "GAMES", "cod2") : Path.Combine(other, "CoD2")) + "\n");
                Equal(0, Uninstall.Remove(folder, true, false, platform).Count);
                Equal((true, false), (File.Exists(Path.Combine(inside, "main/iw_00.iwd")), Directory.Exists(Path.Combine(folder, "main"))));
            });
        // The launcher's own file, and the one older versions kept at the top: each can name another folder.
        foreach (var (what, current, older) in new[] { ("only the old file", "", "games/Old"), ("the old file", "outside", "games/Old"),
            ("the launcher's file", "games/New", "outside"), ("both files", "games/New", "games/Old") })
            Case($"keeps the game folder inside that {what} names", (root, folder, platform) =>
            {
                string[] markers = [Path.Combine(folder, "launcher", "data-path.txt"), Path.Combine(folder, "data-path.txt")];
                File.Delete(markers[0]);
                Put(folder, "launcher/launcher-settings.json", "{}");
                foreach (var (marker, place) in markers.Zip([current, older]).Where(pair => pair.Second.Length != 0))
                {
                    if (place != "outside")
                        Put(folder, place + "/main/iw_00.iwd", "game");
                    File.WriteAllText(marker, (place == "outside" ? Path.Combine(root, "Games", "CoD2") : Path.Combine(folder, place)) + "\n");
                }
                Equal(Path.GetFullPath(current is "" ? Path.Combine(folder, older) : current == "outside" ? Path.Combine(root, "Games", "CoD2") : Path.Combine(folder, current)),
                    Uninstall.Read(folder, platform).GameFolder);
                for (int run = 0; run < 2; run++)
                {
                    Equal(0, Uninstall.Remove(folder, true, false, platform).Count);
                    foreach (string place in new[] { current, older }.Where(place => place.StartsWith("games", StringComparison.Ordinal)))
                        Equal(true, File.Exists(Path.Combine(folder, place, "main/iw_00.iwd")));
                    Equal((current != "", true), (File.Exists(markers[0]), File.Exists(markers[1])));
                    Equal((false, false), (Directory.Exists(Path.Combine(folder, "main")), File.Exists(Path.Combine(folder, "launcher/launcher-settings.json"))));
                }
            });
        foreach (bool old in new[] { true, false })
            Case($"moves nothing when one file is fine and the {(old ? "old" : "launcher's")} one can't be read", (_, folder, platform) =>
            {
                string fine = File.ReadAllText(Path.Combine(folder, "launcher", "data-path.txt"));
                File.WriteAllText(Path.Combine(folder, "data-path.txt"), old ? "" : fine);
                File.WriteAllText(Path.Combine(folder, "launcher", "data-path.txt"), old ? fine : "");
                Equal(true, Uninstall.Read(folder, platform).GameUnclear);
                Sequence([new UninstallFailure(folder, UninstallReason.GameFolder)], Uninstall.Remove(folder, true, false, platform));
                Equal((0, true), (platform.Moved.Count, platform.PasswordsThere));
            });
        Case("moves nothing when the launcher's own folder is a link", (root, folder, platform) =>
        {
            Directory.Move(Path.Combine(folder, "launcher"), Path.Combine(root, "launcher"));
            Directory.CreateSymbolicLink(Path.Combine(folder, "launcher"), Path.Combine(root, "launcher"));
            Equal(true, Uninstall.Read(folder, platform).GameUnclear);
        });
        var unclear = new Dictionary<string, Action<string, string, string, UninstallStandIn>>
        {
            ["is empty"] = (_, _, file, _) => File.WriteAllText(file, "\n"),
            ["is too long"] = (_, _, file, _) => File.WriteAllText(file, "/" + new string('a', 40_000)),
            ["is a link"] = (root, _, file, _) => { Put(root, "elsewhere.txt", "/Games\n"); File.Delete(file); File.CreateSymbolicLink(file, Path.Combine(root, "elsewhere.txt")); },
            ["is a folder"] = (_, _, file, _) => { File.Delete(file); Directory.CreateDirectory(file); },
            ["is no text"] = (_, _, file, _) => File.WriteAllBytes(file, [(byte)'/', 0xff, 0xfe, 0x80]),
            ["holds no whole path"] = (_, _, file, _) => File.WriteAllText(file, "Games/CoD2\n"),
            ["holds two lines"] = (root, _, file, _) => File.WriteAllText(file, root + "/Games\n/CoD2\n"),
            ["names a folder inside that is gone"] = (_, folder, file, _) => File.WriteAllText(file, folder + "/games/gone\n"),
            ["names one inside by a link, and it is gone"] = (root, folder, file, _) =>
            {
                Directory.CreateSymbolicLink(Path.Combine(root, "Shortcut"), folder);
                File.WriteAllText(file, root + "/Shortcut/gone/CoD2\n");
            },
            ["names this very folder"] = (_, folder, file, _) => File.WriteAllText(file, folder + "\n"),
            ["names a folder that can't be followed"] = (root, _, file, platform) =>
            {
                platform.Unreadable = Path.Combine(root, "Closed", "CoD2");
                File.WriteAllText(file, platform.Unreadable + "\n");
            },
            ["can't be opened"] = (_, _, file, platform) =>
            {
                if (OperatingSystem.IsWindows())
                    platform.Held = new FileStream(file, FileMode.Open, FileAccess.ReadWrite, FileShare.None);
                else
                    File.SetUnixFileMode(file, UnixFileMode.None);
            },
        };
        foreach (var (what, make) in unclear)
            Case($"moves nothing when the file that remembers the game folder {what}", (root, folder, platform) =>
            {
                make(root, folder, Path.Combine(folder, "launcher", "data-path.txt"), platform);
                using var held = platform.Held;
                var facts = Uninstall.Read(folder, platform);
                Equal((true, true), (facts.GameUnclear, Uninstall.Facts(facts).Contains("Wait=1\r\nKeep", StringComparison.Ordinal)));
                Equal(true, Uninstall.Facts(facts).Contains("Move=These files can’t be moved: ", StringComparison.Ordinal));
                Sequence([new UninstallFailure(folder, UninstallReason.GameFolder)], Uninstall.Remove(folder, true, false, platform));
                Equal((0, true, true), (platform.Moved.Count, platform.PasswordsThere, File.Exists(Path.Combine(folder, "main/players/one/config_mp.cfg"))));
            });
        Case("moves the folder when no game folder was ever chosen", (_, folder, platform) =>
        {
            File.Delete(Path.Combine(folder, "launcher", "data-path.txt"));
            Equal(false, Uninstall.Read(folder, platform).GameUnclear);
            Equal(0, Uninstall.Remove(folder, true, false, platform).Count);
            Equal(false, Directory.Exists(folder));
        });
        Case("moves the folder when the game's own drive isn't there", (root, folder, platform) =>
        {
            File.WriteAllText(Path.Combine(folder, "launcher", "data-path.txt"), root + "/Volumes/Away/CoD2\n");
            Equal(0, Uninstall.Remove(folder, true, false, platform).Count);
        });
        Case("names credentials that stayed", (_, folder, platform) =>
        {
            platform.CredentialsRefuse = true;
            Sequence([UninstallReason.Passwords, UninstallReason.CdKey], Uninstall.Remove(folder, true, true, platform).Select(failure => failure.Reason));
        });
        Check("uninstall answers in one line each", () =>
        {
            string text = Uninstall.Facts(new(@"C:\Users\a\AppData\Local\CoD2 Unbound", true, 214_000_000, true, @"D:\Games\Call of Duty 2", [], false));
            Sequence(["[facts]", @"Folder=C:\Users\a\AppData\Local\CoD2 Unbound", "CdKey=1", "Wait=0",
                @"Keep=Loadouts, settings, demos, screenshots, logs and hosted servers stay in C:\Users\a\AppData\Local\CoD2 Unbound (214 MB), ready if you install CoD2 Unbound again.",
                "Move=All 214 MB. Saved server passwords are deleted from this PC.",
                @"Game=Your Call of Duty 2 game folder, D:\Games\Call of Duty 2, isn’t touched.", "Copy=", ""], text.Split("\r\n"));
            Sequence(["[result]", "Count=1", "Path1=C:\\a[x]=b", "Reason1=" + Uninstall.Reason(UninstallReason.Stayed), ""],
                Uninstall.Result([new("C:\\a[x]\r\n=b", UninstallReason.Stayed)]).Split("\r\n"));
        });

        static void Put(string root, string path, string text)
        {
            string file = Path.Combine(root, path);
            Directory.CreateDirectory(Path.GetDirectoryName(file)!);
            File.WriteAllText(file, text);
        }
    }
}
