using System.Collections.Immutable;
using CoD2Unbound.Core;

namespace CoD2Unbound.Linux.Tests;

internal static class HostedDashboardCases
{
    private sealed class Clock : TimeProvider
    {
        internal TimeSpan Elapsed;
        public override long TimestampFrequency => TimeSpan.TicksPerSecond;
        public override long GetTimestamp() => Elapsed.Ticks;
        public override DateTimeOffset GetUtcNow() => DateTimeOffset.UnixEpoch + Elapsed;
    }

    internal static Task RunAsync()
    {
        var clock = new Clock();
        var board = new LinuxHostedDashboard(clock);
        var server = new HostedServer("one", "^2Practice", GameEdition.Original, HostedReach.Network, 2, "", "",
            HostedRules.Public, "sd", false, "", ["mp_toujane"], 28965);
        var second = server with { Id = "two", Name = "Other", Port = 28966 };
        var firstSeen = DateTimeOffset.UnixEpoch.AddMinutes(-4);
        var full = HostedStatus.Parse("statusResponse\n\\mapname\\mp_toujane_fix\\g_gametype\\sd\\sv_maxclients\\2\\_match_round\\Round 1\n" +
            "4 13 \"Scout\"\n2 8 \"Rifle\"\n") ?? throw new InvalidDataException("Synthetic status");
        var one = full with { Players = [full.Players[0]] };
        var empty = full with { Players = [] };
        HostedRunState Run(HostedStatus? status) => new(HostedPhase.Running, status, firstSeen) { ServerName = server.Name };
        var started = new HostedRunState(HostedPhase.Starting) { ServerName = server.Name };
        var other = new HostedRunState(HostedPhase.Starting) { ServerName = second.Name };
        ImmutableDictionary<string, HostedRunState> States(HostedRunState state) =>
            ImmutableDictionary<string, HostedRunState>.Empty.Add(server.Id, state).Add(second.Id, other);
        void Poll(HostedRunState state) => Check(board.Observe(board.BeginPoll(), States(state)), "Current observation");
        LinuxHostedView View() => board.View(server);

        Check(!board.HasActive && !View().CanStop, "Stopped before launch");
        board.Started(server, started);
        board.Started(second, other);
        var startView = View();
        Check(board.HasActive && startView.CanStop && !startView.CanJoin && !startView.CanAdvance &&
            startView.PlayerCount is null, "Starting without status");
        Poll(Run(full));
        var active = View();
        Check(active.Name == "Practice" && active.PhaseText == "Running for 4 min" && active.Address == "127.0.0.1:28965" &&
            active.Dashboard is { Map: "Toujane", GameType: "Search & Destroy · Round 1", PlayerCount: "2 / 2", IsFull: true } &&
            !active.CanJoin && active.CanAdvance && active.StopMessage.StartsWith("2 players", StringComparison.Ordinal),
            "Full server, custom match text and loopback address");
        Check(!board.ConfirmsStop(startView) && !board.ConfirmsStop(active), "A stop needs a new, matching observation");
        var edited = board.View(server with { Name = "Next game", Engine = GameEdition.Cod2x, Port = 29400 });
        Check(edited.Engine == GameEdition.Original && edited.Address == active.Address && edited.Name == active.Name,
            "Active settings remain as started");
        var updates = board.UpdateServers([second, server]);
        Check(updates is [{ Id: "two", Players: null }, { Id: "one", Players: 2 }],
            "Saved hosting order and unknown player count for an update");

        long early = board.BeginPoll();
        long latest = board.BeginPoll();
        Check(board.Observe(latest, States(Run(one))) && !board.Observe(early, States(Run(full))) &&
            !board.Observe(latest, States(Run(empty))), "Ignore late and replayed observations");
        var occupied = View();
        Check(occupied.CanJoin && occupied.PlayerCount == 1 && occupied.StopMessage.StartsWith("1 player ", StringComparison.Ordinal)
            && !board.ConfirmsStop(active), "Changed player count requires a fresh decision");
        Poll(Run(one));
        Check(board.ConfirmsStop(occupied), "Matching fresh observation");
        Poll(Run(null));
        var unanswered = View();
        Check(!unanswered.CanJoin && !unanswered.CanAdvance && unanswered.Dashboard.Players.IsEmpty &&
            unanswered.PlayerCount is null && unanswered.StopMessage.Contains("unavailable") && !board.ConfirmsStop(occupied),
            "No reply clears roster, join and count");
        Poll(Run(empty));
        var clear = View();
        Check(clear.CanJoin && clear.PlayerCount == 0 && !board.ConfirmsStop(unanswered), "No reply differs from zero");
        clock.Elapsed += TimeSpan.FromSeconds(7);
        Check(!View().CanJoin && View().PlayerCount is null && board.UpdateServers([server])[0].Players is null,
            "Expired observations no longer claim empty servers");

        Poll(Run(one));
        var stopping = View();
        long stale = board.BeginPoll();
        board.Stopping(server.Id);
        Check(!board.Observe(stale, States(Run(one))) && !View().CanStop && View().PlayerCount is null &&
            board.UpdateServers([server])[0].Players is null, "Stopping clears counts and invalidates outstanding status");
        other = new(HostedPhase.Stopped);
        Poll(new HostedRunState(HostedPhase.Stopped, one) { ServerName = server.Name });
        Check(!board.HasActive && !View().CanJoin && View().Dashboard.Players.IsEmpty &&
            board.UpdateServers([server]).IsEmpty && !board.ConfirmsStop(stopping), "Stopped has no roster or update warning");

        server = server with { Mod = "practice", Engine = GameEdition.Cod2x };
        var mod = new HostedFile(HostedFileKind.Mod, server.Mod, [], ["mp_custom"], [], 0, 0)
        {
            GameTypes = ["rounds"],
            Names = ImmutableDictionary<string, string>.Empty.Add("mp_custom", "Sand Bluff").Add("rounds", "Round Play")
        };
        board.Started(server, started);
        Poll(Run(one with { Map = "mp_custom", GameType = "rounds" }) with { Content = new([mod]) });
        var custom = View();
        Check(custom.Dashboard.Map == "Sand Bluff" && custom.Dashboard.GameType == "Round Play · Round 1"
            && !board.ConfirmsStop(stopping), "Custom titles and restart even with identical timestamps");
        Poll(Run(one) with { Since = clock.GetUtcNow() });
        Check(!board.ConfirmsStop(custom) && !View().CanJoin, "Unrecognized replacement cannot inherit the prior run’s endpoint");
        Check(board.Observe(board.BeginPoll(), ImmutableDictionary<string, HostedRunState>.Empty) &&
            !board.HasActive && View().State.Phase == HostedPhase.Stopped, "Missing slot removed");
        Console.WriteLine("PASS Linux hosted dashboard capacity, status expiry, stop review, restart and update player counts");
        return Task.CompletedTask;
    }

    private static void Check(bool success, string scenario)
    {
        if (!success) throw new InvalidOperationException("Linux hosted dashboard failed for " + scenario);
    }
}
