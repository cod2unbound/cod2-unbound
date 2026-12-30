using System.Collections.Immutable;
using System.Globalization;
using CoD2Unbound.Core;

namespace CoD2Unbound.Linux;

internal sealed record LinuxHomeServer(GameServer Server, string Name, string Detail, string? Played, ServerScope? Opens);
internal sealed record LinuxHomeActivity(string Lead, string Title, string Detail, string? ArtworkMap,
    GameProcessIdentity? Game, bool Quitting);
internal sealed record LinuxHomeMatch(string Id, string Map, string Title, string Played, string Ping, string Connection);
internal sealed record LinuxHomeNotice(string Message, string? JoinAgain = null);

internal sealed record LinuxHomeState(
    GameEdition Selected, ImmutableArray<GameEdition> Installed, string? LaunchProblem,
    LinuxHomeActivity Activity, ImmutableArray<LinuxHomeServer> Recent,
    string? ActiveLoadout, string Resolution, string Display, string? DataAttention, bool NeedsKey,
    MatchLibraryState MatchState, LinuxHomeMatch? LastMatch,
    ImmutableArray<NewsDispatch> News, ImmutableArray<NewsDispatch> AllNews, string NewsFoot,
    LinuxHomeNotice? Notice, UpdateInstalledNotice? Updated)
{
    internal bool CanLaunch => LaunchProblem is null;
    internal LinuxHomeServer? LastServer => Recent.FirstOrDefault();
}

/// <summary>One instance per launcher opening. The host supplies snapshots after
/// reconciliation and an updated clock reading refreshes the playing time.</summary>
internal sealed class LinuxHome(string version, TimeProvider? clock = null)
{
    private readonly TimeProvider time = clock ?? TimeProvider.System;
    private GameSessionState? dismissedExit;
    private string? dismissedVersion;

    internal void DismissExit(GameSessionState game) => dismissedExit = game;
    internal void DismissUpdate(UpdateInstalledNotice updated) => dismissedVersion = updated.Version;

    internal LinuxHomeState Read(GameSettings settings, IEnumerable<GameBinary> binaries, GameSessionState game,
        LauncherLibrary library, SetupDataState data, bool hasStoredKey, int damagedFiles = 0, MatchLibrary? matches = null,
        ConfigProfile? loadout = null, UpdateInstalledNotice? updated = null, LinuxGameRecovery? recovery = null)
    {
        var now = time.GetUtcNow();
        var zone = time.LocalTimeZone;
        var installed = binaries.Where(binary => binary.Role == EngineRole.Client)
            .Select(binary => binary.Edition).Distinct().ToImmutableArray();
        string? problem = game.Running ? "Call of Duty 2 is already running." :
            data != SetupDataState.Found ? "Choose a complete game data folder before launching." :
            !installed.Contains(settings.Engine) ? "The selected game version is missing. Choose an installed version." : null;
        string? attention = data != SetupDataState.Found ? "Game data not found" :
            damagedFiles > 0 ? GameFilesWords.Attention(damagedFiles) : null;
        var active = loadout is { IsActive: true } ? loadout : null;
        string display = settings.Fullscreen switch
        {
            "windowed" => "Windowed",
            "exclusive" => "Exclusive fullscreen",
            _ => "Borderless fullscreen"
        };
        var recent = library.Recent.Where(address => !string.IsNullOrEmpty(address) && ServerBrowser.TryAddress(address) is not null)
            .Take(3).Select(address => RecentServer(library, address, game.Running, now, zone)).ToImmutableArray();
        var matchState = settings.MatchSummariesEnabled ? matches?.State ?? MatchLibraryState.Empty : MatchLibraryState.Off;
        var lastMatch = matchState == MatchLibraryState.Ready && matches?.Matches.FirstOrDefault() is { } last
            ? Match(last, now, zone) : null;

        ImmutableArray<NewsDispatch> News(int count) =>
            NewsFeed.Home(version, library.Dispatches, library.News, library.NewsNext, count);
        var state = new LinuxHomeState(settings.Engine, installed, problem, Activity(game, library, recent.FirstOrDefault(), data, now), recent,
            active?.DisplayName, LauncherText.Resolution(active?.RequestedResolution ?? settings.Resolution), display,
            attention, !hasStoredKey, matchState, lastMatch, News(3), News(12),
            NewsFoot(library.DispatchesCheckedAt, now, zone), ExitNotice(game, library),
            updated?.Version == dismissedVersion ? null : updated);
        if (game.Running)
            dismissedExit = null;
        if (dismissedExit is { } previous && game.ShowsSame(previous) && game.LeftEarly == previous.LeftEarly)
            return state with { Notice = null };
        return recovery?.OnHome(game, state) ?? state;
    }

