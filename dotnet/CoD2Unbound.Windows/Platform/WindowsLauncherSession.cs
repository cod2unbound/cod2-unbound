using System.Collections.Immutable;
using System.Reflection;
using System.Text;
using CoD2Unbound.Core;

namespace CoD2Unbound.Windows.Platform;

/// <summary>Composes the platform adapters with the shared setup and settings sessions.</summary>
internal sealed partial class WindowsLauncherSession
{
    private readonly WindowsFiles files = new();
    private readonly ISettingsFolder folder;
    private readonly ISecretStore credentials;
    private readonly ISecretStore serverCredentials;
    private readonly WindowsGameDiscovery discovery;
    private readonly WindowsSettingsFolder gameFolder;
    private readonly WindowsEngineInventory inventory;
    private readonly WindowsGameSessionHost gameHost;
    internal GameLifecycle Game { get; }
    internal string? MigrationProblem => gameHost.MigrationProblem;
    internal bool NeedsLoadoutChoice => gameHost.NeedsLoadoutChoice;
    internal WindowsReports Reports { get; }
    internal ConfigShareSession Share { get; }
    private sealed record LaunchedGame(DateTimeOffset Started, GameEdition Edition, GameProcessIdentity Process,
        bool CrashConsent, Task<UsageGameStart?> UsageStart, WindowsRenderMode Mode, WindowsRenderMode? PreviousMode, bool GraphicsRetry);

    private LaunchedGame? launchedGame;
    private readonly WindowsGraphicsRecovery graphics = new();
    private GameEdition graphicsEdition;
    internal GameEdition GraphicsRetryEdition => graphicsEdition;
    internal GraphicsRecoveryResult GraphicsRecovery => graphics.Last;
    /// <summary>What Home says about the last game's graphics start, until it is closed, acted on, or the next game starts.</summary>
    internal GraphicsStartNotice? GraphicsNotice { get; private set; }
    private (LaunchLink? Link, string? Demo, long? DemoTime, ServerLaunchLoadout? Loadout) graphicsRetryRequest;
    private const string UsageUpdateReceipt = "usage-update.txt";
    private (UpdatePhase Phase, string? Version, UpdateFailureStage? Failed, UpdateIssue Issue)? observedUpdate;
    internal ServerQueryClient ServerQuery { get; }
    internal UdpEndpoint[]? TestMaster { get; }
    internal ServerBrowserPreferences ServerPreferences { get; private set; } = ServerBrowserPreferences.Default;
    internal ServerBrowser Browser { get; }
    private readonly SemaphoreSlim libraryWrites = new(1);
    internal LauncherLibrary Library { get; private set; } = new();
    internal WindowsRenderMode Renderer => Settings.Working.WindowsRenderer ?? WindowsRenderMode.Direct3D9;
    internal LauncherUpdates Updates { get; }
    internal WindowsLauncherUpdate UpdateInstaller { get; }
    private UpdateOutcome lastUpdateOutcome;
    internal bool InstallNeedsRepair => UpdateInstaller.InstallNeedsRepair;
    internal bool SetupUpdating => lastUpdateOutcome == UpdateOutcome.Waiting;
    internal WindowsHosting Hosting { get; }
    private const string RendererFile = "windows-renderer.txt";
    internal string HomePath => gameFolder.Root;
    /// <summary>What each recording says about itself, for Library › Demos, and the program that reads them.</summary>
    internal RecordingHeaders RecordingRows { get; }
    internal IRecordingReader RecordingReader { get; } = RecordingFixture.Reader ?? new WindowsRecordingReader(WindowsRecordingReader.InstalledTool);
    /// <summary>The maps of recordings from above. Null when the map isn't on this computer or can't be drawn.</summary>
    internal Task<MapPlan?> ReadMapPlanAsync(string map, CancellationToken cancellationToken)
    {
        string data = Setup.DataPath;
        var plans = new MapPlans(RecordingFixture.Drawer ?? new WindowsRecordingReader(WindowsRecordingReader.InstalledDrawer), Path.Join(HomePath, MapPlans.Folder),
            () => serverDownloads.List(HomePath, data).OrderByDescending(item => item.Date).Select(item => item.Path));
        return plans.PlanAsync(map, data, cancellationToken);
    }
    internal event Action? ClientStarted;
    /// <summary>Settings › Game Data › Game files. Its news comes back through the main window's queue.</summary>
    internal GameFilesChecker GameFiles { get; }
    internal Action<Action> PostToWindow { get; set; } = run => run();

    private static string? FixtureHome()
    {
#if UPDATE_FIXTURES
        return Environment.GetEnvironmentVariable("COD2_UNBOUND_TEST_HOME");
#else
        return null;
#endif
    }

#if UPDATE_FIXTURES
    internal static bool HasFixtureHome => FixtureHome() is not null;
#endif

    internal static string ResolveHome()
    {
#if UPDATE_FIXTURES
        return FixtureHome() ?? throw new InvalidOperationException("A private test profile is required.");
#else
        return Path.Join(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "CoD2 Unbound");
#endif
    }

