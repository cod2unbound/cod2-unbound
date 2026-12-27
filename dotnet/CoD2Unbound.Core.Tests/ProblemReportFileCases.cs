using System.Globalization;
using System.IO.Compression;
using System.Text;
using System.Text.Json;

namespace CoD2Unbound.Core.Tests;

// The problem report's file, case for case with the Mac's tests/launcher/ProblemReportTests.swift: what it must
// never hold, what it must keep, and how saving fails. Every check reads the saved ZIP back.
internal static partial class Program
{
    /// <summary>The made-up key passes the game's checksum; every name, password and address here is invented.</summary>
    private const string ReportKey = "0000-0000-0000-0000-86D3";

    private static readonly string[] ReportForbidden =
    [
        "86d3", "8^16d3", "codkey",                                                  // the key, whole, grouped and with a colour code inside
        "joinword", "adminword", "oldrcon", "clientword", "consoleword", "word two", "shownword", "hatchword", "launchword", "bindword", "privateword", "let me in", "letmein",
        "alice", "bob smith", "rig22",                                               // account names in folder paths, and the PC's own
        "vargr", "jörg", "j\ufffdrg", "kestrel",                                     // names in the game
        "203.0.113.7", "198.51.100.20", "192.0.2.44", "fe80::1c2b",                  // addresses in logs
        "hunter2"                                                                    // sign-in details in a web address
    ];

    private const string ReportGameLog = $$"""
        CoD2 MP 1.3 build
        Hostname: RIG22
        IP: fe80::1c2b%12
        couldn't exec autoexec.cfg
        cdkey is {{ReportKey}}
        pasted 0000 0000 0000 0000 ^186D3
        broken 0000-0000-0000-0000-8^16d3
        ]/password clientword
        joined with clientword just now
        /connect sniper.example:28960
        sniper.example:28960 resolved to 198.51.100.20:28960
        Connected to 198.51.100.20:28960
        Command line: +set fs_basepath C:\Users\alice\Games +connect 198.51.100.20
        Loading C:\Users\alice\Games\CoD2\main\iw_00.iwd
        Loading C:/Users/Bob Smith/Games/CoD2/main/iw_01.iwd
        Loading "C:\\Users\\alice\\Games\\CoD2\\main\\iw_02.iwd"
        Loading D:\alice\CoD2\main\iw_03.iwd
        ^3Var^1gr^7: hello from me
        VARGR killed Mako with a Kar98k
        vargrson joined the game
        jörg^7 joined the game
        Mako: nice shot, ^2rook
        ----- R_Init: Mako's server Team Northwind -----
        [address omitted] resolved to [address omitted]
        CoD2x 1.4.6.8 started
        joined with consoleword and ^1console^7word
        tried word two
        tried shownword
        tried hatchword
        xy marks the spot
        last whole line

        """;

    private const string ReportLastMinute = "The last minute of the game, form 1\nedition cod2x\n12.345 connection seconds=10.000 snapshots=200 rate=20.0 late=1 dropped=0 clock=2 ping=40 players=12\n19.158 error server reason=server-closed\n";
    private const string ReportServerLog = "Client 3 connecting with 50 challenge ping from 203.0.113.7:28960\nrcon from 203.0.113.7\n" +
        "Bad rcon: adminword\nsaid letmein aloud\nnyx: gg\n";
    private const string NewestLog = "engine-20261219-120000-0000000-aaaa.log", OlderLog = "engine-20261218-120000-0000000-bbbb.log";
    private const string CrashName = "cod2_unbound_crash_0123456789ABCDEF_4242.txt", OldCrashName = "cod2_unbound_crash_0123456789ABCDEF_7.txt";
    private const string GraphicsRecord = "graphics-start=1\npid=42\ncreated=133790000000000000\nstage=first-map\nerror=none\n" +
        "requested=dx9\nactive=dx9\ndescription=Example Graphics 400\nend=1\n";

