using System.Collections.Immutable;
using System.Text.Json;

namespace CoD2Unbound.Core;

public enum UpdatePhase { Idle, Checking, Offered, Downloading, Verifying, Ready, Installing, Installed, StoppingServers }
public enum UpdateFailureStage { Check, Install }
public enum UpdateIssue { None, Refused, Interrupted, ProtectedLocation, SetupFailed, Unexpected, CheckUnavailable }
public sealed class UpdateHeldException(UpdateBlock reason) : IOException
{
    public UpdateBlock Reason { get; } = reason;
}
public sealed record LauncherUpdateState(UpdatePhase Phase = UpdatePhase.Idle, bool WasChecked = false, string? Message = null,
    UpdateFailureStage? FailedStage = null, string? AvailableVersion = null, ReleaseOffer? Offer = null, Uri? ReleaseUrl = null,
    ImmutableArray<ReleaseNoteItem> Notes = default, int? ProgressPercent = null,
    long DownloadedBytes = 0, DateTimeOffset? CheckedAt = null, UpdateIssue Issue = UpdateIssue.None,
    UpdateBlock? Hold = null)
{
    public bool CanCancel => Phase is UpdatePhase.Checking or UpdatePhase.Downloading or UpdatePhase.Verifying or UpdatePhase.StoppingServers;
    public bool IsBusy => CanCancel || Phase == UpdatePhase.Installing;
    /// <summary>Servers the player agreed to stop that were still running when the install gave up: set with a
    /// failed install (Issue Unexpected) or a hold for hosted servers, empty otherwise. See LauncherUpdates.StopFailure.</summary>
    public ImmutableArray<UpdateHostedServer> NotStopped { get; init; } = [];
}
public sealed record LauncherUpdateCheck(LauncherUpdateState State, LauncherLibrary Library, string? NotifyVersion);
public sealed record LauncherActivity(bool GameRunning, bool ServersRunning);

public interface ILauncherReleaseSource
{
    ValueTask<ReleaseFeed> ReleasesAsync(TimeZoneInfo timeZone, CancellationToken cancellationToken);
    ValueTask<ImmutableArray<byte>?> NewsAsync(CancellationToken cancellationToken);
    // News null means keep the prior copy. A missing project file is an explicit empty feed.
}

public interface IWindowsLauncherUpdate
{
    // Own private temporary files until disposal. Verify the expected checksum and the pinned
    // signing publisher before publication. Encapsulate staging, trust checks and installer handoff.
    void CheckInstallLocation();
    ValueTask<IStagedLauncherUpdate> DownloadAsync(ReleaseOffer offer, Action<long> progress, CancellationToken cancellationToken);
    // Takes the same cross-process interlock as game launch and Hosting start, then checks live processes.
    ValueTask<IUpdateInstallLease> AcquireInstallLeaseAsync(CancellationToken cancellationToken);
}
public interface IStagedLauncherUpdate : IAsyncDisposable
{
    ValueTask VerifyAsync(CancellationToken cancellationToken);
    ValueTask InstallAsync(CancellationToken cancellationToken);
}
public interface IUpdateInstallLease : IAsyncDisposable
{
    LauncherActivity Activity { get; }
}

