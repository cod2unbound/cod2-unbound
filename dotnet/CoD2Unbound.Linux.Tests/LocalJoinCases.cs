using CoD2Unbound.Core;
using System.Collections.Immutable;

namespace CoD2Unbound.Linux.Tests;

// Opt-in end-to-end test. The Python wrapper supplies a fresh home and a synthetic
// installation in a separate network namespace. The only endpoint is this test's server.
internal sealed class LocalJoinCases(string data) : IGameDiscovery
{
    public ValueTask<ImmutableArray<GameInstallation>> DiscoverAsync(CancellationToken cancellationToken) =>
        ValueTask.FromResult<ImmutableArray<GameInstallation>>([new(data, [])]);

    internal static async Task RunAsync(string edition, string client, string server, string data)
    {
        if (!Directory.EnumerateDirectories("/sys/class/net").Select(Path.GetFileName).SequenceEqual(["lo"]) ||
            Environment.GetEnvironmentVariable("COD2X_TEST_SERVICE_URL") != "http://127.0.0.1:9" ||
            Environment.GetEnvironmentVariable("COD2X_TEST_UPDATER_ADDRESS") != "127.0.0.1:9" ||
            Environment.GetEnvironmentVariable("COD2X_TEST_UPDATER_URL") != "http://127.0.0.1:9/api/updater/check" ||
            Environment.GetEnvironmentVariable("COD2_SETUP_NONINTERACTIVE") != "1" ||
            Environment.GetEnvironmentVariable("COD2_SETUP_GAME_DIR") != data)
            throw new InvalidOperationException("Run the isolated launcher fixture.");
        var version = edition switch
        {
            "plain" => GameEdition.Original,
            "codx" => GameEdition.Cod2x,
            _ => throw new ArgumentException("Expected plain or codx.")
        };
        var paths = LinuxFolders.FromEnvironment();
        if (new[] { paths.Config, paths.Data, paths.State }.Any(path => Directory.Exists(path.Root)))
            throw new InvalidOperationException("Use an empty private home.");
        await paths.State.WriteAsync(UpdateInstalledRecord.FileName,
            [.. new UpdateInstalledRecord("0.6.0", "0.7.0", ["local"]).Serialize()], default);
        var dedicated = new GameBinary(version, EngineRole.Dedicated, server);
        var app = new LinuxLauncherSession(paths, Path.GetDirectoryName(client)!,
            [new(version, EngineRole.Client, client), dedicated], new SessionCases.Unavailable(),
            action => action(), new LocalJoinCases(data));
        using var limit = new CancellationTokenSource(TimeSpan.FromSeconds(125));
        var token = limit.Token;
        await using var launcher = await LinuxLauncher.OpenAsync(app, "0.7.0", new("Local test"),
            hasStoredKey: true, loopbackOnly: true, token);
        await app.SaveAsync(app.Settings with
        {
            Engine = version, Resolution = "640x480", Fullscreen = "windowed", IntroFilmsPlayed = true, Fps = 30
        });
        if (!await app.Setup.ContinueAsync(cancellationToken: token) || !await app.AcceptFolderAsync(token) ||
            !app.Setup.SkipKey() || !app.Setup.ReviewPersonalization(new("Player", "windowed")) ||
            !await app.FinishAsync(token) || !(await launcher.ReadHomeAsync(token)).CanLaunch)
            throw new InvalidOperationException("Could not finish local setup.");
        Console.WriteLine("PASS: setup completed and Home offered the installed client");
        var host = launcher.Hosting;
        var definition = HostedServer.New("local", "Local game", version) with
        {
            Port = 29717, Reach = HostedReach.Network, Maps = ["mp_toujane"], GameType = "dm", AllowDownload = false
        };
        const string address = "127.0.0.1:29717";
        async Task<HostedStatus> WaitForStatusAsync(bool playing)
        {
            while (true)
            {
                await host.Session.PollAsync(token);
                var state = (await host.Session.SnapshotAsync(token))[definition.Id];
                // SV_Frame reports 999 until this client is active and has acknowledged a
                // snapshot. An early status row alone does not establish a playable join.
                if (state.Phase == HostedPhase.Running && state.Status is { Map: "mp_toujane", GameType: "dm" } status &&
                    (!playing || status.Players.Any(player => player.Ping is >= 0 and < 999)))
                    return status;
                if (state.Phase is not (HostedPhase.Starting or HostedPhase.Running))
                    throw new InvalidOperationException($"Server state {state.Phase}.");
                if (playing)
                {
                    await launcher.ReconcileAsync(token);
                    if (!launcher.Game.Running)
                        throw new InvalidOperationException($"Client exited before join ({launcher.Game.ExitedClient?.Code}).");
                }
                await Task.Delay(500, token);
            }
        }

        try
        {
            var profiles = new LinuxHostingProfiles(host);
            await profiles.CreateAsync(definition, token);
            var prompt = (await launcher.ReadHomeAsync(token)).Updated;
            if (prompt?.StoppedServerNames is not ["Local game"] || !(await host.Session.SnapshotAsync(token)).IsEmpty)
                throw new InvalidOperationException("Reading the update notice must leave the saved server stopped.");
            if (!await launcher.StartStoppedServersAsync(prompt, token) ||
                await launcher.StartStoppedServersAsync(prompt, token) || (await launcher.ReadHomeAsync(token)).Updated != null)
                throw new InvalidOperationException("Expected one explicit server restart after the update.");
            Console.WriteLine("PASS: Home listed the update’s stopped server and accepted one explicit restart");
            if ((await host.Session.SnapshotAsync(token))[definition.Id].Phase != HostedPhase.Starting ||
                !(await WaitForStatusAsync(false)).Players.IsEmpty)
                throw new InvalidOperationException("Expected an empty local server.");
            var browser = launcher.Servers;
            await browser.AddFavoriteAsync(address, token);
            var row = await browser.RefreshServerAsync(address, token);
            if (row is not { Map: "mp_toujane", HasReply: true } || !browser.IsFavorite(address))
                throw new InvalidOperationException("Local server did not appear in Favorites.");
            Console.WriteLine("PASS: hosted server answered the launcher on 127.0.0.1, mp_toujane dm");
            launcher.Desktop.Receive(LinuxActivation.Parse([$"{(version == GameEdition.Original ? "cod2" : "cod2x")}://{address}"]));
            if (!await launcher.Desktop.OpenNextAsync(token) || launcher.Desktop.Review is not LinuxActivation.Connect request ||
                !browser.Library.Recent.IsEmpty || launcher.Game.Running)
                throw new InvalidOperationException("Server link did not wait for confirmation.");
            var review = new LinuxConnectionReview(request.Link);
            review.Confirm(launcher.ConnectionContext(), row);
            if (review.Step != LinuxConnectionStep.Ready)
                throw new InvalidOperationException($"Local review stopped at {review.Step}.");
            if (await launcher.JoinAsync(review, null, token) is not null || !launcher.Game.Running ||
                !browser.Library.Recent.SequenceEqual([address]))
                throw new InvalidOperationException("The launcher did not hand off the local game.");
            Console.WriteLine("PASS: desktop link waited for confirmation, then launched the game and recorded one recent server");
            var active = await WaitForStatusAsync(true);
            Console.WriteLine($"PASS: hosted server measured a local ping of {active.Players.Single().Ping} ms");
            await Task.Delay(3500, token);
            if ((await WaitForStatusAsync(true)).Players.Length != 1)
                throw new InvalidOperationException("Expected one player.");
            Console.WriteLine("PASS: hosted status reported one player on two successive checks");
        }
        finally
        {
            if (launcher.Game.ActiveGame is { } id && !await launcher.CloseGameAsync(id))
                throw new InvalidOperationException("The game did not stop.");
            await host.Session.ShutdownAsync();
        }
        if (launcher.Game.ExitedClient?.Code != 0 || !app.Processes.FindRunning(null, default).IsEmpty)
            throw new InvalidOperationException("Expected clean shutdown.");
        Console.WriteLine("PASS: local client and server shut down");
        var history = new LinuxMatchHistory(app);
        var reviewHistory = await history.ReviewAsync(token);
        if (reviewHistory.State != MatchLibraryState.Ready ||
            reviewHistory.Matches is not [{ Map: "mp_toujane", Mode: "dm", SnapshotsReceived: > 0, FrameCount: > 0 }])
            throw new InvalidOperationException($"Unexpected history after local match ({reviewHistory.State}, {reviewHistory.Matches.Length} records).");
        Console.WriteLine("PASS: Library read the local match, snapshots and frame samples");
        if (await history.DeleteAsync(reviewHistory, confirmed: false, token) ||
            !await history.DeleteAsync(reviewHistory, confirmed: true, token) ||
            (await history.ReviewAsync(token)).State != MatchLibraryState.Empty)
            throw new InvalidOperationException("History deletion did not follow confirmation.");
        Console.WriteLine("PASS: kept the match on cancel, cleared after confirmation, recording still on");
    }
}
