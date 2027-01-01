using CoD2Unbound.Core;
using System.Collections.Immutable;
using System.Text;

namespace CoD2Unbound.Linux;

// The presentation host serializes edits. Slow archive reads and discovery stay off the UI thread.
internal sealed partial class LinuxLauncherSession
{
    private readonly LinuxFolders paths;
    private readonly string installation;
    private readonly IGameDiscovery discovery;
    private readonly LinuxGameFiles files = new();
    private readonly ISecretStore credentials;
    private readonly GameSettingsStorage storage;
    private readonly bool reports, usage;
    private SetupSession? previous;
    private bool completed;

    internal SetupSession Setup { get; private set; } = null!;
    internal ImmutableArray<GameInstallation> Copies { get; private set; } = [];
    internal LinuxSettingsSession Preferences { get; private set; } = null!;
    internal GameSettings Settings => Preferences.Working;
    internal LinuxProcessSupervisor Processes { get; }
    internal LinuxConfigStudio Configs { get; }
    internal GameLifecycle Game { get; }
    internal LinuxMediaFiles Media { get; }
    internal MediaLibrary Library { get; }
    internal GameFilesChecker Check { get; }
    internal LinuxFolders Folders => paths;
    internal ServerPasswordStore ServerPasswords => new(credentials);
    internal string Home => paths.Data.Root;
    internal bool Ready => completed && Setup.Step == SetupStep.Complete;
    private bool Running() => !Processes.FindRunning(EngineRole.Client, default).IsEmpty;

    internal LinuxLauncherSession(LinuxFolders paths, string installation, ImmutableArray<GameBinary> binaries,
        ISecretStore credentials, Action<Action> post, IGameDiscovery? discovery = null,
        bool reports = false, bool usage = false, DemoPlayback? playback = null)
    {
        this.paths = paths;
        this.installation = LinuxGameFiles.NormalizeFolder(installation);
        this.credentials = credentials;
        this.discovery = discovery ?? new LinuxGameDiscovery(binaries);
        this.reports = reports;
        this.usage = usage;
        storage = new(paths.Config);
        Check = new(files, paths.State, TimeProvider.System, post);
        Processes = new(binaries, Path.Join(paths.State.Root, "logs"),
            configRoot: (credentials as LinuxPrivateStore)?.Root);
        Configs = new(Home, Running, () => Settings);
        Media = new(Home);
        Library = new(Media);
        var host = new LinuxGameSession(Processes, Home,
            () => SaveAsync(Settings with { IntroFilmsPlayed = true }), Configs.Open, () => Settings);
#if COD2_CODX_147
        host.TranslationSettingsPath = Path.Join(paths.Config.Root, GameSettingsStorage.FileName);
#endif
        Game = new(Processes, host, files, TimeProvider.System, LinuxGameDiscovery.SteamDownloadUnfinished, playback ?? Media.Playback);
    }

    private bool OwnFolder(string path)
    {
        string selected = LinuxGameFiles.NormalizeFolder(path);
        foreach (string root in new[] { installation, paths.Data.Root, paths.State.Root, paths.Config.Root })
        {
            if (selected == root || selected.StartsWith(root + "/", StringComparison.Ordinal) ||
                root.StartsWith(selected + "/", StringComparison.Ordinal))
                return true;
        }
        return selected == "/";
    }

    internal async Task InitializeAsync(bool hasStoredKey, CancellationToken token = default)
    {
        StopSteamWatch();
        Preferences = new(await storage.ReadAsync(token), storage, paths.Data, () => Setup.DataPath, Processes.Binaries);
        completed = await paths.Config.ReadAsync(SetupSession.CompletionFile, token) is not null;
        var path = await paths.Config.ReadAsync(SetupSession.DataPathFile, token);
        string remembered = path.HasValue ? Encoding.UTF8.GetString(path.Value.AsSpan()).TrimEnd('\r', '\n') : "";
        if (!string.IsNullOrEmpty(remembered))
        {
            try { remembered = LinuxGameDiscovery.ResolveSelection(remembered); }
            catch (IOException) { remembered = ""; }
        }
        if (completed && remembered.Length > 0 && !OwnFolder(remembered))
        {
            Setup = new(files, paths.Config, credentials, remembered, hasStoredKey, step: SetupStep.Complete,
                unfinishedSteam: LinuxGameDiscovery.SteamDownloadUnfinished, initialDataIsRemembered: true);
            if (Ready)
            {
                await Check.RefreshAsync(remembered);
                return;
            }
        }
        await BeginAsync(remembered, hasStoredKey, review: false, token);
    }

    internal async Task ReviewAsync(CancellationToken token = default)
    {
        if (!Ready || Running()) throw new InvalidOperationException("Finish setup and close the game before reviewing setup.");
        var saved = Setup;
        await BeginAsync(saved.DataPath, saved.HasStoredKey, review: true, token);
        previous = saved;
    }

