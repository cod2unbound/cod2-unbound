using System.Collections.Immutable;
using CoD2Unbound.Core;

namespace CoD2Unbound.Linux.Tests;

internal static class HomeCases
{
    private const string First = "127.0.0.1:28960", Silent = "127.0.0.1:28961", Typed = "127.0.0.1:28962";

    internal static void Run()
    {
        var clock = new LocalClock();
        var now = clock.GetUtcNow();
        var home = new LinuxHome("0.7.0", clock);
        var settings = new GameSettings();
        GameBinary[] binaries = [new(GameEdition.Original, EngineRole.Client, "/fixture/original"),
            new(GameEdition.Cod2x, EngineRole.Dedicated, "/fixture/server")];
        var idle = new GameSessionState(null, [], null);
        var library = new LauncherLibrary();
        var first = home.Read(settings, binaries, idle, library, SetupDataState.Found, hasStoredKey: false);
        Check(first is { Installed: [GameEdition.Original], CanLaunch: false, NeedsKey: true, LastServer: null } &&
            first.Activity.Lead == "Ready to play", "A dedicated server cannot launch as a client");
        Check(first.News is [{ Version: "0.7.0", Destination: NewsDestination.Updates }] &&
            first.NewsFoot.Contains("first update check", StringComparison.Ordinal), "Built-in news before a check");
        settings = settings with { Engine = GameEdition.Original };
        var missing = home.Read(settings, binaries, idle, library, SetupDataState.Missing, true, damagedFiles: 3);
        Check(!missing.CanLaunch && missing.DataAttention == "Game data not found" && missing.Activity.ArtworkMap is null,
            "Missing folder takes precedence over an old check");

        var listed = new GameServer(First, ImmutableDictionary<string, string>.Empty
            .Add("sv_hostname", "^2Orchard").Add("g_gametype", "sd").Add("mapname", "mp_toujane"), 42, []);
        library = library.Joined("127.0.0.1:28963", now.AddDays(-4)).Joined(Typed, now.AddDays(-3))
            .Joined(Silent, now.AddHours(-2)).Joined(First, now).RecordReply(listed).RecordMissingReply(Silent) with
        {
            RecentServerNames = ImmutableDictionary<string, string>.Empty.Add(Silent, "^4Remembered"),
            Dispatches = [new("08 MAR", "Release", "", null, now.AddHours(-8), "0.7.0")],
            News = [new("09 MAR", "Loadouts", "", Date: now, Open: "configs"),
                new("07 MAR", "Archive", "", "https://example.invalid/", now.AddDays(-2))],
            NewsNext = new("NEXT", "Next", ""),
            DispatchesCheckedAt = now.AddMinutes(-5)
        };
        var active = new ConfigProfile("main", "Main", true) { RequestedResolution = "1280x720" };
        var page = home.Read(settings, binaries, idle, library, SetupDataState.Found, false, 1, loadout: active);
        Check(page.CanLaunch && page.NeedsKey && page.DataAttention == GameFilesWords.Attention(1) &&
            page.Resolution == "1280 × 720" && page.ActiveLoadout == "Main", "Loadout size and nonblocking attention");
        Check(page.Recent is [
            { Name: "Orchard", Played: "TODAY", Opens: ServerScope.All, Detail: "Toujane · Search & Destroy · Original 1.3" },
            { Name: "Remembered", Played: "YESTERDAY", Opens: ServerScope.Recent, Detail: "Didn’t answer" },
            { Opens: null, Detail: "Joined by address" }] && page.LastServer?.Server.Address == First,
            "Three recent servers, local day boundary and row actions");
        Check(page.News is [{ Destination: NewsDestination.Configs }, { Title: "Release" }, { Stamp: "NEXT" }] &&
            page.AllNews.Length == 4 && page.AllNews[2].Destination == NewsDestination.None &&
            page.NewsFoot == "Checked today at 00:25.", "Cached feed order, safe links and local time");

        var client = new GameProcessIdentity(1, now.AddMinutes(-75));
        var running = new GameSessionState(client.CreatedAt, [client], null, Activity: new(client, First, null));
        page = home.Read(settings, binaries, running, library, SetupDataState.Found, true);
        Check(!page.CanLaunch && page.Activity.Title == "Toujane" && page.Activity.Lead.Contains("NORTH AFRICA",
            StringComparison.Ordinal) && page.Activity.Detail == "Orchard · Search & Destroy · Playing for 1 h 15 min" &&
            page.Recent.All(row => row.Opens is null), "Playing a match");
        page = home.Read(settings, binaries, running with { Activity = new(client, null, "/fixture/round.dm_1"), Quitting = true },
            library, SetupDataState.Found, true);
        Check(page.Activity.Quitting && page.Activity.Detail == "Demo · round.dm_1 · Playing for 1 h 15 min",
            "Closing while playing a recording");

        var early = idle with { LastExit = new(false, null), LeftEarly = First };
        var updated = new UpdateInstalledNotice("0.7.0", "0.6.0").WithStopped(["^2Practice"]);
        page = home.Read(settings, binaries, early, library, SetupDataState.Found, true, updated: updated);
        Check(page.Notice?.JoinAgain == First && page.Updated?.StoppedServerNames.Single() == "Practice",
            "Early exit retry and post-update notice");
        home.DismissExit(early);
        home.DismissUpdate(updated);
        page = home.Read(settings, binaries, early, library, SetupDataState.Found, true, updated: updated);
        Check(page.Notice is null && page.Updated is null, "Dismissal survives redraw");
        var crash = idle with { LastExit = new(true, null), ExitedClient = (client, now, 2) };
        Check(home.Read(settings, binaries, crash, library, SetupDataState.Found, true).Notice is { JoinAgain: null },
            "A different exit is still shown");
        home.DismissExit(crash);
        Check(home.Read(settings, binaries, crash with { ExitedClient = (client, now.AddMinutes(1), 2) },
            library, SetupDataState.Found, true).Notice is not null, "An identical later failure has its own notice");

        var last = new MatchSummary
        {
            SchemaVersion = 1, EndedAt = "2026-03-08T22:15:00Z", EndReason = "round", Map = "mp_carentan",
            Mode = "ctf", DurationSeconds = 120, ServerAddress = First, RuleHints = ImmutableDictionary<string, string>.Empty,
            FrameCount = 0, CapSampleFrames = 0, CapFPS = 0, PingSamples = 1, PingAverageMS = 27, PingMaximumMS = 27,
            PacketsReceived = 98, PacketsLost = 2, PacketLossPercent = 2, SnapshotsReceived = 1
        };
        var history = MatchLibrary.Load(true, () => [last with { Map = "mp_toujane" }, last]);
        page = home.Read(settings, binaries, idle, library, SetupDataState.Found, true, matches: history);
        Check(page.LastMatch is { Title: "Carentan · Capture the Flag", Played: "TODAY · 2 MIN", Ping: "27 ms",
            Connection: "Some dips" }, "Newest match summary");
        page = home.Read(settings with { MatchSummariesEnabled = false }, binaries, idle, library,
            SetupDataState.Found, true, matches: history);
        Check(page.LastMatch is null && page.MatchState == MatchLibraryState.Off, "Disabled summaries stay hidden");
        Console.WriteLine("PASS: Linux Home activity, recent servers, matches, cached news and notice dismissals");
    }

    private sealed class LocalClock : TimeProvider
    {
        public override DateTimeOffset GetUtcNow() => new(2026, 3, 8, 22, 30, 0, TimeSpan.Zero);
        public override TimeZoneInfo LocalTimeZone { get; } =
            TimeZoneInfo.CreateCustomTimeZone("Fixture", TimeSpan.FromHours(2), "Fixture", "Fixture");
    }

    private static void Check(bool success, string scenario)
    {
        if (!success)
            throw new InvalidOperationException($"Linux Home failed: {scenario}");
    }
}
