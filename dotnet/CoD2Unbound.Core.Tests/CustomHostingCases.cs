using System.Collections.Immutable;
using System.Diagnostics;
using System.IO.Compression;
using System.Security.Cryptography;
using System.Text;
using System.Text.Json;
using System.Text.Json.Nodes;

namespace CoD2Unbound.Core.Tests;

internal static partial class Program
{
    private static void CustomHostingParity(JsonElement fixture, ZpamRelease release)
    {
        foreach (var row in fixture.GetProperty("limits").EnumerateArray())
            Check($"as much is read from an archive of {row.GetProperty("maps")} maps and {row.GetProperty("lists")} lists as on the Mac", () =>
                WithHostingScratch(root =>
                {
                    int Number(string name) => row.GetProperty(name).GetInt32();
                    int maps = Number("maps"), types = Number("types"), lists = Number("lists"), named = Number("named"), padding = Number("padding");
                    var entries = new List<(string, string)>();
                    for (int number = Math.Max(maps, Math.Max(types, lists)) - 1; number >= 0; number--)
                    {
                        if (number < maps)
                            entries.Add(($"maps/mp/mp_field_{number}.d3dbsp", ""));
                        if (number < types)
                            entries.AddRange([($"maps/mp/gametypes/kind_{number}.gsc", ""), ($"maps/mp/gametypes/kind_{number}.txt", $"\"Kind {number}\" team")]);
                        if (number >= lists)
                            continue;
                        string text = string.Concat(Enumerable.Range(number, named).Select(map => $"{{ map \"mp_field_{map}\" longname \"Field {map}, France\" }}\n"));
                        entries.Add(($"mp/list_{number}.arena", text + string.Concat(Enumerable.Repeat("a ", Math.Max(0, padding - text.Length) / 2))));
                    }
                    string folder = Path.Combine(root, "largemod");
                    Iwd(folder, "z_large.iwd", [.. entries]);
                    var mod = new HostingContentStore().Inspect(folder);
                    string[][] found = [[.. mod.Maps], [.. mod.GameTypes],
                        [.. mod.Names.OrderBy(name => name.Key, StringComparer.Ordinal).Select(name => $"{name.Key}={name.Value}")]];
                    foreach (var (list, expected) in found.Zip(row.GetProperty("found").EnumerateArray()))
                    {
                        Equal(expected.GetProperty("count").GetInt32(), list.Length);
                        Equal(expected.String("sha256"), Convert.ToHexStringLower(SHA256.HashData(Encoding.UTF8.GetBytes(string.Join('\n', list)))));
                    }
                }));
        Check("custom hosting reads the Swift fixture builder’s archives and matches the form, arguments, config and export", () =>
        {
            WithHostingScratch(root =>
            {
                foreach (var input in fixture.GetProperty("archives").EnumerateArray())
                    WriteHostingFile(root, input.String("path")!, input.Bytes("bytes"));
                var store = new HostingContentStore();
                var content = new HostedContent([store.Inspect(Path.Combine(root, "unbound_pack.iwd")), store.Inspect(Path.Combine(root, "unboundmod"))]);
                var expectedFiles = fixture.GetProperty("content").EnumerateArray().ToArray();
                Equal(expectedFiles.Length, content.Files.Length);
                foreach (var (file, expected) in content.Files.Zip(expectedFiles))
                {
                    Equal(expected.String("name"), file.Name);
                    Equal(expected.String("title"), file.Title);
                    Equal(expected.GetProperty("bytes").GetInt64(), file.Bytes);
                    Equal(expected.GetProperty("archiveBytes").GetInt64(), file.ArchiveBytes);
                    Sequence(expected.GetProperty("maps").EnumerateArray().Select(value => value.GetString()), file.Maps);
                    Sequence(expected.GetProperty("gameTypes").EnumerateArray().Select(value => value.GetString()), file.GameTypes);
                    Sequence(expected.GetProperty("copied").EnumerateArray().Select(value => value.GetString()), file.Copied);
                    Sequence(expected.GetProperty("archives").EnumerateArray().Select(value => value.GetString()), file.Archives);
                    var names = expected.GetProperty("names").EnumerateObject().ToArray();
                    Equal(names.Length, file.Names.Count);
                    foreach (var name in names)
                        Equal(name.Value.GetString(), file.Names[name.Name]);
                }
                Equal(fixture.String("summary"), HostingCustom.Summary(content));
                Equal(fixture.String("footer"), HostingCustom.Footer(content));
                foreach (var size in fixture.GetProperty("sizes").EnumerateArray())
                    Equal(size.String("title"), HostingCustom.Size(size.GetProperty("bytes").GetInt64()));
                foreach (var row in fixture.GetProperty("cases").EnumerateArray())
                {
                    var server = ReadParityServer(row);
                    var saved = HostedServerJson.Read(HostedServerJson.Write([server]).AsSpan()).Single();
                    Equal((server.Mod, server.AllowDownload, server.DownloadAddress), (saved.Mod, saved.AllowDownload, saved.DownloadAddress));
                    string? template = row.String("template");
                    Equal(row.String("config"), HostingConfig.Render(server, template, content: content));
                    Equal(null, SecondCommand(HostingConfig.Render(server, template, content: content)));
                    HostingExportEqual(row.GetProperty("export"),
                        HostingConfig.Export(server, template, release, passwords: false, matchSettings: true, content));
                    var form = new HostedContentPresentation(server, content);
                    Sequence(row.GetProperty("arguments").EnumerateArray().Select(value => value.GetString()),
                        GameLaunchPlan.Dedicated(server.Engine, "/Games/CoD2", "/home/test", server.Port,
                            server.Reach == HostedReach.Listed, mod: form.ActiveMod?.Name).Arguments);
                    Sequence(row.GetProperty("customMaps").EnumerateArray().Select(map => (map.String("map")!, map.String("file")!)), form.CustomMaps);
                    Sequence(row.GetProperty("gameTypes").EnumerateArray().Select(type => type.GetString()), form.GameTypes.Select(type => type.Id));
                    Equal(row.String("addressProblem"), form.DownloadAddress.Problem);
                    Equal(row.String("downloadsLine"), form.DownloadsLine);
                    Equal(row.String("runningLine"), form.RunningLine);
                    Equal("Unbound Yard", form.MapTitle("mp_unbound_yard"));
                    Equal(server.Rules == HostedRules.Public, form.ShowsDownloadAddress);
                    Equal(server.Rules == HostedRules.Public, form.GameTypes.Any(type => type.Title == "Unbound TDM"));
                }
            });
        });

        Check("archive and mod folder names, the join hint and the game's download record agree with the Mac launcher", () =>
        {
            foreach (var row in fixture.GetProperty("names").EnumerateArray())
                Equal((row.String("name"), row.GetProperty("valid").GetBoolean()),
                    (row.String("name"), HostingCustom.ValidArchiveName(row.String("name")!, row.String("folder")!)));
            foreach (var row in fixture.GetProperty("folders").EnumerateArray())
                Equal((row.String("name"), row.GetProperty("valid").GetBoolean()), (row.String("name"), HostingCustom.ValidModFolder(row.String("name")!)));
            foreach (var row in fixture.GetProperty("serverLines").EnumerateArray())
                Equal(row.String("line"), HostingCustom.ServerLine(row.String("mod")!, row.String("map")!, row.GetProperty("allowsDownload").GetBoolean()));
            foreach (var row in fixture.GetProperty("room").EnumerateArray())
                Equal(row.GetProperty("outOfRoom").GetBoolean(), HostingCustom.OutOfRoom(ReadParityServer(row),
                    new([.. row.GetProperty("content").EnumerateArray().Select(file => new HostedFile(file.String("kind") == "mod" ? HostedFileKind.Mod : HostedFileKind.Map,
                        file.String("name")!, [], [], [.. file.GetProperty("archives").EnumerateArray().Select(name => name.GetString()!)], 1, 1))])));
            Sequence([HostingCustom.RoomTitle, HostingCustom.RoomMessage], fixture.GetProperty("roomWords").EnumerateArray().Select(word => word.GetString()!));
            var downloads = fixture.GetProperty("downloads");
            WithHostingScratch(root =>
            {
                foreach (var file in downloads.GetProperty("files").EnumerateArray())
                    WriteHostingFile(root, file.String("path")!, new byte[file.GetProperty("bytes").GetInt32()]);
                WriteHostingFile(root, "server-downloads.txt", downloads.Bytes("record"));
                Sequence(downloads.GetProperty("listed").EnumerateArray().Select(value => value.GetString()),
                    new ServerDownloads().List(root, "").Select(item => item.Id));
            });
        });

        Check("old hosted lists load with custom content defaults and new lists retain the old fields", () =>
        {
            var row = fixture.GetProperty("cases")[0];
            var server = ReadParityServer(row);
            var obj = JsonNode.Parse(row.GetProperty("server").GetRawText())!.AsObject();
            foreach (string key in new[] { "mod", "allowDownload", "downloadAddress" })
                obj.Remove(key);
            var old = HostedServerJson.Read(Encoding.UTF8.GetBytes($"[{obj.ToJsonString()}]")).Single();
            Equal(("", true, ""), (old.Mod, old.AllowDownload, old.DownloadAddress));
            obj["mod"] = obj["allowDownload"] = obj["downloadAddress"] = null;
            var missing = HostedServerJson.Read(Encoding.UTF8.GetBytes($"[{obj.ToJsonString()}]")).Single();
            Equal(old, missing with { Maps = old.Maps });
            using var written = JsonDocument.Parse(HostedServerJson.Write([server]).AsMemory());
            foreach (var property in row.GetProperty("server").EnumerateObject())
            {
                string key = property.Name;
                Equal(true, JsonElement.DeepEquals(property.Value, written.RootElement[0].GetProperty(key)));
            }
        });
    }

