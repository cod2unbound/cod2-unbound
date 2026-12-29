using System.Collections.Immutable;
using System.Text;

namespace CoD2Unbound.Core.Tests;

internal static partial class Program
{
    private static void LifecycleFlowCases()
    {
        Check("Studio cancellation and restart restore exact temporary selection", () =>
        {
            var files = new FixtureProfileFiles();
            var store = new ConfigProfileStore(files, ConfigDialect.Cod2x);
            var main = store.Create("Main", "Main", new("seta sensitivity 2\r\n"u8, ConfigDialect.Cod2x));
            var other = store.Create("Other", "Other", new("seta sensitivity 3\r\n"u8, ConfigDialect.Cod2x));
            files.Files[ActivePath] = [.. "Main\r\n// retained selection\r\n"u8];
            var original = files.Files[ActivePath];
            var clock = new FixedClock();
            var identity = new GameProcessIdentity(100, clock.GetUtcNow());
            bool running = false;
            var session = new ConfigStudioSession(files, ConfigDialect.Cod2x, () => running, clock);
            session.Refresh();
            session.Focus("Other");
            session.SetDraft(other.Document.SetSetting("sensitivity", "4"));
            ProfileRejects(ConfigProfileFailure.Conflict, () => session.PrepareLaunch());
            files.Files["main/players/Other/config_mp.cfg"] = [.. "seta sensitivity 8\r\n"u8];
            session.Refresh();
            ProfileRejects(ConfigProfileFailure.Conflict, () => session.SaveDraft("Stale"));
            session.RebaseDraft(session.State.Current!.Version);
            _ = session.SaveDraft("Reapply from new version");
            Equal("4", store.Read("Other").Document.EffectiveSetting("sensitivity"));
            Equal("Other", session.PrepareLaunch(connectionProfileId: "Other")!.ProfileId);
            Equal("Other", store.ActiveSelection().ProfileId);
            ProfileRejects(ConfigProfileFailure.GameRunning, () => session.PrepareLaunch());
            session.CancelLaunch();
            Sequence(original, files.Files[ActivePath]);

            var fix = new ConfigConnectionLaunch("localhost", ImmutableDictionary<string, string>.Empty.Add("com_maxfps", "250"));
            var launch = session.PrepareLaunch(LaunchLink.Direct("localhost"), "Main", fix, main.Version);
            Equal(true, launch!.ConnectionIsolated);
            Equal(true, launch.ProfileId.StartsWith("csconn", StringComparison.Ordinal));
            session.CommitLaunch(identity);
            running = true;
            var restarted = new ConfigStudioSession(files, ConfigDialect.Cod2x, () => running, clock);
            restarted.ReconcileGames([identity]);
            Equal(true, restarted.IsReadOnly);
            Equal(false, restarted.State.Profiles.Any(profile => profile.Id == launch.ProfileId));
            files.Files[ConfigPath] = [.. "seta sensitivity 5\r\n"u8];
            running = false;
            restarted.ReconcileGames([]);
            restarted.ReconcileGames([]);
            Sequence(original, files.Files[ActivePath]);
            Equal(null, restarted.State.Profiles.FirstOrDefault(profile => profile.Id == launch.ProfileId));
            Equal(1, store.History("Main").Count(entry => entry.Source == ConfigHistorySource.GameSession));
        });

        Check("Game deduplicates starts and drives reconnect and quit on virtual time", () =>
        {
            var clock = new AdvancingClock();
            var processes = new TestProcessSupervisor();
            var files = new MemoryPlatform("C:/data");
            var host = new TestGameHost(processes, clock);
            var lifecycle = new GameLifecycle(processes, host, files, clock);
            var request = new ClientLaunchRequest(GameEdition.Cod2x, new GameSettings(), "C:/data", "C:/home");
            Equal(GameStartState.NeedsSetup, lifecycle.StartAsync(request, false).GetAwaiter().GetResult());
            Equal(GameStartState.MissingData, lifecycle.StartAsync(request, true).GetAwaiter().GetResult());
            foreach (string archive in GameArchives.Required)
                files.PutFile(archive);
            Equal(GameStartState.Started, lifecycle.StartAsync(request, true).GetAwaiter().GetResult());
            Equal(GameStartState.AlreadyRunning, lifecycle.StartAsync(request, true).GetAwaiter().GetResult());
            Equal(1, processes.Starts.Count);
            Equal(1, host.Reservations);
            Equal<string?>(null, processes.Starts[0].EnvironmentChanges[CrashReporting.ConsentVariable]);
            Equal(null, lifecycle.State.Activity!.ServerAddress);
            var consenting = request with { Settings = request.Settings with { SendCoD2xReports = true } };
            var consentPlan = WindowsLaunchPlan.Client(consenting, new(GameEdition.Cod2x, EngineRole.Client, "C:/engine.exe"), "C:/home");
            Equal("1", consentPlan.Start.EnvironmentChanges[CrashReporting.ConsentVariable]);
            var target = lifecycle.State.Games.Single();
            Equal(GameLinkDelivery.Delivered, lifecycle.ConnectToRunningAsync(target, LaunchLink.Direct("localhost")).GetAwaiter().GetResult());
            Equal("localhost:28960", lifecycle.State.Activity!.ServerAddress);
            Equal(3, host.Deliveries);
            Equal(TimeSpan.FromMilliseconds(400), clock.GetElapsedTime(0));
            Equal(true, lifecycle.QuitGameAsync(target).GetAwaiter().GetResult());
            Sequence(new[] { false, true }, host.QuitCalls);
            Equal(TimeSpan.FromMilliseconds(10_650), clock.GetElapsedTime(0));
            Equal(false, lifecycle.State.Running);
            Equal(false, lifecycle.State.LastExit!.Value.Unexpected);
            host.Observed = [new(target.Id, target.CreatedAt.AddSeconds(1))];
            Equal(GameStartState.Attached, lifecycle.StartAsync(request, true).GetAwaiter().GetResult());
            Equal(null, lifecycle.State.Activity);
            Equal(GameLinkDelivery.Failed, lifecycle.ConnectToRunningAsync(target, LaunchLink.Direct("localhost")).GetAwaiter().GetResult());
        });

        Check("A recording with a space is watched from the launcher's own copy, which goes with the game", () =>
        {
            string home = Directory.CreateTempSubdirectory("cod2-watching-").FullName;
            try
            {
                string demos = Path.Combine(home, "main", "demos"), place = Path.Combine(demos, DemoPlayback.Folder), copy = Path.Combine(place, "recording.dm_1");
                Directory.CreateDirectory(demos);
                File.WriteAllText(Path.Combine(demos, "harbor night.dm_1"), "the night");
                File.WriteAllText(Path.Combine(demos, "harbor_night.dm_1"), "another match");
                void OnlyTheirs()
                {
                    Sequence(["harbor night.dm_1", "harbor_night.dm_1"],
                        Directory.EnumerateFileSystemEntries(demos).Select(path => Path.GetFileName(path)!).Order(StringComparer.Ordinal));
                    Equal("the night", File.ReadAllText(Path.Combine(demos, "harbor night.dm_1")));
                    Equal("another match", File.ReadAllText(Path.Combine(demos, "harbor_night.dm_1")));
                }
                void Leave()
                {
                    Directory.CreateDirectory(place);
                    File.WriteAllText(copy, "left");
                }

                var clock = new AdvancingClock();
                var processes = new TestProcessSupervisor();
                var files = new MemoryPlatform("C:/data");
                foreach (string archive in GameArchives.Required)
                    files.PutFile(archive);
                var host = new TestGameHost(processes, clock);
                GameLifecycle Launcher() => new(processes, host, files, clock, playback: new DemoPlayback(home));
                var request = new ClientLaunchRequest(GameEdition.Original, new GameSettings(), "C:/data", "C:/home") { Demo = "harbor night", DemoTime = 73_000 };

                // The launcher was closed meanwhile: its next look clears the copy, but not under a game that still runs.
                Leave();
                host.Observed = [new(7, clock.GetUtcNow())];
                var lifecycle = Launcher();
                lifecycle.ReconcileAsync().GetAwaiter().GetResult();
                Equal(true, File.Exists(copy));
                host.Observed = [];
                lifecycle.ReconcileAsync().GetAwaiter().GetResult();
                OnlyTheirs();

                foreach (int code in new[] { 0, unchecked((int)0xC0000005) })
                {
                    Equal(GameStartState.Started, lifecycle.StartAsync(request, true).GetAwaiter().GetResult());
                    Sequence(["+demo", DemoPlayback.Name, "73000"], processes.Starts[^1].EngineArguments.SkipWhile(word => word != "+demo").Take(3));
                    Equal("the night", File.ReadAllText(copy));
                    Equal("harbor night", lifecycle.State.Activity!.DemoName);
                    lifecycle.ReconcileAsync().GetAwaiter().GetResult();
                    Equal(true, File.Exists(copy));
                    processes.Process!.Complete(code);
                    lifecycle.ReconcileAsync().GetAwaiter().GetResult();
                    Equal(false, lifecycle.State.Running);
                    OnlyTheirs();
                }

                // A start that fails leaves none after the next look, and a playable name needs none.
                processes.FailStart = true;
                Refused(() => lifecycle.StartAsync(request, true).GetAwaiter().GetResult());
                lifecycle.ReconcileAsync().GetAwaiter().GetResult();
                OnlyTheirs();
                processes.FailStart = false;
                Equal(GameStartState.Started, lifecycle.StartAsync(request with { Demo = "harbor_night" }, true).GetAwaiter().GetResult());
                Equal("harbor_night", lifecycle.State.Activity!.DemoName);
                OnlyTheirs();

                // A file of someone else's in the launcher's place stays, and nothing is removed through a link there.
                Leave();
                File.WriteAllText(Path.Combine(place, "my own.dm_1"), "own");
                var playback = new DemoPlayback(home);
                Equal(true, playback.Clear());
                Sequence(["my own.dm_1"], Directory.EnumerateFiles(place).Select(path => Path.GetFileName(path)!));
                Directory.Delete(place, recursive: true);
                string elsewhere = Directory.CreateDirectory(Path.Combine(home, "elsewhere")).FullName;
                File.WriteAllText(Path.Combine(elsewhere, "recording.dm_1"), "own");
                if (!OperatingSystem.IsWindows()) // Windows asks for a right most accounts lack.
                {
                    Directory.CreateSymbolicLink(place, elsewhere);
                    Equal(false, playback.Clear());
                    Refused(() => playback.PrepareAsync("harbor night").GetAwaiter().GetResult());
                    Equal("own", File.ReadAllText(Path.Combine(elsewhere, "recording.dm_1")));
                }
            }
            finally { Directory.Delete(home, recursive: true); }
        });

        Check("Launch accepts a complete remembered Steam folder after setup", () =>
        {
            var clock = new AdvancingClock();
            var processes = new TestProcessSupervisor();
            var files = new MemoryPlatform("C:/data");
            foreach (string archive in GameArchives.Required.SkipLast(1))
                files.PutFile(archive);
            var lifecycle = new GameLifecycle(processes, new TestGameHost(processes, clock), files, clock, _ => true);
            var request = new ClientLaunchRequest(GameEdition.Cod2x, new GameSettings(), "C:/data", "C:/home");
            Equal(GameStartState.MissingData, lifecycle.StartAsync(request, true).GetAwaiter().GetResult());
            files.PutFile(GameArchives.Required[^1]);
            Equal(GameStartState.Started, lifecycle.StartAsync(request, true).GetAwaiter().GetResult());
            Equal(1, processes.Starts.Count);
        });

        Check("Closing a starting game retries the graceful request when the window appears", () =>
        {
            var clock = new AdvancingClock();
            var processes = new TestProcessSupervisor();
            var files = new MemoryPlatform("C:/data");
            foreach (string archive in GameArchives.Required)
                files.PutFile(archive);
            var host = new TestGameHost(processes, clock) { GracefulOnAttempt = 2 };
            var lifecycle = new GameLifecycle(processes, host, files, clock);
            var request = new ClientLaunchRequest(GameEdition.Original, new GameSettings(), "C:/data", "C:/home")
                { Link = LaunchLink.Direct("example.org:28961") };
            Equal(GameStartState.Started, lifecycle.StartAsync(request, true).GetAwaiter().GetResult());
            Equal("example.org:28961", lifecycle.State.Activity!.ServerAddress);
            Equal(true, lifecycle.QuitGameAsync(lifecycle.State.Games.Single()).GetAwaiter().GetResult());
            Sequence(new[] { false, false }, host.QuitCalls);
            Equal(TimeSpan.FromMilliseconds(500), clock.GetElapsedTime(0));
            // Closed here, so nothing offers the join again.
            Equal<string?>(null, lifecycle.State.LeftEarly);
        });

        Check("A game that closes right after a join offers the join again", () =>
        {
            var clock = new AdvancingClock();
            var processes = new TestProcessSupervisor();
            var files = new MemoryPlatform("C:/data");
            foreach (string archive in GameArchives.Required)
                files.PutFile(archive);
            var lifecycle = new GameLifecycle(processes, new TestGameHost(processes, clock), files, clock);
            string? Play(int seconds, int code, LaunchLink? link)
            {
                var request = new ClientLaunchRequest(GameEdition.Cod2x, new GameSettings(), "C:/data", "C:/home") { Link = link };
                Equal(GameStartState.Started, lifecycle.StartAsync(request, true).GetAwaiter().GetResult());
                clock.Advance(TimeSpan.FromSeconds(seconds));
                processes.Process!.Complete(code);
                lifecycle.ReconcileAsync().GetAwaiter().GetResult();
                Equal(false, lifecycle.State.Running);
                return lifecycle.State.LeftEarly;
            }
            var server = LaunchLink.Direct("example.org:28961");
            Equal("example.org:28961", Play(4, 0, server));
            Equal<string?>(null, Play(40, 0, server));
            Equal<string?>(null, Play(4, 9, server));
            Equal<string?>(null, Play(4, 0, null));
        });

        Check("The answer to a join goes with its game, however that ends", () =>
        {
            var clock = new AdvancingClock();
            var processes = new TestProcessSupervisor();
            var files = new MemoryPlatform("C:/data");
            foreach (string archive in GameArchives.Required)
                files.PutFile(archive);
            var lifecycle = new GameLifecycle(processes, new TestGameHost(processes, clock), files, clock);
            var request = new ClientLaunchRequest(GameEdition.Original, new GameSettings(), "C:/data", "C:/home")
                { Link = LaunchLink.Direct("127.0.0.1") };
            Equal(null, lifecycle.State.StatusOf("Launching"));
            GameSessionState Look()
            {
                lifecycle.ReconcileAsync().GetAwaiter().GetResult();
                return lifecycle.State;
            }
            foreach (int code in new[] { 1, 0, unchecked((int)0xC0000005) })
            {
                var before = Look();
                Equal(GameStartState.Started, lifecycle.StartAsync(request, true).GetAwaiter().GetResult());
                var status = lifecycle.State.StatusOf("Launching")!;
                Equal(true, status.Stands(Look()));
                processes.Process!.Complete(code);
                Equal(false, status.Stands(Look()));
                Equal(null, lifecycle.State.StatusOf("Launching"));
                Equal(false, lifecycle.State.ShowsSame(before));
                Equal(true, Look().ShowsSame(lifecycle.State));
            }

            // Two games that close alike, the second between two looks: the pages still hear of its end.
            var closed = lifecycle.State;
            Equal(GameStartState.Started, lifecycle.StartAsync(request, true).GetAwaiter().GetResult());
            var last = lifecycle.State.StatusOf("Launching")!;
            processes.Process!.Complete(closed.ExitedClient!.Value.Code);
            Equal(closed.LastExit, Look().LastExit);
            Equal(false, lifecycle.State.ShowsSame(closed));
            Equal(false, last.Stands(lifecycle.State));

            // Nothing started, so nothing is said; a sentence about no game stays.
            processes.FailStart = true;
            Refused(() => lifecycle.StartAsync(request, true).GetAwaiter().GetResult());
            Equal(null, lifecycle.State.StatusOf("Launching"));
            Equal(true, new JoinStatus("This server needs CoD2x.").Stands(lifecycle.State));
        });

        Check("Two games end in both orders, and only the launcher's own has an exit code", () =>
        {
            foreach (var (own, ownFirst, crashed, unexpected) in new[]
                { (0, true, true, true), (0, false, true, true), (1, true, true, true), (0, true, false, false), (0, false, false, false),
                  (9, true, false, true), (9, false, false, true) })
            {
                var clock = new AdvancingClock();
                var processes = new TestProcessSupervisor();
                var files = new MemoryPlatform("C:/data");
                foreach (string archive in GameArchives.Required)
                    files.PutFile(archive);
                var host = new TestGameHost(processes, clock) { Crashed = crashed };
                var lifecycle = new GameLifecycle(processes, host, files, clock);
                GameSessionState Look()
                {
                    lifecycle.ReconcileAsync().GetAwaiter().GetResult();
                    return lifecycle.State;
                }
                var request = new ClientLaunchRequest(GameEdition.Cod2x, new GameSettings(), "C:/data", "C:/home");
                Equal(GameStartState.Started, lifecycle.StartAsync(request, true).GetAwaiter().GetResult());
                host.Observed = [new(987_654, clock.GetUtcNow())];
                Equal(2, Look().Games.Length);
                if (ownFirst)
                    processes.Process!.Complete(own);
                else
                    host.Observed = [];
                Equal(true, Look().Running);
                if (ownFirst)
                    host.Observed = [];
                else
                    processes.Process!.Complete(own);
                var state = Look();
                Equal(false, state.Running);
                Equal(unexpected, state.LastExit!.Value.Unexpected);
                Equal(own, state.ExitedClient!.Value.Code);

                // A game that runs alone afterwards is judged by its own exit code again.
                Equal(GameStartState.Started, lifecycle.StartAsync(request, true).GetAwaiter().GetResult());
                processes.Process!.Complete(0);
                Equal(false, Look().LastExit!.Value.Unexpected);
            }
        });

        Check("Game close's ten-second grace includes time spent checking the process", () =>
        {
            var clock = new AdvancingClock();
            var processes = new TestProcessSupervisor();
            var files = new MemoryPlatform("C:/data");
            foreach (string archive in GameArchives.Required)
                files.PutFile(archive);
            var host = new TestGameHost(processes, clock);
            var lifecycle = new GameLifecycle(processes, host, files, clock);
            var request = new ClientLaunchRequest(GameEdition.Original, new GameSettings(), "C:/data", "C:/home");
            Equal(GameStartState.Started, lifecycle.StartAsync(request, true).GetAwaiter().GetResult());
            var started = clock.GetUtcNow();
            host.FindCost = TimeSpan.FromMilliseconds(250);
            Equal(true, lifecycle.QuitGameAsync(lifecycle.State.Games.Single()).GetAwaiter().GetResult());
            var grace = host.ForcedAt!.Value - started;
            Equal(true, grace >= TimeSpan.FromSeconds(10) && grace <= TimeSpan.FromMilliseconds(10_250));
        });

        Check("Studio launch records game-written settings once and releases a failed reservation", () =>
        {
            var files = new FixtureProfileFiles();
            var clock = new AdvancingClock();
            var processes = new TestProcessSupervisor();
            var gameFiles = new MemoryPlatform("C:/data");
            foreach (string archive in GameArchives.Required)
                gameFiles.PutFile(archive);
            var store = new ConfigProfileStore(files, ConfigDialect.Stock);
            var main = store.Create("Main", "Main", new("seta sensitivity 2\r\nseta r_mode 800x600\r\n"u8, ConfigDialect.Stock));
            store.Select("Main", null);
            var studio = new ConfigStudioSession(files, ConfigDialect.Stock, () => false, clock);
            var host = new TestGameHost(processes, clock, studio);
            var lifecycle = new GameLifecycle(processes, host, gameFiles, clock);
            var request = new ClientLaunchRequest(GameEdition.Original, new GameSettings(), "C:/data", "C:/home");

            processes.FailStart = true;
            try
            {
                _ = lifecycle.StartAsync(request, true).GetAwaiter().GetResult();
                throw new InvalidOperationException("The fixture launch should have failed.");
            }
            catch (IOException error) when (error.Message == "Fixture spawn failed.") { }
            Equal(false, studio.IsReadOnly);
            Equal(0, store.History("Main").Count(entry => entry.Source == ConfigHistorySource.GameSession));

            processes.FailStart = false;
            Equal(GameStartState.Started, lifecycle.StartAsync(request, true).GetAwaiter().GetResult());
            Equal("Main", host.Request!.Studio!.ProfileId);
            Equal("800x600", host.Request.Loadout!["r_mode"]);
            Equal(true, studio.IsReadOnly);
            files.Files[ConfigPath] = [.. "seta sensitivity 5\r\n"u8];
            processes.Process!.Complete(0);
            lifecycle.ReconcileAsync().GetAwaiter().GetResult();
            lifecycle.ReconcileAsync().GetAwaiter().GetResult();

            var match = store.History("Main").Single(entry => entry.Source == ConfigHistorySource.GameSession);
            Sequence(main.Version.Config, match.Before.Config);
            Sequence(files.Files[ConfigPath], match.After.Config);
            Equal(false, studio.IsReadOnly);
            var restoredBefore = store.Restore("Main", match.Id, store.Read("Main").Version, ConfigSnapshotRevision.Before);
            Sequence(match.Before.Config, restoredBefore.After.Config);
            var restoredAfter = store.Restore("Main", match.Id, store.Read("Main").Version, ConfigSnapshotRevision.After);
            Sequence(match.After.Config, restoredAfter.After.Config);
        });

        Check("A long saved game folder blocks a new client or hosted server", () =>
        {
            const string message = "This folder’s path is too long for the game. Move or copy the Call of Duty 2 folder to a shorter path, such as your home folder.";
            string dataPath = "C:/" + string.Concat(Enumerable.Repeat(new string('a', 150) + "/", 6)) + new string('b', 20);
            var files = new MemoryPlatform(dataPath);
            foreach (string archive in GameArchives.Required)
                files.PutFile(archive);
            var processes = new TestProcessSupervisor();
            var clock = new AdvancingClock();
            var game = new GameLifecycle(processes, new TestGameHost(processes, clock), files, clock);
            var launch = new ClientLaunchRequest(GameEdition.Original, new(), dataPath, "C:/home");
            Equal(GameStartState.MissingData, game.StartAsync(launch, true).GetAwaiter().GetResult());
            Equal(GameStartState.MissingData, game.StartAsync(launch with
                { Link = LaunchLink.Direct("127.0.0.1:28960") }, true).GetAwaiter().GetResult());

            var hosting = new HostingSession(processes, new TestHostingFiles(), files, new StatusUdp(), clock, _ => true, "127.0.0.1");
            var server = HostedServer.New("lan", "Kit Lantern Room");
            var binary = new GameBinary(server.Engine, EngineRole.Dedicated, "C:/engine.exe");
            var stopped = hosting.StartAsync(server, binary, dataPath, "C:/hosting").GetAwaiter().GetResult();
            Equal(HostedPhase.Failed, stopped.Phase);
            Equal(message, stopped.Problem);
            Equal(0, processes.Starts.Count);
        });

        Check("Hosting exports the saved settings without changing a running server", () =>
        {
            var processes = new TestProcessSupervisor();
            var gameFiles = new MemoryPlatform("C:/data");
            foreach (string archive in GameArchives.Required)
                gameFiles.PutFile(archive);
            var files = new TestHostingFiles();
            var session = new HostingSession(processes, files, gameFiles, new StatusUdp(), new AdvancingClock(), _ => true, "127.0.0.1");
            var active = HostedServer.New("scrim", "Live name") with { AdminPassword = "old-password" };
            var binary = new GameBinary(active.Engine, EngineRole.Dedicated, "C:/engine.exe");
            _ = session.StartAsync(active, binary, "C:/data", "C:/hosting").GetAwaiter().GetResult();
            session.PollAsync().GetAwaiter().GetResult();
            var before = Sync(session.SnapshotAsync())[active.Id];
            Equal(HostedPhase.Running, before.Phase);

            var saved = active with { Name = "Saved name", AdminPassword = "new-password", Port = 28990 };
            var list = HostedServerJson.Read(HostedServerJson.Write([HostedServer.New("other"), saved]).AsSpan());
            Equal(null, HostedServer.FindSaved(list, "missing"));
            var target = HostedServer.FindSaved(list, "SCRIM")!;
            Equal("C:/exports/saved-name-server", Sync(session.ExportAsync(target, "C:/exports", null, null, false, true)));
            var config = new ConfigDocument(Encoding.UTF8.GetBytes(files.Export![HostingConfig.ConfigName]), ConfigDialect.Cod2x);
            Equal("Saved name", config.EffectiveSetting("sv_hostname"));
            Equal("CHANGE_ME", config.EffectiveSetting("rcon_password"));
            Equal(true, files.Export["start-windows.bat"].Contains("+set net_port 28990", StringComparison.Ordinal));
            Equal(before, Sync(session.SnapshotAsync())[active.Id]);
            Equal(1, processes.Starts.Count);
            Equal(false, processes.Process!.Exited.IsCompleted);
            session.StopAllAsync().GetAwaiter().GetResult();
        });

        Check("Hosting publishes private config, polls status, reaps a server and exports", () =>
        {
            var processes = new TestProcessSupervisor();
            var clock = new AdvancingClock();
            var files = new MemoryPlatform("C:/data");
            var hostingFiles = new TestHostingFiles();
            var udp = new StatusUdp();
            foreach (string archive in GameArchives.Required)
                files.PutFile(archive);
            var session = new HostingSession(processes, hostingFiles, files, udp, clock, port => port != 28961, "127.0.0.1");
            var server = HostedServer.New("test") with { Name = "Test", JoinPassword = "join secret", AdminPassword = "admin secret" };
            var binary = new GameBinary(server.Engine, EngineRole.Dedicated, "C:/engine.exe");
            Equal(HostedPhase.PortBusy, session.StartAsync(server with { Port = 28961 }, binary, "C:/data", "C:/hosting").GetAwaiter().GetResult().Phase);
            Equal(HostedPhase.Starting, session.StartAsync(server, binary, "C:/data", "C:/hosting").GetAwaiter().GetResult().Phase);
            var process = processes.Process!;
            var start = processes.Starts.Single();
            Equal("127.0.0.1", start.EngineArguments[start.EngineArguments.IndexOf("net_ip") + 1]);
            Equal($"main/{HostingConfig.ConfigName}", start.PrivateFiles.Single().RelativePath);
            Equal(true, start.PrivateFiles.Single().Data.AsSpan().StartsWith("sets g_competitive \"0\"\n"u8));
            Equal(2, start.LogSecrets.Length);
            session.PollAsync().GetAwaiter().GetResult();
            var states = Sync(session.SnapshotAsync());
            Equal(HostedPhase.Running, states[server.Id].Phase);
            Equal("mp_toujane", states[server.Id].Status!.Map);
            Equal(UpdateBlock.ServersRunning, ReleasePackage.Block(false, true));
            Equal(true, session.NextMapAsync(server.Id).GetAwaiter().GetResult());
            Equal(TimeSpan.FromMilliseconds(550), clock.GetElapsedTime(0));
            Equal(true, session.ChangeInvitationAsync(server.Id, null).GetAwaiter().GetResult());
            var firstGroup = Sync(session.SnapshotAsync())[server.Id].Invitation;
            Equal(true, firstGroup.HasValue);
            Equal(false, session.ChangeInvitationAsync(server.Id, null).GetAwaiter().GetResult());
            Equal(false, session.ChangeInvitationAsync(server.Id, Guid.NewGuid()).GetAwaiter().GetResult());
            Equal(true, session.ChangeInvitationAsync(server.Id, firstGroup).GetAwaiter().GetResult());
            Equal(null, Sync(session.SnapshotAsync())[server.Id].Invitation);
            Equal(false, process.Exited.IsCompleted);
            Equal(true, session.ChangeInvitationAsync(server.Id, null).GetAwaiter().GetResult());
            session.PollAsync().GetAwaiter().GetResult();
            var fresh = Sync(session.SnapshotAsync())[server.Id].Invitation;
            Equal(true, fresh.HasValue && fresh != firstGroup);
            Equal(false, session.ChangeInvitationAsync(server.Id, firstGroup).GetAwaiter().GetResult());
            process.Complete(2);
            session.PollAsync().GetAwaiter().GetResult();
            Equal(HostedPhase.Failed, Sync(session.SnapshotAsync())[server.Id].Phase);
            Equal(null, Sync(session.SnapshotAsync())[server.Id].Invitation);
            Equal(false, session.ChangeInvitationAsync(server.Id, fresh).GetAwaiter().GetResult());
            Equal(false, session.NextMapAsync(server.Id).GetAwaiter().GetResult());
            Equal("C:/exports/test-server", Sync(session.ExportAsync(server, "C:/exports", null, null, false, false)));
            Equal(true, hostingFiles.Export!.ContainsKey(HostingConfig.ConfigName));
            _ = session.StartAsync(server, binary, "C:/data", "C:/hosting").GetAwaiter().GetResult();
            session.StopAllAsync().GetAwaiter().GetResult();
            Equal(HostedPhase.Stopped, Sync(session.SnapshotAsync())[server.Id].Phase);
            Equal(HostedPhase.Starting, session.StartAsync(server, binary, "C:/data", "C:/hosting").GetAwaiter().GetResult().Phase);
            var first = processes.Process!;
            var other = server with { Id = "test2", Port = 28962 };
            Equal(HostedPhase.Starting, session.StartAsync(other, binary, "C:/data", "C:/hosting").GetAwaiter().GetResult().Phase);
            var second = processes.Process!;
            session.ShutdownAsync().GetAwaiter().GetResult();
            Equal(true, first.Exited.IsCompleted);
            Equal(true, second.Exited.IsCompleted);
            Equal(true, Sync(session.SnapshotAsync()).Values.All(state => state.Phase == HostedPhase.Stopped));
            Equal(HostedPhase.Failed, session.StartAsync(server, binary, "C:/data", "C:/hosting").GetAwaiter().GetResult().Phase);
            Equal(4, processes.Starts.Count);
        });
    }

