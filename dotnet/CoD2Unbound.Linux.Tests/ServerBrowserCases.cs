using System.Collections.Immutable;
using System.Text;
using CoD2Unbound.Core;

namespace CoD2Unbound.Linux.Tests;

internal static class ServerBrowserCases
{
    private const string Original = "127.0.0.1:28960", Cod2x = "127.0.0.1:28961";
    private static readonly TimeSpan Deadline = TimeSpan.FromSeconds(5);

    internal static async Task RunAsync()
    {
        var folder = new MemoryFolder();
        var wire = new Replies();
        var page = await LinuxServerBrowser.LoadAsync(folder, wire);
        Check(page.ShouldRefreshOnOpen(true) && !page.ShouldRefreshOnOpen(false), "Automatic refresh policy");
        await page.AddFavoriteAsync("LOCALHOST");
        await page.AddFavoriteAsync("localhost:28960");
        page.Scope = ServerScope.Favorites;
        var pending = page.Visible().Single();
        Check(pending.Address == "localhost:28960" && !pending.HasReply && page.IsFavorite("localhost"),
            "One canonical favorite before any reply");
        page.Scope = ServerScope.Hosting;
        await page.RefreshAsync();
        Check(!page.ShouldRefreshOnOpen(true) && wire.Requests == 0, "Opening saved and hosted lists sends nothing");

        page.Scope = ServerScope.All;
        var pause = new Barrier();
        wire.Pause = pause;
        var progress = new ProgressRecorder(page);
        var refresh = page.RefreshAsync(progress);
        await pause.Started.Task.WaitAsync(Deadline);
        Check(page.Refreshing && !page.RefreshSettledAsync().IsCompleted, "Refresh has outstanding requests");
        await page.ToggleFavoriteAsync(Original);
        await page.RecordJoinAsync(Cod2x);
        pause.Resume.SetResult();
        await refresh.WaitAsync(Deadline);
        wire.Pause = null;
        Check(page.Latest is { Refreshing: false, Asked: 3, Finished: 3, Answered: 2, MastersDidNotAnswer: false } &&
            !page.Refreshing && !page.ShouldRefreshOnOpen(true), "Refresh progress and cache age");
        Check(progress.Started && progress.RowsOnCompletion == 2, "Completion observes the updated cache");
        Check(page.Visible().Select(server => server.Address).SequenceEqual([Cod2x, Original]), "Default ping order");
        page.SortBy(ServerSort.Players);
        Check(page.Ascending && page.Visible().Select(server => server.PlayerCount).SequenceEqual([1L, 5L]),
            "Switching from ping to players starts with the fewest players");
        page.SortBy(ServerSort.Players);
        Check(!page.Ascending && page.Visible().Select(server => server.PlayerCount).SequenceEqual([5L, 1L]),
            "Selecting players again reverses the order");
        page.Search = "olive";
        Check(page.ScopedCount == 2 && page.Visible().Single().Address == Original, "Search ignores color codes");
        page.Search = "";
        var filters = new ServerFilters(ServerEditionFilter.Cod2x, Mode: "tdm", MaxPing: 50);
        await page.SetFiltersAsync(filters);
        var saved = await LinuxServerBrowser.LoadAsync(folder, wire);
        Check(saved.Filters == filters && saved.Visible().Single().Address == Cod2x, "Filters and cache survive reopening");
        await saved.SetFiltersAsync(new());
        saved.Scope = ServerScope.Favorites;
        Check(saved.ScopedCount == 2 && saved.Visible()[0].Address == Original &&
            ServerBrowser.SavedServerStatus(saved.Library, saved.Visible()[1]) == "Didn’t answer",
            "A refresh preserves concurrent favorite edits and silent rows");
        await saved.ToggleFavoriteAsync("localhost");
        saved.Scope = ServerScope.Recent;
        Check(saved.Visible().Single().Address == Cod2x && saved.Library.Played.ContainsKey(Cod2x),
            "Refresh preserves a concurrent join");
        await saved.ClearRecentAsync();
        Check(saved.ScopedCount == 0 && saved.Library.Played.IsEmpty && saved.Library.RecentServerNames.IsEmpty,
            "Clear recent servers and timestamps");

        wire.Silent = true;
        Check(await saved.RefreshServerAsync(Original) is null && saved.Library.SilentAddresses.Contains(Original),
            "Missing single reply");
        wire.Silent = false;
        Check(await saved.RefreshServerAsync(Original) is { HasReply: true } && !saved.Library.SilentAddresses.Contains(Original),
            "A reply clears the missing flag");
        await CheckCancellationAsync(saved, wire);
        folder.FailWrites = true;
        try
        {
            await saved.ToggleFavoriteAsync(Original);
            throw new InvalidOperationException("Failed write appeared successful");
        }
        catch (IOException) { }
        Check(saved.IsFavorite(Original), "A failed save keeps the previous favorites");
        Console.WriteLine("PASS: Linux server browser with in-memory replies, saved filters, favorites and cancellation");
    }