    internal WindowsLauncherSession()
    {
#if UPDATE_FIXTURES
        if (Environment.GetEnvironmentVariable("COD2_UNBOUND_TEST_MASTER_PORT") is { } test)
            TestMaster = int.TryParse(test, out int port) && port is > 0 and <= 65535 ? [new("127.0.0.1", port)] : [];
        credentials = new WindowsCredentials();
        serverCredentials = new ProbeCredentials(
            Environment.GetEnvironmentVariable("COD2_UNBOUND_TEST_SERVER_PASSWORD_WRITE_FAILURE") == "1");
#else
        credentials = serverCredentials = new WindowsCredentials();
#endif
        gameFolder = new WindowsSettingsFolder(ResolveHome(), allowNestedWrites: true);
        var settingsFolder = new WindowsSettingsFolder(Path.Join(HomePath, "launcher"));
        folder = settingsFolder;
        RecordingRows = new(RecordingReader, folder,
            name => WindowsFiles.Under(HomePath, Path.Join(MediaLibrary.Folder(MediaKind.Demo), name)));
        Reports = new(HomePath, settingsFolder, Version);
        var shares = new ConfigShareRecords(new WindowsConfigShareStorage(settingsFolder));
        Share = new(new(new(new HttpConfigShareTransport(), WindowsConfigShareStorage.ServiceAddress()), shares), shares, Record);
        string installRoot = Path.GetFullPath(Path.Join(AppContext.BaseDirectory, ".."));
        inventory = new WindowsEngineInventory(installRoot, files);
        discovery = new WindowsGameDiscovery(inventory);
        GameFiles = new(files, folder, TimeProvider.System, run => PostToWindow(run));
        var processes = new WindowsProcessSupervisor(inventory, Path.Join(folder.Root, "logs"));
        gameHost = new(inventory, files, HomePath, () => Settings.Working, SaveIntroAsync);
        Game = new GameLifecycle(processes, gameHost, files, TimeProvider.System, WindowsGameDiscovery.SteamDownloadUnfinished,
            new DemoPlayback(HomePath, path => new WindowsFiles.DirectoryHandles(path)));
        ServerQuery = new ServerQueryClient(new WindowsUdpTransport(TestMaster is not null));
        Browser = new ServerBrowser(ServerQuery, TimeProvider.System);
        Hosting = new(HomePath, inventory, files, TestMaster is not null);
        UpdateInstaller = new(installRoot, HomePath, Version, inventory, () => new(Game.State.Running, Hosting.HasActiveServers),
            FlushForUpdateAsync);
        Updates = new LauncherUpdates(new WindowsReleaseSource(TestMaster is not null), TimeProvider.System,
            Version, (version, assets) => WindowsReleaseAssets.Offer(version, assets, WindowsReleaseSource.LocalAssetOrigin),
            TimeZoneInfo.Local, WindowsReleaseAssets.IsNewer, UpdateInstaller.Log, (version, assets) =>
            {
                _ = WindowsReleaseAssets.Offer(version, assets, WindowsReleaseSource.LocalAssetOrigin, out var problem);
                return problem ?? "The release did not provide a usable update.";
            });
    }

    internal LauncherSettingsSession Settings { get; private set; } = null!;
    internal SetupSession Setup { get; private set; } = null!;
    internal bool SetupComplete { get; private set; }

    internal async Task InitializeAsync()
    {
        foreach (string name in new[] { GameSettingsStorage.FileName, SetupSession.DataPathFile, SetupSession.CompletionFile, LauncherLibrary.FileName })
        {
            if (await folder.ReadAsync(name, default) is null && await gameFolder.ReadAsync(name, default) is { } bytes)
                await folder.WriteAsync(name, bytes, default);
        }
        Library = await LauncherLibrary.LoadAsync(folder);
        ServerPreferences = await ServerBrowserPreferences.LoadAsync(folder);
        var storage = new GameSettingsStorage(folder);
        Settings = new LauncherSettingsSession(await storage.ReadAsync(), storage, TimeProvider.System);
        if (await folder.ReadAsync(RendererFile, default) is { } renderer)
        {
            if (Settings.Working.WindowsRenderer is null && renderer.AsSpan().SequenceEqual("dx7\n"u8))
                await UpdateSettingsAsync(Settings.Working with { WindowsRenderer = WindowsRenderMode.DirectX7 });
            await folder.DeleteAsync(RendererFile, default);
        }
        var progress = SetupProgress.Read(await folder.ReadAsync(SetupSession.CompletionFile, default));
        SetupComplete = progress is not null;
        await Reports.InitializeAsync(Settings.Working, SetupComplete);
        if (Reports.Usage.Available && Reports.Usage.Consent != Settings.Working.UsageConsent)
            await UpdateSettingsAsync(Settings.Working.WithUsageConsent(Reports.Usage.Consent));
        string? remembered = await folder.ReadAsync(SetupSession.DataPathFile, default) is { } path
            ? Encoding.UTF8.GetString(path.AsSpan()).Trim()
            : null;
        // A later choice in Settings wins. If migration lost the path, recover the confirmed copy.
        if (string.IsNullOrEmpty(remembered) && progress is not null && Path.IsPathFullyQualified(progress.GameFolder))
            remembered = progress.GameFolder;
        bool hasKey = SetupSession.KeyTail(await credentials.ReadAsync(SetupSession.KeySecret, default)) is not null;
        Setup = SetupComplete && !string.IsNullOrEmpty(remembered)
            ? new SetupSession(files, folder, credentials, remembered, hasKey, step: SetupStep.Complete,
                unfinishedSteam: WindowsGameDiscovery.SteamDownloadUnfinished)
            : await CreateSetupAsync(remembered, hasKey, SetupComplete ? SetupStep.Complete : SetupStep.Welcome,
                wizard: !SetupComplete);
        SetupComplete = Setup.Step == SetupStep.Complete;
        await RestoreFoundUpdateAsync();
        RefreshUpdateOutcome();
        await ReadInstalledRecordAsync();
        await RecordInstalledUpdateAsync();
        if (GraphicsFixture.Start() is { } fixture)
            ApplyGraphicsFixture(fixture);
    }