    private sealed class TestProcessSupervisor : IProcessSupervisor
    {
        public List<EngineProcessStart> Starts { get; } = [];
        public TestProcess? Process { get; private set; }
        public bool FailStart { get; set; }
        public ValueTask<IEngineProcess> StartAsync(EngineProcessStart start, CancellationToken cancellationToken)
        {
            if (FailStart)
                throw new IOException("Fixture spawn failed.");
            Starts.Add(start);
            Process = new(Starts.Count);
            return ValueTask.FromResult<IEngineProcess>(Process);
        }
        public ValueTask<ImmutableArray<int>> FindEngineProcessesAsync(CancellationToken cancellationToken) =>
            ValueTask.FromResult<ImmutableArray<int>>([]);
    }

    private static void Refused(Action operation)
    {
        try { operation(); }
        catch (IOException) { return; }
        throw new InvalidDataException("Expected an I/O refusal.");
    }

    private sealed class TestProcess(int id) : IEngineProcess
    {
        private readonly TaskCompletionSource<int> completion = new(TaskCreationOptions.RunContinuationsAsynchronously);
        public int Id => id;
        public Task<int> Exited => completion.Task;
        public bool ExitOnStop { get; set; } = true;
        public void Complete(int code) => completion.TrySetResult(code);
        public ValueTask StopAsync(CancellationToken cancellationToken)
        {
            if (ExitOnStop)
                Complete(0);
            return ValueTask.CompletedTask;
        }
        public ValueTask DisposeAsync() => ValueTask.CompletedTask;
    }