    private static ProblemReportInput ReportFixture(string root)
    {
        string home = Path.Join(root, "home"), profile = Path.Join(root, "alice");
        // The engine writes a letter outside ASCII as one Windows byte.
        Put("launcher/logs/" + NewestLog, ReportGameLog, Encoding.Latin1);
        Put("launcher/logs/" + OlderLog, "older session\n");
        Put("launcher/logs/updates/update.log", "0.5.1 offered\nRunning C:\\Users\\alice\\AppData\\Local\\CoD2 Unbound\\launcher\\updates\\setup.exe\n");
        // The second is not one that the game writes: it shows that the record passes the blanking like every log.
        Put("launcher/logs/last-minute-1.log", ReportLastMinute);
        Put("launcher/logs/last-minute-2.log", "joinword 198.51.100.20:28960 C:\\Users\\alice\\x vargr\n");
        Put("hosting/hosted-servers.json", """
            [{"id":"one","name":"Iron Larks","joinPassword":"let me in","adminPassword":"adminword","port":28960,
              "downloadAddress":"https://host:hunter2@files.example/maps?token=hunter2","friendlyFire":true},
             {"id":"two","name":"Iron Larks","joinPassword":"","adminPassword":"joinword","port":28961,"downloadAddress":"","friendlyFire":false},
             {"id":"three","name":"../Vargr/room","joinPassword":"","adminPassword":"","port":28962,"downloadAddress":"","friendlyFire":false},
             {"id":"../../outside","name":"Outside","joinPassword":"","adminPassword":""}]
            """);
        Put("hosting/servers/one/logs/" + NewestLog, ReportServerLog);
        Put("hosting/servers/two/logs/" + NewestLog, "second server\n");
        Put("hosting/servers/three/logs/" + NewestLog, "third server\n");
        Put("hosting/servers/one/main/unbound_server.cfg", """
            // Password to join, empty for an open server
            set g_password "letmein"
            set rcon_password "adminword"
            // set rcon_password "oldrcon"
            set sv_privatePassword privateword
            set sv_hostname "Iron Larks"
            seta sv_wwwBaseURL "https://host:hunter2@files.example/maps?token=hunter2"  // where players download from
            seta sv_other "https://host:hunter2@files.example/maps?key=hunter2"
            set g_gametype "sd"

            """);
        Put("hosting/servers/two/main/unbound_server.cfg", "set g_password \"\"\nset sv_hostname \"Iron Larks\"\n");
        Put(CrashName, WindowsCrashReport.Example);
        Put(OldCrashName, "Reason: 0xC0000005\nCommand line: cod2 +connect 192.0.2.44\nPath: C:\\Users\\alice\\x\nconsole: vargr dropped by 192.0.2.44:28960\n]/password consoleword\n]set g_password word two; map mp_dawnville\n\"password\" is: \"shownword^7\" default: \"^7\"\n]\\rcon login \"hatchword\"\n]password xy\nframe 0 main\n");
        Put("graphics-start-cod2x.txt", GraphicsRecord);
        Put("main/players/Vargr/config_mp.cfg", $$"""
            // generated by Call of Duty
            seta name "^3Var^7gr"
            seta password "clientword"
            seta sensitivity "2.35"
            bind F1 "connect 198.51.100.77:28960"
            bind F2 "rcon login bindword"
            bind F3 "set name kestrel"
            seta cl_hwid "x"
            // {{ReportKey}}
            seta snd_volume "0.8"

            """, Encoding.Latin1);
        Put("main/players/scrim/config_mp.cfg", "seta name \"Jörg\"\nseta r_mode \"1280x720\"\n", Encoding.Latin1);
        Put("launcher/launcher-settings.json", """
            {"advanced":"+set password launchword\ncl_maxpackets 100\n+set fs_extra C:\\Users\\alice\\mods","fps":125,"resolution":"2560x1440","vsync":false,"volume":0.8}
            """);
        // Never in the report.
        Put("launcher/launcher-library.json", "NEVERLIBRARY 198.51.100.20:28960");
        Put("launcher/launcher-servers.json", "NEVERSERVERS");
        Put("launcher/shared-setups.json", "NEVERSHARED");
        Put("launcher/data-path.txt", "NEVERPATH");
        Put("main/players/Vargr/studio.json", "NEVERCOMPANION");
        Put("main/launch.cfg", "NEVERLAUNCH codkey=" + ReportKey);
        // A link must not lead out of the launcher's folder. Making one needs a right most Windows accounts lack.
        Put("../elsewhere.txt", "NEVERLINKED");
        try { File.CreateSymbolicLink(Path.Join(home, "cod2_unbound_crash_0123456789ABCDEF_9.txt"), Path.Join(root, "elsewhere.txt")); }
        catch (Exception error) when (OperatingSystem.IsWindows() && error is IOException or UnauthorizedAccessException) { }
        Directory.CreateDirectory(Path.Join(profile, "CoD2", "main"));
        File.WriteAllText(Path.Join(profile, "CoD2", "main", "iw_00.iwd"), "archive");
        return new(home, new(profile, "alice", "RIG22"), Path.Join(profile, "CoD2"),
            "CoD2 Unbound 0.5.2 (512)\nCoD2x 1.4.6.8 · Original 1.3\nWindows 11 24H2 (26100) · x64\nGraphics: Direct3D 9 · Display: 2560 × 1440 borderless", true);

        void Put(string path, string text, Encoding? encoding = null)
        {
            string file = Path.GetFullPath(Path.Join(home, path));
            Directory.CreateDirectory(Path.GetDirectoryName(file)!);
            File.WriteAllBytes(file, (encoding ?? new UTF8Encoding(false)).GetBytes(text.ReplaceLineEndings("\n")));
        }
    }