    private void ApplyGraphicsFixture(GraphicsFixture.Exit fixture)
    {
        if (WindowsGraphicsProbe.Read(new MemoryStream(Encoding.ASCII.GetBytes(fixture.Record))) is not { } record ||
            record.RequestedMode is not { } mode)
            return;
        ApplyGraphicsRecord(record, record.Process, fixture.Edition, mode, Settings.Working.WindowsRenderer,
            fixture.Elapsed, fixture.Code != 0, fixture.Retry, fixture.Code);
    }

    internal static string ProductVersion { get; } = typeof(WindowsLauncherSession).Assembly
        .GetCustomAttribute<AssemblyInformationalVersionAttribute>()!.InformationalVersion;

    internal string Version => ProductVersion;

    internal async Task RecordStartupAsync(LauncherPlace route, string? homeLayout)
    {
        // Overwrite the previous startup result. Only status fields belong in this log.
        string status = FormattableString.Invariant(
            $"{DateTimeOffset.UtcNow:O} pid={Environment.ProcessId} route={route} home={homeLayout ?? "-"} game={Setup.Data.State} key={(Setup.HasStoredKey ? "Recognised" : "Missing")} version={Version}\n");
        try
        {
            await folder.WriteAsync("startup.log", [.. Encoding.UTF8.GetBytes(status)], default);
        }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException)
        {
            StartupTrace.Mark($"startup log unavailable (0x{error.HResult:X8})");
        }
    }

    internal GameServer ServerForAddress(string address) => ServerBrowser.SavedServer(Library, address);

    internal MapPixels? ReadMapArtwork(string map) =>
        MapArtwork.Find(map, MapArtwork.ArchiveOrder.Select<string, Func<Stream>>(name =>
            () => WindowsFiles.Open(Setup.DataPath, name)));

    internal ImmutableDictionary<int, string> ReadGameKeys(ConfigDialect dialect) =>
        GameKeys.Keys(GameKeys.Files(files, Setup.DataPath), dialect);

    internal ImmutableArray<MatchSummary> ReadMatches()
    {
        try
        {
            using var input = WindowsFiles.Open(HomePath, "main/stats/matches.jsonl");
            return MatchSummaries.Read(input);
        }
        catch (FileNotFoundException) { return []; }
        catch (DirectoryNotFoundException) { return []; }
    }

    internal async Task<GameStartState> JoinAsync(ServerAddress address, GameEdition? edition = null, UsageJoin source = UsageJoin.List,
        GameServer? observation = null, ServerLaunchLoadout? loadout = null)
    {
        var result = await LaunchAsync(LaunchLink.Direct(address.Address, address.Password ?? "") with
            { Invitation = address.Invitation }, edition, serverLoadout: loadout);
        if (result == GameStartState.Started)
            await RecordJoinAsync(address.Address, edition ?? Settings.Working.Engine, source, observation);
        return result;
    }

    internal Task<SetupSession> ChangeGameDataAsync() => CreateSetupAsync(Setup.DataPath, Setup.HasStoredKey, SetupStep.Data);

    internal void SetGameData(string path)
    {
        Setup.AdoptSavedData(path);
        GameFiles.Accept(Setup.DataPath);
    }

    internal async ValueTask<string?> KeyEndingAsync() =>
        SetupSession.KeyTail(await credentials.ReadAsync(SetupSession.KeySecret, default));

    internal async Task<bool> ReplaceKeyAsync(string key)
    {
        await using var lease = await WindowsGameSessionHost.OpenLeaseAsync(HomePath, ".launcher-start.lock", default);
        RequireStopped();
        var change = new SetupSession(files, folder, credentials, Setup.DataPath, Setup.HasStoredKey, step: SetupStep.Key,
            unfinishedSteam: WindowsGameDiscovery.SteamDownloadUnfinished);
        change.ReplaceKey();
        if (!await change.ContinueAsync(key))
            return false;
        Setup = new SetupSession(files, folder, credentials, Setup.DataPath, change.HasStoredKey, step: Setup.Step,
            unfinishedSteam: WindowsGameDiscovery.SteamDownloadUnfinished);
        Record(new(UsageKind.SettingChanged, (int)UsageSetting.CdKey));
        return true;
    }

    internal Task DeleteMatchHistoryAsync() => gameFolder.DeleteAsync("main/stats/matches.jsonl", default).AsTask();
    internal string LogsPath => Path.Join(folder.Root, "logs");
    internal async Task FinishSetupAsync()
    {
        SetupComplete = Setup.Step == SetupStep.Complete;
        if (SetupComplete)
            await Reports.Usage.HoldAsync(false);
    }

    internal void Record(UsageEvent? item)
    {
        if (Reports.Usage is { } usage)
            _ = usage.RecordAsync(item);
    }

    internal void Opened(UsagePage page) => Record(UsageEvent.Page(page));
    internal string? LastProblem { get; private set; }

    internal void ShowError(UsageProblem kind)
    {
        LastProblem = UsageEvent.ProblemLine(kind);
        Record(UsageEvent.Problem(kind));
    }

    internal async Task SetUsageAsync(bool enabled, UsageSource source)
    {
        if (!await Reports.Usage.SetConsentAsync(enabled ? UsageConsent.Yes : UsageConsent.No, source,
            answer => UpdateSettingsAsync(Settings.Working.WithUsageConsent(answer))))
            throw new IOException("The usage data choice could not be saved.");
        if (!enabled)
            await ClearUsageUpdateAsync();
    }

    internal async Task ResetUsageAsync()
    {
        if (!await Reports.Usage.ResetAsync())
            throw new IOException("The install number could not be reset.");
        await ClearUsageUpdateAsync();
    }

    internal async Task SetCrashAsync(bool enabled)
    {
        if (!enabled)
            Reports.CancelCrash();
        await UpdateSettingsAsync(Settings.Working with { SendCrashReports = enabled, CrashReportsAsked = true });
    }

    internal Task SetCoD2xReportsAsync(bool enabled) =>
        UpdateSettingsAsync(Settings.Working with { SendCoD2xReports = enabled });