public sealed class LauncherUpdates(ILauncherReleaseSource source, TimeProvider clock, string currentVersion,
    Func<string, IEnumerable<ReleaseAsset>, ReleaseOffer?> selectOffer, TimeZoneInfo timeZone,
    Func<string, string, bool>? isNewer = null, Action<string>? diagnostic = null,
    Func<string, IEnumerable<ReleaseAsset>, string>? describeRefusal = null)
{
    private const string Unanswered =
        "The update server didn’t answer. Check your connection and try again. Your current version keeps working.";
    private static readonly Uri ReleasesPage = new("https://github.com/cod2unbound/cod2-unbound/releases");
    private LauncherUpdateState state = new(Notes: []);
    private int busy;
    private IStagedLauncherUpdate? verified;
    private ImmutableArray<UpdateHostedServer> notStopped = [];
    private Func<LauncherLibrary, LauncherLibrary>? listed;
    public LauncherUpdateState State => Volatile.Read(ref state);
    /// <summary>The confirmed servers that didn't stop, with the card's pair and the reason; null otherwise.</summary>
    public UpdateStopFailure? StopFailure => State.NotStopped.IsDefaultOrEmpty ? null
        : new(currentVersion, [.. State.NotStopped.Select(server => server.PlainName)]);
    public event Action<LauncherUpdateState>? Changed;

    /// <summary>The version an earlier opening found, offered again without asking anybody, until this one has caught up.</summary>
    public LauncherLibrary RestoreFound(LauncherLibrary library)
    {
        if (library.FoundUpdate is not { } found)
            return library;
        if (!IsNewer(found.Version))
            return library with { FoundUpdate = null };
        if (selectOffer(found.Version, found.Assets) is { } offer)
            Publish(new(Phase: UpdatePhase.Offered, WasChecked: true, AvailableVersion: found.Version,
                ReleaseUrl: ReleaseNotes.BrowserLink(found.Link), Offer: offer with { ListedByGitHub = found.ListedByGitHub },
                Notes: found.Notes, CheckedAt: library.DispatchesCheckedAt));
        return library;
    }

    /// <summary>What the list said when Install asked for it, for the next opening. Save it after an install that didn't
    /// go through.</summary>
    public LauncherLibrary KeepListed(LauncherLibrary library) => listed?.Invoke(library) ?? library;

    private bool IsNewer(string version) => (isNewer ?? ReleaseNotes.IsNewer)(version, currentVersion);

    public void RestoreInstallResult(bool installed, DateTimeOffset? checkedAt = null) =>
        Publish(new(Phase: installed ? UpdatePhase.Installed : UpdatePhase.Idle, WasChecked: true,
            FailedStage: installed ? null : UpdateFailureStage.Install, ReleaseUrl: ReleasesPage, Notes: [],
            CheckedAt: checkedAt, Issue: installed ? UpdateIssue.None : UpdateIssue.SetupFailed));

    public void RefreshInstallBlock(LauncherActivity activity)
    {
        var snapshot = State;
        var hold = ReleasePackage.Block(activity.GameRunning, activity.ServersRunning);
        if (snapshot.Phase == UpdatePhase.Ready && hold != snapshot.Hold && Volatile.Read(ref busy) == 0)
            Publish(snapshot with { Hold = hold });
    }

    public async ValueTask DiscardVerifiedAsync()
    {
        var staged = Interlocked.Exchange(ref verified, null);
        if (staged is not null)
            await staged.DisposeAsync().ConfigureAwait(false);
    }

    public static bool AutoCheckDue(DateTimeOffset now, DateTimeOffset? attempted, DateTimeOffset? checkedAt, bool gameRunning) =>
        !gameRunning && now >= NextDue(attempted, checkedAt);
    public static TimeSpan WaitForAutomaticCheck(DateTimeOffset now, DateTimeOffset? attempted, DateTimeOffset? checkedAt) =>
        TimeSpan.FromSeconds(Math.Clamp((NextDue(attempted, checkedAt) - now).TotalSeconds, 300, 3600));

    public async Task<LauncherUpdateCheck> CheckAsync(LauncherLibrary library, bool automatic = false,
        CancellationToken cancellationToken = default)
    {
        if (State.Phase is UpdatePhase.Ready or UpdatePhase.Installing || Interlocked.Exchange(ref busy, 1) != 0)
            return new(State, library, null);
        var before = State;
        Publish(before with { Phase = UpdatePhase.Checking, WasChecked = before.WasChecked || !automatic,
            Message = null, Issue = UpdateIssue.None, FailedStage = null });
        try
        {
            var release = await source.ReleasesAsync(timeZone, cancellationToken).ConfigureAwait(false);
            NewsFeed? news = null;
            try
            {
                if (await source.NewsAsync(cancellationToken).ConfigureAwait(false) is { } bytes)
                    news = bytes.IsEmpty ? new([], null) : NewsFeed.Parse(bytes.AsMemory(), clock.GetUtcNow(), timeZone);
            }
            catch (Exception error) when (IsFetchError(error, cancellationToken)) { }
            cancellationToken.ThrowIfCancellationRequested();
            var (found, keep) = Read(release);
            library = keep(library) with { News = news?.Items ?? library.News, NewsNext = news is null ? library.NewsNext : news.Next };
            Publish(found);
            return new(State, library, automatic ? found.Offer?.Version : null);
        }
        catch (OperationCanceledException) when (cancellationToken.IsCancellationRequested)
        {
            Publish(before);
            return new(State, library, null);
        }
        catch (Exception error) when (IsFetchError(error, cancellationToken))
        {
            LogError(error);
            Publish(automatic ? before : State with { Phase = UpdatePhase.Idle, FailedStage = UpdateFailureStage.Check,
                Issue = UpdateIssue.CheckUnavailable,
                Message = Unanswered });
            return new(State, library, null);
        }
        finally { Volatile.Write(ref busy, 0); }
    }

    // What the release list says now: the state to show, and what the library remembers of it.
    private (LauncherUpdateState State, Func<LauncherLibrary, LauncherLibrary> Keep) Read(ReleaseFeed release)
    {
        var now = clock.GetUtcNow();
        string? version = release.LatestVersion is { } latest && IsNewer(latest) ? latest : null;
        var offer = version is null ? null : selectOffer(version, release.LatestAssets);
        LauncherUpdateState next;
        if (offer is not null)
            next = new(Phase: UpdatePhase.Offered, WasChecked: true, AvailableVersion: version, ReleaseUrl: release.LatestUrl,
                Offer: offer with { ListedByGitHub = release.ListedByGitHub }, Notes: release.LatestNotes, CheckedAt: now);
        else if (version is not null)
        {
            diagnostic?.Invoke(describeRefusal?.Invoke(version, release.LatestAssets) ?? "The release did not provide a valid Windows Setup.");
            next = new(WasChecked: true, AvailableVersion: version, Issue: UpdateIssue.Refused,
                FailedStage: UpdateFailureStage.Check, ReleaseUrl: release.LatestUrl ?? ReleasesPage, Notes: [], CheckedAt: now);
        }
        else
            next = new(WasChecked: true, Notes: [], CheckedAt: now);
        var found = offer is null ? null : new FoundUpdate(version!, release.LatestUrl?.OriginalString, release.ListedByGitHub,
            [.. release.LatestAssets.Where(asset => asset.Url == offer.Archive.Url || asset.Url == offer.Checksums)], release.LatestNotes);
        return (next, library => library with
        {
            Dispatches = release.Dispatches.IsEmpty ? library.Dispatches : release.Dispatches,
            Releases = [.. release.Details.Concat(library.Releases)
                .Where(item => item.Version == currentVersion || item.Version == release.LatestVersion)
                .DistinctBy(item => item.Version).OrderByDescending(item => item.Version == currentVersion).Take(2)],
            DispatchesCheckedAt = now, FoundUpdate = found
        });
    }

    // Install asks for the list first: what an earlier check found can have been taken back or followed by a newer one.
    // Null when nothing can be installed any more; the state then says why.
    private async Task<ReleaseOffer?> ListedNowAsync(LauncherUpdateState before, ReleaseOffer offer, CancellationToken cancellationToken)
    {
        Publish(before with { Phase = UpdatePhase.Checking, FailedStage = null, Message = null, Issue = UpdateIssue.None, Hold = null });
        ReleaseFeed release;
        try { release = await source.ReleasesAsync(timeZone, cancellationToken).ConfigureAwait(false); }
        catch (Exception error) when (IsFetchError(error, cancellationToken))
        {
            Publish(State with { Message = Unanswered });
            throw new LauncherUpdateException(Unanswered, error, UpdateIssue.Unexpected);
        }
        cancellationToken.ThrowIfCancellationRequested();
        var (now, keep) = Read(release);
        listed = keep;
        if (now.Offer == offer)
            return offer;
        await DiscardVerifiedAsync().ConfigureAwait(false);
        Publish(now.Offer is not null || now.Issue == UpdateIssue.Refused ? now : now with
        {
            FailedStage = UpdateFailureStage.Install, Issue = UpdateIssue.Unexpected, Message = UpdateWords.Withdrawn(offer.Version)
        });
        return now.Offer;
    }

    public UpdateInstallAction GetInstallAction(LauncherActivity activity, ImmutableArray<UpdateHostedServer> servers)
    {
        var snapshot = State;
        bool canInstall = snapshot.Offer is not null && snapshot.Issue != UpdateIssue.ProtectedLocation &&
            !snapshot.IsBusy && Volatile.Read(ref busy) == 0 && !activity.GameRunning &&
            (!activity.ServersRunning || !servers.IsDefaultOrEmpty);
        return new(snapshot.Offer, canInstall, servers.IsDefault ? [] : servers);
    }

    // Keep the action from the click and pass it only after the confirmation is accepted, if shown.
    public Task<LauncherUpdateState> InstallAsync(IWindowsLauncherUpdate adapter, UpdateInstallAction action,
        Func<(LauncherActivity Activity, ImmutableArray<UpdateHostedServer> Servers)> observe,
        Func<string, Task> stopServer, CancellationToken cancellationToken = default) =>
        !action.CanInstall ? Task.FromResult(State) : InstallCoreAsync(adapter, cancellationToken, action.Offer,
            () => StopBeforeDownloadAsync(action, observe, stopServer, cancellationToken));

    public Task<LauncherUpdateState> InstallAsync(IWindowsLauncherUpdate adapter, CancellationToken cancellationToken = default) =>
        InstallCoreAsync(adapter, cancellationToken);

    private async Task<UpdateBlock?> StopBeforeDownloadAsync(UpdateInstallAction action,
        Func<(LauncherActivity Activity, ImmutableArray<UpdateHostedServer> Servers)> observe,
        Func<string, Task> stopServer, CancellationToken cancellationToken)
    {
        cancellationToken.ThrowIfCancellationRequested();
        var (activity, servers) = observe();
        if (activity.GameRunning)
            return UpdateBlock.GameRunning;
        if (servers.IsDefaultOrEmpty)
            return activity.ServersRunning ? UpdateBlock.ServersRunning : null;
        var confirmed = action.Servers.Select(server => server.Id).ToHashSet(StringComparer.OrdinalIgnoreCase);
        if (servers.Any(server => !confirmed.Contains(server.Id)))
            return UpdateBlock.ServersRunning;

        // The adapter publishes its refreshed Hosting state on the calling thread after each server exits.
        Publish(State with { Phase = UpdatePhase.StoppingServers, FailedStage = null, Issue = UpdateIssue.None, Hold = null,
            Message = action.Servers.Length == 1 ? "Stopping your server…" : "Stopping your servers…" });
        try
        {
            foreach (var server in servers)
                await stopServer(server.Id);
        }
        catch (Exception) when (!cancellationToken.IsCancellationRequested)
        {
            notStopped = StillRunning(confirmed, observe().Servers);
            throw;
        }

        cancellationToken.ThrowIfCancellationRequested();
        var (after, remaining) = observe();
        notStopped = StillRunning(confirmed, remaining);
        return ReleasePackage.Block(after.GameRunning, after.ServersRunning || !remaining.IsDefaultOrEmpty);
    }

    private static ImmutableArray<UpdateHostedServer> StillRunning(HashSet<string> confirmed, ImmutableArray<UpdateHostedServer> running) =>
        running.IsDefaultOrEmpty ? [] : [.. running.Where(server => confirmed.Contains(server.Id))];

    private async Task<LauncherUpdateState> InstallCoreAsync(IWindowsLauncherUpdate adapter,
        CancellationToken cancellationToken, ReleaseOffer? expectedOffer = null, Func<Task<UpdateBlock?>>? beforeDownload = null)
    {
        if (Interlocked.Exchange(ref busy, 1) != 0)
            return State;
        var before = State;
        bool keepVerified = false;
        notStopped = [];
        try
        {
            if (before.Offer is not { } offer || !IsNewer(offer.Version) ||
                (expectedOffer is not null && (offer != expectedOffer || before.Phase == UpdatePhase.Installing)))
            {
                keepVerified = true;
                return State;
            }
            adapter.CheckInstallLocation();
            // Before a server is stopped for it, and back on the caller's thread, where the servers are looked at.
            if (await ListedNowAsync(before, offer, cancellationToken) is not { } current)
                return State;
            if (current != offer)
                (before, offer) = (State, current);
            if (beforeDownload is not null && await beforeDownload().ConfigureAwait(false) is { } earlyBlock)
            {
                keepVerified = true;
                Publish(before with { Hold = earlyBlock, NotStopped = earlyBlock == UpdateBlock.ServersRunning ? notStopped : [] });
                return State;
            }
            if (verified is null)
            {
                Publish(State with { Phase = UpdatePhase.Downloading, FailedStage = null, Message = null,
                    Issue = UpdateIssue.None, ProgressPercent = 0, DownloadedBytes = 0, Hold = null });
                verified = await adapter.DownloadAsync(offer, bytes =>
                {
                    int percent = (int)(bytes * 100 / offer.Archive.Size);
                    if (percent != State.ProgressPercent)
                        Publish(State with { ProgressPercent = percent, DownloadedBytes = bytes });
                }, cancellationToken).ConfigureAwait(false);
                Publish(State with { Phase = UpdatePhase.Verifying, ProgressPercent = null, DownloadedBytes = offer.Archive.Size });
                await verified.VerifyAsync(cancellationToken).ConfigureAwait(false);
            }
            await using var lease = await adapter.AcquireInstallLeaseAsync(cancellationToken).ConfigureAwait(false);
            if (ReleasePackage.Block(lease.Activity.GameRunning, lease.Activity.ServersRunning) is { } block)
                throw new UpdateHeldException(block);

            cancellationToken.ThrowIfCancellationRequested();
            Publish(State with { Phase = UpdatePhase.Installing, Hold = null,
                Message = State.Phase == UpdatePhase.StoppingServers ? null : State.Message });
            await verified.InstallAsync(CancellationToken.None).ConfigureAwait(false);
        }
        catch (UpdateHeldException error)
        {
            keepVerified = true;
            diagnostic?.Invoke(error.Reason == UpdateBlock.GameRunning ? "Setup handoff held for the game." : "Setup handoff held for hosted servers.");
            Publish(State with { Phase = UpdatePhase.Ready, Hold = error.Reason,
                Message = State.Phase == UpdatePhase.StoppingServers ? null : State.Message });
        }
        catch (OperationCanceledException) when (cancellationToken.IsCancellationRequested)
        {
            string message = State.Phase == UpdatePhase.StoppingServers
                ? "Update cancelled. This version is unchanged." : "Download cancelled.";
            Publish(State with { Phase = UpdatePhase.Offered, Message = message, ProgressPercent = null, Hold = null });
        }
        catch (Exception error)
        {
            LogError(error);
            Publish(State with { Phase = UpdatePhase.Idle, FailedStage = UpdateFailureStage.Install, ProgressPercent = null, Hold = null,
                Message = State.Phase == UpdatePhase.StoppingServers ? null : State.Message,
                Issue = error is LauncherUpdateException refusal ? refusal.Issue : UpdateIssue.Unexpected,
                NotStopped = State.Phase == UpdatePhase.StoppingServers ? notStopped : [] });
        }
        finally
        {
            try
            {
                if (!keepVerified)
                    await DiscardVerifiedAsync().ConfigureAwait(false);
            }
            finally { Volatile.Write(ref busy, 0); }
        }
        return State;
    }

    private void LogError(Exception error) => diagnostic?.Invoke(error is LauncherUpdateException known
        ? $"{known.Message} ({(known.InnerException ?? known).HResult:X8})"
        : $"Update operation failed ({error.GetType().Name}, {error.HResult:X8}).");

    public async Task AutoCheckAsync(Func<DateTimeOffset?> attempted, Func<LauncherLibrary> library, Action<DateTimeOffset> recordAttempt,
        Func<bool> gameRunning, Action<LauncherUpdateCheck> publish, CancellationToken cancellationToken)
    {
        await Task.Delay(TimeSpan.FromSeconds(8), clock, cancellationToken).ConfigureAwait(false);
        while (!cancellationToken.IsCancellationRequested)
        {
            var saved = library();
            var now = clock.GetUtcNow();
            var lastAttempt = attempted();
            var wait = WaitForAutomaticCheck(now, lastAttempt, saved.DispatchesCheckedAt);
            if (Volatile.Read(ref busy) == 0 && AutoCheckDue(now, lastAttempt, saved.DispatchesCheckedAt, gameRunning()))
            {
                recordAttempt(now);
                publish(await CheckAsync(saved, automatic: true, cancellationToken).ConfigureAwait(false));
            }
            await Task.Delay(wait, clock, cancellationToken).ConfigureAwait(false);
        }
    }

    private void Publish(LauncherUpdateState next)
    {
        // The servers that didn't stop belong only to the failure or the hold that reported them.
        if (!next.NotStopped.IsDefaultOrEmpty && next.Hold != UpdateBlock.ServersRunning &&
            !(next.FailedStage == UpdateFailureStage.Install && next.Issue == UpdateIssue.Unexpected))
            next = next with { NotStopped = [] };
        Volatile.Write(ref state, next);
        Changed?.Invoke(next);
    }

    private static DateTimeOffset NextDue(DateTimeOffset? attempt, DateTimeOffset? check)
    {
        var last = attempt.GetValueOrDefault() > check.GetValueOrDefault() ? attempt.GetValueOrDefault() : check.GetValueOrDefault();
        return last > DateTimeOffset.MaxValue.AddDays(-1) ? DateTimeOffset.MaxValue : last.AddDays(1);
    }

    private static bool IsFetchError(Exception error, CancellationToken cancellationToken) =>
        error is IOException or HttpRequestException or JsonException or UnauthorizedAccessException ||
        (error is OperationCanceledException && !cancellationToken.IsCancellationRequested);
}