    private static HostedServer ReadParityServer(JsonElement row) =>
        HostedServerJson.Read(Encoding.UTF8.GetBytes("[" + row.GetProperty("server").GetRawText() + "]")).Single();

    private static void CustomHostingCases()
    {
        Check("custom archives use safe BSP and game type names and read stored and deflated titles", () => WithHostingScratch(root =>
        {
            var store = new HostingContentStore();
            var (_, pack, mod) = BuildHostingFiles(root);
            var map = store.Inspect(pack);
            Sequence(new[] { "mp_kestrel_ridge", "mp_saltmarsh" }, map.Maps);
            Equal("Map pack", map.Badge);
            Equal("Kestrel Ridge, Saltmarsh", map.Detail);
            Equal("Saltmarsh", map.Names["mp_saltmarsh"]);
            var file = store.Inspect(mod);
            Equal("Northwind Realism", file.DisplayName);
            Equal("Mod", file.Badge);
            Equal("Folder northwind · game types Fireteam, Hold the Line · maps Frostbite", file.Detail);
            Sequence(new[] { "description.txt", "sounds/loose.txt", "z_northwind.iwd", "z_northwind_names.iwd" }, file.Copied);
            Sequence(new[] { "fireteam", "hold_the_line" }, file.GameTypes);
            Sequence(new[] { "mp_frostbite" }, file.Maps);
            Sequence(new[] { "z_northwind.iwd", "z_northwind_names.iwd" }, file.Archives);
            Equal("Hold The Line", HostingCatalog.GameTypeTitle("hold_the_line"));
            Equal("LTS", HostingCatalog.GameTypeTitle("lts"));
        }));

        Check("custom file refusals match the hosting sheet and Windows paths remain usable", () => WithHostingScratch(root =>
        {
            var store = new HostingContentStore();
            var (mill, _, _) = BuildHostingFiles(root);
            string notZip = WriteHostingFile(root, "quarry_v2.zip", "some words"u8.ToArray());
            Equal("Open it in File Explorer and add the .iwd files inside it. Nothing was copied.", Refused(notZip).Message);
            Equal("“quarry_v2.zip” isn’t a game archive.", Refused(notZip).Title);
            Equal(HostingFileProblemKind.NotArchive, Refused(WriteHostingFile(root, "broken.iwd", new byte[100])).Kind);
            foreach (var (name, kind) in new[] { ("my map.iwd", HostingFileProblemKind.BadName),
                         ("iw_07.iwd", HostingFileProblemKind.Stock), ("iw_CoD2x_01.iwd", HostingFileProblemKind.Stock) })
            {
                string copy = Path.Combine(root, name);
                File.Copy(mill, copy);
                Equal(kind, Refused(copy).Kind);
            }
            foreach (string name in new[] { "main", "hosting", "Launcher" })
                Equal(HostingFileProblemKind.BadFolder, Refused(Directory.CreateDirectory(Path.Combine(root, name)).FullName).Kind);
            string empty = Directory.CreateDirectory(Path.Combine(root, "realism_beta")).FullName;
            Equal("The folder “realism_beta” has no .iwd files in it.", Refused(empty).Title);
            Equal(HostingFileProblemKind.NoArchives, Refused(empty).Kind);
            string crowded = Directory.CreateDirectory(Path.Combine(root, "everything", "deep")).FullName;
            for (int i = 0; i <= HostingCustom.ModFileLimit; i++)
                File.WriteAllBytes(Path.Combine(crowded, $"{i}"), []);
            Equal(HostingFileProblemKind.TooMuch, Refused(Path.GetDirectoryName(crowded)!).Kind);
            string deep = Directory.CreateDirectory(Path.Combine(root, "long_path", new string('a', 100), new string('b', 100))).FullName;
            File.WriteAllBytes(Path.Combine(deep, new string('c', 60)), []);
            Equal(HostingFileProblemKind.LongPath, Refused(Path.Combine(root, "long_path")).Kind);
            Equal("A path inside “long_path” is too long for the game.", Refused(Path.Combine(root, "long_path")).Title);
            foreach (string invalid in new[] { "con", "NUL", "LPT2", "a.", "a " })
                Equal(false, HostingCustom.ValidModFolder(invalid));
            foreach (string invalid in new[] { "con.iwd", "nul.example.iwd", "file.iwd.", "file.iwd " })
                Equal(false, HostingCustom.ValidArchiveName(invalid));

            HostingFileProblem Refused(string source)
            {
                try { _ = store.Inspect(source); }
                catch (HostingFileException error) { return error.Problem; }
                throw new InvalidOperationException("The selected file was accepted.");
            }
        }));

        Check("hosting stages files, confirms case-insensitive replacement, keeps hand-added maps and removes only owned files", () =>
            WithHostingScratch(root =>
            {
                var store = new HostingContentStore(freeSpace: _ => long.MaxValue);
                var editor = new HostedContentEditor(store);
                string home = Path.Combine(root, "hosted");
                var (mill, pack, mod) = BuildHostingFiles(root);
                var server = HostedServer.New("one");
                var added = editor.Add(server, home, HostedContent.None, [pack, mill, mod], running: false);
                Equal(null, added.Problem);
                Equal("northwind", added.Server.Mod);
                Equal(3, added.Content.Files.Length);
                Equal(true, File.Exists(Path.Combine(home, "northwind", "sounds", "loose.txt")));
                Equal(false, File.Exists(Path.Combine(home, "northwind", ".DS_Store")));
                Equal(false, Directory.EnumerateDirectories(home, ".incoming-*").Any());
                using (var saved = JsonDocument.Parse(File.ReadAllBytes(Path.Combine(home, "custom-files.json"))))
                    Equal(3, saved.RootElement.GetProperty("files").GetArrayLength());

                string newer = Iwd(Path.Combine(root, "again"), "OLD_MILL.iwd", [
                    ("maps/mp/mp_old_mill.d3dbsp", "replaced"), ("maps/mp/mp_old_mill_night.d3dbsp", "added")]);
                var request = editor.Add(added.Server, home, added.Content, [newer], running: false);
                Equal(true, request.Replacement?.Message.StartsWith("This server already has a file with that name.", StringComparison.Ordinal));
                var replaced = editor.Replace(added.Server, home, added.Content, request.Replacement!, running: false);
                Sequence(new[] { "mp_old_mill", "mp_old_mill_night" }, replaced.Content.Files.Single(file => file.Id == "map:old_mill.iwd").Maps);

                string quarry = Iwd(root, "quarry.iwd", [("maps/mp/mp_quarry.d3dbsp", "fixture")]);
                var smallDisk = new HostedContentEditor(new(freeSpace: _ => 10));
                Equal(HostingFileProblemKind.Room, smallDisk.Add(server, home, replaced.Content, [quarry], running: false).Problem?.Kind);
                var unknownDisk = new HostedContentEditor(new(freeSpace: _ => null));
                Equal(HostingFileProblemKind.SpaceUnknown, unknownDisk.Add(server, home, replaced.Content, [quarry], running: false).Problem?.Kind);
                Equal(false, File.Exists(Path.Combine(home, "main", "quarry.iwd")));
                Equal(HostingFileProblemKind.InUse, editor.Add(server, home, replaced.Content, [quarry], running: true).Problem?.Kind);

                File.Copy(pack, Path.Combine(home, "main", "by_hand.iwd"));
                File.Copy(pack, Path.Combine(home, "main", "zpam412.iwd"));
                WriteHostingFile(home, "northwind/games_mp.log", "log"u8.ToArray());
                var adopted = store.Refresh(home);
                Equal(true, adopted.MapArchives.Any(file => file.Name == "by_hand.iwd"));
                Equal(false, adopted.MapArchives.Any(file => file.Name == "zpam412.iwd"));
                server = replaced.Server with { GameType = "fireteam", Maps = ["mp_toujane", "mp_frostbite", "mp_old_mill", "mp_saltmarsh"] };
                var removed = editor.Remove(server, home, adopted, adopted.Mod("northwind")!, running: false);
                Equal("", removed.Server.Mod);
                Equal("tdm", removed.Server.GameType);
                Sequence(new[] { "mp_toujane", "mp_old_mill", "mp_saltmarsh" }, removed.Server.Maps);
                Equal(true, File.Exists(Path.Combine(home, "northwind", "games_mp.log")));
                Equal(false, File.Exists(Path.Combine(home, "northwind", "z_northwind.iwd")));
                Equal(null, store.Refresh(home).Mod("northwind"));
                var removedMap = editor.Remove(removed.Server, home, removed.Content, adopted.MapArchives.Single(file => file.Name == "old_mill.iwd"), running: false);
                Sequence(new[] { "mp_toujane", "mp_saltmarsh" }, removedMap.Server.Maps);
                Equal(false, File.Exists(Path.Combine(home, "main", "old_mill.iwd")));
            }));

        Check("a mod that changes during the copy is refused by its folder's name and nothing is copied", () => WithHostingScratch(root =>
        {
            var (_, _, mod) = BuildHostingFiles(root);
            var store = new HostingContentStore(open: path =>
            {
                if (path.EndsWith("loose.txt", StringComparison.Ordinal))
                    File.AppendAllText(path, "still saving");
                return new FileStream(path, FileMode.Open, FileAccess.Read, FileShare.Read);
            }, freeSpace: _ => long.MaxValue);
            string home = Path.Combine(root, "home");
            var result = new HostedContentEditor(store).Add(HostedServer.New("one"), home, HostedContent.None, [mod], running: false);
            Equal(HostingFileProblemKind.ChangedDuringCopy, result.Problem?.Kind);
            Equal("“northwind” changed while it was being copied.", result.Problem?.Title);
            Equal(true, result.Content.IsEmpty);
            Equal(false, File.Exists(Path.Combine(home, "northwind", "z_northwind.iwd")));
            Equal(false, Directory.EnumerateDirectories(home, ".incoming-*").Any());
        }));

        Check("custom replacement failure leaves the installed archive and its record intact", () => WithHostingScratch(root =>
        {
            string original = Iwd(root, "first.iwd", [("maps/mp/mp_first.d3dbsp", "original")]);
            string replacement = Iwd(Path.Combine(root, "new"), "first.iwd", [("maps/mp/mp_changed.d3dbsp", "changed")]);
            string home = Path.Combine(root, "home");
            var editor = new HostedContentEditor(new(freeSpace: _ => long.MaxValue));
            var added = editor.Add(HostedServer.New("one"), home, HostedContent.None, [original], running: false);
            var proposal = editor.Add(added.Server, home, added.Content, [replacement], running: false);
            string marker = Path.Combine(home, "custom-files.json");
            byte[] previous = File.ReadAllBytes(marker);
            if (OperatingSystem.IsWindows())
            {
                using var held = new FileStream(marker, FileMode.Open, FileAccess.Read, FileShare.Read);
                var failed = editor.Replace(added.Server, home, added.Content, proposal.Replacement!, running: false);
                Equal(HostingFileProblemKind.InUse, failed.Problem?.Kind);
            }
            else
            {
                File.Delete(marker);
                Directory.CreateDirectory(marker);
                var failed = editor.Replace(added.Server, home, added.Content, proposal.Replacement!, running: false);
                Equal(HostingFileProblemKind.UnsafePath, failed.Problem?.Kind);
                Directory.Delete(marker);
                File.WriteAllBytes(marker, previous);
            }
            Sequence(previous, File.ReadAllBytes(marker));
            Sequence(new[] { "mp_first" }, new HostingContentStore().Inspect(Path.Combine(home, "main", "first.iwd")).Maps);
            Equal(false, Directory.EnumerateDirectories(home, ".incoming-*").Any());
        }));

        Check("hosting passes the selected mod and POSIX paths to the platform before adding the private config", () =>
        {
            var files = new MemoryPlatform("/games/Call of Duty 2");
            foreach (string archive in GameArchives.Required)
                files.PutFile(archive);
            var store = new TestHostingFiles
            {
                Content = new([new(HostedFileKind.Mod, "northwind", ["northwind.iwd"], [], ["northwind.iwd"], 1000, 1000)])
            };
            var processes = new TestProcessSupervisor();
            var server = HostedServer.New("one") with
            {
                Mod = "northwind", Port = 28962, Reach = HostedReach.Listed, JoinPassword = "join", AdminPassword = "admin"
            };
            var binary = new GameBinary(server.Engine, EngineRole.Dedicated, "/opt/game/server");
            var hosting = new HostingSession(processes, store, files, new StatusUdp(), TimeProvider.System, _ => true,
                "127.0.0.1", dedicatedStart: (engine, home, data, port, listed, bind, mod) =>
                {
                    Equal(binary, engine);
                    Equal("/hosting/servers/one", home);
                    Equal(files.Root, data);
                    Equal(server.Port, port);
                    Equal(true, listed);
                    Equal("127.0.0.1", bind);
                    Equal(server.Mod, mod);
                    var plan = GameLaunchPlan.Dedicated(engine.Edition, data, home, port, listed, bind, mod);
                    return new EngineProcessStart(engine.Path, home, home, plan.Arguments, []);
                });
            var started = hosting.StartAsync(server, binary, files.Root, "/hosting/").GetAwaiter().GetResult();
            Equal(HostedPhase.Starting, started.Phase);
            var start = processes.Starts.Single();
            Equal(binary.Path, start.Executable);
            Equal("main/unbound_server.cfg", start.PrivateFiles.Single().RelativePath);
            Sequence(new[] { "join", "admin" }, start.LogSecrets);
            hosting.ShutdownAsync().GetAwaiter().GetResult();
        });

        Check("the hosting start path refuses a missing mod and gives both editions their content at process creation", () =>
        {
            var files = new MemoryPlatform("C:/data");
            foreach (string archive in GameArchives.Required)
                files.PutFile(archive);
            foreach (var edition in Enum.GetValues<GameEdition>())
            {
                var store = new TestHostingFiles();
                var processes = new TestProcessSupervisor();
                var hosting = new HostingSession(processes, store, files, new StatusUdp(), TimeProvider.System, _ => true, "127.0.0.1");
                var server = HostedServer.New("one", edition: edition) with { Mod = "northwind", GameType = "fireteam", Maps = ["mp_frostbite"] };
                var binary = new GameBinary(edition, EngineRole.Dedicated, "C:/engine.exe");
                var missingRules = hosting.StartAsync(server with { Rules = HostedRules.Zpam }, binary, "C:/data", "C:/hosting").GetAwaiter().GetResult();
                Equal(HostedPhase.Failed, missingRules.Phase);
                Equal("This server needs zPAM, which isn’t on this PC yet. Get it in the server’s settings, then start again.", missingRules.Problem);
                var missing = hosting.StartAsync(server, binary, "C:/data", "C:/hosting").GetAwaiter().GetResult();
                Equal(HostedPhase.Failed, missing.Phase);
                Equal(HostingConfig.MissingModMessage(server, HostedContent.None), missing.Problem);
                Equal(0, processes.Starts.Count);
                store.Content = new([new(HostedFileKind.Mod, "northwind", ["northwind.iwd"], ["mp_frostbite"], ["northwind.iwd"], 1000, 1000)
                    { GameTypes = ["fireteam"] }]);
                var started = hosting.StartAsync(server, binary, "C:/data", "C:/hosting").GetAwaiter().GetResult();
                Equal(HostedPhase.Starting, started.Phase);
                Equal(store.Content, started.Content);
                var start = processes.Starts.Single();
                Sequence(new[] { "+set", "fs_game", "northwind", "+exec", "unbound_server.cfg" }, start.EngineArguments.TakeLast(5));
                var config = start.PrivateFiles.Single();
                Equal("main/unbound_server.cfg", config.RelativePath);
                var cfg = new ConfigDocument(config.Data.AsSpan(), ConfigDialect.Cod2x);
                Equal("fireteam", cfg.EffectiveSetting("g_gametype"));
                Equal("gametype fireteam map mp_frostbite", cfg.EffectiveSetting("sv_maprotation"));
                Equal("1", cfg.EffectiveSetting("sv_allowDownload"));
                Equal("0", cfg.EffectiveSetting("sv_wwwDownload"));
                hosting.ShutdownAsync().GetAwaiter().GetResult();
            }
        });

        if (OperatingSystem.IsWindows())
            Check("Windows server preparation removes old zPAM archives and keeps custom maps", () => WithHostingScratch(root =>
            {
                var files = new CoD2Unbound.Windows.Platform.WindowsHostingFiles(root, loopbackOnly: true);
                string home = Path.Combine(root, "servers", "one");
                (string Path, string Body)[] packageEntries = [("maps/mp/mp_match.d3dbsp", "fixture")];
                Iwd(Path.Combine(root, "zpam", "4.12"), "match_maps.iwd", packageEntries);
                string main = Path.Combine(home, "main");
                string oldPackage = Iwd(main, "match_maps.iwd", packageEntries);
                string custom = Iwd(main, "custom.iwd", [("maps/mp/mp_custom.d3dbsp", "fixture")]);
                var content = files.ReadContent(home);
                Sequence(new[] { "custom.iwd" }, content.MapArchives.Select(file => file.Name));

                _ = files.PrepareAsync("one", home, null, content, default).GetAwaiter().GetResult();
                Equal(false, File.Exists(oldPackage));
                Equal(true, File.Exists(custom));
            }));

        Check("a mod folder and server download review skip links and junctions below their roots", () => WithHostingScratch(root =>
        {
            var (_, _, mod) = BuildHostingFiles(root);
            string outside = Directory.CreateDirectory(Path.Combine(root, "outside")).FullName;
            WriteHostingFile(outside, "unrelated.iwd", "outside"u8.ToArray());
            string link = Path.Combine(mod, "linked");
            if (OperatingSystem.IsWindows())
            {
                using var create = Process.Start(new ProcessStartInfo(Path.Combine(Environment.SystemDirectory, "cmd.exe"),
                    $"/d /c mklink /J \"{link}\" \"{outside}\"") { UseShellExecute = false, CreateNoWindow = true });
                create!.WaitForExit();
                Equal(0, create.ExitCode);
            }
            else
                Directory.CreateSymbolicLink(link, outside);
            try
            {
                var store = OperatingSystem.IsWindows()
                    ? new HostingContentStore((path, create) => new CoD2Unbound.Windows.Platform.WindowsFiles.DirectoryHandles(path, create),
                        path => CoD2Unbound.Windows.Platform.WindowsFiles.Open(Path.GetDirectoryName(path)!, Path.GetFileName(path)))
                    : new HostingContentStore();
                Equal(false, store.Inspect(mod).Copied.Any(relative => relative.StartsWith("linked/", StringComparison.Ordinal)));
                var review = new ServerDownloads().Review(root, outside, gameRunning: false);
                Equal(false, review.Items.Any(item => item.Path.StartsWith(link, StringComparison.Ordinal)));
            }
            finally { Directory.Delete(link); }
        }));

        Check("download address handling, missing mods, and the details line match the launcher wording", () =>
        {
            foreach (var (input, address) in new[] { ("", (string?)null), ("https://maps.example.net/cod2", "https://maps.example.net/cod2"),
                         ("HTTP://a.example/", "HTTP://a.example"), ("http://192.168.1.20:8080/cod2/", "http://192.168.1.20:8080/cod2") })
                Equal(new HostingDownloadCheck(address, null), HostingDownloads.Check(input));
            foreach (string input in new[] { "ftp://a.example", "https://", "https://a.example/x y", "https://a.example/\";quit",
                         "https://x@y.example/path", "https://a.example/?", "https://a.example/#" })
                Equal(true, HostingDownloads.Check(input).Problem is not null);
            Equal("Northwind isn’t in this server’s folder any more. Add it again in Custom files, or choose None.",
                HostingConfig.MissingModMessage(HostedServer.New() with { Mod = "northwind" }, HostedContent.None));
            Equal("Runs the mod northwind and the custom map Saltmarsh. The game downloads what you don’t have when you join.",
                HostingCustom.ServerLine(" northwind\n", "mp_saltmarsh", allowsDownload: true));
            Equal("Runs the mod northwind. The game downloads what you don’t have when you join.",
                HostingCustom.ServerLine("northwind", "mp_toujane", allowsDownload: true));
            Equal("Runs the custom map Old Mill. The game downloads what you don’t have when you join.",
                HostingCustom.ServerLine("", "mp_old_mill", allowsDownload: true));
            Equal(null, HostingCustom.ServerLine("", "mp_toujane"));
            Equal(null, HostingCustom.ServerLine("", ""));
            var reported = new GameServer("127.0.0.1:28960", ImmutableDictionary<string, string>.Empty
                .Add("mapname", "mp_old_mill").Add("sv_allowdownload", "0"), 0, []);
            Equal("Runs the custom map Old Mill.", reported.CustomContentLine);
            Equal("Runs the custom map Old Mill.", (reported with { Fields = reported.Fields.Remove("sv_allowdownload") }).CustomContentLine);
            Equal("Runs the custom map Old Mill. The game downloads what you don’t have when you join.",
                (reported with { Fields = reported.Fields.SetItem("sv_allowdownload", "1") }).CustomContentLine);
        });

        Check("hosting archive names leave room for their folder and a conflict suffix", () => WithHostingScratch(root =>
        {
            string atLimit = Iwd(root, new string('a', 45) + ".iwd", [("mp/test.arena", "fixture")]);
            string overLimit = Iwd(root, new string('a', 46) + ".iwd", [("mp/test.arena", "fixture")]);
            var store = new HostingContentStore();
            Equal(Path.GetFileName(atLimit), store.Inspect(atLimit).Name);
            bool refused = false;
            try { store.Inspect(overLimit); }
            catch (HostingFileException error) when (error.Problem.Kind == HostingFileProblemKind.BadName) { refused = true; }
            Equal(true, refused);
            // In a mod folder the folder's own name counts too: 32 characters leave 21 for the archive's name.
            Equal(true, HostingCustom.ValidArchiveName(new string('b', 17) + ".iwd", new string('m', 32)));
            Equal(false, HostingCustom.ValidArchiveName(new string('b', 18) + ".iwd", new string('m', 32)));
            Equal(false, HostingCustom.ValidArchiveName("CON.iwd"));
            Equal(false, HostingCustom.ValidModFolder("LPT1"));
        }));

        Check("an unsaved mod choice survives a file edit that ran against the saved server", () =>
        {
            static HostedFile Mod(string name) => new(HostedFileKind.Mod, name, [$"z_{name}.iwd"], [], [$"z_{name}.iwd"], 1, 1);
            var map = new HostedFile(HostedFileKind.Map, "old_mill.iwd", ["old_mill.iwd"], ["mp_old_mill"], ["old_mill.iwd"], 1, 1);
            var two = new HostedContent([Mod("northwind"), Mod("ironlarks")]);
            Equal("ironlarks", HostedContentEditor.FormMod("ironlarks", two, new HostedContent(two.Files.Add(map))));
            Equal("ironlarks", HostedContentEditor.FormMod("ironlarks", two, two));
            Equal("", HostedContentEditor.FormMod("", two, new HostedContent(two.Files.Add(map))));
            Equal("", HostedContentEditor.FormMod("ironlarks", two, new HostedContent([Mod("northwind")])));
            Equal("larch", HostedContentEditor.FormMod("", HostedContent.None, new HostedContent([Mod("larch")])));
            Equal("larch", HostedContentEditor.FormMod("gone", HostedContent.None, new HostedContent([Mod("larch")])));
            Equal("ironlarks", HostedContentEditor.FormMod("ironlarks", two, new HostedContent([Mod("northwind"), Mod("ironlarks"), Mod("larch")])));
        });

        Check("same-named server downloads have distinct Remove labels and are removed by relative path", () =>
            WithHostingScratch(root =>
            {
                string first = WriteHostingFile(root, "main/map.iwd", [1]);
                string second = WriteHostingFile(root, "mods/league/map.iwd", [2]);
                WriteHostingFile(root, "server-downloads.txt",
                    "cod2-unbound-downloads 1\n1 main/map.iwd\n1 mods/league/map.iwd\n"u8.ToArray());
                var downloads = new ServerDownloads();
                var review = downloads.Review(root, "", gameRunning: false);
                Sequence(["Move main/map.iwd to the Recycle Bin", "Move mods/league/map.iwd to the Recycle Bin"],
                    review.Items.Select(item => item.RemoveLabel));
                var remaining = downloads.Remove(review, [review.Items[0]], root, "", () => false, File.Delete);
                Equal(false, File.Exists(first));
                Equal(true, File.Exists(second));
                Equal(second, remaining.Review.Items.Single().Path);
            }));

        Check("server downloads list only eligible IWDs and recycle one or all after checking the running game lock", () =>
            WithHostingScratch(root =>
            {
                foreach (var (path, bytes) in new[] { ("main/coastal_pack.iwd", 96), ("main/old_mill.iwd", 21),
                             ("main/old_mill.1a2b3c4d.iwd", 22), ("main/iw_00.iwd", 9), ("main/localized_english_iw01.iwd", 9),
                             ("main/iw_CoD2x_01.iwd", 9), ("main/players/me/config_mp.cfg", 3), ("main/old_mill.iwd.tmp", 5),
                             ("northwind/z_northwind.iwd", 31), ("mods/ironlarks/ironlarks_maps.iwd", 164),
                             ("hosting/servers/x/main/hosted.iwd", 7), ("cod2x/iw_CoD2x_01.iwd", 9), ("shaders/x.iwd", 1),
                             ("steam/Call of Duty 2/main/zzz.iwd", 1), ("loose.iwd", 1), ("game-data/main/not_downloaded.iwd", 5),
                             ("launcher/private.iwd", 5) })
                    WriteHostingFile(root, path, new byte[bytes]);
                string data = Path.Combine(root, "game-data");
                var downloads = new ServerDownloads();
                Equal(0, downloads.List(root, data).Length);
                const string records = "cod2-unbound-downloads 1\n96 MAIN/Coastal_Pack.iwd\n22 main/old_mill.1a2b3c4d.iwd\n" +
                    "31 northwind/z_northwind.iwd\n32 NORTHWIND/Z_NORTHWIND.iwd\n164 mods/ironlarks/ironlarks_maps.iwd\n" +
                    "9 main/iw_00.iwd\n5 game-data/main/not_downloaded.iwd\n5 launcher/private.iwd\n";
                string receipt = WriteHostingFile(root, "server-downloads.txt", Encoding.UTF8.GetBytes(records));
                var review = downloads.Review(root, data, gameRunning: false);
                Sequence(new[] { "main/coastal_pack.iwd", "main/old_mill.1a2b3c4d.iwd", "mods/ironlarks/ironlarks_maps.iwd" },
                    review.Items.Select(item => item.Id));
                Equal(true, review.Summary.StartsWith("3 files · ", StringComparison.Ordinal));
                var first = review.Items[0];
                var stale = first with { Path = Path.Combine(root, "main", "iw_00.iwd") };
                bool rejected = false;
                try { downloads.Remove(stale, root, data, File.Delete); }
                catch (IOException) { rejected = true; }
                Equal(true, rejected && File.Exists(stale.Path));
                var removed = downloads.Remove(review, [first], root, data, () => true, File.Delete);
                Equal(true, File.Exists(first.Path));
                Equal(false, removed.Review.CanRemove);
                Equal("The game is running and may be using these files. Quit the game to remove them.", removed.Review.RunningMessage);
                removed = downloads.Remove(review, [first], root, data, () => false, File.Delete);
                Equal(false, File.Exists(first.Path));
                Equal(2, removed.Review.Items.Length);
                string later = WriteHostingFile(root, "main/arrived_after_review.iwd", []);
                File.AppendAllText(receipt, "0 main/arrived_after_review.iwd\n");
                var all = downloads.Remove(removed.Review, removed.Review.Items, root, data, () => false, File.Delete);
                Equal(later, all.Review.Items.Single().Path);
                Equal(true, File.Exists(stale.Path) && File.Exists(Path.Combine(root, "main", "old_mill.iwd")));
                File.WriteAllText(receipt, "unknown record\n0 main/arrived_after_review.iwd\n");
                Equal(0, downloads.List(root, data).Length);
            }));
    }

