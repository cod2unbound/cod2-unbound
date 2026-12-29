using System.Collections.Immutable;
using System.Globalization;

namespace CoD2Unbound.Core;

public enum ServerScope { All, Favorites, Recent, Hosting }
public enum ServerSort { Players, Name, Ping }
public enum ServerEditionFilter { All, Cod2x, Stock }

public sealed record ServerFilters(ServerEditionFilter Version = ServerEditionFilter.All, string? Mode = null,
    int? MaxPing = null, bool HideEmpty = false, bool HideFull = false, bool HidePassworded = false, bool HidePunkbuster = false)
{
    public static ImmutableArray<int> PingLimits { get; } = [50, 100, 150, 250];
    public int Count => new[] { Version != ServerEditionFilter.All, Mode is not null, MaxPing is not null,
        HideEmpty, HideFull, HidePassworded, HidePunkbuster }.Count(value => value);

    public bool Admits(GameServer server) =>
        (server.HasReply || (Version == ServerEditionFilter.All && Mode is null && MaxPing is null)) &&
        (Version == ServerEditionFilter.All || (Version == ServerEditionFilter.Cod2x) == server.IsCod2x) &&
        (Mode is null || server.GameType.ToLowerInvariant() == Mode) &&
        (MaxPing is null || server.Ping < MaxPing) && (!HideEmpty || server.PlayerCount != 0) &&
        (!HideFull || ServerFacts.From(server).Occupancy != ServerOccupancy.Full) && (!HidePassworded || !server.PasswordRequired) &&
        (!HidePunkbuster || !server.PunkBuster);
}

public sealed record ServerRefreshState(ImmutableArray<GameServer> Servers, bool Refreshing, int Asked,
    int Finished, int Answered, bool MastersDidNotAnswer, string? Message = null);

public sealed class ServerBrowser(ServerQueryClient query, TimeProvider clock)
{
    private int active;
    public bool ShouldRefreshOnOpen(bool enabled, LauncherLibrary library) =>
        enabled && Volatile.Read(ref active) == 0 && (library.CachedAt is not { } time || clock.GetUtcNow() - time >= TimeSpan.FromMinutes(2));

    /// <summary>Servers asked at the same time. A server gets two short questions.</summary>
    public const int Window = 32;
    /// <summary>One server becomes due in this time.</summary>
    public static TimeSpan Spacing { get; } = TimeSpan.FromMilliseconds(15);
    /// <summary>After a wait that took longer than <see cref="Spacing"/>, at most this many start together.</summary>
    private const int Together = 4;
    private static readonly TimeSpan ReportEvery = TimeSpan.FromMilliseconds(100), SaveEvery = TimeSpan.FromSeconds(2);

