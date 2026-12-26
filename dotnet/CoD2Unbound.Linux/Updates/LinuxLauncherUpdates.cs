using System.Collections.Immutable;
using CoD2Unbound.Core;

namespace CoD2Unbound.Linux;

// Only checks and notices. No in-place installation, package transfers or server controls.
internal sealed class LinuxLauncherUpdates(string version, LinuxUpdatePolicy policy, LinuxServerBrowser browser,
    ReleaseDownload? download = null, TimeProvider? clock = null, TimeZoneInfo? timeZone = null)
{
    private readonly LauncherUpdates updates = new(new LinuxReleaseSource(policy, download), clock ?? TimeProvider.System,
        version, policy.Select, timeZone ?? TimeZoneInfo.Local);
    private readonly HashSet<string> shown = new(StringComparer.Ordinal);
    private DateTimeOffset? attempted;
    private UpdateInstalledRecord? record;
    private bool dismissed;

    internal LauncherUpdateState State => updates.State;
    internal bool CanCheck => policy.AssetName is not null && !State.IsBusy;
    internal string Instructions => policy.Instructions;
    internal string Status => State switch
    {
        _ when policy.AssetName is null => Instructions,
        { Phase: UpdatePhase.Checking } => "Checking for updates…",
        { Issue: UpdateIssue.CheckUnavailable } => "Couldn’t check for updates. Check your connection and try again.",
        { Issue: UpdateIssue.Refused } => "The release did not list a valid package and checksum for this installation.",
        { Phase: UpdatePhase.Offered, AvailableVersion: { } latest } => $"CoD2 Unbound {latest} is available.",
        _ when InstalledNotice is { } notice => notice.SettingsTitle,
        { WasChecked: true } => "No newer Linux package was listed.",
        _ => "Not checked yet."
    };

    internal event Action<LauncherUpdateState> Changed
    {
        add => updates.Changed += value;
        remove => updates.Changed -= value;
    }

    internal async Task RestoreFoundAsync(CancellationToken token = default)
    {
        token.ThrowIfCancellationRequested();
        var library = browser.Library;
        if (library.FoundUpdate is not { } found || updates.RestoreFound(library).FoundUpdate is not null)
            return;
        try
        {
            await browser.UpdateLibraryAsync(current => current.FoundUpdate == found
                ? current with { FoundUpdate = null } : current, token).ConfigureAwait(false);
        }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException) { }
    }

    internal TimeSpan WaitForAutomaticCheck() => LauncherUpdates.WaitForAutomaticCheck(
        (clock ?? TimeProvider.System).GetUtcNow(), attempted, browser.Library.DispatchesCheckedAt);

    internal async Task<string?> CheckAsync(bool automatic, GameSettings settings, LauncherActivity activity,
        CancellationToken token = default)
    {
        token.ThrowIfCancellationRequested();
        if (!CanCheck)
            return null;
        var previous = browser.Library;
        if (automatic)
        {
            var now = (clock ?? TimeProvider.System).GetUtcNow();
            if (!settings.CheckUpdatesAutomatically ||
                !LauncherUpdates.AutoCheckDue(now, attempted, previous.DispatchesCheckedAt, activity.GameRunning))
                return null;
            attempted = now;
        }
        var result = await updates.CheckAsync(previous, automatic, token).ConfigureAwait(false);
        var next = result.Library;
        if (!ReferenceEquals(next, previous))
        {
            // The browser may have saved a favorite or a server reply while the feed was in flight.
            await browser.UpdateLibraryAsync(current => current with
            {
                Dispatches = next.Dispatches, DispatchesCheckedAt = next.DispatchesCheckedAt,
                News = next.News, NewsNext = next.NewsNext, Releases = next.Releases, FoundUpdate = next.FoundUpdate
            }, token).ConfigureAwait(false);
        }
        return result.NotifyVersion;
    }

    // Called on the presentation thread with the version nominated by an automatic check.
    internal async Task<bool> NotifyAsync(string? automaticVersion, bool foreground, LauncherActivity activity,
        Func<string, bool>? deliver, CancellationToken token = default)
    {
        token.ThrowIfCancellationRequested();
        if (automaticVersion is null || deliver is null || State.Phase != UpdatePhase.Offered ||
            State.AvailableVersion != automaticVersion || shown.Contains(automaticVersion) ||
            !UpdateNotification.ShouldShow(automaticVersion, foreground, activity, true, browser.Library.NotifiedUpdates) ||
            !deliver(automaticVersion))
            return false;
        shown.Add(automaticVersion);
        await browser.UpdateLibraryAsync(current => current with
        {
            NotifiedUpdates = [.. current.NotifiedUpdates.Append(automaticVersion).Distinct(StringComparer.Ordinal)]
        }, token).ConfigureAwait(false);
        return true;
    }

    internal UpdateInstalledNotice? InstalledNotice { get; private set; }

    // An external package operation may leave a receipt. A first install or an absent receipt says nothing.
    internal async Task LoadNoticeAsync(ISettingsFolder state, CancellationToken token = default)
    {
        if (InstalledNotice is not null)
            return;
        try
        {
            if (await state.ReadAsync(UpdateInstalledRecord.FileName, token).ConfigureAwait(false) is not { } bytes)
                return;
            await state.DeleteAsync(UpdateInstalledRecord.FileName, token).ConfigureAwait(false);
            if (UpdateInstalledRecord.Parse(bytes.AsSpan()) is { } saved && ReleaseNotes.IsNewer(saved.To, saved.From) &&
                UpdateInstalledNotice.From(saved, version, version.Split('+')[0]) is { } notice)
            {
                record = saved;
                InstalledNotice = notice;
            }
        }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException) { }
    }

    private ImmutableArray<HostedServer> stopped = [];
    private UpdateInstalledNotice? displayed;

    internal async Task<UpdateInstalledNotice?> ReadHomeNoticeAsync(LinuxHostingProfiles profiles, CancellationToken token)
    {
        displayed = null;
        stopped = [];
        if (dismissed || record is not { } saved || InstalledNotice is not { } notice) return null;
        if (saved.StoppedServers.IsDefaultOrEmpty) return notice;
        try
        {
            stopped = await profiles.StillStoppedAsync(saved.StoppedServers, token);
            return displayed = notice.WithStopped(stopped.Select(server => server.Name));
        }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException or System.Text.Json.JsonException)
        {
            // The installation still completed. No server action is possible without a reliable list.
            return notice;
        }
    }

    // Only the foreground command for this particular notice may consume its restart list.
    internal async Task<ImmutableArray<HostedServer>> TakeStoppedAsync(UpdateInstalledNotice shown,
        LinuxHostingProfiles profiles, CancellationToken token)
    {
        if (dismissed || !ReferenceEquals(displayed, shown) || stopped.IsEmpty || record is null) return [];
        var previous = stopped;
        displayed = null;
        stopped = [];
        var current = await profiles.StillStoppedAsync(record.StoppedServers, token);
        if (current.Length != previous.Length ||
            !current.Zip(previous, LinuxHostingProfiles.Matches).All(match => match)) return [];
        DismissNotice();
        return current;
    }

    internal void DismissNotice()
    {
        dismissed = true;
        displayed = null;
        stopped = [];
    }
}