    private static (string Mill, string Pack, string Mod) BuildHostingFiles(string root)
    {
        string mill = Iwd(root, "old_mill.iwd", [("maps/mp/mp_old_mill.d3dbsp", "fixture"), ("MAPS/MP/MP_OLD_MILL.D3DBSP", "duplicate")]);
        string pack = Iwd(root, "coastal_pack.iwd", [
            ("maps/mp/mp_saltmarsh.d3dbsp", "fixture"), ("maps/mp/mp_kestrel_ridge.d3dbsp", "fixture"),
            ("maps/mp/sub/mp_nested.d3dbsp", "fixture"), ("maps/mp/../bad.d3dbsp", "fixture"), ("maps/mp/mp c.d3dbsp", "fixture"),
            ("mp/coastal.arena", "{ map \"mp_saltmarsh\" longname \"Saltmarsh, Coast\" } { map \"mp_kestrel_ridge\" longname \"MPUI_KESTREL\" }")]);
        string mod = Path.Combine(root, "northwind");
        Iwd(mod, "z_northwind.iwd", [
            ("maps/mp/gametypes/hold_the_line.gsc", "fixture"), ("maps/mp/gametypes/FIRETEAM.GSC", "fixture"),
            ("maps/mp/gametypes/_helper.gsc", "fixture"), ("maps/mp/gametypes/tdm.gsc", "fixture"),
            ("maps/mp/gametypes/sub/x.gsc", "fixture"), ("maps/mp/gametypes/fireteam.txt", "\"MPUI_FIRETEAM\" team"),
            ("maps/mp/mp_frostbite.d3dbsp", "fixture")]);
        Iwd(mod, "z_northwind_names.iwd", [("maps/mp/gametypes/hold_the_line.txt", "\"Hold the Line\" team\n" + new string(' ', 400))],
            CompressionLevel.SmallestSize);
        WriteHostingFile(mod, "description.txt", "^1Northwind Realism\nsecond line"u8.ToArray());
        WriteHostingFile(mod, "sounds/loose.txt", "loose"u8.ToArray());
        WriteHostingFile(mod, ".DS_Store", "hidden"u8.ToArray());
        return (mill, pack, mod);
    }

    private static string Iwd(string folder, string name, (string Path, string Body)[] entries, CompressionLevel compression = CompressionLevel.NoCompression)
    {
        Directory.CreateDirectory(folder);
        string path = Path.Combine(folder, name);
        using var archive = ZipFile.Open(path, ZipArchiveMode.Create);
        foreach (var (entry, body) in entries)
        {
            using var stream = archive.CreateEntry(entry, compression).Open();
            stream.Write(Encoding.UTF8.GetBytes(body));
        }
        return path;
    }

    private static string WriteHostingFile(string root, string relative, byte[] bytes)
    {
        string path = Path.Combine(root, relative.Replace('/', Path.DirectorySeparatorChar));
        Directory.CreateDirectory(Path.GetDirectoryName(path)!);
        File.WriteAllBytes(path, bytes);
        return path;
    }

    private static void WithHostingScratch(Action<string> test)
    {
        string root = Directory.CreateTempSubdirectory("cod2-hosting-").FullName;
        try { test(root); }
        finally { Directory.Delete(root, recursive: true); }
    }
}