    /// <summary>Asks the saved servers at once and the masters for the list beside them; every server a master names
    /// joins as it arrives. <paramref name="save"/> gets what has arrived every two seconds, so a quit or a crash
    /// keeps it; the caller saves the returned library itself.</summary>
    public async Task<LauncherLibrary> RefreshAsync(LauncherLibrary library, ImmutableArray<GameServer> current,
        IProgress<ServerRefreshState> progress, CancellationToken cancellationToken = default,
        IEnumerable<UdpEndpoint>? mastersOverride = null, Func<LauncherLibrary, Task>? save = null)
    {
        if (Interlocked.Exchange(ref active, 1) != 0)
            return library;
        var earlier = current.IsEmpty ? library.Cache : current;
        var gate = new Lock();
        var queue = new ServerRefreshQueue(library, earlier);
        var fresh = new List<GameServer>();
        var answered = new HashSet<string>(StringComparer.Ordinal);
        var questions = new List<Task>();
        bool mastersAnswered = false, mastersFinished = false, changed = false;
        int waiting = 0, finished = 0;
        try
        {
            progress.Report(State(true));
            questions.Add(AskMastersAsync());
            long? reported = null;
            long saved = clock.GetTimestamp();
            int savedAnswers = 0;
            // Windows rounds a short wait up, so the pace follows the clock and not the number of waits.
            var due = Spacing;
            long paced = saved;
            while (!cancellationToken.IsCancellationRequested)
            {
                due += clock.GetElapsedTime(paced);
                if (due > Together * Spacing)
                    due = Together * Spacing;
                var next = new List<string>(Together);
                bool done, report;
                int answers;
                lock (gate)
                {
                    while (due >= Spacing && waiting < Window && queue.Take(mastersAnswered || mastersFinished) is { } address)
                    {
                        next.Add(address);
                        waiting++;
                        due -= Spacing;
                    }
                    // With nobody left to ask for now, the time is not saved up for a burst later.
                    bool nobody = due >= Spacing;
                    if (nobody)
                        due = TimeSpan.Zero;
                    done = nobody && next.Count == 0 && mastersFinished && waiting == 0;
                    report = !done && changed && (reported is not { } last || clock.GetElapsedTime(last) >= ReportEvery);
                    if (report)
                        changed = false;
                    answers = fresh.Count;
                }
                foreach (string address in next)
                    questions.Add(AskAsync(address));
                // Counted from here: a slow first question must not bring the second one forward.
                paced = clock.GetTimestamp();
                if (done)
                    break;
                if (report)
                {
                    progress.Report(State(true));
                    reported = clock.GetTimestamp();
                }
                if (save is not null && answers > savedAnswers && clock.GetElapsedTime(saved) >= SaveEvery)
                {
                    // The list's age changes only at the end.
                    await save(library with { Cache = State(true).Servers }).ConfigureAwait(false);
                    savedAnswers = answers;
                    saved = clock.GetTimestamp();
                }
                await Task.Delay(Spacing, clock, cancellationToken).ConfigureAwait(false);
            }
        }
        catch (OperationCanceledException) when (cancellationToken.IsCancellationRequested) { }
        finally
        {
            try { await Task.WhenAll(questions).ConfigureAwait(false); }
            finally { Volatile.Write(ref active, 0); }
        }

        bool stopped = cancellationToken.IsCancellationRequested;
        var servers = State(false).Servers;
        if (!stopped || fresh.Count > 0)
        {
            bool complete = mastersAnswered && !stopped;
            library = library.RememberRecentServerNames(earlier.Concat(fresh));
            if (complete)
            {
                servers = [.. servers.Where(server => answered.Contains(server.Address))];
                library = library with
                {
                    SilentAddresses = queue.Addresses.Except(answered, StringComparer.Ordinal).ToImmutableHashSet(StringComparer.Ordinal)
                };
            }
            // Stopped early, the rows not reached are as old as they were, and so is the list.
            bool allFresh = mastersAnswered && servers.All(server => answered.Contains(server.Address));
            library = library with { Cache = servers, CachedAt = complete || allFresh ? clock.GetUtcNow() : library.CachedAt };
        }
        string count = FormattableString.Invariant($"{fresh.Count} {(fresh.Count == 1 ? "server" : "servers")}");
        progress.Report(State(false) with
        {
            Servers = servers,
            Message = stopped ? $"Refresh stopped. {count} answered." :
                mastersAnswered ? $"{count} answered." : "The master servers didn’t answer."
        });
        return library;

        async Task AskMastersAsync()
        {
            try
            {
                await query.MasterAddressesAsync(mastersOverride, cancellationToken, found =>
                {
                    if (found.IsEmpty)
                        return;
                    lock (gate)
                    {
                        mastersAnswered = changed = true;
                        queue.Discover(found);
                    }
                }).ConfigureAwait(false);
            }
            catch (OperationCanceledException) when (cancellationToken.IsCancellationRequested) { }
            finally
            {
                lock (gate)
                    mastersFinished = true;
            }
        }

        async Task AskAsync(string address)
        {
            GameServer? server = null;
            try { server = await query.ServerAsync(address, cancellationToken).ConfigureAwait(false); }
            catch (OperationCanceledException) when (cancellationToken.IsCancellationRequested) { }
            finally
            {
                lock (gate)
                {
                    waiting--;
                    finished++;
                    changed = true;
                    if (server is not null && answered.Add(address))
                        fresh.Add(server);
                }
            }
        }

        // An answer replaces its server's row; the others keep their saved figures.
        ServerRefreshState State(bool refreshing)
        {
            lock (gate)
                return new([.. fresh, .. earlier.Where(server => !answered.Contains(server.Address))], refreshing,
                    queue.Addresses.Count, finished, fresh.Count, mastersFinished && !mastersAnswered);
        }
    }