    private static Dictionary<string, string> ReportEntries(byte[] archive)
    {
        using var zip = new ZipArchive(new MemoryStream(archive));
        return zip.Entries.ToDictionary(entry => entry.FullName, entry =>
        {
            using var reader = new StreamReader(entry.Open(), Encoding.UTF8);
            return reader.ReadToEnd();
        });
    }

    private static void ProblemReportFileCases()
    {
        string root = Path.Join(Path.GetTempPath(), "cod2-report-" + Guid.NewGuid().ToString("N")[..8]);
        try
        {
            string desktop = Directory.CreateDirectory(Path.Join(root, "Desktop")).FullName;
            var input = ReportFixture(root);
            var now = new DateTimeOffset(2026, 12, 19, 14, 2, 0, TimeSpan.FromHours(2));
            string target = Path.Join(desktop, ProblemReportWords.FileName(ProblemReportWords.Stamp(now)));
            // Windows' save dialog leaves an empty file under the chosen name.
            File.WriteAllBytes(target, []);
            List<int> steps = [];
            int size = ProblemReportBuilder.Save(input, target, now, steps.Add);
            byte[] archive = File.ReadAllBytes(target);
            var files = ReportEntries(archive);

            Check("The problem report is saved in five steps under its dated name, and nothing else is left beside it", () =>
            {
                Equal(archive.Length, size);
                Sequence([0, 1, 2, 3, 4], steps);
                Sequence(["CoD2 Unbound problem report 2026-12-19 14.02.zip"], Directory.GetFileSystemEntries(desktop).Select(file => Path.GetFileName(file)!));
            });

            // What must not be in it.
            foreach (string word in ReportForbidden)
                Check("Nowhere in the problem report: " + word, () =>
                    Sequence([], files.Where(file => file.Key.Contains(word, StringComparison.OrdinalIgnoreCase) ||
                        file.Value.Replace("vargrson joined the game", "", StringComparison.Ordinal).Contains(word, StringComparison.OrdinalIgnoreCase)).Select(file => file.Key)));
            Check("The server library, shared setups, companion, launch and linked files stay out of the problem report", () =>
                Equal(false, files.Values.Any(text => text.Contains("NEVER", StringComparison.Ordinal))));

            // What must still be in it.
            string[] log = files.GetValueOrDefault("logs/game/" + NewestLog, "").Split('\n');
            foreach (string line in new[]
            {
                "CoD2 MP 1.3 build", "couldn't exec autoexec.cfg", @"Loading ~\Games\CoD2\main\iw_00.iwd", "Loading ~/Games/CoD2/main/iw_01.iwd",
                "Hostname: [name omitted]", "IP: [address omitted]", @"Loading D:\[name omitted]\CoD2\main\iw_03.iwd",
                "vargrson joined the game", "Mako: nice shot, ^2rook", "----- R_Init: Mako's server Team Northwind -----",
                "[address omitted] resolved to [address omitted]", "CoD2x 1.4.6.8 started", "xy marks the spot", "last whole line",
                "[name omitted]: hello from me", "[name omitted] killed Mako with a Kar98k", ProblemReportBlanker.LineMark
            })
                Check("The problem report's game log keeps: " + line, () => Equal(true, log.Contains(line)));
            Check("A hosted server's log keeps its lines without the players' addresses, in a folder of its own", () =>
            {
                string server = files["logs/servers/Iron Larks/" + NewestLog];
                Equal(true, server.Contains("Client 3 connecting with 50 challenge ping from [address omitted]", StringComparison.Ordinal) && server.Contains("nyx: gg", StringComparison.Ordinal));
                Equal("second server\n", files["logs/servers/Iron Larks 2/" + NewestLog]);
                Equal(true, files.Any(file => file.Value == "third server\n" && file.Key.StartsWith("logs/servers/", StringComparison.Ordinal)));
                Equal(false, files.Keys.Any(name => name.Contains("..", StringComparison.Ordinal) || name.Split('/').Length > 4));
            });
            Check("Crash reports, the graphics start record and the update log go in", () =>
            {
                Equal(WindowsCrashReport.Example, files["logs/crash/" + CrashName]);
                Equal(ReportLastMinute, files["logs/last-minute/last-minute-1.log"]);
                Equal(true, files.ContainsKey("logs/last-minute/last-minute-2.log"));
                Equal(false, WindowsCrashReport.IsReportName("last-minute-1.log")); // Only a crash report can be sent.
                string old = files["logs/crash/" + OldCrashName];
                Equal(true, old.Contains("Reason: 0xC0000005", StringComparison.Ordinal) && old.Contains(@"Path: ~\x", StringComparison.Ordinal) && old.Contains("frame 0 main", StringComparison.Ordinal));
                Equal(GraphicsRecord, files["graphics/graphics-start-cod2x.txt"]);
                Equal("0.5.1 offered\nRunning ~\\AppData\\Local\\CoD2 Unbound\\launcher\\updates\\setup.exe\n", files["logs/updates/update.log"]);
            });
            Check("A loadout keeps its settings and loses the name", () =>
            {
                string config = files["settings/loadouts/[name omitted]/config_mp.cfg"];
                foreach (string kept in new[] { "seta name \"[name omitted]\"", "seta sensitivity \"2.35\"", "seta snd_volume \"0.8\"", "connect 198.51.100.77:28960" })
                    Equal(true, config.Contains(kept, StringComparison.Ordinal));
                Equal(true, files["settings/loadouts/scrim/config_mp.cfg"].Contains("seta r_mode \"1280x720\"", StringComparison.Ordinal));
            });
            Check("The hosted servers stay readable JSON and say whether a password is set", () =>
            {
                using var hosted = JsonDocument.Parse(files["settings/hosting/hosted-servers.json"]);
                var first = hosted.RootElement[0];
                Equal("[password omitted]", first.String("joinPassword"));
                Equal("", hosted.RootElement[1].String("joinPassword"));
                Equal(28960, first.GetProperty("port").GetInt32());
                Equal(true, first.GetProperty("friendlyFire").GetBoolean());
                Equal("https://files.example/maps", first.String("downloadAddress"));
            });
            Check("A server's config keeps everything but its passwords", () =>
            {
                string rules = files["settings/hosting/Iron Larks/unbound_server.cfg"];
                foreach (string kept in new[] { "set g_password \"[password omitted]\"", "set rcon_password \"[password omitted]\"", "set g_gametype \"sd\"",
                    "// Password to join, empty for an open server", "seta sv_other \"https://files.example/maps\"", "seta sv_wwwBaseURL \"https://files.example/maps\"" })
                    Equal(true, rules.Contains(kept, StringComparison.Ordinal));
                Equal(true, files["settings/hosting/Iron Larks 2/unbound_server.cfg"].Contains("set g_password \"\"", StringComparison.Ordinal));
            });
            Check("The launcher's settings keep their values", () =>
            {
                using var settings = JsonDocument.Parse(files["settings/launcher-settings.json"]);
                Equal(125, settings.RootElement.GetProperty("fps").GetInt32());
                Equal(ProblemReportBlanker.LineMark + "\ncl_maxpackets 100\n+set fs_extra ~\\mods", settings.RootElement.String("advanced"));
            });
            foreach (string line in new[] { "CoD2 Unbound 0.5.2 (512)", "Graphics: Direct3D 9 · Display: 2560 × 1440 borderless", "CD key stored: yes",
                $"Game folder: ~{Path.DirectorySeparatorChar}CoD2", "Game archives: 1 of 16", "main/iw_00.iwd: 7 bytes", "main/iw_01.iwd: missing" })
                Check("The problem report's facts say: " + line, () => Equal(true, files["facts.txt"].Split('\n').Contains(line)));
            string about = files[ProblemReportWords.AboutName];
            Check("about-this-report.txt lists every other file and counts what was blanked", () =>
            {
                Sequence([], files.Keys.Except(about.Split('\n')).Where(name => name != ProblemReportWords.AboutName));
                foreach (string kind in new[] { "Left out, for a possible key, password or command line: ", "Password blanked: ", "Your name in the game blanked: ",
                    "Your account name in a folder path blanked: ", "Address blanked: " })
                    Equal(true, int.Parse(about.Split('\n').Single(line => line.StartsWith(kind, StringComparison.Ordinal))[kind.Length..], CultureInfo.InvariantCulture) > 0);
            });

            Check("A password word far along a long line, a short password and a short name are blanked as whole words", () =>
            {
                var pass = new ProblemReportBlanker(input.Owner, ["let me in", "Xy9"], ["^3Var^7gr", "[TNW] Pike", "Al"]);
                string far = string.Concat(Enumerable.Repeat("x ", 700)) + "password hidden";
                Equal(ProblemReportBlanker.LineMark, pass.Log(far));
                Equal(false, pass.Config("bind x \"" + far + "\"").Contains("hidden", StringComparison.Ordinal));
                Equal(ProblemReportBlanker.LineMark, pass.Log("l^1et me in"));
                Equal(ProblemReportBlanker.LineMark, pass.Log("say xy9."));
                Equal("proxy99 and the Allies", pass.Log("proxy99 and the Allies"));
                Equal("[name omitted] left, [name omitted] too", pass.Log("[tnw] pike left, al too"));
                Equal("Sound file not found: weapons/kar98k_fire_01.wav", pass.Log("Sound file not found: weapons/kar98k_fire_01.wav"));
            });

            // A file that can't go in never stops the report.
            File.WriteAllText(Path.Join(input.Home, "launcher", "launcher-settings.json"), "{not json");
            string locked = Path.Join(input.Home, "launcher", "logs", OlderLog);
            string longLog = Path.Join(input.Home, "launcher", "logs", "updates", "update.log");
            File.WriteAllText(longLog, new string('x', 99) + "\n" + string.Concat(Enumerable.Repeat(new string('y', 99) + "\n", ProblemReportBuilder.LogLimit / 100)));
            var partial = ReportEntries(WithLocked(locked, () => ProblemReportBuilder.Gather(input with { DataPath = $"/{ReportKey}/CoD2" }, now)));
            string told = partial[ProblemReportWords.AboutName];
            Check("A file that still holds something key-shaped is left out of the problem report and listed", () =>
            {
                Equal(false, partial.ContainsKey("facts.txt"));
                Equal(true, told.Contains("still looked like a CD key\nfacts.txt", StringComparison.Ordinal));
            });
            Check("Files the problem report can't read are listed", () =>
                Equal(true, told.Contains($"Couldn’t be read\nsettings/launcher-settings.json\nlogs/game/{OlderLog}", StringComparison.Ordinal)));
            Check("A log over the limit goes in from its end and is listed", () =>
            {
                Equal(true, told.Contains("Only the end of these logs is in this report\nlogs/updates/update.log", StringComparison.Ordinal));
                string end = partial["logs/updates/update.log"];
                Equal(true, !end.Contains('x') && end.Length is > 0 and <= ProblemReportBuilder.LogLimit);
            });

            // Saving that fails.
            Check("Too little space names the drive and what is needed", () =>
                Equal(true, Refused(target, freeSpace: 10)?.StartsWith("There isn’t enough space on ", StringComparison.Ordinal)));
            Check("A disk that fills up while writing gives the same reason, any other failure names the folder", () =>
            {
                string full = ProblemReportBuilder.Failure(new IOException("full", unchecked((int)0x80070070)), target, 1_800_000).Message;
                Equal(true, full.StartsWith("There isn’t enough space on ", StringComparison.Ordinal) && full.EndsWith("Free up 2 MB, or choose another place.", StringComparison.Ordinal));
                if (OperatingSystem.IsWindows())
                    Equal(true, full.Contains($"on drive {Path.GetPathRoot(target)![..2]}.", StringComparison.Ordinal));
                Equal("CoD2 Unbound can’t save in “Desktop”. Choose another place, such as your Desktop.",
                    ProblemReportBuilder.Failure(new UnauthorizedAccessException(), target, 5).Message);
            });
            Check("A folder that isn't there is named", () =>
                Equal("CoD2 Unbound can’t save in “Shared”. Choose another place, such as your Desktop.", Refused(Path.Join(root, "Shared", "a.zip"))));
            Check("A file that reads back differently is refused", () => Equal(ProblemReportWords.CheckFailed, Refused(target, readBack: file =>
            {
                byte[] bytes = File.ReadAllBytes(file);
                bytes[bytes.Length / 2] ^= 1;
                return bytes;
            })));
            Check("After every failed save the earlier report is untouched and no unfinished file is left", Untouched);
            Check("Cancel stops the save at every step and leaves the earlier report as it was", () =>
            {
                for (int step = 0; step < 5; step++)
                {
                    using var cancel = new CancellationTokenSource();
                    bool stopped = false;
                    try { ProblemReportBuilder.Save(input, target, now, reached => { if (reached == step) cancel.Cancel(); }, cancellationToken: cancel.Token); }
                    catch (OperationCanceledException) { stopped = true; }
                    Equal(true, stopped);
                }
                Untouched();
            });
            Check("The empty file Windows' save dialog made goes after a failed or cancelled save", () =>
            {
                string fresh = Path.Join(desktop, "fresh.zip");
                File.WriteAllBytes(fresh, []);
                Equal(true, Refused(fresh, freeSpace: 10) is not null);
                Untouched();
                File.WriteAllBytes(fresh, []);
                using var cancel = new CancellationTokenSource();
                cancel.Cancel();
                try { ProblemReportBuilder.Save(input, fresh, now, cancellationToken: cancel.Token); }
                catch (OperationCanceledException) { }
                Untouched();
            });

            string? Refused(string file, long? freeSpace = null, Func<string, byte[]>? readBack = null)
            {
                try { ProblemReportBuilder.Save(input, file, now, freeSpace: freeSpace is { } free ? _ => free : null, readBack: readBack); }
                catch (ProblemReportException error) { return error.Message; }
                return null;
            }

            void Untouched()
            {
                Sequence(archive, File.ReadAllBytes(target));
                Sequence([target], Directory.GetFileSystemEntries(desktop));
            }
        }
        finally { Directory.Delete(root, recursive: true); }

        static byte[] WithLocked(string file, Func<byte[]> run)
        {
            if (OperatingSystem.IsWindows())
            {
                using var hold = new FileStream(file, FileMode.Open, FileAccess.Read, FileShare.None);
                return run();
            }
            File.SetUnixFileMode(file, UnixFileMode.None);
            try { return run(); }
            finally { File.SetUnixFileMode(file, UnixFileMode.UserRead | UnixFileMode.UserWrite); }
        }
    }
}
