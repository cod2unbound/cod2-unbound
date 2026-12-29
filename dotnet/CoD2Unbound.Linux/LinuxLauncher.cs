using CoD2Unbound.Core;

namespace CoD2Unbound.Linux;

// Lifetime of the main window. UI events use Desktop.RunAsync to serialize commands.
// Reading a snapshot never refreshes servers, transfers an update or opens a link.
internal sealed class LinuxLauncher : IAsyncDisposable
{
    private readonly string version;
    private readonly Lazy<ConfigReadyCheck> readiness = new(() =>
        new(ConfigCatalog.LoadBundled(), ConfigRules.LoadBundled(), TimeProvider.System));
    private (GameProcessIdentity Id, GameEdition Edition)? started;

    internal string Version => version;
    internal LinuxLauncherSession Session { get; }
    internal LinuxDesktop Desktop { get; }
    internal LinuxHome Home { get; }
    internal LinuxHosting Hosting { get; }
    internal LinuxServerBrowser Servers { get; }
    internal LinuxLibrarySession Library { get; }
    internal LinuxLauncherUpdates Updates { get; }
    internal LinuxSettingsSession Preferences => Session.Preferences;
    internal GameSessionState Game => Session.Game.State;

    private LinuxLauncher(LinuxLauncherSession session, LinuxHosting hosting, LinuxServerBrowser servers,
        string version, LinuxLauncherUpdates updates)
    {
        Session = session;
        this.version = version;
        Desktop = new(session);
        Home = new(version);
        Hosting = hosting;
        Servers = servers;
        Updates = updates;
        Library = new(session.Media, session.Library, session.Folders.State, () => Game.Running,
            dataPath: () => session.Setup.DataPath, home: session.Home,
            busy: () => !session.Processes.FindRunning(EngineRole.Client, default).IsEmpty);
    }

    internal static async Task<LinuxLauncher> OpenAsync(LinuxLauncherSession session, string version,
        LinuxUpdatePolicy updates, bool hasStoredKey, bool loopbackOnly, CancellationToken token = default)
    {
        await session.InitializeAsync(hasStoredKey, token);
        var hosting = new LinuxHosting(session.Home, session.Processes, loopbackOnly);
        var servers = await LinuxServerBrowser.LoadAsync(session.Folders.State, hosting.Transport, token);
        var notices = new LinuxLauncherUpdates(version, updates, servers);
        await notices.RestoreFoundAsync(token);
        await notices.LoadNoticeAsync(session.Folders.State, token);
        if (session.Ready)
        {
            await session.Game.ReconcileAsync(token);
            session.Check.SetGameRuns(session.Game.State.Running);
        }
        return new(session, hosting, servers, version, notices);
    }

    internal async Task<LinuxHomeState> ReadHomeAsync(CancellationToken token = default)
    {
        RequireSetup();
        var settings = Session.Settings;
        var mode = settings.Engine == GameEdition.Original ? ConfigDialect.Stock : ConfigDialect.Cod2x;
        var active = await ConfigProfileStore.ReadActiveForDisplayAsync(Session.Folders.Data, token, mode);
        var matches = await Task.Run(() => LinuxLibrarySession.ReadMatches(Session.Home, settings.MatchSummariesEnabled), token);
        var state = Home.Read(settings, Session.Processes.Binaries, Game, Servers.Library, Session.Setup.Data.State,
            Session.Setup.HasStoredKey, Session.Check.Damaged, matches, active,
            await Updates.ReadHomeNoticeAsync(new(Hosting), token));
        return Session.Processes.Recovery?.OnHome(Game, state) ?? state;
    }

    internal async Task<bool> StartStoppedServersAsync(UpdateInstalledNotice shown, CancellationToken token = default)
    {
        RequireSetup();
        var stopped = await Updates.TakeStoppedAsync(shown, new(Hosting), token);
        bool success = !stopped.IsEmpty;
        foreach (var server in stopped)
        {
            var binary = Session.Processes.Binaries.FirstOrDefault(b =>
                b.Role == EngineRole.Dedicated && b.Edition == server.Engine);
            var result = await Hosting.Session.StartAsync(server, binary, Session.Setup.DataPath, Hosting.Root, token);
            Hosting.Dashboard.Started(server, result);
            success &= result.Phase is HostedPhase.Starting or HostedPhase.Running;
        }
        return success;
    }

    internal LinuxProblemReport ProblemReport(string? adapter = null) =>
        LinuxProblemReport.Create(version, Session.Settings, Session.Check.Result, adapter, home: Session.Home);

    internal async Task<GameStartState> LaunchAsync(CancellationToken token = default) =>
        await StartAsync(Session.Settings.Engine, token);