    private static LinuxHomeServer RecentServer(LauncherLibrary library, string address, bool running,
        DateTimeOffset now, TimeZoneInfo zone)
    {
        var server = ServerBrowser.SavedServer(library, address);
        bool listed = !server.Fields.IsEmpty;
        string?[] details = [KnownMap(server) is { } map ? MapCatalog.DisplayName(map) : null,
            server.GameType == "—" ? null : GameModes.Long(server.GameType),
            listed ? server.IsCod2x ? "CoD2x" : "Original 1.3" : null];
        string text = string.Join(" · ", details.OfType<string>());
        ServerScope? scope = listed ? ServerScope.All : library.SilentAddresses.Contains(address) ? ServerScope.Recent : null;
        return new(server, QuakeColors.Plain(server.Name),
            text.Length > 0 ? text : ServerBrowser.SavedServerStatus(library, server),
            library.Played.TryGetValue(address, out var date) ? MatchFacts.Played(date, now, zone, false) : null,
            running ? null : scope);
    }

    private static string? KnownMap(GameServer? server) =>
        server is null || server.Map == "Unknown" ? null : MapCatalog.Key(server.Map);

    private static LinuxHomeActivity Activity(GameSessionState game, LauncherLibrary library,
        LinuxHomeServer? last, SetupDataState data, DateTimeOffset now)
    {
        if (!game.Running)
            return new(last is null ? "Ready to play" : "Welcome back", "CoD2 Unbound",
                last is null ? "Launch opens the game menu. You can also pick a server here first." :
                    "Launch opens the game menu, where you can join, host or change your options.",
                data == SetupDataState.Found ? "mp_toujane" : null, null, false);

        var server = game.Activity?.ServerAddress is { } address ? ServerBrowser.SavedServer(library, address) : null;
        string? map = KnownMap(server);
        string lead = map is not null && MapCatalog.Region(map) is { } region ? $"In the field now · {region}" : "In the field now";
        string?[] details = [server is null ? null : QuakeColors.Plain(server.Name),
            server is not null && server.GameType != "—" ? GameModes.Long(server.GameType) : null,
            server is null && game.Activity?.DemoName is { } demo ? "Demo · " + Path.GetFileName(demo) : null,
            game.PlayingFor(now)];
        return new(lead, map is null ? "CoD2 Unbound" : MapCatalog.DisplayName(map),
            string.Join(" · ", details.OfType<string>()), map ?? KnownMap(last?.Server), game.ActiveGame, game.Quitting);
    }

    private static LinuxHomeMatch Match(MatchSummary match, DateTimeOffset now, TimeZoneInfo zone)
    {
        string played = MatchFacts.Duration(match.DurationSeconds).ToUpperInvariant();
        if (MatchFacts.Date(match.EndedAt) is { } date)
            played = MatchFacts.Played(date, now, zone, false) + " · " + played;
        var quality = MatchFacts.Connection(match.PacketsReceived > 0 ? 1 : 0, match.PacketLossPercent);
        return new(match.Id, match.Map, $"{MapCatalog.DisplayName(match.Map)} · {GameModes.Long(match.Mode)}", played,
            match.PingAverageMS is { } ping ? $"{ping:F0} ms" : "Not measured", MatchFacts.ConnectionText(quality));
    }

    private static string NewsFoot(DateTimeOffset? checkedAt, DateTimeOffset now, TimeZoneInfo zone)
    {
        if (checkedAt is not { } date)
            return "News appears after the first update check.";
        var local = TimeZoneInfo.ConvertTime(date, zone);
        string when = MatchFacts.Played(date, now, zone, false) switch
        {
            "TODAY" => "today",
            "YESTERDAY" => "yesterday",
            _ => "on " + local.ToString("d MMMM", CultureInfo.CurrentCulture)
        };
        return $"Checked {when} at {local.ToString("HH:mm", CultureInfo.InvariantCulture)}.";
    }

    private static LinuxHomeNotice? ExitNotice(GameSessionState game, LauncherLibrary library)
    {
        if (game.Running)
            return null;
        if (game.LastExit is { Unexpected: true })
            return new("The game closed unexpectedly. Your settings and loadouts are safe.");
        if (game.LeftEarly is not { } address || ServerBrowser.TryAddress(address) is null)
            return null;
        string name = QuakeColors.Plain(ServerBrowser.SavedServer(library, address).Name);
        return new(GameExit.LeftEarlyNotice(name), address);
    }
}