public sealed class LauncherSettingsSession(GameSettings initial, GameSettingsStorage storage, TimeProvider clock)
{
    private readonly SemaphoreSlim gate = new(1);
    private GameSettings working = initial;
    private GameSettings saved = initial;
    private long edited;
    public GameSettings Working => Volatile.Read(ref working);
    public GameSettings Saved => Volatile.Read(ref saved);

    public void Replace(GameSettings value)
    {
        Volatile.Write(ref edited, clock.GetTimestamp());
        Volatile.Write(ref working, value);
    }

    public void Reset(GameSettings defaults) => Replace(Working.Reset(defaults));

    public async Task SaveAfterQuietAsync(CancellationToken cancellationToken = default)
    {
        var quiet = TimeSpan.FromMilliseconds(250);
        while (quiet - clock.GetElapsedTime(Volatile.Read(ref edited)) is { Ticks: > 0 } remaining)
            await Task.Delay(remaining, clock, cancellationToken).ConfigureAwait(false);
        await FlushAsync(cancellationToken).ConfigureAwait(false);
    }

    public async Task FlushAsync(CancellationToken cancellationToken = default)
    {
        await gate.WaitAsync(cancellationToken).ConfigureAwait(false);
        try
        {
            var candidate = Working;
            if (Saved == candidate)
                return;
            await storage.WriteAsync(candidate, cancellationToken).ConfigureAwait(false);
            Volatile.Write(ref saved, candidate);
        }
        finally { gate.Release(); }
    }
}

