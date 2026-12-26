using System.Collections.Immutable;
using System.Text;

namespace CoD2Unbound.Core;

public readonly record struct UdpEndpoint(string Host, int Port);
public sealed record UdpExchange(UdpEndpoint Endpoint, ImmutableArray<byte> Request, TimeSpan SetupTimeout,
    TimeSpan ResponseTimeout, int ResponseLimit, int MaxPacketBytes)
{
    /// <summary>For a reply of several packets: gets each as it arrives and says how much longer without
    /// another one means the reply is complete. The response timeout still ends it.</summary>
    public Func<ImmutableArray<byte>, TimeSpan>? Quiet { get; init; }
}
public sealed record UdpReplies(ImmutableArray<ImmutableArray<byte>> Packets, TimeSpan? FirstRoundTrip = null);

public interface IUdpTransport
{
    // Use connected UDP, a separate setup deadline and a reply timer starting at send.
    // Call the exchange's Quiet, when it has one, with each packet as it arrives.
    // Timeout/socket failure returns packets already received. Cancellation may throw.
    Task<UdpReplies> ExchangeAsync(UdpExchange exchange, CancellationToken cancellationToken);
}

public sealed class ServerQueryClient(IUdpTransport transport, TimeProvider? time = null, Func<Guid>? newChallenge = null)
{
    private readonly TimeProvider clock = time ?? TimeProvider.System;
    private readonly Func<Guid> challengeFactory = newChallenge ?? Guid.NewGuid;
    private static readonly ImmutableArray<UdpEndpoint> Masters =
        [new("cod2master.activision.com", 20710), new("master.cod2x.me", 20710)];

    public async Task<ImmutableArray<string>> MasterAddressesAsync(CancellationToken cancellationToken = default) =>
        await MasterAddressesAsync(Masters, cancellationToken).ConfigureAwait(false);

    /// <summary>A master sends its list as a burst of packets. <paramref name="found"/> gets each packet's servers
    /// as it arrives, from any master and on any thread. After the packet with the end marker only a late one can
    /// still come; without a marker a longer silence ends the list.</summary>
    public async Task<ImmutableArray<string>> MasterAddressesAsync(IEnumerable<UdpEndpoint>? endpoints,
        CancellationToken cancellationToken = default, Action<ImmutableArray<string>>? found = null)
    {
        int[] protocols = [118, 120];
        var requests = (endpoints ?? Masters).SelectMany(endpoint => protocols.Select(protocol =>
            ExchangeAsync(endpoint, FormattableString.Invariant($"getservers {protocol} full empty"), 1500, 64, cancellationToken, packet =>
            {
                found?.Invoke(WireParser.Master(packet.AsSpan()));
                return TimeSpan.FromMilliseconds(WireParser.MasterEnds(packet.AsSpan()) ? 250 : 500);
            })));
        var replies = await Task.WhenAll(requests).ConfigureAwait(false);
        return [.. replies.SelectMany(reply => reply.Packets).SelectMany(packet => WireParser.Master(packet.AsSpan()))
            .Distinct(StringComparer.Ordinal).Order(StringComparer.Ordinal).Take(2048)];
    }

    /// <summary>This computer's address on the internet as the CoD2x list sees it: the question a public CoD2x server
    /// asks it.</summary>
    public async Task<string?> OwnAddressAsync(UdpEndpoint? list = null, CancellationToken cancellationToken = default)
    {
        var replies = await ExchangeAsync(list ?? Masters[1], "getIp", 1500, 1, cancellationToken);
        return replies.Packets.Select(packet => HostedLookup.OwnAddress(packet.AsSpan())).FirstOrDefault(address => address is not null);
    }

    /// <summary>The lists a public server of this edition reports to. The original game knows Activision's alone.</summary>
    public static ImmutableArray<UdpEndpoint> Lists(GameEdition edition) => edition == GameEdition.Cod2x ? Masters : [Masters[0]];

    /// <summary>Everything in those lists now, and whether one of them came whole: only then a missing server is missing.</summary>
    public async Task<(ImmutableArray<string> Addresses, bool Answered)> ListedAsync(GameEdition edition,
        ImmutableArray<UdpEndpoint>? lists = null, CancellationToken cancellationToken = default)
    {
        int[] protocols = edition == GameEdition.Cod2x ? [118, 120] : [118];
        var answers = await Task.WhenAll((lists ?? Lists(edition)).Select(list => Task.WhenAll(protocols.Select(protocol =>
            ExchangeAsync(list, FormattableString.Invariant($"getservers {protocol} full empty"), 1500, 64, cancellationToken,
                packet => TimeSpan.FromMilliseconds(WireParser.MasterEnds(packet.AsSpan()) ? 250 : 500))))));
        return ([.. answers.SelectMany(list => list).SelectMany(reply => reply.Packets).SelectMany(packet => WireParser.Master(packet.AsSpan())).Distinct()],
            answers.Any(list => list.All(reply => reply.Packets.Any(packet => WireParser.MasterEnds(packet.AsSpan())))));
    }

    public async Task<GameServer?> ServerAsync(string address, CancellationToken cancellationToken = default)
    {
        LaunchLink link;
        try { link = LaunchLink.Direct(address); }
        catch (FormatException) { return null; }

        int colon = link.Address.IndexOf(':');
        var endpoint = colon < 0
            ? new UdpEndpoint(link.Address, LaunchLink.DefaultPort)
            : new UdpEndpoint(link.Address[..colon], (int)(WireParser.Integer(link.Address[(colon + 1)..]) ?? LaunchLink.DefaultPort));
        string challenge = challengeFactory().ToString().ToUpperInvariant()[..12];
        // Both questions go out together and wait equally long for their answers.
        var replies = await Task.WhenAll(ExchangeAsync(endpoint, $"getstatus {challenge}", 650, 1, cancellationToken),
            ExchangeAsync(endpoint, $"getinfo {challenge}", 650, 1, cancellationToken)).ConfigureAwait(false);
        var status = Parse(replies[0], address);
        var info = Parse(replies[1], address);
        if (info is null)
            return status;
        return status?.MergeInfo(info) ?? info with { ObservedAt = null };
    }

    private GameServer? Parse(UdpReplies replies, string address)
    {
        int ping = (int)(replies.FirstRoundTrip?.TotalMilliseconds ?? 0);
        foreach (var packet in replies.Packets)
        {
            try { return WireParser.Status(packet.AsSpan(), address, ping, clock.GetUtcNow()); }
            catch (WireResponseException) { }
        }
        return null;
    }

    private Task<UdpReplies> ExchangeAsync(UdpEndpoint endpoint, string command, int milliseconds, int limit,
        CancellationToken cancellationToken, Func<ImmutableArray<byte>, TimeSpan>? quiet = null)
    {
        cancellationToken.ThrowIfCancellationRequested();
        ImmutableArray<byte> request = [.. WireParser.Marker, .. Encoding.UTF8.GetBytes(command)];
        return transport.ExchangeAsync(new(endpoint, request, TimeSpan.FromSeconds(2), TimeSpan.FromMilliseconds(milliseconds),
            limit, WireParser.MaxPacketBytes) { Quiet = quiet }, cancellationToken);
    }
}
