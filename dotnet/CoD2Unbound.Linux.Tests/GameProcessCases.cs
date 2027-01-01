using System.Collections.Immutable;
using System.ComponentModel;
using System.Text;
using CoD2Unbound.Core;

namespace CoD2Unbound.Linux.Tests;

internal static class GameProcessCases
{
    internal static void Run()
    {
        if (!OperatingSystem.IsLinux())
            throw new PlatformNotSupportedException();
        var temp = Directory.CreateTempSubdirectory("linux-process-");
        try { CheckAsync(temp.FullName).GetAwaiter().GetResult(); }
        finally { temp.Delete(recursive: true); }
        Console.WriteLine("PASS: Linux game plans, reservations, synthetic child I/O, cleanup and cancellation");
    }

    private static async Task CheckAsync(string root)
    {
        string home = Path.Join(root, "game home"), data = Path.Join(root, "Κύπρος files"), logs = Path.Join(root, "logs");
        var client = new GameBinary(GameEdition.Cod2x, EngineRole.Client, Path.Join(root, "client"));
        var server = new GameBinary(GameEdition.Original, EngineRole.Dedicated, Path.Join(root, "server"));
        File.WriteAllText(client.Path, "synthetic");
        File.WriteAllText(server.Path, "synthetic");
        var request = new ClientLaunchRequest(client.Edition, new GameSettings { SendCoD2xReports = true }, data, home);
        var link = LaunchLink.Direct("127.0.0.1:28960", "fixture-only");
        var child = new Child();
        int starts = 0, intros = 0;
        var processes = new LinuxProcessSupervisor([client, server], logs, info =>
        {
            starts++;
            Check(info.FileName == client.Path && info.WorkingDirectory == home && !info.UseShellExecute &&
                info.RedirectStandardInput && info.RedirectStandardError && info.RedirectStandardOutput, "Direct child pipes");
            Check(info.ArgumentList.Contains($"\"{data}\"") && info.ArgumentList.Contains($"\"{home}\""), "Literal quotes");
            Check(!info.ArgumentList.Any(value => value.Contains(link.Password)) &&
                !info.Environment.ContainsKey(WindowsLaunchPlan.ServerJoinVariable), "Private join omitted from start");
            Check(info.Environment[CrashReporting.ConsentVariable] == "1", "CoD2x consent");
            return child;
        });
        var session = new LinuxGameSession(processes, home, () => { intros++; return ValueTask.CompletedTask; });
        var values = ImmutableDictionary<string, string>.Empty.Add("R_Mode", "800x600").Add("sensitivity", "4");
        var loadout = LinuxGameSession.ClientPlan(request with { Loadout = values }, client);
        Check(loadout.Start.EnvironmentChanges["COD2_UNBOUND_CONFIGURE_KEEP"] == "r_mode", "Only explicit graphics settings are protected");
        var original = client with { Edition = GameEdition.Original };
#if COD2_CODX_147
        var translations = request.Settings.ShareTranslations(true);
        var savedChoice = Path.Join(home, "config", GameSettingsStorage.FileName);
        foreach (var target in new[] { original, client })
        {
            var launch = request with { Edition = target.Edition, Settings = translations };
            var env = LinuxGameSession.ClientPlan(launch, target, savedChoice).Start.EnvironmentChanges;
            Check(env["COD2_UNBOUND_LANGUAGE_SETTINGS"] == (target == client ? savedChoice : null),
                "Only CoD2x receives the path for checking translation permission");
        }
#endif
        foreach (var edition in new[] { original, client })
        {
            var launch = request with { Edition = edition.Edition, Loadout = values };
            var chosen = LinuxGameSession.ClientPlan(launch with { Studio = new("Import-1234") }, edition);
            Check(chosen.Start.EnvironmentChanges.TryGetValue("COD2_PROFILE_CHOSEN", out var flag) && flag == "1",
                "A selected loadout should skip the in-game profile picker");
            var unselected = LinuxGameSession.ClientPlan(launch, edition);
            Check(unselected.Start.EnvironmentChanges.TryGetValue("COD2_PROFILE_CHOSEN", out flag) && flag is null,
                "Without a profile selection the game must not inherit a choice");
        }
        var watch = LinuxGameSession.ClientPlan(request with
        {
            Edition = original.Edition, Demo = "round.dm_1", DemoTime = 12000
        }, original);
        Check(watch.Start.EngineArguments.TakeLast(3).SequenceEqual(["+demo", "round.dm_1", "12000"]) &&
            watch.Start.EnvironmentChanges[CrashReporting.ConsentVariable] is null, "Recording edition and round offset");
        var publicPlan = LinuxGameSession.ClientPlan(request with { Edition = original.Edition, Link = LaunchLink.Direct("127.0.0.1") }, original);
        Check(publicPlan.Start.EngineArguments.TakeLast(2).SequenceEqual(["+connect", "127.0.0.1"]) &&
            publicPlan.Start.EnvironmentChanges[CrashReporting.ConsentVariable] is null, "Original public join");
        await ExpectAsync<IOException>(() => session.ReserveAsync(request with { Edition = original.Edition }, default).AsTask());
        await ExpectAsync<LaunchPlanException>(() => session.ReserveAsync(request with { Demo = "test.dm_1", Link = link }, default).AsTask());

        string stored = Path.Join(home, Cod2xFiles.StoredPath), placed = Path.Join(home, Cod2xFiles.PlacedPath);
        Directory.CreateDirectory(Path.GetDirectoryName(stored)!);
        File.WriteAllText(stored, "private menu");
        await using (var intro = await session.ReserveAsync(request, default))
        {
            Check(intro.Plan.PlaysIntroFilms, "First launch");
#if COD2_CODX_147
            Check(!File.Exists(placed) && File.Exists(stored), "A partial menu set never mounts");
#else
            Check(File.ReadAllText(placed) == "private menu", "CoD2x launch places menus before starting the process");
#endif
            using var timeout = new CancellationTokenSource();
            var competing = LinuxGameSession.OpenLeaseAsync(home, ".launcher-start.lock", timeout.Token);
            timeout.Cancel();
            await ExpectAsync<OperationCanceledException>(() => competing.AsTask());
            await intro.CommitAsync(child.Identity, true, default);
        }
        await using (var reservation = await session.ReserveAsync(request with { Link = link }, default))
        {
            Check(!reservation.Plan.PlaysIntroFilms && reservation.Plan.Start.PrivateFiles.IsEmpty, "Join skips intro and files");
            var start = reservation.Plan.Start with { LogSecrets = [link.Password] };
            await using var owned = await processes.StartAsync(start, default);
            var identity = session.IdentityOf(owned);
            await reservation.CommitAsync(identity, false, default);
            Check(identity == child.Identity && intros == 1 && starts == 1, "Identity and intro commit");
            Check(child.Commands == "set password \"fixture-only\"\nconnect 127.0.0.1:28960\n", "Join by pipe");
            var stale = identity with { CreatedAt = identity.CreatedAt.AddSeconds(1) };
            Check(await session.DeliverAsync(stale, link, default) == GameLinkDelivery.Failed &&
                !await session.RequestQuitAsync(stale, true, default) && !child.Killed, "PID reuse");
            Check(await session.RequestQuitAsync(identity, false, default) &&
                child.Commands.EndsWith("quit\n", StringComparison.Ordinal), "Graceful quit");
            child.Finish(1);
            Check(await owned.Exited == 1 && child.Disposed && !child.Killed, "Normal exit and disposal");
        }
        var plain = new LinuxGameSession(new LinuxProcessSupervisor([original], logs), home, () => ValueTask.CompletedTask);
        await using (var launch = await plain.ReserveAsync(request with { Edition = original.Edition }, default))
#if COD2_CODX_147
            Check(!File.Exists(placed) && File.Exists(stored), "A partial menu set never mounts");
#else
            Check(!File.Exists(placed) && File.Exists(stored), "Original launch removes only the private mounted copy");
#endif
        var (logPath, _) = session.FindExitFiles(DateTimeOffset.MinValue);
        CheckPrivate(logPath!);
        string log = File.ReadAllText(logPath!);
        Check(log.Contains("output line") && log.Contains("error line") && !log.Contains(link.Password), "Both filtered pipes");

        var dedicated = LinuxProcessSupervisor.Dedicated(server, home, data, 28960, true, "127.0.0.1", null) with
        {
            PrivateFiles = [new("main/server.cfg", [1, 2, 3])]
        };
        Check(string.Join(' ', dedicated.EngineArguments).Contains("+set dedicated 1 ") &&
            dedicated.EnvironmentChanges["COD2_CAPTURE_SERVER_CONSOLE"] == "1", "Local server stays unlisted");
        string longRoot = string.Concat(Enumerable.Repeat("/" + new string('a', 231), 4));
        foreach (var edition in new[] { GameEdition.Original, GameEdition.Cod2x })
        {
            var engine = server with { Edition = edition };
            var longPlan = LinuxProcessSupervisor.Dedicated(engine, longRoot, longRoot, 28960, false,
                "192.168.100.100", new string('m', 32));
            Check(Encoding.UTF8.GetByteCount("+set dedicated 1 " + string.Join(' ', longPlan.EngineArguments)) == 2048 &&
                longPlan.EngineArguments[^1] == HostingConfig.ConfigName, "Long server plan keeps the last option");
            await ExpectAsync<LaunchPlanException>(() => Task.FromResult(
                LinuxProcessSupervisor.Dedicated(engine, longRoot + "b", data, 28960, false, "127.0.0.1", null)));
            await ExpectAsync<LaunchPlanException>(() => Task.FromResult(
                LinuxProcessSupervisor.Dedicated(engine, home, longRoot + "b", 28960, false, "127.0.0.1", null)));
        }
        string config = Path.Join(home, "main/server.cfg");
        var failure = new LinuxProcessSupervisor([server], logs, _ =>
        {
            CheckPrivate(config);
            throw new Win32Exception(13);
        });
        await ExpectAsync<IOException>(() => failure.StartAsync(dedicated, default).AsTask());
        Check(!File.Exists(config), "Failed launch removes only its own file");
        File.WriteAllText(config, "existing");
        await ExpectAsync<IOException>(() => failure.StartAsync(dedicated, default).AsTask());
        Check(File.ReadAllText(config) == "existing", "Never replace another launch file");
        File.Delete(config);
        Directory.CreateSymbolicLink(Path.Join(home, "link"), root);
        await ExpectAsync<IOException>(() => failure.StartAsync(dedicated with { PrivateFiles = [new("link/test", [])] }, default).AsTask());
        Check(!File.Exists(Path.Join(root, "test")), "Reject linked directory");
        await ExpectAsync<IOException>(() => failure.StartAsync(dedicated with { PrivateFiles = [new("../test", [])] }, default).AsTask());

        // The server can run for hours. Its generated config may no longer be the file at that name.
        string serverLogs = Path.Join(home, "logs");
        string notes = Path.Join(serverLogs, "engine-000-notes.log");
        File.WriteAllText(notes, "keep");
        for (int i = 0; i < GameSessionLog.SessionLimit; ++i)
            File.WriteAllText(Path.Join(serverLogs, $"engine-20000101-000000-{i:D7}-{Guid.NewGuid():N}.log"), "old");
        foreach (bool replace in new[] { true, false })
        {
            var hosted = new Child();
            var supervisor = new LinuxProcessSupervisor([server], logs, _ => hosted);
            await using var owned = await supervisor.StartAsync(dedicated, default);
            if (replace) File.Delete(config);
            File.WriteAllText(config, "player edits");
            hosted.Finish(0);
            await owned.Exited;
            Check(File.Exists(config) && File.ReadAllText(config) == "player edits", "Keep replaced or edited server file");
            File.Delete(config);
        }
        Check(File.Exists(notes), "Keep unrelated log files");
        Check(Directory.GetFiles(serverLogs).Length == GameSessionLog.SessionLimit + 1, "Rotate only launcher logs");

        using var cancel = new CancellationTokenSource();
        var stopped = new Child(brokenInput: true);
        var interrupted = new LinuxProcessSupervisor([server], logs, _ => { cancel.Cancel(); return stopped; });
        await ExpectAsync<OperationCanceledException>(() => interrupted.StartAsync(dedicated, cancel.Token).AsTask());
        Check(stopped.Killed && stopped.Disposed && !File.Exists(config), "Cancellation reaps child and removes config");
        await ExpectAsync<OperationCanceledException>(() => processes.StartAsync(publicPlan.Start, cancel.Token).AsTask());
        Check(starts == 1, "Pre-cancelled start did not spawn");
    }

