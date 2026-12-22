using System.Collections.Concurrent;
using System.Collections.Immutable;
using System.Diagnostics;
using System.Net;
using System.Net.Sockets;
using System.Text;
using System.Text.Json;
using CoD2Unbound.Windows.Platform;

namespace CoD2Unbound.Core.Tests;

internal static partial class Program
{
    private static void ServerRefreshCases()
    {
        Check("Public refresh remembers unusable replies across relaunch and queries saved and hidden servers",
            () => RememberedRefreshOrder().GetAwaiter().GetResult());
        Check("Cancelled and masterless refreshes preserve the last completed public result",
            () => IncompleteRefreshOrder().GetAwaiter().GetResult());
        Check("Favorites retains unanswered addresses across refresh, relaunch, reply and removal",
            () => SavedFavorites().GetAwaiter().GetResult());
        Check("Recent retains an unanswered server's name across refresh, relaunch and reply",
            () => SavedRecent().GetAwaiter().GetResult());
        Check("Saved servers without a reply sort last by players and by ping in both directions", RowsWithoutReplySortLast);
        Check("Refreshing one server records a missing reply and clears it when the server answers", SingleRefreshOutcome);
        Check("Old and malformed library data starts with no silent addresses", () =>
        {
            foreach (string field in new[] { "", ",\"silentAddresses\":null", ",\"silentAddresses\":42",
                ",\"silentAddresses\":[\"127.0.0.1:12345\",null]" })
            {
                var library = LauncherLibrary.Read(Encoding.UTF8.GetBytes(
                    "{\"favorites\":[\"127.0.0.1:12345\"]" + field + "}"));
                Sequence(["127.0.0.1:12345"], library.Favorites);
                Sequence(Array.Empty<string>(), SavedSilentAddresses(library));
            }
        });
        Check("24 loopback servers deliver the last usable reply earlier with the same query budget and spacing",
            () => RefreshTiming().GetAwaiter().GetResult());
    }

    private static async Task SavedFavorites()
    {
        await using var rig = new RefreshRig(RefreshReply.Both, RefreshReply.Both);
        rig.Discover(0, 1);
        string saved = rig.Address(0), other = rig.Address(1);
        var (live, _) = await rig.RefreshAsync(new LauncherLibrary { Favorites = [saved, other] });
        rig.Discover(1);
        rig.SetReply(0, RefreshReply.Silent);
        var (silent, completed) = await rig.RefreshAsync(live);
        Sequence([other], completed.States[^1].Servers.Select(server => server.Address));
        AssertOnlyAddress(SavedRows(silent, ServerScope.Favorites, saved).Single(), saved);
        var reopened = LauncherLibrary.Read(silent.Write().AsMemory());
        Sequence([saved, other], SavedRows(reopened, ServerScope.Favorites).Select(server => server.Address));
        AssertOnlyAddress(SavedRows(reopened, ServerScope.Favorites, saved).Single(), saved);
        Sequence([other], ServerBrowser.Visible(reopened, reopened.Cache, ServerScope.Favorites, new(MaxPing: 250),
            "", ServerSort.Name, true).Select(server => server.Address));

        rig.SetReply(0, RefreshReply.Both);
        var (answered, _) = await rig.RefreshAsync(reopened);
        var reply = SavedRows(answered, ServerScope.Favorites, saved).Single();
        Equal(saved, reply.Address);
        Equal(true, reply.Ping >= 0);
        Equal("Fixture", reply.Name);

        reopened = LauncherLibrary.Read((reopened with { Favorites = reopened.Favorites.Remove(saved) }).Write().AsMemory());
        Sequence([other], SavedRows(reopened, ServerScope.Favorites).Select(server => server.Address));
    }

