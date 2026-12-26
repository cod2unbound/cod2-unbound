using System.Collections.Immutable;
using System.Text.Json;

namespace CoD2Unbound.Core.Tests;

internal static partial class Program
{
    private static void HostedUpdateCases()
    {
        using var fixture = Fixtures("hosting");
        var updates = new HostedUpdateTest().Updates;
        foreach (var row in fixture.RootElement.GetProperty("updateHosting").EnumerateArray())
            Check("Hosted install action matches the Swift reference words", () =>
            {
                ImmutableArray<UpdateHostedServer> servers = [.. row.GetProperty("servers").EnumerateArray().Select(server =>
                    new UpdateHostedServer(server.String("id")!, server.String("name")!,
                        server.GetProperty("players") is { ValueKind: JsonValueKind.Number } players ? players.GetInt32() : null))];
                var action = updates.GetInstallAction(new(false, !servers.IsEmpty), servers);
                Equal(true, action.CanInstall);
                Equal(row.String("settingsButtonTitle"), action.SettingsButtonTitle);
                Equal(row.String("homeButtonTitle"), action.HomeButtonTitle);
                Equal(row.String("hostingNotice"), action.HostingNotice);
                Sequence(row.GetProperty("summaries").EnumerateArray().Select(item => item.GetString()), action.Servers.Select(server => server.Summary));
                var expected = row.GetProperty("confirmation");
                Equal(expected.ValueKind != JsonValueKind.Null, action.NeedsConfirmation);
                if (action.Confirmation is { } question)
                {
                    Equal(expected.String("title"), question.Title);
                    Equal(expected.String("message"), question.Message);
                    Equal(expected.String("actionTitle"), question.ActionTitle);
                    Equal(expected.String("cancelTitle"), question.CancelTitle);
                }
            });

        Check("Hosted update reads active names and roster counts from Hosting", () =>
        {
            var status = HostedStatus.Parse("statusResponse\n\\mapname\\mp_toujane\n12 4 \"Player\"\n")!;
            KeyValuePair<string, HostedRunState>[] running =
            [
                new("one", new(HostedPhase.Running, Status: status) { ServerName = "^2Juniper Rifles" }),
                new("two", new(HostedPhase.Starting) { ServerName = "Linden Practice" }),
                new("three", new(HostedPhase.Stopping) { ServerName = "Last Stand" }),
                new("four", new(HostedPhase.Stopped)),
                new("five", new(HostedPhase.Failed))
            ];
            var servers = UpdateHostedServer.FromHosting(running);
            Sequence(["one", "two", "three"], servers.Select(server => server.Id));
            Sequence(["“Juniper Rifles” · 1 player", "“Linden Practice” · Player count unavailable",
                "“Last Stand” · Player count unavailable"], servers.Select(server => server.Summary));
        });

        Check("Cancel dismisses a hosting confirmation without stopping or downloading", () =>
        {
            var flow = new HostedUpdateTest();
            var action = flow.Action();
            Equal(true, action.NeedsConfirmation);
            Equal("Cancel", action.Confirmation?.CancelTitle);
            // Cancel discards the action without invoking the install entry point.
            Equal(UpdatePhase.Offered, flow.Updates.State.Phase);
            Equal(2, flow.Servers.Length);
            Equal(0, flow.Installer.Downloads);
        });

        Check("Confirmed update waits for every hosted server before requesting the first file", () =>
        {
            var processes = new TestProcessSupervisor();
            var files = new MemoryPlatform("C:/data");
            foreach (string archive in GameArchives.Required)
                files.PutFile(archive);
            var hosting = new HostingSession(processes, new TestHostingFiles(), files, new StatusUdp(), TimeProvider.System,
                _ => true, "127.0.0.1");
            TestProcess Start(string id, string name, int port)
            {
                var server = HostedServer.New(id, name) with { Port = port };
                var binary = new GameBinary(server.Engine, EngineRole.Dedicated, "C:/engine.exe");
                Equal(HostedPhase.Starting, hosting.StartAsync(server, binary, "C:/data", "C:/hosting").GetAwaiter().GetResult().Phase);
                var process = processes.Process!;
                process.ExitOnStop = false;
                return process;
            }
            var first = Start("one", "Juniper Rifles", 28960);
            var second = Start("two", "Linden Practice", 28961);
            (LauncherActivity Activity, ImmutableArray<UpdateHostedServer> Servers) Observe()
            {
                var servers = UpdateHostedServer.FromHosting(Sync(hosting.SnapshotAsync()));
                return (new(false, !servers.IsEmpty), servers);
            }

            var flow = new HostedUpdateTest();
            flow.Installer.BeforeDownload = () =>
            {
                Equal(true, first.Exited.IsCompleted);
                Equal(true, second.Exited.IsCompleted);
                Equal(true, Observe().Servers.IsEmpty);
            };
            var current = Observe();
            var action = flow.Updates.GetInstallAction(current.Activity, current.Servers);
            var install = flow.Updates.InstallAsync(flow.Installer, action, Observe, id => hosting.StopAsync(id));
            try
            {
                SpinWait.SpinUntil(() => flow.Updates.State.Phase == UpdatePhase.StoppingServers, TimeSpan.FromSeconds(10));
                Equal(UpdatePhase.StoppingServers, flow.Updates.State.Phase);
                Equal("Stopping your servers…", flow.Updates.State.Message);
                Equal(false, install.IsCompleted);
                Equal(0, flow.Installer.Downloads);
                Equal(UpdatePhase.StoppingServers,
                    flow.Updates.InstallAsync(flow.Installer, action, Observe, id => hosting.StopAsync(id)).GetAwaiter().GetResult().Phase);
            }
            finally
            {
                first.Complete(0);
                second.Complete(0);
            }
            Equal(UpdatePhase.Installing, install.GetAwaiter().GetResult().Phase);
            Equal(1, flow.Installer.Downloads);
            Equal(1, flow.Installer.Installed);
            Equal(true, Observe().Servers.IsEmpty);
            Equal(2, processes.Starts.Count);
        });

        Check("Hosting remains stopped when the update file request fails", () =>
        {
            var flow = new HostedUpdateTest { Servers = [HostedUpdateTest.First] };
            flow.Installer.BeforeDownload = () =>
            {
                Equal(true, flow.Servers.IsEmpty);
                throw new IOException("Fixture download failed.");
            };
            var result = flow.InstallAsync(flow.Action()).GetAwaiter().GetResult();
            Equal(UpdateFailureStage.Install, result.FailedStage);
            Equal(true, flow.Servers.IsEmpty);
            Sequence(["one"], flow.Stopped);
            Equal(1, flow.Installer.Downloads);
            Equal(0, flow.Installer.Installed);
        });

        Check("A game in progress blocks an install before and after the hosting question", () =>
        {
            var flow = new HostedUpdateTest();
            var action = flow.Action();
            flow.GameRunning = true;
            Equal(false, flow.Action().CanInstall);
            Equal(false, flow.Action().NeedsConfirmation);
            var result = flow.InstallAsync(action).GetAwaiter().GetResult();
            Equal(UpdateBlock.GameRunning, result.Hold);
            Equal(0, flow.Stopped.Count);
            Equal(0, flow.Installer.Downloads);
        });

        Check("A server absent from the confirmation prevents shutdown and download", () =>
        {
            var flow = new HostedUpdateTest { Servers = [HostedUpdateTest.First] };
            var action = flow.Action();
            flow.Servers = flow.Servers.Add(new("new", "New Server", 1));
            var result = flow.InstallAsync(action).GetAwaiter().GetResult();
            Equal(UpdateBlock.ServersRunning, result.Hold);
            Equal(0, flow.Stopped.Count);
            Equal(0, flow.Installer.Downloads);
        });

        Check("A failed stop prevents the update file request", () =>
        {
            var flow = new HostedUpdateTest { Servers = [HostedUpdateTest.First],
                BeforeServerExit = () => throw new IOException("Fixture stop failed.") };
            var result = flow.InstallAsync(flow.Action()).GetAwaiter().GetResult();
            Equal(UpdateFailureStage.Install, result.FailedStage);
            Equal(1, flow.Servers.Length);
            Equal(0, flow.Installer.Downloads);
        });

        Check("A newly active server after the confirmed stops prevents the update file request", () =>
        {
            var flow = new HostedUpdateTest { Servers = [HostedUpdateTest.First] };
            flow.BeforeServerExit = () =>
            {
                flow.OtherServerRunning = true;
                return Task.CompletedTask;
            };
            var result = flow.InstallAsync(flow.Action()).GetAwaiter().GetResult();
            Equal(UpdateBlock.ServersRunning, result.Hold);
            Sequence(["one"], flow.Stopped);
            Equal(0, flow.Installer.Downloads);
        });

        Check("With no server, the install action can download without a question", () =>
        {
            var flow = new HostedUpdateTest { Servers = [] };
            var action = flow.Action();
            Equal(true, action.CanInstall);
            Equal(false, action.NeedsConfirmation);
            Equal(UpdatePhase.Installing, flow.InstallAsync(action).GetAwaiter().GetResult().Phase);
            Equal(1, flow.Installer.Downloads);
            Equal(0, flow.Stopped.Count);
        });

        Check("The servers are looked at and stopped on the caller's thread, also after a slow release list", () =>
        {
            var thread = new CallerThread();
            var before = SynchronizationContext.Current;
            SynchronizationContext.SetSynchronizationContext(thread);
            try
            {
                using var fixture = Fixtures("settings");
                var row = fixture.RootElement.GetProperty("release")[1];
                var releases = new TestReleases([.. System.Text.Encoding.UTF8.GetBytes(row.GetProperty("json").GetString()!)]) { Slow = true };
                var updates = new LauncherUpdates(releases, TimeProvider.System, "0.0.1",
                    (item, assets) => ReleasePackage.Offer(item, MacArchive(item), assets), TimeZoneInfo.Utc);
                Equal(UpdatePhase.Offered, thread.Run(updates.CheckAsync(new())).State.Phase);
                int own = Environment.CurrentManagedThreadId;
                var servers = ImmutableArray.Create(HostedUpdateTest.First);
                var looked = new List<int>();
                (LauncherActivity Activity, ImmutableArray<UpdateHostedServer> Servers) Observe()
                {
                    looked.Add(Environment.CurrentManagedThreadId);
                    return (new(false, !servers.IsEmpty), servers);
                }
                var installer = new TestInstaller(new(false, false));
                var state = thread.Run(updates.InstallAsync(installer, updates.GetInstallAction(new(false, true), servers), Observe, id =>
                {
                    looked.Add(Environment.CurrentManagedThreadId);
                    servers = [];
                    return Task.CompletedTask;
                }));
                Equal((UpdatePhase.Installing, 1), (state.Phase, installer.Downloads));
                Sequence([own, own, own], looked);
            }
            finally
            {
                SynchronizationContext.SetSynchronizationContext(before);
            }
        });

        Check("A confirmation cannot stop servers after its offer disappears", () =>
        {
            var flow = new HostedUpdateTest();
            var action = flow.Action();
            flow.Updates.RestoreInstallResult(installed: true);
            Equal(UpdatePhase.Installed, flow.InstallAsync(action).GetAwaiter().GetResult().Phase);
            Equal(0, flow.Stopped.Count);
            Equal(0, flow.Installer.Downloads);
        });

        Check("Cancelling while Windows stops a hosted server skips the download", () =>
        {
            using var cancel = new CancellationTokenSource();
            var flow = new HostedUpdateTest { Servers = [HostedUpdateTest.First], BeforeServerExit = () =>
            {
                cancel.Cancel();
                return Task.CompletedTask;
            } };
            var result = flow.InstallAsync(flow.Action(), cancel.Token).GetAwaiter().GetResult();
            Equal(UpdatePhase.Offered, result.Phase);
            Equal("Update cancelled. This version is unchanged.", result.Message);
            Equal(true, flow.Servers.IsEmpty);
            Equal(0, flow.Installer.Downloads);
        });
    }

