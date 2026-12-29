using System.Collections.Immutable;
using CoD2Unbound.Core;

namespace CoD2Unbound.Linux;

internal sealed record LinuxHostedView(string Id, string Name, GameEdition Engine, string Address,
    HostedRunState State, HostedDashboard Dashboard, string PhaseText, object Run, long Observation)
{
    internal int? PlayerCount => State.Status?.Players.Length;
    internal bool CanJoin => Dashboard.CanJoin;
    internal bool CanAdvance => State.Phase == HostedPhase.Running && State.Status is not null;
    internal bool CanStop => State.Phase is HostedPhase.Starting or HostedPhase.Running;
    internal string StopMessage => PlayerCount switch
    {
        null => "Player count unavailable. Anyone still playing will be disconnected.",
        0 => "Nobody is playing right now.",
        1 => "1 player will be disconnected.",
        int count => $"{count} players will be disconnected."
    };
}

/// <summary>Used on the desktop command queue. The caller owns polling and all server actions.</summary>
internal sealed class LinuxHostedDashboard(TimeProvider? timeProvider = null)
{
    // HostingSession.WatchAsync refreshes every three seconds. A paused or suspended view must
    // not keep offering a join or claiming an empty server after two missed refreshes.
    private static readonly TimeSpan Lifetime = TimeSpan.FromSeconds(6);
    private readonly TimeProvider clock = timeProvider ?? TimeProvider.System;
    private readonly Dictionary<string, Slot> slots = new(StringComparer.OrdinalIgnoreCase);
    private long sequence, pending, requestedAt, observed, observedAt;
    private sealed record Slot(object Run, HostedServer? Started, HostedRunState State);

    internal bool HasActive => slots.Values.Any(slot => Active(slot.State));

    private static bool Active(HostedRunState state) =>
        state.Phase is HostedPhase.Starting or HostedPhase.Running or HostedPhase.Stopping;

    // Dashboard settings are fixed at launch. Editing a saved definition applies to the next start.
    // The dashboard does not need passwords or a download URL.
    private static HostedServer DisplaySettings(HostedServer server) =>
        new(server.Id, server.Name, server.Engine, server.Reach, server.Players, "", "", server.Rules,
            server.GameType, server.FriendlyFire, server.MatchMode, server.Maps, server.Port)
        { Mod = server.Mod, AllowDownload = server.AllowDownload };

    internal void Started(HostedServer server, HostedRunState state)
    {
        pending = 0;
        slots[server.Id] = new(new object(), Active(state) ? DisplaySettings(server) : null,
            state with { ServerName = server.Name, Status = null });
    }

    internal void Stopping(string id)
    {
        pending = 0;
        if (slots.TryGetValue(id, out var slot) && Active(slot.State))
            slots[id] = slot with { State = slot.State with { Phase = HostedPhase.Stopping, Status = null } };
    }

    internal long BeginPoll()
    {
        requestedAt = clock.GetTimestamp();
        return pending = ++sequence;
    }

    // Only the most recently requested complete poll can replace the displayed snapshot.
    // Do not call with a cached snapshot from before PollAsync.
    internal bool Observe(long observation, ImmutableDictionary<string, HostedRunState> states)
    {
        if (observation == 0 || observation != pending) return false;
        pending = 0;
        observed = observation;
        observedAt = requestedAt;
        foreach (string missing in slots.Keys.Except(states.Keys, StringComparer.OrdinalIgnoreCase).ToArray())
            slots.Remove(missing);
        foreach (var (id, state) in states)
        {
            if (slots.TryGetValue(id, out var prior) && SameRun(prior.State, state))
                slots[id] = prior with { State = state };
            else slots[id] = new(new object(), null, state);
        }
        return true;
    }

    private static bool SameRun(HostedRunState before, HostedRunState after) =>
        Active(before) && Active(after) && (before.ServerName is null || after.ServerName is null ||
            before.ServerName == after.ServerName) &&
        (before.Phase == HostedPhase.Starting || after.Phase == HostedPhase.Stopping ||
            before.Phase == after.Phase && before.Since == after.Since);

    private bool Fresh => observed != 0 && clock.GetElapsedTime(observedAt) < Lifetime;

    private HostedRunState Visible(Slot slot) =>
        slot.State.Phase == HostedPhase.Running && Fresh ? slot.State : slot.State with { Status = null };

    internal LinuxHostedView View(HostedServer saved)
    {
        var slot = slots.GetValueOrDefault(saved.Id) ?? new Slot(new object(), null, new(HostedPhase.Stopped));
        var state = Visible(slot);
        var server = slot.Started ?? saved;
        var dashboard = HostedDashboard.From(server, state);
        if (state.Content is { IsEmpty: false } content && state.Status is { } status)
        {
            if (status.Map.Length != 0) dashboard = dashboard with { Map = content.MapTitle(status.Map) };
            if (HostingConfig.ActiveMod(server, content) is { } mod)
                dashboard = dashboard with { GameType = string.Join(" · ",
                    new[] { mod.GameTypeTitle(status.GameType), status.MatchInfo }.OfType<string>()) };
        }
        // An unrecognized run has no verified port or edition. Never use a later draft to join it.
        if (slot.Started is null) dashboard = dashboard with { CanJoin = false };
        string phase = state.Phase == HostedPhase.Running && state.Since is { } since
            ? $"Running for {Math.Max(0, (int)(clock.GetUtcNow() - since).TotalMinutes)} min"
            : state.Phase.ToString();
        return new(server.Id, QuakeColors.Plain(state.ServerName ?? server.Name), server.Engine,
            HostedJoinAddresses.From(server, [], loopbackOnly: true).ThisPc, state, dashboard, phase, slot.Run, observed);
    }

    // Confirm only after another complete observation. Missing status is distinct from zero players.
    internal bool ConfirmsStop(LinuxHostedView shown) =>
        shown.CanStop && pending == 0 && Fresh && observed > shown.Observation &&
        slots.TryGetValue(shown.Id, out var slot) && ReferenceEquals(slot.Run, shown.Run) &&
        slot.State.Phase == shown.State.Phase && Visible(slot).Status?.Players.Length == shown.PlayerCount;

    internal ImmutableArray<UpdateHostedServer> UpdateServers(IEnumerable<HostedServer> saved)
    {
        var order = saved.Select((server, index) => (server.Id, index))
            .ToDictionary(item => item.Id, item => item.index, StringComparer.OrdinalIgnoreCase);
        return UpdateHostedServer.FromHosting(slots.OrderBy(pair => order.GetValueOrDefault(pair.Key, int.MaxValue))
            .ThenBy(pair => pair.Key, StringComparer.Ordinal)
            .Select(pair => KeyValuePair.Create(pair.Key, Visible(pair.Value))));
    }
}