    private static async Task SavedRecent()
    {
        await using var rig = new RefreshRig(RefreshReply.Both, RefreshReply.Both);
        rig.Discover(0, 1);
        string saved = rig.Address(0), other = rig.Address(1);
        var (live, _) = await rig.RefreshAsync(new LauncherLibrary().Joined(other, DateTimeOffset.UtcNow)
            .Joined(saved, DateTimeOffset.UtcNow));
        rig.Discover(1);
        rig.SetReply(0, RefreshReply.Silent);
        var (silent, _) = await rig.RefreshAsync(live);
        AssertOnlyAddress(SavedRows(silent, ServerScope.Recent, saved).Single(), saved);
        var reopened = LauncherLibrary.Read(silent.Write().AsMemory());
        Sequence(reopened.Recent, SavedRows(reopened, ServerScope.Recent).Select(server => server.Address));
        var row = SavedRows(reopened, ServerScope.Recent, saved).Single();
        AssertOnlyAddress(row, saved);
        Equal("Fixture", row.Name);
        Equal(row.Name, ServerBrowser.SavedServer(reopened, saved).Name);
        Equal("Didn’t answer", ServerBrowser.SavedServerStatus(reopened, row));

        rig.SetReply(0, RefreshReply.Both);
        var (answered, _) = await rig.RefreshAsync(reopened);
        var reply = SavedRows(answered, ServerScope.Recent, saved).Single();
        Equal(saved, reply.Address);
        Equal(true, reply.Ping >= 0);
        Equal("", ServerBrowser.SavedServerStatus(answered, reply));
        var cleared = LauncherLibrary.Read(answered.ClearRecent().Write().AsMemory());
        Equal(0, SavedRows(cleared, ServerScope.Recent).Length);
        Equal(0, cleared.RecentServerNames.Count);
    }

    private static void RowsWithoutReplySortLast()
    {
        GameServer Reply(string address, int ping, string players) => new(address,
            ImmutableDictionary<string, string>.Empty.Add("clients", players).Add("sv_maxclients", "12"), ping, []);
        var library = new LauncherLibrary
        {
            Favorites = ["a:1", "b:1", "c:1", "d:1"],
            Cache = [Reply("b:1", 80, "9"), Reply("d:1", 20, "3")]
        };
        foreach (var sort in new[] { ServerSort.Ping, ServerSort.Players })
        {
            Sequence(["d:1", "b:1", "a:1", "c:1"], Order(sort, true));
            Sequence(["b:1", "d:1", "c:1", "a:1"], Order(sort, false));
        }
        Sequence(["a:1", "b:1", "c:1", "d:1"], Order(ServerSort.Name, true));

        IEnumerable<string> Order(ServerSort sort, bool ascending) => ServerBrowser.Visible(library, library.Cache,
            ServerScope.Favorites, new(), "", sort, ascending).Select(server => server.Address);
    }

    private static void SingleRefreshOutcome()
    {
        const string address = "192.0.2.22:28960";
        var library = new LauncherLibrary { Favorites = [address] };
        var row = ServerBrowser.SavedServer(library, address);
        Equal("Not refreshed yet", ServerBrowser.SavedServerStatus(library, row));
        Equal("Its name, map and players show here once it answers.", ServerBrowser.SavedServerHelp(library, row));
        library = LauncherLibrary.Read(library.RecordMissingReply(address).Write().AsMemory());
        Equal("Didn’t answer", ServerBrowser.SavedServerStatus(library, row));
        Equal("It may be offline or busy. Join still tries to connect.", ServerBrowser.SavedServerHelp(library, row));
        var reply = new GameServer(address, ImmutableDictionary<string, string>.Empty.Add("sv_hostname", "Quarry Row"), 44, []);
        library = LauncherLibrary.Read(library.RecordReply(reply).Write().AsMemory());
        Equal(0, library.SilentAddresses.Count);
        row = ServerBrowser.SavedServer(library, address);
        Equal("Quarry Row", row.Name);
        Equal("", ServerBrowser.SavedServerStatus(library, row));
        Equal("Quarry Row", ServerBrowser.SavedServer(library.RecordMissingReply(address), address).Name);
    }

    private static GameServer[] SavedRows(LauncherLibrary library, ServerScope scope, string search = "") =>
        [.. ServerBrowser.Visible(library, library.Cache, scope, new(), search, ServerSort.Name, true)];

    private static void AssertOnlyAddress(GameServer row, string address)
    {
        Equal(address, row.Address);
        Equal(-1, row.Ping);
        Equal(false, row.Fields.ContainsKey("mapname"));
        Equal(false, row.Fields.ContainsKey("clients"));
        Equal(0, row.Players.Length);
    }