    public static ImmutableArray<GameServer> Visible(LauncherLibrary library, ImmutableArray<GameServer> current,
        ServerScope scope, ServerFilters filters, string search, ServerSort sort, bool ascending, CultureInfo? culture = null)
    {
        IEnumerable<GameServer> selected = scope switch
        {
            ServerScope.All => current,
            ServerScope.Favorites => SavedServers(library.Favorites.Order(StringComparer.Ordinal)),
            ServerScope.Recent => SavedServers(library.Recent.Take(30)),
            _ => []
        };
        string value = search.Trim();
        var compare = (culture ?? CultureInfo.CurrentCulture).CompareInfo;
        selected = selected.Where(server => filters.Admits(server) &&
            (value.Length == 0 || compare.IndexOf(SearchText(server), value, CompareOptions.IgnoreCase) >= 0));
        // A comparison by name reads it without its colour codes; each name loses them once, not once per comparison.
        return [.. selected.Select(server => (Server: server, Name: sort == ServerSort.Name ? QuakeColors.Plain(server.Name) : ""))
            .Order(Comparer<(GameServer Server, string Name)>.Create((left, right) =>
            // Without a reply there are no players or ping to compare: those rows come last in either direction.
            sort != ServerSort.Name && left.Server.HasReply != right.Server.HasReply ? right.Server.HasReply.CompareTo(left.Server.HasReply)
            : ascending ? Compare(left, right) : Compare(right, left))).Select(row => row.Server)];

        IEnumerable<GameServer> SavedServers(IEnumerable<string> addresses)
        {
            var byAddress = current.Concat(library.Cache).ToLookup(item => item.Address, StringComparer.Ordinal);
            return addresses.Select(address => byAddress[address].FirstOrDefault() ??
                GameServer.Saved(address, library.RecentServerNames.GetValueOrDefault(address)));
        }

        static string SearchText(GameServer server) => server.HasReply
            ? string.Join(' ', QuakeColors.Plain(server.Name), server.Map, MapCatalog.DisplayName(server.Map), server.Mod, server.Address)
            : string.Join(' ', QuakeColors.Plain(server.Name), server.Address);

        int Compare((GameServer Server, string Name) left, (GameServer Server, string Name) right)
        {
            int order = sort switch
            {
                ServerSort.Players => left.Server.PlayerCount.CompareTo(right.Server.PlayerCount),
                ServerSort.Ping => left.Server.Ping.CompareTo(right.Server.Ping),
                _ => compare.Compare(left.Name, right.Name, CompareOptions.IgnoreCase | CompareOptions.NumericOrdering)
            };
            return order == 0 ? StringComparer.Ordinal.Compare(left.Server.Address, right.Server.Address) : order;
        }
    }

    public static GameServer SavedServer(LauncherLibrary library, string address) =>
        library.Cache.FirstOrDefault(server => server.Address == address) ??
        GameServer.Saved(address, library.RecentServerNames.GetValueOrDefault(address));

    public static string SavedServerStatus(LauncherLibrary library, GameServer server) => server.HasReply ? ""
        : library.SilentAddresses.Contains(server.Address) ? "Didn’t answer"
        : library.Recent.Contains(server.Address) ? "Joined by address" : "Not refreshed yet";