    private sealed class TestGameHost(TestProcessSupervisor processes, TimeProvider clock, ConfigStudioSession? studio = null) : IGameSessionHost
    {
        public int Reservations { get; private set; }
        public int Deliveries { get; private set; }
        public List<bool> QuitCalls { get; } = [];
        public int? GracefulOnAttempt { get; init; }
        public TimeSpan FindCost { get; set; }
        public DateTimeOffset? ForcedAt { get; private set; }
        public ImmutableArray<GameProcessIdentity> Observed { get; set; } = [];
        public ValueTask<ImmutableArray<GameProcessIdentity>> FindClientsAsync(CancellationToken cancellationToken)
        {
            if (clock is AdvancingClock advancing)
                advancing.Advance(FindCost);
            return ValueTask.FromResult(Observed);
        }
        public GameProcessIdentity IdentityOf(IEngineProcess process) => new(process.Id, clock.GetUtcNow());
        public ValueTask<IGameLaunchReservation> ReserveAsync(ClientLaunchRequest request, CancellationToken cancellationToken)
        {
            Reservations++;
            Request = studio?.PrepareClientLaunch(request) ?? request;
            return ValueTask.FromResult<IGameLaunchReservation>(new TestReservation(WindowsLaunchPlan.Client(Request,
                new(request.Edition, EngineRole.Client, "C:/engine.exe"), "C:/home"), studio));
        }
        public ClientLaunchRequest? Request { get; private set; }
        public ValueTask ReconcileProfilesAsync(ImmutableArray<GameProcessIdentity> games, CancellationToken cancellationToken)
        {
            if (studio is not null && !studio.State.LaunchReserved)
                studio.ReconcileGames(games);
            return ValueTask.CompletedTask;
        }
        public ValueTask<GameLinkDelivery> DeliverAsync(GameProcessIdentity target, LaunchLink link, CancellationToken cancellationToken) =>
            ValueTask.FromResult(++Deliveries == 3 ? GameLinkDelivery.Delivered : GameLinkDelivery.Pending);
        public ValueTask<bool> RequestQuitAsync(GameProcessIdentity target, bool force, CancellationToken cancellationToken)
        {
            QuitCalls.Add(force);
            if (force)
                ForcedAt = clock.GetUtcNow();
            if (force || QuitCalls.Count == GracefulOnAttempt)
                processes.Process!.Complete(0);
            return ValueTask.FromResult(GracefulOnAttempt is null || force || QuitCalls.Count >= GracefulOnAttempt);
        }
        public bool Crashed { get; set; } = true;
        public (string? Log, string? Crash) FindExitFiles(DateTimeOffset since) => ("/fixture/log", Crashed ? "/fixture/crash" : null);
        private sealed class TestReservation(WindowsLaunchPlan plan, ConfigStudioSession? studio) : IGameLaunchReservation
        {
            public WindowsLaunchPlan Plan => plan;
            public ValueTask CommitAsync(GameProcessIdentity game, bool intro, CancellationToken cancellationToken)
            {
                studio?.CommitLaunch(game);
                return ValueTask.CompletedTask;
            }
            public ValueTask DisposeAsync()
            {
                if (studio is not null && studio.State.LaunchReserved)
                    studio.CancelLaunch();
                return ValueTask.CompletedTask;
            }
        }
    }

