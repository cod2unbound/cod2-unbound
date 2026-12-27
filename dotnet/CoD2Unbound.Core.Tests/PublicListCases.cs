using System.Collections.Immutable;
using System.Text;
using System.Text.Json;

namespace CoD2Unbound.Core.Tests;

internal static partial class Program
{
    private static void PublicListCases(JsonElement root)
    {
        foreach (var row in root.GetProperty("looks").EnumerateArray())
            Check($"Swift reading of the public list: {row.String("state")}", () =>
            {
                int port = row.Int("port");
                var found = HostedLookup.Result(row.String("own"), port,
                    row.GetProperty("others").EnumerateArray().Select(item => item.GetInt32()).ToHashSet(), Texts(row.GetProperty("listed")),
                    row.GetProperty("answered").GetBoolean(), TimeSpan.FromSeconds(row.Int("seconds")), DateTimeOffset.UnixEpoch);
                Equal(row.String("state"), JsonNamingPolicy.CamelCase.ConvertName(found.State.ToString()));
                Equal(row.String("address"), found.Address);
                Equal(row.String("title"), found.Title("20:14"));
                Equal(row.String("detail"), found.Detail(port).Replace("this PC", "this computer", StringComparison.Ordinal));
            });
        foreach (var row in root.GetProperty("answers").EnumerateArray())
            Check("Swift reading of the own address", () =>
                Equal(row.String("address"), HostedLookup.OwnAddress([.. WireParser.Marker, .. Encoding.UTF8.GetBytes(row.String("packet")!)])));
        Check("a server on the network only says so on both", () =>
            Sequence(Texts(root.GetProperty("network")), [HostedLookup.NetworkTitle, HostedLookup.NetworkDetail]));
        Check("the copy buttons have the same names on both", () => Sequence(Texts(root.GetProperty("copies")),
            new[] { HostedPlace.Internet, HostedPlace.Network }.SelectMany(place => new[] { place.CopyCode("7K2F-9QXM"), place.CopyAddress("203.0.113.24:28960") })));
        Check("the public list is asked only for a running public server whose page is open", () =>
        {
            var udp = new ListUdp();
            var clock = new ManualClock();
            clock.Advance(3600);
            var list = new HostedPublicList(new ServerQueryClient(udp), clock);
            var server = HostedServer.New("one") with { Reach = HostedReach.Listed, Port = 28960 };
            var running = new HostedRunState(HostedPhase.Running, Since: clock.GetUtcNow().AddMinutes(-9));
            int shown = 0;
            string[] Look(HostedServer one, HostedRunState state, bool open = true)
            {
                udp.Asked.Clear();
                list.FollowAsync(one, state, [28961], () => open, () => shown++).GetAwaiter().GetResult();
                return [.. udp.Asked.Order(StringComparer.Ordinal)];
            }

            Equal(0, Look(server with { Reach = HostedReach.Network }, running).Length);
            Equal(0, Look(server, new(HostedPhase.Starting)).Length);
            Equal(0, Look(server, new(HostedPhase.Stopped)).Length);
            Equal(0, Look(server, running, open: false).Length);
            Equal(null, list.For("one"));

            udp.Own = "203.0.113.24";
            udp.Listed = [203, 0, 113, 24, 28960 >> 8, 28960 & 255];
            string[] all = ["cod2master.activision.com getservers 118 full empty", "cod2master.activision.com getservers 120 full empty",
                "master.cod2x.me getIp", "master.cod2x.me getservers 118 full empty", "master.cod2x.me getservers 120 full empty"];
            Sequence(all, Look(server, running));
            Equal(HostedLookupState.Seen, list.For("one")!.State);
            Equal("203.0.113.24:28960", list.For("one")!.Address);
            Equal(2, shown);
            clock.Advance(179);
            Equal(0, Look(server, running).Length);
            clock.Advance(1);
            udp.Listed = [];
            Sequence(all, Look(server, running));
            Equal(HostedLookupState.NotSeen, list.For("one")!.State);
            list.Again("one");
            Equal(new HostedLookup(Address: "203.0.113.24:28960"), list.For("one"));
            udp.Own = null;
            Sequence(["master.cod2x.me getIp"], Look(server, running));
            Equal(HostedLookupState.NoAnswer, list.For("one")!.State);
            Equal(null, list.For("one")!.Address);

            // A new run starts over, and the original edition has one list.
            udp.Own = "203.0.113.24";
            var restarted = running with { Since = clock.GetUtcNow() };
            Sequence(["cod2master.activision.com getservers 118 full empty", "master.cod2x.me getIp"], Look(server with { Engine = GameEdition.Original }, restarted));
            Equal(HostedLookupState.Looking, list.For("one")!.State);
            list.Forget("one");
            Equal(null, list.For("one"));

            // A page closed while the first answer is on its way asks no further.
            bool page = true;
            udp.Asked.Clear();
            udp.Answering = () => page = false;
            list.FollowAsync(server, running, [], () => page, () => throw new InvalidOperationException("nothing to show")).GetAwaiter().GetResult();
            Sequence(["master.cod2x.me getIp"], udp.Asked);
            Equal(null, list.For("one"));
        });
    }

    /// Stands in for every list there is: nothing leaves this process, and each question is kept.
    private sealed class ListUdp : IUdpTransport
    {
        public List<string> Asked { get; } = [];
        public string? Own { get; set; }
        public ImmutableArray<byte> Listed { get; set; } = [];
        public Action? Answering { get; set; }

        public Task<UdpReplies> ExchangeAsync(UdpExchange exchange, CancellationToken cancellationToken)
        {
            string command = Encoding.UTF8.GetString(exchange.Request.AsSpan()[4..]);
            Equal(20710, exchange.Endpoint.Port);
            Asked.Add($"{exchange.Endpoint.Host} {command}");
            Answering?.Invoke();
            if (command == "getIp")
                return Task.FromResult(new UdpReplies(Own is null ? [] : [[.. WireParser.Marker, .. Encoding.UTF8.GetBytes($"getIpResponse \"{Own}:41000\"")]]));
            return Task.FromResult(new UdpReplies([[.. WireParser.Marker, .. "getserversResponse\n\0"u8,
                .. Listed.IsEmpty ? Listed : Listed.Insert(0, 92), .. "\\EOT\0\0\0"u8]]));
        }
    }
}