    private async Task BeginAsync(string preferred, bool hasKey, bool review, CancellationToken token)
    {
        StopSteamWatch();
        var installs = await discovery.DiscoverAsync(token);
        if (preferred.Length > 0 && !installs.Any(copy => copy.DataPath == preferred))
            installs = installs.Insert(0, new(preferred, []));
        var wizard = await Task.Run(() =>
        {
            var allowed = installs.Where(copy => !OwnFolder(copy.DataPath)).ToArray();
            var copies = LinuxGameDiscovery.Complete(files, preferred, allowed);
            var whole = copies.Length > 1 ? copies.FirstOrDefault(copy =>
                files.Look(copy.DataPath) is { Damaged.IsEmpty: true, Missing.IsEmpty: true }) : null;
            var first = whole ?? copies.FirstOrDefault() ?? SetupDiscovery.FirstCompleteOverlongCopy(
                files, allowed, LinuxGameDiscovery.SteamDownloadUnfinished);
            string chosen = first?.DataPath ?? (completed ? preferred : "");
            var session = new SetupSession(files, paths.Config, credentials, chosen, hasKey, canCancel: review,
                hasReportService: reports && (review || !Settings.CrashReportsAsked),
                hasUsageService: usage && (review || Settings.UsageConsent == UsageConsent.NotAsked),
                deferWrites: true, look: files.Look, inOwnFolder: OwnFolder,
                unfinishedSteam: LinuxGameDiscovery.SteamDownloadUnfinished);
            return (session, copies);
        }, token);
        token.ThrowIfCancellationRequested();
        (Setup, Copies) = wizard;
    }

    internal bool CancelReview()
    {
        StopSteamWatch();
        if (previous is null || !Setup.Cancel()) return false;
        Setup = previous;
        previous = null;
        _ = Check.RefreshAsync(Setup.DataPath);
        return true;
    }

    internal async Task<bool> AcceptFolderAsync(CancellationToken token = default)
    {
        StopSteamWatch();
        if (Setup.Step != SetupStep.Data) return false;
        if (!await Task.Run(async () => await Setup.ContinueAsync(cancellationToken: token), token))
            return false;
        Check.Accept(Setup.DataPath);
        return true;
    }

    internal ValueTask SaveAsync(GameSettings settings) => Preferences.SaveAsync(settings);

    internal async Task<bool> FinishAsync(CancellationToken token = default)
    {
        StopSteamWatch();
        if (Setup.Step != SetupStep.Ready || OwnFolder(Setup.DataPath)) return false;
        await using var launch = await LinuxGameSession.OpenLeaseAsync(Home, ".launcher-start.lock", token);
        if (Running()) throw new ConfigProfileException(ConfigProfileFailure.GameRunning);
        if (!await Setup.ContinueAsync(cancellationToken: token, applyReview: ApplyAsync)) return false;
        completed = true;
        previous = null;
        return true;
    }

    private async ValueTask ApplyAsync()
    {
        var updated = Settings;
        if (Setup.Personalization is { } player)
        {
            if (Setup.ReviewedConfig is not null || player.Name is not null)
            {
                await using var lease = await LinuxGameSession.OpenLeaseAsync(Home, "main/players/.studio.lock", default);
                if (Running()) throw new ConfigProfileException(ConfigProfileFailure.GameRunning);
                var store = Configs.Store(Settings.Engine, lease);
                if (Setup.ReviewedConfig is not null)
                    await Setup.ApplyReviewedConfigAsync(store);
                else if (player.Name is { } name)
                {
                    if (store.ActiveSelection().ProfileId is null) Configs.Open(Settings.Engine, lease);
                    var id = store.ActiveSelection().ProfileId ?? throw new ConfigProfileException(ConfigProfileFailure.MissingProfile);
                    store.SavePlayerName(id, name);
                }
            }
            updated = updated with { Fullscreen = player.Display };
        }
        if (Setup.CrashChoice is { } crash)
            updated = updated with { SendCrashReports = crash, CrashReportsAsked = true };
        if (Setup.UsageChoice is { } consent)
            updated = updated.WithUsageConsent(consent ? UsageConsent.Yes : UsageConsent.No);
        if (updated != Settings) await SaveAsync(updated);
    }

    internal async Task<GameStartState> StartAsync(LaunchLink? link = null, string? demo = null,
        CancellationToken token = default, GameEdition? edition = null, long? demoTime = null,
        ServerLaunchLoadout? serverLoadout = null)
    {
        if (!Ready) return GameStartState.NeedsSetup;
        if (OwnFolder(Setup.DataPath) || !LinuxGameFiles.IsDirectory(Setup.DataPath))
            return GameStartState.MissingData;
        // An opened server link or recording can request a different edition for just this launch.
        var request = new ClientLaunchRequest(edition ?? Settings.Engine, Settings, Setup.DataPath, Home)
        {
            Link = link, Demo = demo, DemoTime = demoTime, ServerLoadout = serverLoadout
        };
        var start = await Game.StartAsync(request, true, token);
        Check.SetGameRuns(Game.State.Running);
        return start;
    }
}
