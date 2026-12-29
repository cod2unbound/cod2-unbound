using CoD2Unbound.Core;

namespace CoD2Unbound.Linux.Tests;

internal static class ServerCases
{
    internal static async Task RunAsync(string edition, string executable, string data)
    {
        if (Environment.GetEnvironmentVariable("COD2X_TEST_SERVICE_URL") != "http://127.0.0.1:9" ||
            Environment.GetEnvironmentVariable("COD2X_TEST_UPDATER_ADDRESS") != "127.0.0.1:9" ||
            Environment.GetEnvironmentVariable("COD2X_TEST_UPDATER_URL") != "http://127.0.0.1:9/api/updater/check")
            throw new InvalidOperationException("Run the isolated dedicated server fixture.");
        var version = edition switch
        {
            "plain" => GameEdition.Original,
            "codx" => GameEdition.Cod2x,
            _ => throw new ArgumentException("Expected plain or codx.")
        };
        var paths = LinuxFolders.FromEnvironment();
        if (Directory.Exists(paths.Data.Root) || Directory.Exists(paths.State.Root))
            throw new InvalidOperationException("Use an empty private home.");
        var binary = new GameBinary(version, EngineRole.Dedicated, executable);
        var processes = new LinuxProcessSupervisor([binary], paths.State.Root);
        var host = new LinuxHosting(paths.Data.Root, processes, loopbackOnly: true);
        var server = HostedServer.New("trial", "Trial", version) with
        {
            Port = 29717, Maps = ["mp_toujane", "mp_carentan"], GameType = "dm", AllowDownload = false
        };
        var session = host.Session;
        using var limit = new CancellationTokenSource(TimeSpan.FromSeconds(110));
        try
        {
            var result = await session.StartAsync(server, binary, data, host.Root, limit.Token);
            if (result.Phase != HostedPhase.Starting)
                throw new InvalidOperationException($"Could not start the server ({result.Phase}, {result.Problem}).");
            Console.WriteLine($"Started {edition} via HostingSession on 127.0.0.1");
            while (true)
            {
                await session.PollAsync(limit.Token);
                var state = (await session.SnapshotAsync(limit.Token))[server.Id];
                if (state.Phase == HostedPhase.Running && state.Status is { Map: "mp_toujane", GameType: "dm" }) break;
                if (state.Phase is not (HostedPhase.Starting or HostedPhase.Running))
                    throw new InvalidOperationException($"Server exited before status ({state.Phase}).");
                await Task.Delay(250, limit.Token);
            }
            Console.WriteLine("PASS: hosted server reported mp_toujane and dm on loopback");
        }
        finally { await session.ShutdownAsync(); }
        if ((await session.SnapshotAsync())[server.Id].Phase != HostedPhase.Stopped ||
            !processes.FindRunning(EngineRole.Dedicated, default).IsEmpty ||
            File.Exists(Path.Join(host.Root, "servers", server.Id, "main", HostingConfig.ConfigName)))
            throw new InvalidOperationException("Server shutdown or private file cleanup failed.");
        Console.WriteLine("PASS: launcher stopped the server and removed the launch configuration");
    }
}