    /// <summary>A thread that takes work back, as the launcher's window does.</summary>
    private sealed class CallerThread : SynchronizationContext
    {
        private readonly System.Collections.Concurrent.BlockingCollection<(SendOrPostCallback Work, object? State)> queue = [];
        public override void Post(SendOrPostCallback d, object? state) => queue.Add((d, state));
        internal T Run<T>(Task<T> task)
        {
            while (!task.IsCompleted)
                if (queue.TryTake(out var item, TimeSpan.FromMilliseconds(5)))
                    item.Work(item.State);
            return task.GetAwaiter().GetResult();
        }
    }

    private sealed class HostedUpdateTest
    {
        internal static UpdateHostedServer First { get; } = new("one", "Juniper Rifles", 1);
        internal ImmutableArray<UpdateHostedServer> Servers { get; set; } = [First, new("two", "Linden Practice", 0)];
        internal List<string> Stopped { get; } = [];
        internal bool GameRunning { get; set; }
        internal bool OtherServerRunning { get; set; }
        /// <summary>A stop that returns while the server keeps running (it didn't stop in time).</summary>
        internal bool IgnoreStop { get; set; }
        internal Func<Task> BeforeServerExit { get; set; } = () => Task.CompletedTask;
        internal LauncherUpdates Updates { get; }
        internal TestInstaller Installer { get; } = new(new(false, false));