    /// <summary>The details panel's sentence for a saved server without a reply.</summary>
    public static string SavedServerHelp(LauncherLibrary library, GameServer server) => server.HasReply ? ""
        : library.SilentAddresses.Contains(server.Address) ? "It may be offline or busy. Join still tries to connect."
        : "Its name, map and players show here once it answers.";

    public static string? TryAddress(string address)
    {
        try { return LaunchLink.CanonicalAddress(address); }
        catch (FormatException) { return null; }
    }
}

/// <summary>Whom one refresh asks, and in which order: the saved servers, then each one a master names, and last the
/// servers that stayed silent the time before. Nobody is asked twice.</summary>
internal sealed class ServerRefreshQueue
{
    private const int DiscoveredLimit = 2048;
    private readonly ImmutableHashSet<string> silent;
    private readonly Queue<string> next = new(), last = new();
    private readonly HashSet<string> addresses = new(StringComparer.Ordinal);
    private int discovered;

    internal ServerRefreshQueue(LauncherLibrary library, IEnumerable<GameServer> shown)
    {
        silent = library.SilentAddresses;
        Add(library.Favorites.Concat(library.Recent).Concat(shown.Concat(library.Cache).Select(server => server.Address)), int.MaxValue);
    }

    internal IReadOnlyCollection<string> Addresses => addresses;

    internal void Discover(IEnumerable<string> found) => discovered += Add(found, DiscoveredLimit - discovered);

    /// <summary>silentToo: a master has answered (or none will), so the servers it names had their turn first.</summary>
    internal string? Take(bool silentToo) => next.TryDequeue(out string? address) || (silentToo && last.TryDequeue(out address)) ? address : null;

    private int Add(IEnumerable<string> found, int limit)
    {
        int added = 0;
        foreach (string address in found.Select(ServerBrowser.TryAddress).OfType<string>().Order(StringComparer.Ordinal))
        {
            if (added == limit)
                break;
            if (!addresses.Add(address))
                continue;
            (silent.Contains(address) ? last : next).Enqueue(address);
            added++;
        }
        return added;
    }
}

public sealed record ServerAddress(string Address, string? Password)
{
    public PrivateInvitation? Invitation { get; init; }
    public override string ToString() => Address;

    public static ServerAddress? Parse(string input)
    {
        string text = input.Trim();
        foreach (string scheme in new[] { "cod2x://", "cod2://" })
        {
            if (!text.StartsWith(scheme, StringComparison.OrdinalIgnoreCase))
                continue;
            text = text[scheme.Length..];
            if (LaunchLink.TryParse("cod2x://" + text, out var link))
                return new(LaunchLink.CanonicalAddress(link.Address), link.Password.Length > 0 ? link.Password : null);
            break;
        }
        text = Uri.UnescapeDataString(text).Replace('+', ' ').TrimEnd('/').Trim();
        foreach (string prefix in new[] { "connect/", "connect " })
            if (text.StartsWith(prefix, StringComparison.OrdinalIgnoreCase))
                text = text[prefix.Length..].Trim();
        return !text.Contains(' ') && ServerBrowser.TryAddress(text) is { } address ? new(address, null) : null;
    }

    public static string? JoinLink(string address, GameEdition edition = GameEdition.Cod2x) =>
        ServerBrowser.TryAddress(address) is { } normalized
            ? (edition == GameEdition.Original ? "cod2://" : "cod2x://") + "%2Bconnect+" + normalized + "/"
            : null;

    public static string? PasswordProblem(string password) => password.Any(character => character is < ' ' or >= '\x7f' or '"' or ';' or '\\')
        ? "Passwords can’t contain quotation marks, semicolons, backslashes or letters outside plain English." : null;
}

public sealed class ServerPasswordStore(ISecretStore secrets)
{
    public ValueTask<string?> ReadAsync(string address, CancellationToken cancellationToken = default) =>
        secrets.ReadAsync(Slot(address), cancellationToken);