    private static void CheckPrivate(string path)
    {
        if (!OperatingSystem.IsLinux())
            throw new PlatformNotSupportedException();
        Check(File.GetUnixFileMode(path) == (UnixFileMode.UserRead | UnixFileMode.UserWrite), "Owner-only file");
    }

    private static void Check(bool success, string message)
    {
        if (!success) throw new InvalidOperationException(message);
    }

    private static async Task ExpectAsync<T>(Func<Task> operation) where T : Exception
    {
        try { await operation(); }
        catch (T) { return; }
        throw new InvalidOperationException($"Expected {typeof(T).Name}");
    }

    private sealed class Child : ILinuxChild
    {
        private readonly TaskCompletionSource<int> result = new(TaskCreationOptions.RunContinuationsAsynchronously);
        private readonly MemoryStream input = new();
        public Child(bool brokenInput = false)
        {
            if (brokenInput) input.Dispose();
        }

        public GameProcessIdentity Identity { get; } = new(123, DateTimeOffset.UtcNow);
        public Stream Input => input;
        public Stream Output { get; } = new MemoryStream(Encoding.UTF8.GetBytes("output line\nfixture-only\n"));
        public Stream Error { get; } = new MemoryStream(Encoding.UTF8.GetBytes("error line\nfixture-only"));
        public Task<int> Exited => result.Task;
        internal string Commands => Encoding.UTF8.GetString(input.ToArray());
        internal bool Disposed { get; private set; }
        internal bool Killed { get; private set; }
        internal void Finish(int code) => result.TrySetResult(code);
        public void Kill() { Killed = true; Finish(137); }
        public void Dispose()
        {
            input.Dispose();
            Output.Dispose();
            Error.Dispose();
            Disposed = true;
        }
    }
}