    private static async Task RememberedRefreshOrder()
    {
        await using var rig = new RefreshRig(RefreshReply.Silent, RefreshReply.Invalid, RefreshReply.Status, RefreshReply.Info,
            RefreshReply.Silent, RefreshReply.Both, RefreshReply.Both);
        rig.Discover(3, 0, 2, 1, 0);
        var old = LauncherLibrary.Read(Encoding.UTF8.GetBytes(
            $$"""{"favorites":["{{rig.Address(1)}}","{{rig.Address(4)}}"],"recent":["{{rig.Address(5)}}"]}"""));
        var (learned, first) = await rig.RefreshAsync(old);
        Sequence(rig.Addresses(0, 1, 2, 3, 4, 5), first.Asked);
        Sequence(rig.Addresses(2, 3, 5), learned.Cache.Select(server => server.Address).Order(StringComparer.Ordinal));

        Equal(0, ServerBrowser.Visible(learned, learned.Cache, ServerScope.All, new(HideEmpty: true),
            "hidden by search", ServerSort.Name, true).Length);
        rig.Discover(0, 1, 2, 3, 6);
        rig.SetReply(0, RefreshReply.Both);
        var (recovered, second) = await rig.RefreshAsync(LauncherLibrary.Read(learned.Write().AsMemory()));
        Sequence(rig.Addresses(2, 3, 5, 6, 0, 1, 4), second.Asked);
        Sequence(rig.Addresses(1, 4), SavedSilentAddresses(recovered));

        // A forgotten address rejoins the first group when it returns.
        rig.Discover(0, 2, 3);
        recovered = recovered with { Favorites = recovered.Favorites.Remove(rig.Address(1)) };
        var (withoutFormerServer, third) = await rig.RefreshAsync(recovered);
        Sequence(rig.Addresses(0, 2, 3, 5, 4), third.Asked);
        Sequence(rig.Addresses(4), SavedSilentAddresses(withoutFormerServer));
    }

    private static async Task IncompleteRefreshOrder()
    {
        await using var rig = new RefreshRig(RefreshReply.Silent, RefreshReply.Both, RefreshReply.Both, RefreshReply.Both,
            RefreshReply.Both, RefreshReply.Both, RefreshReply.Both);
        rig.Discover(0, 1, 2, 3, 4, 5, 6);
        var (learned, _) = await rig.RefreshAsync(new LauncherLibrary());
        rig.SetReply(1, RefreshReply.Silent);
        using var stop = new CancellationTokenSource();
        var (stopped, cancelled) = await rig.RefreshAsync(learned, state =>
        {
            if (state.Refreshing && state.Finished == 6)
                stop.Cancel();
        }, stop.Token);
        Equal(true, stop.IsCancellationRequested);
        Equal(5, cancelled.States[^1].Answered);
        Sequence(rig.Addresses(1, 2, 3, 4, 5, 6), cancelled.Asked);
        Sequence(rig.Addresses(0), SavedSilentAddresses(stopped));

        rig.Discover();
        rig.SetReply(0, RefreshReply.Both);
        var (offline, fallback) = await rig.RefreshAsync(stopped with
        {
            Favorites = stopped.Favorites.Union(rig.Addresses(0, 1))
        });
        Equal(true, fallback.States[^1].MastersDidNotAnswer);
        Sequence(rig.Addresses(1, 0), fallback.Asked);
        Sequence(rig.Addresses(0), SavedSilentAddresses(offline));

        rig.Discover(0, 1, 2, 3, 4, 5, 6);
        var (completed, next) = await rig.RefreshAsync(offline);
        Sequence(rig.Addresses(1, 2, 3, 4, 5, 6, 0), next.Asked);
        Sequence(rig.Addresses(1), SavedSilentAddresses(completed));
    }