    public ValueTask RememberAsync(string address, string? password, CancellationToken cancellationToken = default)
    {
        if (password is { Length: > 0 } value)
            _ = LaunchLink.Direct(address, value);
        return secrets.WriteAsync(Slot(address), string.IsNullOrEmpty(password) ? null : password, cancellationToken);
    }

    private static string Slot(string address) => "server-password/" + LaunchLink.CanonicalAddress(address);
}

/// <summary>What would stop a join once the game has started, in the order it is asked.</summary>
public enum JoinQuestion { None, PunkBuster, CdKey }

public enum ServerAdmissionAction { Launch, LookUp, CheckInProgress, ConfirmVersion, MissingCod2x }
public sealed record ServerAdmissionResult(ServerAdmissionAction Action, GameEdition Edition, string? Problem = null);

/// <summary>Join attempts share one endpoint-bound edition choice for the current game.</summary>
public sealed class ServerAdmission
{
    private readonly HashSet<string> checkedAddresses = new(StringComparer.Ordinal);
    private readonly HashSet<string> lookingUp = new(StringComparer.Ordinal);
    private string? matchAddress;
    private GameEdition? matchEdition;

    public GameEdition? MatchEdition => matchEdition;
    public void EndGame() { matchAddress = null; matchEdition = null; }

    /// <summary>A server that needs PunkBuster sends this game away, and without a CD key the game joins nothing.
    /// A server that hasn't answered is not called anything.</summary>
    public static JoinQuestion Asks(GameServer? server, bool hasKey, bool tryAnyway = false) =>
        server?.PunkBuster == true && !tryAnyway ? JoinQuestion.PunkBuster
            : hasKey ? JoinQuestion.None : JoinQuestion.CdKey;

    public static GameEdition EditionFor(GameServer? server, GameEdition normal) =>
        server?.IsCod2x == true ? GameEdition.Cod2x : normal;

    public ServerAdmissionResult Evaluate(LaunchLink link, GameServer? server, GameEdition normal,
        IReadOnlySet<GameEdition> installed, bool alwaysUseServerVersion, GameEdition? advertisedEdition = null)
    {
        string address = LaunchLink.CanonicalAddress(link.Address);
        if (server is not null && ServerBrowser.TryAddress(server.Address) != address)
            server = null;
        var needed = server is null && advertisedEdition == GameEdition.Cod2x
            ? GameEdition.Cod2x : EditionFor(server, normal);
        bool confirmed = matchAddress == address && matchEdition == GameEdition.Cod2x;
        EndGame();
        if (server is null && advertisedEdition is null)
        {
            return normal == GameEdition.Original && !checkedAddresses.Contains(address)
                ? new(lookingUp.Add(address) ? ServerAdmissionAction.LookUp : ServerAdmissionAction.CheckInProgress, normal)
                : new(ServerAdmissionAction.Launch, normal);
        }
        if (needed == normal)
            return new(ServerAdmissionAction.Launch, normal);
        if (!installed.Contains(needed))
            return new(ServerAdmissionAction.MissingCod2x, normal,
                "This server runs CoD2x, which this copy of CoD2 Unbound doesn’t include. Reinstall the app to get it.");
        if (!confirmed && !alwaysUseServerVersion)
            return new(ServerAdmissionAction.ConfirmVersion, needed);
        AcceptVersion(address, needed);
        return new(ServerAdmissionAction.Launch, needed);
    }

    public void AcceptVersion(string address, GameEdition edition)
    {
        matchAddress = LaunchLink.CanonicalAddress(address);
        matchEdition = edition;
    }

    public void LookUpFinished(string address, bool cancelled)
    {
        string canonical = LaunchLink.CanonicalAddress(address);
        lookingUp.Remove(canonical);
        if (!cancelled)
            checkedAddresses.Add(canonical);
    }
}