        internal HostedUpdateTest()
        {
            // The check, then Install and Try Again, which each ask for the list before a server is stopped.
            var list = Reply(System.Net.HttpStatusCode.OK, UpdateRelease(GitHubRoot, GitHubNotes));
            var http = new UpdateHttp(list, Reply(System.Net.HttpStatusCode.NotFound), list, list);
            Updates = CreateUpdater(http.Download);
            Equal(UpdatePhase.Offered, Updates.CheckAsync(new()).GetAwaiter().GetResult().State.Phase);
            Installer.BeforeDownload = () => Equal(true, Servers.IsEmpty);
        }

        private (LauncherActivity Activity, ImmutableArray<UpdateHostedServer> Servers) Observe() =>
            (new(GameRunning, OtherServerRunning || !Servers.IsEmpty), Servers);

        internal UpdateInstallAction Action() => Updates.GetInstallAction(Observe().Activity, Servers);

        internal Task<LauncherUpdateState> InstallAsync(UpdateInstallAction action, CancellationToken token = default) =>
            Updates.InstallAsync(Installer, action, Observe, StopAsync, token);

        private async Task StopAsync(string id)
        {
            await BeforeServerExit();
            Stopped.Add(id);
            if (!IgnoreStop)
                Servers = Servers.RemoveAll(server => server.Id == id);
        }
    }
}