    private static async Task RefreshTiming()
    {
        await using var rig = new RefreshRig([.. Enumerable.Range(0, 24)
            .Select(index => index % 2 == 0 ? RefreshReply.Silent : RefreshReply.Both)]);
        rig.Discover([.. Enumerable.Range(0, 24)]);
        var (learned, baseline) = await rig.RefreshAsync(new LauncherLibrary());
        Equal(50, rig.DatagramsReceived);
        var (_, ordered) = await rig.RefreshAsync(learned);
        Equal(100, rig.DatagramsReceived);
        foreach (var run in new[] { baseline, ordered })
        {
            Equal(2, run.Queries.Count(query => query.Command == "getservers"));
            Equal(48, run.Queries.Count(query => query.Command != "getservers"));
            var starts = run.Queries.Where(query => query.Command == "getstatus").Select(query => query.Started).ToArray();
            Equal(true, starts.Zip(starts.Skip(1), Stopwatch.GetElapsedTime)
                .All(gap => gap >= TimeSpan.FromMilliseconds(25)));
            foreach (string address in rig.Addresses([.. Enumerable.Range(0, 24)]))
            {
                var requests = run.Queries.Where(query => query.Address == address).ToArray();
                Sequence(["getstatus", "getinfo"], requests.Select(query => query.Command));
                Sequence([650d, 350d], requests.Select(query => query.Exchange.ResponseTimeout.TotalMilliseconds));
                Equal(true, requests.All(query => query.Exchange.ResponseLimit == 1 &&
                    query.Exchange.SetupTimeout == TimeSpan.FromSeconds(2)));
            }
            Sequence(Enumerable.Repeat(TimeSpan.FromMilliseconds(40), 24), run.Delays);
            Sequence([6, 12, 18, 24], run.States.Where(state => state.Refreshing && state.Finished > 0)
                .Select(state => state.Finished));
            Equal(12, run.States[^1].Answered);
        }

        Console.WriteLine(FormattableString.Invariant(
            $"24 loopback endpoints, 12 silent, measured from first status send: baseline last reply {baseline.LastReply.TotalSeconds:F3}s, refresh {baseline.Elapsed.TotalSeconds:F3}s"));
        Console.WriteLine(FormattableString.Invariant(
            $"24 loopback endpoints, 12 silent, measured from first status send: ordered last reply {ordered.LastReply.TotalSeconds:F3}s, refresh {ordered.Elapsed.TotalSeconds:F3}s"));
        Equal(true, baseline.LastReply - ordered.LastReply > TimeSpan.FromSeconds(1));
    }

    private static IEnumerable<string> SavedSilentAddresses(LauncherLibrary library)
    {
        using var document = JsonDocument.Parse(library.Write().AsMemory());
        return document.RootElement.GetProperty("silentAddresses").EnumerateArray()
            .Select(address => address.GetString()!).ToArray();
    }

    private enum RefreshReply { Silent, Invalid, Status, Info, Both }

    private sealed class RefreshRig : IAsyncDisposable
    {
        private readonly UdpClient[] servers;
        private readonly UdpClient master = new(new IPEndPoint(IPAddress.Loopback, 0));
        private readonly CancellationTokenSource lifetime = new();
        private readonly Task[] listeners;
        private readonly RefreshReply[] replies;
        private byte[]? masterReply;
        private int datagramsReceived;

        public RefreshRig(params RefreshReply[] replies)
        {
            this.replies = replies;
            servers = replies.Select(_ => new UdpClient(new IPEndPoint(IPAddress.Loopback, 0)))
                .OrderBy(AddressOf, StringComparer.Ordinal).ToArray();
            listeners = [.. servers.Select((server, index) => ListenAsync(server, command => ServerReply(index, command))),
                ListenAsync(master, _ => Volatile.Read(ref masterReply))];
        }

        private static int Port(UdpClient socket) => ((IPEndPoint)socket.Client.LocalEndPoint!).Port;
        private static string AddressOf(UdpClient socket) => FormattableString.Invariant($"127.0.0.1:{Port(socket)}");
        public int DatagramsReceived => Volatile.Read(ref datagramsReceived);
        public string Address(int index) => AddressOf(servers[index]);
        public string[] Addresses(params int[] indices) => [.. indices.Select(Address)];
        public void SetReply(int index, RefreshReply reply) => replies[index] = reply;

        public void Discover(params int[] indices) => Volatile.Write(ref masterReply, indices.Length == 0 ? null
            : [.. Packet("getserversResponse"), .. indices.SelectMany(index =>
            {
                int port = Port(servers[index]);
                return new byte[] { 92, 127, 0, 0, 1, (byte)(port >> 8), (byte)port };
            }), .. "\\EOT\0\0\0"u8]);