#if COD2_CODX_147
    internal Task SetTranslationsAsync(bool enabled) =>
        UpdateSettingsAsync(Settings.Working.ShareTranslations(enabled));
#endif

    internal ValueTask<ConfigProfile?> ReadLoadoutAsync() => ConfigProfileStore.ReadActiveForDisplayAsync(gameFolder, dialect: PlayerDialect);

    internal async Task<ImmutableArray<ConfigProfile>> ReadLoadoutChoicesAsync()
    {
        string players = Path.Join(HomePath, "main", "players");
        try
        {
            using var root = new WindowsFiles.DirectoryHandles(players);
            var ids = new DirectoryInfo(players).EnumerateDirectories()
                .Where(entry => (entry.Attributes & FileAttributes.ReparsePoint) == 0).Select(entry => entry.Name);
            var dialect = Settings.Working.Engine == GameEdition.Cod2x ? ConfigDialect.Cod2x : ConfigDialect.Stock;
            return await ConfigProfileStore.ReadChoicesAsync(gameFolder, ids, dialect: dialect);
        }
        catch (Exception error) when (error is FileNotFoundException or DirectoryNotFoundException) { return []; }
    }

    internal async Task SelectLoadoutAsync(string id)
    {
        await using var launch = await WindowsGameSessionHost.OpenLeaseAsync(HomePath, ".launcher-start.lock", default);
        await using var profile = await WindowsGameSessionHost.OpenLeaseAsync(HomePath, "main/players/.studio.lock", default);
        if (Game.State.Running || !inventory.FindRunning(EngineRole.Client, default).IsEmpty)
            throw new ConfigProfileException(ConfigProfileFailure.GameRunning);
        if (!gameHost.ChooseFirstLoadout(id, profile))
            await ConfigProfileStore.SelectForNextLaunchAsync(gameFolder, id);
    }

    internal async Task<(string Name, string? Loadout, string Key)> ReadPlayerAsync()
    {
        var loadout = await ReadLoadoutAsync();
        string? name = await ReadRawPlayerNameAsync();
        return (name ?? SetupPlayer.Unknown, loadout?.DisplayName,
            Setup.HasStoredKey ? "CD key looks right" : "No CD key stored");
    }

    internal string? GraphicsChipChoices()
    {
        try
        {
            var names = WindowsGraphicsFacts.AdapterNames();
            if (names.Length < 2)
                return null;
            using var preferences = Microsoft.Win32.Registry.CurrentUser.OpenSubKey(@"Software\Microsoft\DirectX\UserGpuPreferences");
            var clients = inventory.Installed.Where(binary => binary.Role == EngineRole.Client)
                .Select(binary => (binary.Edition == GameEdition.Cod2x ? "CoD2x" : "Original 1.3",
                    preferences?.GetValue(binary.Path, null, Microsoft.Win32.RegistryValueOptions.DoNotExpandEnvironmentNames) as string));
            return WindowsGraphicsFacts.ChipChoices(names, WindowsGraphicsFacts.Read(1).Name, WindowsGraphicsFacts.Read().Name, clients);
        }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException or System.Security.SecurityException
                                      or DllNotFoundException or EntryPointNotFoundException) { return null; }
    }

    internal bool ClientIsRunning => Game.State.Running || !inventory.FindRunning(EngineRole.Client, default).IsEmpty;

    internal bool HasClient(GameEdition edition) =>
        inventory.Installed.Any(binary => binary is { Role: EngineRole.Client } && binary.Edition == edition);

    internal Task<GameStartState> LaunchAsync(LaunchLink? link = null, GameEdition? edition = null, string? demo = null,
        long? demoTime = null, ServerLaunchLoadout? serverLoadout = null) =>
        LaunchCoreAsync(link, edition, demo, demoTime, serverLoadout, retryMode: null);

    internal async Task<GameStartState?> RetryGraphicsAsync(LaunchLink? link = null, string? demo = null,
        ServerLaunchLoadout? serverLoadout = null)
    {
        if (SetupUpdating || ClientIsRunning || graphics.TakeRetry() is not { } mode)
            return null;
        if (GraphicsFixture.Trial(mode) is { } trial)
        {
            ApplyGraphicsFixture(trial);
            return GameStartState.Started;
        }
        long? demoTime = null;
        // Home's Try button repeats what the failed start was for: the menu, the same server, or the same demo.
        if (link is null && demo is null && serverLoadout is null)
            (link, demo, demoTime, serverLoadout) = graphicsRetryRequest;
        GraphicsNotice = null;
        GraphicsFixture.BeforeTrial();
        return await LaunchCoreAsync(link, graphicsEdition, demo, demoTime, serverLoadout, mode);
    }

    /// <summary>Home's close button, or one of the message's own actions: the message is not shown again.</summary>
    internal void DismissGraphicsNotice(GraphicsStartNotice notice)
    {
        if (ReferenceEquals(GraphicsNotice, notice))
            GraphicsNotice = null;
    }

    private async Task<GameStartState> LaunchCoreAsync(LaunchLink? link, GameEdition? edition, string? demo,
        long? demoTime, ServerLaunchLoadout? serverLoadout, WindowsRenderMode? retryMode)
    {
        if (SetupUpdating)
            throw new IOException("Wait for the launcher update to finish before opening the game.");
        var settings = Settings.Working;
        var launchSettings = retryMode is { } retry ? settings with { WindowsRenderer = retry } : settings;
        var mode = launchSettings.WindowsRenderer ?? WindowsRenderMode.Direct3D9;
        var request = new ClientLaunchRequest(edition ?? settings.Engine, launchSettings, Setup.DataPath, HomePath)
            { Link = link, Demo = demo, DemoTime = demoTime, ServerLoadout = serverLoadout };
        var usage = Reports.Usage;
        var installAtLaunch = usage.InstallNumber;
        GameStartState start;
        try { start = await Game.StartAsync(request, SetupComplete); }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException or LaunchPlanException or System.ComponentModel.Win32Exception)
        {
            ShowError(UsageProblem.GameStart);
            throw;
        }
        if (start is GameStartState.NeedsSetup or GameStartState.MissingData)
            ShowError(UsageProblem.GameData);
        if (start == GameStartState.Started)
        {
            var state = Game.State;
            if ((state.Activity?.Game ?? state.ExitedClient?.Process) is { } process)
            {
                graphics.Clear();
                GraphicsNotice = null;
                graphicsRetryRequest = (link, demo, demoTime, serverLoadout);
                launchedGame = new(state.StartedAt ?? DateTimeOffset.UtcNow, request.Edition, process,
                    SetupComplete && settings.CrashReportsAsked && settings.SendCrashReports,
                    usage.RecordGameStartAsync(installAtLaunch, request.Edition, mode, UsageEvent.ModeFor(settings.Fullscreen)),
                    mode, settings.WindowsRenderer, retryMode.HasValue);
                if (state.Running)
                    ClientStarted?.Invoke();
                else
                    GameObserved(state);
            }
        }
        return start;
    }

    internal void GameObserved(GameSessionState state)
    {
        if (state.Running || Game.State.Running || state.LastExit is not { } exit || launchedGame is not { } launched)
            return;
        launchedGame = null;
        ObserveGraphics(state, launched);
        _ = Reports.Usage.RecordGameEndAsync(launched.UsageStart, state.OwnGameFailed,
            (int)(DateTimeOffset.UtcNow - launched.Started).TotalMinutes);
        if (exit.Unexpected)
        {
            ShowError(UsageProblem.GameExit);
            if (launched.CrashConsent && Settings.Working.SendCrashReports)
                _ = SendCrashAsync(launched.Started, launched.Edition, launched.Process.Id);
        }
    }

    private void ObserveGraphics(GameSessionState state, LaunchedGame launched)
    {
        if (state.ExitedClient is not { } client || client.Process != launched.Process)
            return;
        var elapsed = client.ObservedAt - client.Process.CreatedAt;
        if (elapsed > WindowsGraphicsRecovery.StartupWindow && !launched.GraphicsRetry)
            return;

        GraphicsStartRecord? record = null;
        try
        {
            using var input = WindowsFiles.Open(HomePath, WindowsGraphicsProbe.FileName(launched.Edition));
            record = WindowsGraphicsProbe.Read(input);
        }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException) { }

        // The general launcher treats exit 1 as handled. Inside the graphics
        // startup window a matching record can still identify a fatal stage.
        ApplyGraphicsRecord(record, launched.Process, launched.Edition, launched.Mode, launched.PreviousMode, elapsed,
            !state.Quitting && (state.OwnGameFailed || client.Code == 1), launched.GraphicsRetry, client.Code);
    }

    /// <summary>Classifies one game's graphics start record and chooses what Home says about it.</summary>
    private void ApplyGraphicsRecord(GraphicsStartRecord? record, GameProcessIdentity process, GameEdition edition,
        WindowsRenderMode mode, WindowsRenderMode? previousMode, TimeSpan elapsed, bool unexpected, bool retry, int code)
    {
        graphicsEdition = edition;
        var result = graphics.Observe(record, process, mode, elapsed, unexpected, retry);
        bool kept = false;
        if (result.RememberMode is { } remember && Settings.Working.WindowsRenderer == previousMode)
        {
            kept = true;
            _ = RememberGraphicsAsync(remember);
        }
        // A trial the player overrode in Settings is not kept, so Home has nothing to say about it.
        if ((result.Failure != GraphicsStartFailure.None || kept) && WindowsGraphicsMessages.For(result) is { } message)
            GraphicsNotice = new(process, message, WindowsGraphicsMessages.Details(
                WindowsGraphicsMessages.SummaryVersions(Version, edition, ShortWindowsVersion()),
                WindowsGraphicsMessages.SummaryExit(elapsed, code), result.Record!.Text));
    }

    private async Task RememberGraphicsAsync(WindowsRenderMode mode)
    {
        Settings.Replace(Settings.Working with { WindowsRenderer = mode });
        try { await Settings.FlushAsync(); }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException)
        {
            // Keep the working choice for this launcher session if the save fails.
        }
    }

    private async Task SendCrashAsync(DateTimeOffset since, GameEdition edition, int process)
    {
        try
        {
            string? key = await credentials.ReadAsync(SetupSession.KeySecret, default);
            await Reports.SendCrashesAsync(since, edition, process, key, SetupComplete && Settings.Working.SendCrashReports);
        }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException or System.ComponentModel.Win32Exception) { }
    }

    internal Task<string?> ReadLatestLogAsync() => ReadLatestLogAsync(LogsPath);

    internal static async Task<string?> ReadLatestLogAsync(string logPath, int maxBytes = 256 * 1024)
    {
        if (!Directory.Exists(logPath))
            return null;
        using var root = new WindowsFiles.DirectoryHandles(logPath);
        var log = new DirectoryInfo(logPath).EnumerateFiles("engine-*.log")
            .Where(file => (file.Attributes & FileAttributes.ReparsePoint) == 0)
            .OrderByDescending(file => file.LastWriteTimeUtc).FirstOrDefault();
        if (log is null)
            return null;
        using var input = WindowsFiles.Open(logPath, log.Name);
        input.Seek(Math.Max(0, input.Length - maxBytes), SeekOrigin.Begin);
        using var text = new StreamReader(input);
        return await text.ReadToEndAsync();
    }

    internal Task SetRendererAsync(WindowsRenderMode renderer) =>
        UpdateSettingsAsync(Settings.Working with { WindowsRenderer = renderer });

    internal async Task<AdvancedSettingsReview> ReviewAdvancedAsync(string draft, GameSettings candidate)
    {
        var profile = await ConfigProfileStore.ReadActiveForLaunchAsync(gameFolder,
            candidate.Engine == GameEdition.Cod2x ? ConfigDialect.Cod2x : ConfigDialect.Stock);
        string data = Setup.DataPath.Length == 0 ? HomePath : Setup.DataPath;
        var display = WindowsDisplays.ForLoadout(WindowsDisplayInventory.ReadForGame(),
            candidate.WindowsMonitor, profile?.Values.GetValueOrDefault("r_monitor"));
        return AdvancedSettings.Inspect(candidate, draft, profile is not null, settings =>
        {
            try
            {
                var request = new ClientLaunchRequest(settings.Engine, settings, data, HomePath)
                    { Studio = profile?.Studio, Loadout = profile?.Values };
                _ = WindowsLaunchPlan.Client(request, new(settings.Engine, EngineRole.Client, "cod2_win32.exe"),
                    HomePath, settings.WindowsRenderer ?? WindowsRenderMode.Direct3D9, files, display: display);
                return null;
            }
            catch (LaunchPlanException error) { return error.Message; }
        });
    }

    internal async Task<string?> CheckUpdatesAsync(bool automatic, CancellationToken cancellationToken = default)
    {
        var before = Library;
        var check = await Updates.CheckAsync(before, automatic, cancellationToken);
        var next = check.Library;
        if (!ReferenceEquals(before, next))
            await UpdateLibraryAsync(library => library with
            {
                Dispatches = next.Dispatches, DispatchesCheckedAt = next.DispatchesCheckedAt,
                News = next.News, NewsNext = next.NewsNext, Releases = next.Releases, FoundUpdate = next.FoundUpdate
            });
        return check.NotifyVersion;
    }

    /// After an install that didn't go through: what the list said when it asked.
    internal async Task KeepUpdateListAsync()
    {
        try { await UpdateLibraryAsync(Updates.KeepListed); }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException) { }
    }

    /// The update an earlier opening found. It was counted as offered then.
    private async Task RestoreFoundUpdateAsync()
    {
        var kept = Updates.RestoreFound(Library);
        observedUpdate = (Updates.State.Phase, Updates.State.AvailableVersion, null, UpdateIssue.None);
        if (kept.FoundUpdate is not null || Library.FoundUpdate is null)
            return;
        try { await UpdateLibraryAsync(library => library with { FoundUpdate = null }); }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException) { }
    }

    internal void ObserveUpdate(LauncherUpdateState state)
    {
        var observation = (state.Phase, state.AvailableVersion, state.FailedStage, state.Issue);
        if (observedUpdate == observation)
            return;
        observedUpdate = observation;
        var kind = state.Phase switch
        {
            UpdatePhase.Offered => UsageKind.UpdateOffered,
            UpdatePhase.Downloading => UsageKind.UpdateDownloading,
            UpdatePhase.Verifying => UsageKind.UpdateVerifying,
            UpdatePhase.Ready => UsageKind.UpdateReady,
            UpdatePhase.Installing => UsageKind.UpdateInstalling,
            _ => (UsageKind?)null
        };
        if (kind is { } usage && state.AvailableVersion is { } to)
            Record(UsageEvent.Update(usage, Version, to));
        if (state.FailedStage is { } failure)
            ShowError(failure == UpdateFailureStage.Check ? UsageProblem.UpdateCheck : UsageProblem.UpdateInstall);
    }

    private async Task FlushForUpdateAsync()
    {
        await Settings.FlushAsync();
        await WriteInstalledRecordAsync();
        if (Reports.Usage.InstallNumber is { } install && Updates.State.AvailableVersion is { } to &&
            UsageEvent.Version(to) is { } tag)
        {
            try { await folder.WriteAsync(UsageUpdateReceipt, [.. Encoding.UTF8.GetBytes($"{install:D} {Version} {tag}")], default); }
            catch (Exception error) when (error is IOException or UnauthorizedAccessException) { }
        }
        await Reports.Usage.FlushAsync();
    }

    internal async Task RecordInstalledUpdateAsync()
    {
        try
        {
            if (await folder.ReadAsync(UsageUpdateReceipt, default) is not { Length: < 85 } bytes)
                return;
            var words = Encoding.UTF8.GetString(bytes.AsSpan()).Split(' ');
            if (lastUpdateOutcome == UpdateOutcome.Installed && words.Length == 3 && words[2] == Version &&
                Guid.TryParseExact(words[0], "D", out var install) && install == Reports.Usage.InstallNumber)
                await Reports.Usage.RecordAsync(UsageEvent.Update(UsageKind.UpdateInstalled, words[1], Version));
            if (lastUpdateOutcome != UpdateOutcome.Waiting)
                await ClearUsageUpdateAsync();
        }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException) { }
    }

    private async Task ClearUsageUpdateAsync()
    {
        try { await folder.DeleteAsync(UsageUpdateReceipt, default); }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException) { }
    }

    internal bool CanCheckUpdates => !SetupUpdating &&
        (TestMaster is null || WindowsReleaseSource.Fixture is not null || WindowsReleaseSource.LocalOrigin is not null);
    internal bool CanAutoCheckUpdates => !SetupUpdating && (TestMaster is null || WindowsReleaseSource.LocalOrigin is not null);

    internal void RefreshUpdateOutcome()
    {
        lastUpdateOutcome = UpdateInstaller.ReadOutcome();
        if (lastUpdateOutcome is UpdateOutcome.Failed or UpdateOutcome.Installed)
            Updates.RestoreInstallResult(lastUpdateOutcome == UpdateOutcome.Installed, Library.DispatchesCheckedAt);
    }

    internal async Task RefreshServersAsync(ServerScope scope, IProgress<ServerRefreshState> progress, CancellationToken cancellationToken)
    {
        Record(new(UsageKind.ServerListRefreshed, (int)scope));
        try
        {
            var library = Library;
            var next = await Task.Run(() => Browser.RefreshAsync(library, library.Cache, progress, cancellationToken, TestMaster, SaveAsync));
            await SaveAsync(next);

            Task SaveAsync(LauncherLibrary next) => UpdateLibraryAsync(current =>
                current.RememberRecentServerNames(library.Cache.Concat(next.Cache)) with
                {
                    Cache = next.Cache,
                    CachedAt = next.CachedAt,
                    SilentAddresses = ReferenceEquals(library.SilentAddresses, next.SilentAddresses)
                        ? current.SilentAddresses : next.SilentAddresses
                });
        }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException or System.Net.Sockets.SocketException)
        {
            ShowError(UsageProblem.ServerList);
            throw;
        }
    }

    internal Task ToggleFavoriteAsync(string address) => UpdateLibraryAsync(library => library with
    {
        Favorites = library.Favorites.Contains(address) ? library.Favorites.Remove(address) : library.Favorites.Add(address)
    });

    private async Task UpdateLibraryAsync(Func<LauncherLibrary, LauncherLibrary> update)
    {
        await libraryWrites.WaitAsync();
        try
        {
            var library = update(Library);
            await library.SaveAsync(folder);
            Library = library;
        }
        finally { libraryWrites.Release(); }
    }

    internal async Task UpdateSettingsAsync(GameSettings choice)
    {
        var before = Settings.Saved;
        Settings.Replace(choice);
        try
        {
            await Settings.FlushAsync();
            if (!choice.SendCrashReports)
                Reports.CancelCrash();
            foreach (var item in UsageEvent.Changed(before, Settings.Saved))
                Record(item);
        }
        catch
        {
            Settings.Replace(Settings.Saved);
            throw;
        }
    }

    private async ValueTask SaveIntroAsync() => await UpdateSettingsAsync(Settings.Working with { IntroFilmsPlayed = true });

    private async Task<SetupSession> CreateSetupAsync(string? remembered, bool hasKey, SetupStep step,
        bool wizard = false, bool review = false)
    {
        var (candidates, overlong) = await FindGameDataAsync(remembered);
        if (wizard)
            SetupCopies = candidates;
        bool reuseRemembered = review && SetupComplete && !string.IsNullOrEmpty(remembered) &&
            SetupDiscovery.InspectRemembered(files, remembered, WindowsGameDiscovery.SteamDownloadUnfinished).State == SetupDataState.Found;
        // Of several copies found, one whose archives are whole comes first.
        var whole = wizard && candidates.Length > 1
            ? await Task.Run(() => candidates.FirstOrDefault(copy => LookAtFiles(copy.DataPath) is { Damaged.IsEmpty: true })) : null;
        string? found = reuseRemembered ? remembered : (whole ?? candidates.FirstOrDefault())?.DataPath ?? overlong?.DataPath;
        string initialPath = SetupSession.InitialDataPath(found, remembered, SetupComplete);
        return new SetupSession(files, folder, credentials, initialPath, hasKey, canCancel: review, step: step,
            hasReportService: Reports.CrashAvailable && (review || (!Settings.Working.CrashReportsAsked && !SetupComplete)),
            hasUsageService: review ? Reports.Usage.Available : Reports.Usage.ShouldAsk && !SetupComplete,
            unfinishedSteam: WindowsGameDiscovery.SteamDownloadUnfinished, deferWrites: wizard, initialDataIsRemembered: reuseRemembered,
            look: wizard ? LookAtFiles : null, inOwnFolder: InOwnFolder);
    }

    /// <summary>In what an uninstall or an update moves: the launcher's folder for the player's files and the installed program.</summary>
    private bool InOwnFolder(string path)
    {
        string program = Path.TrimEndingDirectorySeparator(AppContext.BaseDirectory), install = Path.GetFullPath(Path.Join(program, ".."));
        return Uninstall.Leads(path, [HomePath, File.Exists(Path.Join(install, "unins000.exe")) ? install : program], WindowsFiles.RealPath);
    }

    /// <summary>Setup's quick look; null when the folder can't be read.</summary>
    private GameFilesLook? LookAtFiles(string path)
    {
        try { return GameFilesCheck.Look(files, path); }
        catch (GameFilesUnreadableException) { return null; }
    }

#if UPDATE_FIXTURES
    private sealed class ProbeCredentials(bool rejectServerWrites) : ISecretStore
    {
        private readonly Dictionary<string, string> values = new(StringComparer.Ordinal);

        public ValueTask<string?> ReadAsync(string name, CancellationToken cancellationToken)
        {
            cancellationToken.ThrowIfCancellationRequested();
            lock (values)
                return ValueTask.FromResult(values.GetValueOrDefault(name));
        }

        public ValueTask WriteAsync(string name, string? value, CancellationToken cancellationToken)
        {
            cancellationToken.ThrowIfCancellationRequested();
            if (rejectServerWrites && name != SetupSession.KeySecret)
                throw new IOException("Fixture refused to store the password.");
            lock (values)
            {
                if (value is null)
                    values.Remove(name);
                else
                    values[name] = value;
            }
            return ValueTask.CompletedTask;
        }
    }
#endif
}

/// <summary>Home's message about one game's graphics start, with the text Details… shows.</summary>
internal sealed record GraphicsStartNotice(GameProcessIdentity Process, GraphicsMessage Message, string Details);
