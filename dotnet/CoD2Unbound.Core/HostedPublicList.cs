using System.Collections.Concurrent;
using System.Collections.Immutable;
using System.Text;

namespace CoD2Unbound.Core;

public enum HostedLookupState { Looking, Seen, NotSeen, NoAnswer }

/// <summary>Where an address of a server holds, and what a screen reader calls the buttons that copy it and its code.
/// HostingPlace in launcher/Hosting.swift says the same.</summary>
public enum HostedPlace { Internet, Network, ThisComputer }

public static class HostedPlaceNames
{
    private static string Name(HostedPlace place) => place switch
    {
        HostedPlace.Internet => "the internet",
        HostedPlace.Network => "your network",
        _ => "this PC"
    };
    public static string CopyCode(this HostedPlace place, string code) => $"Copy the join code for {Name(place)}, {code}";
    public static string CopyAddress(this HostedPlace place, string address) => $"Copy the address on {Name(place)}, {address}";
}

/// <summary>
/// Whether a public server shows up in the public list. It proves that the list reached the server, not that everybody
/// can, and the words say no more than that. The list also shows which port the router gives the server, which can be
/// another one than its own. HostingLookup in launcher/Hosting.swift says the same.
/// </summary>
/// <param name="At">When the list was last asked.</param>
/// <param name="Address">The address on the internet, once known. Without one there is nothing to look for, and no code to give.</param>
public sealed record HostedLookup(HostedLookupState State = HostedLookupState.Looking, DateTimeOffset? At = null, string? Address = null)
{
    /// <summary>The page looks again this often, and a server that hasn't run this long yet may still be on its way in.</summary>
    public static readonly TimeSpan Interval = TimeSpan.FromMinutes(3);
    public const string NetworkTitle = "Only on your network";
    public const string NetworkDetail = "This server isn’t in the public list, so there is nothing to look up. To let friends in over the internet, choose The Internet under Who can join.";

    /// <summary>What the lists said. <paramref name="own"/> is this computer's address on the internet,
    /// <paramref name="others"/> the ports of its other servers, whose entries say nothing about this one.
    /// <paramref name="answered"/> is whether a list came whole.</summary>
    public static HostedLookup Result(string? own, int port, IReadOnlySet<int> others, IEnumerable<string> listed, bool answered,
        TimeSpan runningFor, DateTimeOffset at)
    {
        if (own is null)
            return new(HostedLookupState.NoAnswer, at);
        if (Find(own, port, others, listed) is { } found)
            return new(HostedLookupState.Seen, at, found);
        return answered
            ? new(runningFor < Interval ? HostedLookupState.Looking : HostedLookupState.NotSeen, at, Endpoint(own, port))
            : new(HostedLookupState.NoAnswer, at);
    }

    /// <summary>The entry of this server: its own port, or the one other port at this address that no other server here
    /// has. With several such ports the list doesn't say which is whose.</summary>
    public static string? Find(string own, int port, IReadOnlySet<int> others, IEnumerable<string> listed)
    {
        var ports = listed.Select(entry => entry.Split(':')).Where(parts => parts.Length == 2 && parts[0] == own)
            .Select(parts => WireParser.Integer(parts[1])).OfType<long>().Select(value => (int)value).ToHashSet();
        if (ports.Contains(port))
            return Endpoint(own, port);
        ports.ExceptWith(others);
        return ports.Count == 1 ? Endpoint(own, ports.Single()) : null;
    }

    /// <summary>The address in the list's answer to “getIp”, which comes in quotation marks and with a port. One that
    /// only a network of its own knows is no answer.</summary>
    public static string? OwnAddress(ReadOnlySpan<byte> packet)
    {
        if (packet.Length > 256 || !packet.StartsWith(WireParser.Marker))
            return null;
        string[] words = Encoding.UTF8.GetString(packet[4..]).Split([' ', '"', '\n', '\r', '\0'], StringSplitOptions.RemoveEmptyEntries);
        if (words is not ["getIpResponse", var answer])
            return null;
        string address = answer.Split(':')[0];
        return JoinCode.For(Endpoint(address, HostedServer.DefaultPort)) is null || JoinCode.IsPrivate(address) ? null : address;
    }

