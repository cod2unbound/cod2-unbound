using System.Collections.Immutable;
using CoD2Unbound.Core;

namespace CoD2Unbound.Linux;

/// <summary>One launcher session. Opening a page or changing a filter never sends a query.</summary>
internal sealed class LinuxServerBrowser
{
    private readonly ISettingsFolder folder;
    private readonly TimeProvider clock;
    private readonly ServerBrowser browser;
    private readonly SemaphoreSlim writes = new(1);
    private readonly Lock refreshGate = new();
    private CancellationTokenSource? active;
    private TaskCompletionSource? settling;
    private volatile LauncherLibrary library;
    private volatile ServerBrowserPreferences preferences;
    private volatile ServerRefreshState? latest;

    private LinuxServerBrowser(ISettingsFolder folder, IUdpTransport transport, TimeProvider clock,
        LauncherLibrary library, ServerBrowserPreferences preferences)
    {
        this.folder = folder;
        this.clock = clock;
        this.library = library;
        this.preferences = preferences;
        Query = new(transport, clock);
        browser = new(Query, clock);
    }

    internal static async Task<LinuxServerBrowser> LoadAsync(ISettingsFolder folder, IUdpTransport transport,
        CancellationToken token = default, TimeProvider? clock = null) =>
        new(folder, transport, clock ?? TimeProvider.System,
            await LauncherLibrary.LoadAsync(folder, token).ConfigureAwait(false),
            await ServerBrowserPreferences.LoadAsync(folder, token).ConfigureAwait(false));

    internal ServerQueryClient Query { get; }
    internal LauncherLibrary Library => library;
    internal ServerFilters Filters => preferences.Filters;
    internal ServerScope Scope { get; set; }
    internal string Search { get; set; } = "";
    internal ServerSort Sort { get; private set; } = ServerSort.Ping;
    internal bool Ascending { get; private set; } = true;
    internal bool Refreshing { get { lock (refreshGate) return active is not null; } }
    internal ServerRefreshState? Latest => latest;
    internal bool ShouldRefreshOnOpen(bool enabled) =>
        Scope != ServerScope.Hosting && !Refreshing && browser.ShouldRefreshOnOpen(enabled, library);

    private ImmutableArray<GameServer> Rows => latest is { Refreshing: true } pending ? pending.Servers : library.Cache;
    internal ImmutableArray<GameServer> Visible() =>
        ServerBrowser.Visible(library, Rows, Scope, Filters, Search, Sort, Ascending);

    internal int ScopedCount => Scope switch
    {
        ServerScope.All => Rows.Length,
        ServerScope.Favorites => library.Favorites.Count,
        ServerScope.Recent => Math.Min(library.Recent.Length, 30),
        _ => 0
    };

    internal void SortBy(ServerSort sort)
    {
        Ascending = Sort == sort ? !Ascending : sort != ServerSort.Ping;
        Sort = sort;
    }

    internal Task SetFiltersAsync(ServerFilters filters, CancellationToken token = default) =>
        UpdatePreferencesAsync(current => current with { Filters = filters }, token);

    internal async Task ClearRecentAsync(CancellationToken token = default)
    {
        await UpdatePreferencesAsync(current => current with { LaunchedAt = current.LaunchedAt.Clear() }, token)
            .ConfigureAwait(false);
        await UpdateLibraryAsync(current => current.ClearRecent(), token).ConfigureAwait(false);
    }

    internal bool IsFavorite(string address) =>
        ServerBrowser.TryAddress(address) is { } key && library.Favorites.Contains(key);

    internal Task AddFavoriteAsync(string address, CancellationToken token = default) =>
        UpdateLibraryAsync(current => current with
        {
            Favorites = current.Favorites.Add(LaunchLink.CanonicalAddress(address))
        }, token);

    internal Task ToggleFavoriteAsync(string address, CancellationToken token = default) =>
        UpdateLibraryAsync(current =>
        {
            string key = LaunchLink.CanonicalAddress(address);
            var favorites = current.Favorites;
            return current with { Favorites = favorites.Contains(key) ? favorites.Remove(key) : favorites.Add(key) };
        }, token);

    // Called after a successful handoff only. A link opening the Connect dialog isn't a join.
    internal Task RecordJoinAsync(string address, GameServer? observation = null, CancellationToken token = default) =>
        UpdateLibraryAsync(current =>
        {
            string key = LaunchLink.CanonicalAddress(address);
            var joined = current.Joined(key, clock.GetUtcNow());
            // A cached row must not erase a later missing reply.
            return observation is { HasReply: true } && observation.Address == key
                ? joined.RecordReply(observation) with { SilentAddresses = joined.SilentAddresses } : joined;
        }, token);