    private sealed class TestHostingFiles : IHostingFiles
    {
        public ImmutableDictionary<string, string>? Export { get; private set; }
        public HostedContent Content { get; set; } = HostedContent.None;
        public HostedContent ReadContent(string home) => Content;
        public bool HasPackage(ZpamLine line) => false;
        public ValueTask<string?> PrepareAsync(string id, string home, ZpamLine? package, CancellationToken cancellationToken) =>
            ValueTask.FromResult<string?>(null);
        public ValueTask<string> PublishExportAsync(string parent, string baseName, ImmutableDictionary<string, string> files,
            CancellationToken cancellationToken)
        {
            Export = files;
            return ValueTask.FromResult(parent + "/" + baseName);
        }
    }

    private sealed class StatusUdp : IUdpTransport
    {
        public Task<UdpReplies> ExchangeAsync(UdpExchange exchange, CancellationToken cancellationToken)
        {
            Equal("127.0.0.1", exchange.Endpoint.Host);
            string command = Encoding.Latin1.GetString(exchange.Request.AsSpan()[4..]);
            if (command.Contains(" inviteOpen ", StringComparison.Ordinal))
                return Task.FromResult(new UdpReplies([[.. WireParser.Marker, .. "print\nInvitation open\n"u8]]));
            if (command.Contains(" inviteClose ", StringComparison.Ordinal))
                return Task.FromResult(new UdpReplies([[.. WireParser.Marker, .. "print\nInvitation closed\n"u8]]));
            if (command != "getstatus")
                return Task.FromResult(new UdpReplies([]));
            return Task.FromResult(new UdpReplies([[.. WireParser.Marker, .. "statusResponse\n\\mapname\\mp_toujane\\g_gametype\\dm\n"u8]]));
        }
    }