    public string Title(string time) => State switch
    {
        HostedLookupState.Looking => "Looking in the public list…",
        HostedLookupState.Seen => $"Seen in the public list at {time}",
        HostedLookupState.NotSeen => $"Not seen in the public list at {time}",
        _ => $"The public list didn’t answer at {time}"
    };

    public string Detail(int port) => State switch
    {
        HostedLookupState.Looking => "A server that has just started can take a few minutes to appear. Only the list is asked.",
        HostedLookupState.Seen => "The list reached your server. That doesn’t mean every friend can: ask one to try.",
        HostedLookupState.NotSeen => "Friends on the internet may not get in. Look at these first:",
        _ => FormattableString.Invariant($"That says nothing about your server. Your internet address and its code appear here when the list answers. Your router has to pass UDP port {port} to this PC.")
    };

    /// <summary>What a host can look at when the server isn't in the list. The first one has the guide's link.</summary>
    public static ImmutableArray<string> Steps(int port, string? local) =>
    [
        FormattableString.Invariant($"Your router has to pass UDP port {port} to this PC{(local is null ? "" : ", " + local)}."),
        "If Windows asks whether the server may use the network, choose Allow. Windows Firewall has to let it through.",
        "A server that has just started can take a few minutes to appear."
    ];

    private static string Endpoint(string host, int port) => FormattableString.Invariant($"{host}:{port}");
}

/// <summary>What the public list last said of each running public server. The page of a server asks for a look while it
/// is open; nothing is asked for a server that isn't public or isn't running.</summary>
/// <param name="lists">Stand-ins for the lists and for the one that says the own address, for tests.</param>
public sealed class HostedPublicList(ServerQueryClient query, TimeProvider clock, ImmutableArray<UdpEndpoint>? lists = null)
{
    private sealed record Entry(DateTimeOffset Since, HostedLookup Lookup);
    private readonly ConcurrentDictionary<string, Entry> entries = new(StringComparer.OrdinalIgnoreCase);
    private readonly ConcurrentDictionary<string, bool> busy = new(StringComparer.OrdinalIgnoreCase);
    // The ports that servers here had since the app started: the list keeps an entry for a while.
    private readonly ConcurrentDictionary<int, bool> usedPorts = new();

    public HostedLookup? For(string id) => entries.GetValueOrDefault(id)?.Lookup;
    public void Started(HostedServer server) => usedPorts[server.Port] = true;
    public void Forget(string id) => entries.TryRemove(id, out _);
    /// <summary>Look Again: the next look is due now.</summary>
    public void Again(string id)
    {
        if (entries.TryGetValue(id, out var entry))
            entries[id] = entry with { Lookup = new(Address: entry.Lookup.Address) };
    }

    /// <summary>One look when one is due. <paramref name="open"/> says whether the page is still open on the same run:
    /// once it isn't, nothing more is asked. <paramref name="changed"/> is called when there is something new to show.</summary>
    public async Task FollowAsync(HostedServer server, HostedRunState state, IEnumerable<int> otherPorts, Func<bool> open, Action changed)
    {
        if (server.Reach != HostedReach.Listed || state is not { Phase: HostedPhase.Running, Since: { } since } || !open())
            return;
        string id = server.Id;
        if (entries.TryGetValue(id, out var kept) && kept.Since == since && kept.Lookup.At is { } last && clock.GetUtcNow() - last < HostedLookup.Interval)
            return;
        if (!busy.TryAdd(id, true))
            return;
        try
        {
            string? own = await query.OwnAddressAsync(lists is { } first ? first[^1] : null);
            if (!open())
                return;
            // Known before the list is through: friends can have the code already.
            var shown = entries.TryGetValue(id, out var before) && before.Since == since ? before.Lookup : new HostedLookup();
            if (own is not null && shown.Address is null)
            {
                Keep(new(At: shown.At, Address: FormattableString.Invariant($"{own}:{server.Port}")));
                changed();
            }
            var (listed, answered) = own is null ? ([], false) : await query.ListedAsync(server.Engine, lists);
            if (!open())
                return;
            var now = clock.GetUtcNow();
            Keep(HostedLookup.Result(own, server.Port, otherPorts.Concat(usedPorts.Keys).ToHashSet(), listed, answered, now - since, now));
            changed();
        }
        finally { busy.TryRemove(id, out _); }

        void Keep(HostedLookup lookup) => entries[id] = new(since, lookup);
    }
}
