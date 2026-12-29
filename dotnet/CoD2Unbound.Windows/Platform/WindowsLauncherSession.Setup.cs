using System.Collections.Immutable;
using CoD2Unbound.Core;

namespace CoD2Unbound.Windows.Platform;

internal sealed partial class WindowsLauncherSession
{
    private SetupSession? priorSetup;

    internal SetupCheck CheckThisPC(string? game)
    {
        try
        {
            var drive = new DriveInfo(Path.GetPathRoot(folder.Root)!);
            return SetupCheck.Inspect(OperatingSystem.IsWindowsVersionAtLeast(10, 0, 19041),
                WindowsHardware.Direct3DAvailable(), WindowsFiles.CanSave(folder.Root) && WindowsFiles.CanSave(HomePath),
                drive.AvailableFreeSpace, string.IsNullOrEmpty(game) || GameArchives.Required.Any(name => !files.IsRegularFile(game, name))
                    ? null : LookAtFiles(game), requireGame: game is not null);
        }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException or ArgumentException)
        {
            return new("Check that the drive for your files is connected.");
        }
    }

    internal bool ReviewingSetup => priorSetup is not null;
    internal bool SetupActive => !SetupComplete || ReviewingSetup;
    internal ImmutableArray<GameInstallation> SetupCopies { get; private set; } = [];
    private (string DataPath, (WindowsProfileDiscovery Found, string[] Searched) Result)? installedProfiles;
    private ConfigDialect PlayerDialect => Settings.Working.Engine == GameEdition.Cod2x ? ConfigDialect.Cod2x : ConfigDialect.Stock;

    internal async Task StartSetupAgainAsync()
    {
        RequireStopped();
        await Settings.FlushAsync();
        var review = await CreateSetupAsync(Setup.DataPath, Setup.HasStoredKey, SetupStep.Data, wizard: true, review: true);
        priorSetup = Setup;
        Setup = review;
    }

#if UPDATE_FIXTURES
    /// <summary>Fixture builds only: stands in for discovery so Setup's picture states can be drawn.</summary>
    internal void PreviewSetupCopies(ImmutableArray<GameInstallation> copies) => SetupCopies = copies;

