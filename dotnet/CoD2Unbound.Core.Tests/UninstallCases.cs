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
                throw new NoRecycleBinException("no bin");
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
                Put(folder, "data-path.txt", Path.Combine(root, "Games", "CoD2") + "\n");
                Put(root, "Games/CoD2/main/iw_00.iwd", "game");
                Put(root, "local/Another App/data", "theirs");
                test(root, folder, new UninstallStandIn(Path.Combine(root, "bin")));
                Equal(true, File.Exists(Path.Combine(root, "Games/CoD2/main/iw_00.iwd")));
                Equal(true, File.Exists(Path.Combine(root, "local/Another App/data")));
            }
            finally { Directory.Delete(root, recursive: true); }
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
            Equal(true, File.Exists(Path.Combine(folder, "data-path.txt")));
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
            File.WriteAllText(Path.Combine(folder, "data-path.txt"), Path.Combine(folder, "games", "CoD2") + "\n");
            Equal(true, Uninstall.Read(folder, platform).Bytes < before + 200);
            Equal(0, Uninstall.Remove(folder, true, false, platform).Count);
            Equal(true, File.Exists(Path.Combine(folder, "games/CoD2/main/iw_00.iwd")));
            Equal((false, false), (File.Exists(Path.Combine(folder, "games/other.txt")), Directory.Exists(Path.Combine(folder, "main"))));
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
                @"Game=Your Call of Duty 2 game folder, D:\Games\Call of Duty 2, isn’t touched.", ""], text.Split("\r\n"));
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