    internal async Task<GameStartState> WatchAsync(long? milliseconds, CancellationToken token = default)
    {
        RequireSetup();
        var recording = await Library.PrepareWatchAsync(token, milliseconds);
        return await StartAsync(recording.Edition, token, demo: recording.Demo, milliseconds: milliseconds);
    }

    private async Task<GameStartState> StartAsync(GameEdition edition, CancellationToken token, LaunchLink? link = null,
        string? demo = null, long? milliseconds = null, ServerLaunchLoadout? loadout = null)
    {
        if (!Session.Ready) return GameStartState.NeedsSetup;
        await Preferences.FlushAsync(token);
        if (Preferences.HasUnsavedChanges)
            throw new LaunchPlanException("Finish editing or discard the additional game options first.");
        var result = await Session.StartAsync(link, demo, token, edition, milliseconds, loadout);
        if (result == GameStartState.Started && Game.ActiveGame is { } id)
            started = (id, edition);
        return result;
    }

    internal async Task ReconcileAsync(CancellationToken token = default)
    {
        if (!Session.Ready) return;
        await Session.Game.ReconcileAsync(token);
        Session.Check.SetGameRuns(Game.Running);
        if (started is { } owned && !Game.Games.Contains(owned.Id)) started = null;
    }

    internal async Task<bool> CloseGameAsync(GameProcessIdentity target, CancellationToken token = default)
    {
        if (!Game.Games.Contains(target)) return false;
        try { return await Session.Game.QuitGameAsync(target, token); }
        finally { Session.Check.SetGameRuns(Game.Running); }
    }

    private void RequireSetup()
    {
        if (!Session.Ready) throw new InvalidOperationException("Finish setup first.");
    }

    internal ServerReadySession CheckServer(GameEdition edition)
    {
        RequireSetup();
        return new(readiness.Value, Servers.Query, Session.Configs.Open(edition));
    }

    internal LinuxConnectionContext ConnectionContext(bool hasSavedPassword = false)
    {
        RequireSetup();
        var running = Game.ActiveGame;
        GameEdition? edition = started is { } owned && owned.Id == running ? owned.Edition : null;
        return new(Session.Settings.Engine, Preferences.Editions.ToHashSet(), Session.Setup.HasStoredKey,
            Preferences.AlwaysUseServerVersion, running, edition,
            edition is { } current && Session.Configs.Open(current).IsTemporaryServerLoadout, hasSavedPassword);
    }

    // Consume a completed review once. Never route a connection to a different game
    // if the selected process exits or a second game appears while a question is open.
    internal async Task<string?> JoinAsync(LinuxConnectionReview review, ServerReadySession? ready,
        CancellationToken token = default)
    {
        RequireSetup();
        await ReconcileAsync(token);
        var plan = review.Take();
        if (plan.Running != Game.ActiveGame)
            throw new InvalidOperationException("The running game changed. Choose Join again.");
        var mode = plan.Edition == GameEdition.Original ? ConfigCatalogMode.Stock : ConfigCatalogMode.Cod2x;
        var loadout = ready?.Prepare(plan.Link, plan.Observation, mode);
        if (plan.Running is { } id)
        {
            if (loadout is not null || started != (id, plan.Edition) ||
                await Session.Game.ConnectToRunningAsync(id, plan.Link, token) != GameLinkDelivery.Delivered)
                throw new InvalidOperationException("Couldn’t pass this connection to the running game.");
        }
        else if (await StartAsync(plan.Edition, token, plan.Link, loadout: loadout) != GameStartState.Started)
            throw new InvalidOperationException("Couldn’t start a new game. Check your game folder and running games.");

        // Failure to record the handoff must not cause another attempt to join.
        try
        {
            await Servers.RecordJoinAsync(plan.Link.Address, plan.Observation);
            if (plan.RememberVersion)
            {
                Preferences.RememberServerVersion();
                await Preferences.FlushAsync();
            }
            if (plan.PasswordChoice != LinuxPasswordChoice.Unchanged)
                await Session.ServerPasswords.RememberAsync(plan.Link.Address,
                    plan.PasswordChoice == LinuxPasswordChoice.Remember ? plan.Link.Password : null);
        }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException or NotSupportedException)
        {
            return "The game received the connection, but the launcher couldn’t save all your choices.";
        }
        return plan.Warning;
    }

    public async ValueTask DisposeAsync()
    {
        Session.Check.Cancel();
        Servers.StopRefresh();
        Library.Dispose();
        await Servers.RefreshSettledAsync();
        await Hosting.Session.ShutdownAsync();
    }
}