        public async Task<(LauncherLibrary Library, RefreshRun Run)> RefreshAsync(LauncherLibrary library,
            Action<ServerRefreshState>? onProgress = null, CancellationToken cancellationToken = default)
        {
            using var timeout = CancellationTokenSource.CreateLinkedTokenSource(cancellationToken);
            timeout.CancelAfter(TimeSpan.FromSeconds(15));
            var udp = new RefreshTransport();
            var clock = new RefreshClock();
            var browser = new ServerBrowser(new ServerQueryClient(udp, clock), clock);
            var states = new List<ServerRefreshState>();
            var progress = new DirectProgress<ServerRefreshState>(state =>
            {
                states.Add(state);
                onProgress?.Invoke(state);
            });
            var next = await browser.RefreshAsync(library, library.Cache, progress, timeout.Token,
                [new UdpEndpoint("127.0.0.1", Port(master))]);
            Equal(cancellationToken.IsCancellationRequested, timeout.IsCancellationRequested);
            return (next, new(udp.Queries.ToArray(), clock.Delays.ToArray(), [.. states], Stopwatch.GetTimestamp()));
        }

        private byte[]? ServerReply(int index, string command) => (replies[index], command) switch
        {
            (RefreshReply.Invalid, _) => Packet("invalidResponse"),
            (RefreshReply.Both or RefreshReply.Status, "getstatus") => Packet("statusResponse\n\\sv_hostname\\Fixture\n"),
            (RefreshReply.Both or RefreshReply.Info, "getinfo") => Packet("infoResponse\n\\hostname\\Fixture\n"),
            _ => null
        };

        private async Task ListenAsync(UdpClient socket, Func<string, byte[]?> reply)
        {
            try
            {
                while (true)
                {
                    var input = await socket.ReceiveAsync(lifetime.Token);
                    Interlocked.Increment(ref datagramsReceived);
                    Equal(true, input.Buffer.AsSpan().StartsWith(WireParser.Marker));
                    var command = Encoding.ASCII.GetString(input.Buffer.AsSpan(4)).Split(' ', 2)[0];
                    if (reply(command) is { } packet)
                        await socket.SendAsync(packet, input.RemoteEndPoint, lifetime.Token);
                }
            }
            catch (OperationCanceledException) when (lifetime.IsCancellationRequested) { }
        }

        public async ValueTask DisposeAsync()
        {
            lifetime.Cancel();
            try { await Task.WhenAll(listeners); }
            finally
            {
                foreach (var server in servers)
                    server.Dispose();
                master.Dispose();
                lifetime.Dispose();
            }
        }
    }

    private sealed record RefreshQuery(UdpExchange Exchange, string Command, long Started)
    {
        public string Address => FormattableString.Invariant($"{Exchange.Endpoint.Host}:{Exchange.Endpoint.Port}");
        public long? Replied { get; set; }
    }

    private sealed record RefreshRun(RefreshQuery[] Queries, TimeSpan[] Delays, ServerRefreshState[] States, long Completed)
    {
        public IEnumerable<string> Asked => Queries.Where(query => query.Command == "getstatus").Select(query => query.Address);
        private long Started => Queries.First(query => query.Command == "getstatus").Started;
        public TimeSpan LastReply => Stopwatch.GetElapsedTime(Started,
            Queries.Where(query => query.Command == "getinfo").Max(query => query.Replied)!.Value);
        public TimeSpan Elapsed => Stopwatch.GetElapsedTime(Started, Completed);
    }

    private sealed class RefreshTransport : IUdpTransport
    {
        private readonly WindowsUdpTransport udp = new(loopbackOnly: true);
        public ConcurrentQueue<RefreshQuery> Queries { get; } = new();

        public async Task<UdpReplies> ExchangeAsync(UdpExchange exchange, CancellationToken cancellationToken)
        {
            var command = Encoding.ASCII.GetString(exchange.Request.AsSpan()[4..]).Split(' ', 2)[0];
            var query = new RefreshQuery(exchange, command, Stopwatch.GetTimestamp());
            Queries.Enqueue(query);
            var reply = await udp.ExchangeAsync(exchange, cancellationToken);
            if (!reply.Packets.IsEmpty)
                query.Replied = Stopwatch.GetTimestamp();
            return reply;
        }
    }

    private sealed class RefreshClock : TimeProvider
    {
        public ConcurrentQueue<TimeSpan> Delays { get; } = new();

        public override ITimer CreateTimer(TimerCallback callback, object? state, TimeSpan dueTime, TimeSpan period)
        {
            Delays.Enqueue(dueTime);
            return System.CreateTimer(callback, state, dueTime, period);
        }
    }
}