    internal Task<GameServer?> RefreshServerAsync(string address, CancellationToken token = default) =>
        RunRefreshAsync(async cancellation =>
        {
            string key = LaunchLink.CanonicalAddress(address);
            var server = await Query.ServerAsync(key, cancellation).ConfigureAwait(false);
            cancellation.ThrowIfCancellationRequested();
            await UpdateLibraryAsync(current => server is null ? current.RecordMissingReply(key) : current.RecordReply(server),
                cancellation).ConfigureAwait(false);
            return server;
        }, token);

    internal Task RefreshAsync(IProgress<ServerRefreshState>? progress = null, CancellationToken token = default)
    {
        if (Scope == ServerScope.Hosting)
            return Task.CompletedTask;
        return RunRefreshAsync(async cancellation =>
        {
            var before = library;
            latest = null;
            var sink = new RefreshProgress(this, progress);
            var result = await Task.Run(() => browser.RefreshAsync(before, before.Cache, sink, cancellation,
                save: SaveAsync)).ConfigureAwait(false);
            // Core returns partial results on Stop. Keep them without advancing the age
            // of a partial list, and merge only refresh fields into the latest library.
            if (!ReferenceEquals(before, result))
                await SaveAsync(result).ConfigureAwait(false);
            sink.Complete();
            return result;

            Task SaveAsync(LauncherLibrary next) => UpdateLibraryAsync(current =>
                current.RememberRecentServerNames(before.Cache.Concat(next.Cache)) with
                {
                    Cache = next.Cache,
                    CachedAt = next.CachedAt,
                    SilentAddresses = ReferenceEquals(before.SilentAddresses, next.SilentAddresses)
                        ? current.SilentAddresses : next.SilentAddresses
                });
        }, token);
    }

    private sealed class RefreshProgress(LinuxServerBrowser owner, IProgress<ServerRefreshState>? progress)
        : IProgress<ServerRefreshState>
    {
        private ServerRefreshState? completed;

        public void Report(ServerRefreshState state)
        {
            if (!state.Refreshing)
            {
                completed = state;
                return;
            }
            owner.latest = state;
            progress?.Report(state);
        }

        // A final notification must see the saved cache rather than the previous rows.
        internal void Complete()
        {
            owner.latest = completed;
            if (completed is not null)
                progress?.Report(completed);
        }
    }

    internal void StopRefresh()
    {
        lock (refreshGate) active?.Cancel();
    }

    internal Task RefreshSettledAsync()
    {
        lock (refreshGate) return settling?.Task ?? Task.CompletedTask;
    }

    private async Task<T> RunRefreshAsync<T>(Func<CancellationToken, Task<T>> run, CancellationToken token)
    {
        token.ThrowIfCancellationRequested();
        using var request = CancellationTokenSource.CreateLinkedTokenSource(token);
        lock (refreshGate)
        {
            if (active is not null)
                throw new InvalidOperationException("A server refresh is already in progress.");
            active = request;
            settling = new(TaskCreationOptions.RunContinuationsAsynchronously);
        }
        try { return await run(request.Token).ConfigureAwait(false); }
        finally
        {
            lock (refreshGate)
            {
                if (latest is { Refreshing: true })
                    latest = null;
                active = null;
                settling!.SetResult();
                settling = null;
            }
        }
    }

    internal async Task UpdateLibraryAsync(Func<LauncherLibrary, LauncherLibrary> update, CancellationToken token = default)
    {
        await writes.WaitAsync(token).ConfigureAwait(false);
        try
        {
            var next = update(library);
            if (next == library)
                return;
            await next.SaveAsync(folder, token).ConfigureAwait(false);
            library = next;
        }
        finally { writes.Release(); }
    }

    private async Task UpdatePreferencesAsync(Func<ServerBrowserPreferences, ServerBrowserPreferences> update,
        CancellationToken token)
    {
        await writes.WaitAsync(token).ConfigureAwait(false);
        try
        {
            var next = update(preferences);
            if (next == preferences)
                return;
            await next.SaveAsync(folder, token).ConfigureAwait(false);
            preferences = next;
        }
        finally { writes.Release(); }
    }
}