#endif
    internal bool CancelSetup()
    {
        if (!Setup.Cancel() || priorSetup is not { } previous)
            return false;
        Setup = previous;
        priorSetup = null;
        _ = GameFiles.RefreshAsync(Setup.DataPath);
        return true;
    }

    /// <summary>Setup's Continue took the game folder: its files are checked while the player goes on.</summary>
    internal void AcceptSetupFolder() => GameFiles.Accept(Setup.DataPath);

    internal async Task<bool> CommitSetupAsync()
    {
        if (CheckThisPC(Setup.DataPath).Problem is { } problem)
            throw new IOException(problem);
        await using var lease = await WindowsGameSessionHost.OpenLeaseAsync(HomePath, ".launcher-start.lock", default);
        RequireStopped();
        if (!await Setup.ContinueAsync(applyReview: ApplyReviewAsync))
            return false;
        priorSetup = null;
        await FinishSetupAsync();
        installedProfiles = null;
        return true;
    }

    private async ValueTask ApplyReviewAsync()
    {
        if (Setup.Personalization is { } edit)
        {
            if (Setup.ReviewedConfig is null && edit.Name is { } name)
                await SaveNameUnderLaunchLeaseAsync(name, id: null);
            if (edit.Display != Settings.Working.Fullscreen)
                await UpdateSettingsAsync(Settings.Working with { Fullscreen = edit.Display });
        }
        if (Setup.CrashChoice is { } crash)
            await SetCrashAsync(crash);
        if (Setup.UsageChoice is { } usage)
            await SetUsageAsync(usage, UsageSource.Setup);
        if (Setup.ReviewedConfig is not null)
        {
            await using var lease = await WindowsGameSessionHost.OpenLeaseAsync(HomePath, "main/players/.studio.lock", default);
            RequireStopped();
            await Setup.ApplyReviewedConfigAsync(SetupProfileStore(lease));
        }
    }

    internal ConfigProfileStore SetupProfileStore(FileStream? lease = null) =>
        new(new WindowsConfigProfiles(HomePath, 0, lease), PlayerDialect, () => ClientIsRunning, hardware: WindowsHardware.Read);

    internal ValueTask<string?> ReadRawPlayerNameAsync() =>
        ConfigProfileStore.ReadPlayerNameAsync(gameFolder, PlayerDialect, preserveColors: true);

    internal async Task SavePlayerNameAsync(string id, string name)
    {
        await using var launch = await WindowsGameSessionHost.OpenLeaseAsync(HomePath, ".launcher-start.lock", default);
        await SaveNameUnderLaunchLeaseAsync(name, id);
    }

    private async Task SaveNameUnderLaunchLeaseAsync(string name, string? id)
    {
        await using var profile = await WindowsGameSessionHost.OpenLeaseAsync(HomePath, "main/players/.studio.lock", default);
        RequireStopped();
        var settings = Settings.Working;
        var dialect = PlayerDialect;
        await Task.Run(() =>
        {
            var profileFiles = new WindowsConfigProfiles(HomePath, 0, profile);
            var store = new ConfigProfileStore(profileFiles, dialect, () => ClientIsRunning);
            if (id is null)
            {
                if (store.ActiveSelection().ProfileId is null)
                    new ConfigStudioSession(profileFiles, dialect, () => ClientIsRunning, TimeProvider.System,
                        hardware: WindowsHardware.Read).MigrateLegacySettings(settings);
                id = store.ActiveSelection().ProfileId ?? throw new ConfigProfileException(ConfigProfileFailure.MissingProfile);
            }
            store.SavePlayerName(id, name);
        });
    }

    private void RequireStopped()
    {
        if (ClientIsRunning)
            throw new ConfigProfileException(ConfigProfileFailure.GameRunning);
    }

    private Task<(ImmutableArray<GameInstallation> Usable, GameInstallation? Overlong)> FindGameDataAsync(string? preferred) => Task.Run(async () =>
    {
        var installs = await discovery.DiscoverAsync(default);
        if (!string.IsNullOrEmpty(preferred) && !installs.Any(copy => SamePath(copy.DataPath, preferred)))
            installs = installs.Insert(0, new(preferred, []));
        var usable = SetupDiscovery.Complete(files, preferred, installs, WindowsGameDiscovery.SteamDownloadUnfinished);
        var overlong = usable.IsEmpty
            ? SetupDiscovery.FirstCompleteOverlongCopy(files, installs.OrderByDescending(copy => SamePath(copy.DataPath, preferred ?? "")),
                WindowsGameDiscovery.SteamDownloadUnfinished)
            : null;
        return (usable, overlong);
    });

    internal static bool SamePath(string left, string right) => string.Equals(left, right, StringComparison.OrdinalIgnoreCase);

    internal Task<(bool Installed, long? RoomNeeded)> SteamInstallRoomAsync() => Task.Run(WindowsGameDiscovery.SteamInstallRoom);

    internal Task<GameInstallation> WaitForSteamAsync(CancellationToken token) => Task.Run(() =>
        SetupDiscovery.WaitForSteamAsync(files, discovery.DiscoverAsync, TimeSpan.FromSeconds(2), token,
            WindowsGameDiscovery.SteamDownloadUnfinished), token);

    internal string? ReadDiscKeyForSetup() => Setup.Step == SetupStep.Key && FixtureHome() is null
        ? WindowsGameDiscovery.ReadDiscKey() : null;

    internal async Task<(WindowsProfileDiscovery Found, string[] Searched)> FindInstalledProfilesAsync(
        string? folder, CancellationToken token)
    {
        if (folder is not null)
            return await Task.Run(() => WindowsInstalledProfiles.Find(folder, [], token), token);

        string dataPath = Setup.DataPath;
        if (installedProfiles is { } saved && SamePath(saved.DataPath, dataPath))
            return saved.Result;

        try
        {
            var result = await Task.Run(async () => await discovery.DiscoverProfilesAsync(dataPath, token), token);
            installedProfiles = (dataPath, result);
            return result;
        }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException)
        {
            return (new([], false, 1), []);
        }
    }

    internal LaunchRecovery RecoverLaunch(GameEdition edition, string message) =>
        LaunchRecovery.Classify(Setup.DataPath,
            SetupDiscovery.InspectRemembered(files, Setup.DataPath, WindowsGameDiscovery.SteamDownloadUnfinished).State == SetupDataState.Found,
            HasClient(edition), message, GameArchives.Gone(files, Setup.DataPath));

    internal async Task<SetupDataChoice> RepairGameDataAsync(string path)
    {
        var change = await ChangeGameDataAsync();
        var choice = change.ChooseData(path, picked: true);
        if (choice.State == SetupDataState.Found && await change.ContinueAsync())
        {
            SetGameData(choice.Path);
            Record(new(UsageKind.SettingChanged, (int)UsageSetting.GameDataFolder));
        }
        return change.Data;
    }
}