    private static async Task CheckCancellationAsync(LinuxServerBrowser page, Replies wire)
    {
        var before = page.Library;
        var pause = new Barrier();
        wire.Pause = pause;
        var refresh = page.RefreshAsync();
        await pause.Started.Task.WaitAsync(Deadline);
        var settled = page.RefreshSettledAsync();
        page.StopRefresh();
        await Task.WhenAll(refresh, settled).WaitAsync(Deadline);
        Check(page.Latest is { Refreshing: false, Answered: 0 } && page.Library == before && !page.Refreshing,
            "Stopping preserves the prior complete list");

        pause = new();
        wire.Pause = pause;
        using var leave = new CancellationTokenSource();
        var single = page.RefreshServerAsync(Cod2x, leave.Token);
        await pause.Started.Task.WaitAsync(Deadline);
        leave.Cancel();
        try
        {
            await single.WaitAsync(Deadline);
            throw new InvalidOperationException("A cancelled row refresh returned a result");
        }
        catch (OperationCanceledException) { }
        Check(page.Library == before && !page.Refreshing, "Row cancellation records no missing reply");
        wire.Pause = null;
    }

    private sealed class ProgressRecorder(LinuxServerBrowser page) : IProgress<ServerRefreshState>
    {
        internal bool Started { get; private set; }
        internal int RowsOnCompletion { get; private set; }

        public void Report(ServerRefreshState state)
        {
            if (state.Refreshing)
                Started = true;
            else
                RowsOnCompletion = page.Visible().Length;
        }
    }

    private sealed class Barrier
    {
        internal TaskCompletionSource Started { get; } = new(TaskCreationOptions.RunContinuationsAsynchronously);
        internal TaskCompletionSource Resume { get; } = new(TaskCreationOptions.RunContinuationsAsynchronously);
    }

    private sealed class Replies : IUdpTransport
    {
        internal Barrier? Pause { get; set; }
        internal bool Silent { get; set; }
        internal int Requests;

        public async Task<UdpReplies> ExchangeAsync(UdpExchange exchange, CancellationToken cancellationToken)
        {
            Interlocked.Increment(ref Requests);
            if (exchange.Quiet is { } report)
            {
                ImmutableArray<byte> packet = [.. WireParser.Marker, .. "getserversResponse\\"u8,
                    127, 0, 0, 1, 0x71, 0x20, (byte)'\\', 127, 0, 0, 1, 0x71, 0x21, .. "\\EOT"u8];
                report(packet);
                return new([packet]);
            }
            if (Pause is { } barrier)
            {
                barrier.Started.TrySetResult();
                await barrier.Resume.Task.WaitAsync(cancellationToken);
            }
            if (Silent || exchange.Endpoint.Host != "127.0.0.1")
                return new([]);
            bool original = exchange.Endpoint.Port == 28960;
            string fields = original
                ? @"\sv_hostname\^1Olive\protocol\118\g_gametype\sd\clients\5"
                : @"\sv_hostname\Forest\protocol\120\g_gametype\tdm\clients\1";
            string header = exchange.Request.AsSpan()[4..].StartsWith("getstatus"u8) ? "statusResponse" : "infoResponse";
            ImmutableArray<byte> reply = [.. WireParser.Marker, .. Encoding.UTF8.GetBytes(header + "\n" + fields)];
            return new([reply], TimeSpan.FromMilliseconds(original ? 75 : 25));
        }
    }

    private sealed class MemoryFolder : ISettingsFolder
    {
        private readonly Dictionary<string, ImmutableArray<byte>> files = new();
        internal bool FailWrites { get; set; }
        public string Root => "/fixture";
        public ValueTask<ImmutableArray<byte>?> ReadAsync(string name, CancellationToken token) =>
            ValueTask.FromResult<ImmutableArray<byte>?>(files.TryGetValue(name, out var value) ? value : null);
        public ValueTask WriteAsync(string name, ImmutableArray<byte> data, CancellationToken token)
        {
            token.ThrowIfCancellationRequested();
            if (FailWrites)
                throw new IOException("Synthetic storage failure.");
            files[name] = data;
            return ValueTask.CompletedTask;
        }
        public ValueTask DeleteAsync(string name, CancellationToken token) => throw new NotSupportedException();
    }

    private static void Check(bool success, string scenario)
    {
        if (!success)
            throw new InvalidOperationException($"Linux server browser failed: {scenario}");
    }
}