    private sealed class AdvancingClock : TimeProvider
    {
        private long ticks;
        public override DateTimeOffset GetUtcNow() => DateTimeOffset.UnixEpoch.AddTicks(GetTimestamp());
        public override long TimestampFrequency => TimeSpan.TicksPerSecond;
        public override long GetTimestamp() => Interlocked.Read(ref ticks);
        internal void Advance(TimeSpan time) => Interlocked.Add(ref ticks, time.Ticks);

        public override ITimer CreateTimer(TimerCallback callback, object? state, TimeSpan dueTime, TimeSpan period)
        {
            Equal(Timeout.InfiniteTimeSpan, period);
            var timer = new VirtualTimer();
            ThreadPool.QueueUserWorkItem(_ =>
            {
                if (timer.Disposed)
                    return;
                Interlocked.Add(ref ticks, dueTime.Ticks);
                callback(state);
            });
            return timer;
        }

        private sealed class VirtualTimer : ITimer
        {
            private bool disposed;
            public bool Disposed => Volatile.Read(ref disposed);
            public bool Change(TimeSpan dueTime, TimeSpan period) => throw new NotSupportedException();
            public void Dispose() => Volatile.Write(ref disposed, true);
            public ValueTask DisposeAsync() { Dispose(); return ValueTask.CompletedTask; }
        }
    }
}