public sealed record AdvancedSettingsReview(GameSettings? Candidate, string? Problem, ImmutableArray<int> LoadoutOwnedLines);

public static class AdvancedSettings
{
    public static AdvancedSettingsReview Inspect(GameSettings current, string draft, bool usesLoadouts,
        Func<GameSettings, string?> validateLargestStart)
    {
        var ignored = ImmutableArray.CreateBuilder<int>();
        string[] lines = draft.Split('\n');
        for (int index = 0; index < lines.Length; index++)
        {
            string line = lines[index];
            if (string.IsNullOrWhiteSpace(line))
                continue;
            var pair = GameSettings.AdvancedPair(line);
            try { _ = (current with { Advanced = line }).Dvars(); }
            catch (LaunchPlanException)
            {
                string problem = pair?.Name.Equals("r_mode", StringComparison.OrdinalIgnoreCase) == true
                    ? usesLoadouts ? "The resolution belongs to each loadout. Change it in Configs." : "Choose the resolution in Settings › Display."
                    : $"Line {index + 1} can’t be used. Enter one setting and its value, without quotes or semicolons. Paths, passwords and your CD key are set by the app.";
                return new(null, problem, ignored.ToImmutable());
            }
            if (usesLoadouts && pair is { } value && !GameSettings.MachineDvarNames.Contains(value.Name))
                ignored.Add(index + 1);
        }
        var candidate = current with { Advanced = draft };
        try { _ = candidate.Dvars(); }
        catch (LaunchPlanException) { return new(null, "These options are too long. Remove some lines and try again.", ignored.ToImmutable()); }
        string? failure = validateLargestStart(candidate);
        return new(failure is null ? candidate : null, failure, ignored.ToImmutable());
    }
}
