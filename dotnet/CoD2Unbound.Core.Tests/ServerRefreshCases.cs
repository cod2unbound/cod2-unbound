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
        Check("24 loopback servers are asked once each, together, no faster than one every 15 ms, with silent ones last",
            () => RefreshTiming().GetAwaiter().GetResult());
        foreach (var (wait, last) in new[] { (15, 885), (31, 899), (82, 1230) })
            Check($"60 servers keep their pace when a wait of 15 ms takes {wait} ms, at most four at once",
                () => RefreshPace(TimeSpan.FromMilliseconds(wait), TimeSpan.FromMilliseconds(last)).GetAwaiter().GetResult());
        Check("Saved servers are asked before a master answers, and one master's servers before the other finishes",
            () => ServersBeforeMasters().GetAwaiter().GetResult());
        Check("32 servers are asked at once and each answer lets one more start", () => RefreshWindow().GetAwaiter().GetResult());
        Check("What has arrived is saved in the middle of a refresh, and Stop keeps it beside the rows not reached",
            () => PartialRefresh().GetAwaiter().GetResult());
        Check("A master's list ends with its marker, after a short silence or with the timeout", () => MasterLists().GetAwaiter().GetResult());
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
        Sequence(rig.Addresses(1, 4, 5, 0, 2, 3), first.Asked);
        Sequence(rig.Addresses(2, 3, 5), learned.Cache.Select(server => server.Address).Order(StringComparer.Ordinal));

        Equal(0, ServerBrowser.Visible(learned, learned.Cache, ServerScope.All, new(HideEmpty: true),
            "hidden by search", ServerSort.Name, true).Length);
        rig.Discover(0, 1, 2, 3, 6);
        rig.SetReply(0, RefreshReply.Both);
        var (recovered, second) = await rig.RefreshAsync(LauncherLibrary.Read(learned.Write().AsMemory()));
        Sequence(rig.Addresses(2, 3, 5, 6, 1, 4, 0), second.Asked);
        Sequence(rig.Addresses(1, 4), SavedSilentAddresses(recovered));

        // A forgotten address rejoins the first group when it returns.
        rig.Discover(0, 2, 3);
        recovered = recovered with { Favorites = recovered.Favorites.Remove(rig.Address(1)) };
        var (withoutFormerServer, third) = await rig.RefreshAsync(recovered);
        Sequence(rig.Addresses(0, 2, 3, 5, 6, 4), third.Asked);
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
            if (state.Refreshing && state.Answered > 0)
                stop.Cancel();
        }, stop.Token);
        Equal(true, stop.IsCancellationRequested);
        Equal(true, cancelled.States[^1].Answered > 0);
        Sequence(rig.Addresses(0), SavedSilentAddresses(stopped));
        Sequence(rig.Addresses(1, 2, 3, 4, 5, 6), stopped.Cache.Select(server => server.Address).Order(StringComparer.Ordinal));
        Equal(learned.CachedAt, stopped.CachedAt);

        rig.Discover();
        rig.SetReply(0, RefreshReply.Both);
        var (offline, fallback) = await rig.RefreshAsync(stopped with
        {
            Favorites = stopped.Favorites.Union(rig.Addresses(0, 1))
        });
        Equal(true, fallback.States[^1].MastersDidNotAnswer);
        Sequence(rig.Addresses(1, 2, 3, 4, 5, 6, 0), fallback.Asked);
        Sequence(rig.Addresses(0, 1, 2, 3, 4, 5, 6), offline.Cache.Select(server => server.Address).Order(StringComparer.Ordinal));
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
            // Counted from the refresh: on a busy PC the first question itself can go out late.
            AssertPace([.. starts.Select(start => Stopwatch.GetElapsedTime(run.Began, start))], TimeSpan.Zero);
            foreach (string address in rig.Addresses([.. Enumerable.Range(0, 24)]))
            {
                var requests = run.Queries.Where(query => query.Address == address).ToArray();
                Sequence(["getstatus", "getinfo"], requests.Select(query => query.Command));
                Equal(true, Stopwatch.GetElapsedTime(requests[0].Started, requests[1].Started) < TimeSpan.FromMilliseconds(100));
                Sequence([650d, 650d], requests.Select(query => query.Exchange.ResponseTimeout.TotalMilliseconds));
                Equal(true, requests.All(query => query.Exchange.ResponseLimit == 1 &&
                    query.Exchange.SetupTimeout == TimeSpan.FromSeconds(2)));
            }
            Equal(true, run.Delays.All(delay => delay == TimeSpan.FromMilliseconds(15)));
            Equal(true, run.States.Length <= run.Elapsed.TotalMilliseconds / 100 + 4);
            Equal(12, run.States[^1].Answered);
        }

        Console.WriteLine(FormattableString.Invariant(
            $"24 loopback endpoints, 12 silent, measured from first status send: baseline last reply {baseline.LastReply.TotalSeconds:F3}s, refresh {baseline.Elapsed.TotalSeconds:F3}s"));
        Console.WriteLine(FormattableString.Invariant(
            $"24 loopback endpoints, 12 silent, measured from first status send: ordered last reply {ordered.LastReply.TotalSeconds:F3}s, refresh {ordered.Elapsed.TotalSeconds:F3}s"));
        Sequence(rig.Addresses([.. Enumerable.Range(0, 24).Where(index => index % 2 == 0)]), ordered.Asked.Skip(12));
        Equal(true, ordered.Elapsed < TimeSpan.FromSeconds(2.5));
    }

    /// <summary>Never more servers than one every 15 ms allows, and never more than four together.</summary>
    private static void AssertPace(TimeSpan[] starts, TimeSpan tolerance)
    {
        for (int index = 0; index < starts.Length; index++)
        {
            if (index * ServerBrowser.Spacing > starts[index] + tolerance)
                throw new InvalidDataException(FormattableString.Invariant($"Server {index + 1} of {starts.Length} started after {starts[index].TotalMilliseconds:F1} ms."));
            Equal(true, index < 4 || starts[index] > starts[index - 4]);
        }
    }

    /// <summary>A clock on which every wait takes as long as the test says, however short it was meant to be.</summary>
    private sealed class SlowClock(TimeSpan wait) : TimeProvider
    {
        private long now;
        public override long TimestampFrequency => TimeSpan.TicksPerSecond;
        public override long GetTimestamp() => Volatile.Read(ref now);
        public override ITimer CreateTimer(TimerCallback callback, object? state, TimeSpan dueTime, TimeSpan period)
        {
            Interlocked.Add(ref now, wait.Ticks);
            ThreadPool.QueueUserWorkItem(_ => callback(state));
            return new Ended();
        }

        private sealed class Ended : ITimer
        {
            public bool Change(TimeSpan dueTime, TimeSpan period) => false;
            public void Dispose() { }
            public ValueTask DisposeAsync() => ValueTask.CompletedTask;
        }
    }

    private static async Task RefreshPace(TimeSpan wait, TimeSpan last)
    {
        var clock = new SlowClock(wait);
        var starts = new ConcurrentQueue<TimeSpan>();
        var udp = new HeldTransport { OnAsked = () => starts.Enqueue(new(clock.GetTimestamp())) };
        udp.FinishMasters();
        var library = new LauncherLibrary { Cache = [.. Enumerable.Range(1, 60).Select(SavedRow)] };
        await new ServerBrowser(new ServerQueryClient(udp), clock).RefreshAsync(library, library.Cache,
            new DirectProgress<ServerRefreshState>(_ => { }), default, [new UdpEndpoint("127.0.0.1", 1)]);
        Equal(60, starts.Count);
        AssertPace([.. starts], TimeSpan.Zero);
        Equal(true, starts.Max() <= last);
    }

    /// <summary>Master packets arrive when the test sends them; servers answer or wait as it says.</summary>
    private sealed class HeldTransport : IUdpTransport
    {
        private readonly TaskCompletionSource mastersDone = new(TaskCreationOptions.RunContinuationsAsynchronously);
        private readonly TaskCompletionSource<Action<ImmutableArray<byte>>> firstMaster = new(TaskCreationOptions.RunContinuationsAsynchronously);
        private readonly SemaphoreSlim releases = new(0);
        private int waiting, most;
        public ConcurrentQueue<string> Asked { get; } = new();
        public bool Held { get; init; }
        public Action? OnAsked { get; init; }
        public int Most => Volatile.Read(ref most);
        public void Release(int count) => releases.Release(count);
        public void FinishMasters() => mastersDone.TrySetResult();
        public async Task SendAsync(params string[] addresses) => (await firstMaster.Task)([.. Packet("getserversResponse"),
            .. addresses.SelectMany(address => new byte[] { 92, 127, 0, 0, byte.Parse(address.Split(':')[0].Split('.')[3], System.Globalization.CultureInfo.InvariantCulture), 113, 32 })]);

        public async Task<UdpReplies> ExchangeAsync(UdpExchange exchange, CancellationToken cancellationToken)
        {
            string command = Encoding.ASCII.GetString(exchange.Request.AsSpan()[4..]).Split(' ', 2)[0];
            if (command == "getservers")
            {
                firstMaster.TrySetResult(packet => exchange.Quiet!(packet));
                await mastersDone.Task.WaitAsync(cancellationToken);
                return new([]);
            }
            if (command == "getinfo")
                return new([]);
            OnAsked?.Invoke();
            Asked.Enqueue($"{exchange.Endpoint.Host}:{exchange.Endpoint.Port}");
            int now = Interlocked.Increment(ref waiting);
            most = Math.Max(most, now);
            try
            {
                if (Held)
                    await releases.WaitAsync(cancellationToken);
            }
            finally { Interlocked.Decrement(ref waiting); }
            return new([[.. Packet("statusResponse\n\\sv_hostname\\Fresh\n")]], TimeSpan.FromMilliseconds(30));
        }
    }

    private static string At(int index) => FormattableString.Invariant($"127.0.0.{index}:28960");
    private static GameServer SavedRow(int index) =>
        new(At(index), ImmutableDictionary<string, string>.Empty.Add("sv_hostname", "Saved"), 80, []);
    private static async Task Settle(Func<bool> condition, double seconds = 5)
    {
        long start = Stopwatch.GetTimestamp();
        while (!condition() && Stopwatch.GetElapsedTime(start).TotalSeconds < seconds)
            await Task.Delay(5);
    }

    private static async Task ServersBeforeMasters()
    {
        var udp = new HeldTransport();
        var browser = new ServerBrowser(new ServerQueryClient(udp), TimeProvider.System);
        var library = new LauncherLibrary { Cache = [SavedRow(1), SavedRow(3), SavedRow(9)], Favorites = [At(8)], SilentAddresses = [At(8), At(9)] };
        var states = new ConcurrentQueue<ServerRefreshState>();
        var refresh = browser.RefreshAsync(library, library.Cache, new DirectProgress<ServerRefreshState>(states.Enqueue), default,
            [new UdpEndpoint("127.0.0.1", 1)]);
        await Settle(() => states.Any(state => state.Answered == 2));
        Sequence([At(1), At(3)], udp.Asked);
        Equal(true, states.All(state => state.Servers.Length == 3 && state.Refreshing));
        Sequence([30, 30, 80], states.Last().Servers.Select(server => server.Ping));
        await udp.SendAsync(At(4), At(1), At(9));
        await udp.SendAsync(At(5), At(4), At(3));
        await Settle(() => udp.Asked.Count == 6);
        Sequence([At(1), At(3), At(4), At(5), At(8), At(9)], udp.Asked);
        Equal(false, refresh.IsCompleted);
        udp.FinishMasters();
        await refresh;
        Equal(6, states.Last().Answered);
    }

    private static async Task RefreshWindow()
    {
        var udp = new HeldTransport { Held = true };
        var browser = new ServerBrowser(new ServerQueryClient(udp), TimeProvider.System);
        var library = new LauncherLibrary { Cache = [.. Enumerable.Range(1, 60).Select(SavedRow)] };
        udp.FinishMasters();
        var refresh = browser.RefreshAsync(library, library.Cache, new DirectProgress<ServerRefreshState>(_ => { }), default,
            [new UdpEndpoint("127.0.0.1", 1)]);
        await Settle(() => udp.Asked.Count == 32);
        await Task.Delay(100);
        Equal(32, udp.Asked.Count);
        udp.Release(1);
        await Settle(() => udp.Asked.Count == 33);
        await Task.Delay(60);
        Equal(33, udp.Asked.Count);
        udp.Release(100);
        var refreshed = await refresh;
        Equal(32, udp.Most);
        Equal(60, udp.Asked.Distinct().Count());
        Equal(60, udp.Asked.Count);
        Equal(true, refreshed.Cache.All(server => server.Ping == 30));
    }

    private static async Task PartialRefresh()
    {
        var udp = new HeldTransport { Held = true };
        var browser = new ServerBrowser(new ServerQueryClient(udp), TimeProvider.System);
        var old = DateTimeOffset.UtcNow.AddMinutes(-10);
        var library = new LauncherLibrary { Cache = [SavedRow(1), SavedRow(2)], CachedAt = old };
        using var stop = new CancellationTokenSource();
        var saves = new ConcurrentQueue<LauncherLibrary>();
        var states = new ConcurrentQueue<ServerRefreshState>();
        var refresh = browser.RefreshAsync(library, library.Cache, new DirectProgress<ServerRefreshState>(states.Enqueue), stop.Token,
            [new UdpEndpoint("127.0.0.1", 1)], next => { saves.Enqueue(next); return Task.CompletedTask; });
        await udp.SendAsync(At(1), At(2), At(3));
        udp.Release(1);
        await Settle(() => !saves.IsEmpty);
        Equal(false, refresh.IsCompleted);
        Sequence([30, 80], saves.Single().Cache.Select(server => server.Ping));
        Equal(old, saves.Single().CachedAt);
        stop.Cancel();
        var stopped = await refresh;
        Sequence([30, 80], stopped.Cache.Select(server => server.Ping));
        Equal(old, stopped.CachedAt);
        Equal(0, stopped.SilentAddresses.Count);
        Sequence(stopped.Cache, states.Last().Servers);
    }

    private static async Task MasterLists()
    {
        byte[] PacketFor(byte last, bool ends) => [.. Packet("getserversResponse"), 92, 127, 0, 0, last, 0x71, 0x20, .. ends ? "\\EOT\0\0\0"u8 : []];
        Equal(true, WireParser.MasterEnds(PacketFor(1, true)));
        Equal(false, WireParser.MasterEnds(PacketFor(1, false)));
        foreach (var (ends, atLeast, below) in new[] { (true, 0.3, 0.9), (false, 0.55, 1.2) })
        {
            using var master = new UdpClient(new IPEndPoint(IPAddress.Loopback, 0));
            var reply = Task.Run(async () =>
            {
                for (int question = 0; question < 2; question++)
                {
                    var input = await master.ReceiveAsync();
                    await master.SendAsync(PacketFor(1, ends), input.RemoteEndPoint);
                    // A packet that overtook the last one still counts.
                    _ = Task.Delay(100).ContinueWith(_ => master.Send(PacketFor(2, false), input.RemoteEndPoint), TaskScheduler.Default);
                }
            });
            var client = new ServerQueryClient(new WindowsUdpTransport(loopbackOnly: true));
            long start = Stopwatch.GetTimestamp();
            var addresses = await client.MasterAddressesAsync([new("127.0.0.1", ((IPEndPoint)master.Client.LocalEndPoint!).Port)]);
            double took = Stopwatch.GetElapsedTime(start).TotalSeconds;
            await reply;
            Sequence([At(1), At(2)], addresses);
            Equal(true, took >= atLeast && took < below);
        }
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
            long began = Stopwatch.GetTimestamp();
            var next = await browser.RefreshAsync(library, library.Cache, progress, timeout.Token,
                [new UdpEndpoint("127.0.0.1", Port(master))]);
            Equal(cancellationToken.IsCancellationRequested, timeout.IsCancellationRequested);
            return (next, new(udp.Queries.ToArray(), clock.Delays.ToArray(), [.. states], began, Stopwatch.GetTimestamp()));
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

    private sealed record RefreshRun(RefreshQuery[] Queries, TimeSpan[] Delays, ServerRefreshState[] States, long Began, long Completed)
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
