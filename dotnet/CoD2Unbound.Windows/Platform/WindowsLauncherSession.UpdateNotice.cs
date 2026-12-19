using System.Collections.Immutable;
using CoD2Unbound.Core;

namespace CoD2Unbound.Windows.Platform;

/// The first opening after the launcher's own update (UpdateInstalledRecord and UpdateInstalledNotice in the shared
/// core): the record the version before leaves, Home's line until it is dismissed, and the servers the update stopped.
internal sealed partial class WindowsLauncherSession
{
    private ImmutableArray<string> serversStoppedForUpdate = [];
    private UpdateInstalledRecord? installedRecord;

    /// For the whole of this opening (Settings › Updates keeps its title); null after a first install.
    internal UpdateInstalledNotice? InstalledNotice { get; private set; }

    /// Home shows the line until Dismiss, What's New or Start Server(s).
    internal bool InstalledNoticeOnHome { get; private set; }

    /// The version without its build part ("0.5.2" for "0.5.2+3.gabc"), as a release names it.
    private string ReleaseVersion => Version.Split('+')[0];

    /// Reads and removes the record at start. An update installed by a version that wrote no record (0.5.1 and
    /// earlier) still says so, from Setup's own result, without the version before or any stopped server.
    private async Task ReadInstalledRecordAsync()
    {
        ImmutableArray<byte>? bytes = null;
        try
        {
            await UpdateNoticeFixture.PrepareAsync(folder, Version);
            bytes = await folder.ReadAsync(UpdateInstalledRecord.FileName, default);
            if (bytes is not null)
                await folder.DeleteAsync(UpdateInstalledRecord.FileName, default);
        }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException) { }
        installedRecord = bytes is { } read ? UpdateInstalledRecord.Parse(read.AsSpan()) : null;
        InstalledNotice = UpdateInstalledNotice.From(installedRecord, Version, ReleaseVersion) ??
            (lastUpdateOutcome == UpdateOutcome.Installed ? new UpdateInstalledNotice(Version, "") : null);
        if (InstalledNotice is null)
            installedRecord = null;
        InstalledNoticeOnHome = InstalledNotice is not null;
    }

    /// The servers the confirmed install stopped, for the record written just before Setup takes over.
    internal void NoteServersStoppedForUpdate(IEnumerable<string> ids) => serversStoppedForUpdate = [.. ids];

    private async Task WriteInstalledRecordAsync()
    {
        if (Updates.State.AvailableVersion is not { } next)
            return;
        try
        {
            await folder.WriteAsync(UpdateInstalledRecord.FileName,
                [.. new UpdateInstalledRecord(Version, next, serversStoppedForUpdate).Serialize()], default);
        }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException) { }
    }

    /// The saved servers the update stopped that are still stopped now, in the Hosting list's order.
    private async Task<ImmutableArray<HostedServer>> StillStoppedAsync()
    {
        if (installedRecord?.StoppedServers is not { IsDefaultOrEmpty: false } ids)
            return [];
        var saved = await Hosting.ReadAsync();
        return [.. saved.Where(server => ids.Contains(server.Id, StringComparer.OrdinalIgnoreCase) && !Hosting.IsActive(server.Id))];
    }

    /// The notice with the stopped servers that are still stopped, or null when Home has nothing to say.
    internal async Task<UpdateInstalledNotice?> ReadHomeInstalledNoticeAsync()
    {
        if (!InstalledNoticeOnHome || InstalledNotice is not { } notice)
            return null;
        try { return notice.WithStopped((await StillStoppedAsync()).Select(server => server.Name)); }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException) { return notice; }
    }

    internal void DismissInstalledNotice() => InstalledNoticeOnHome = false;

    /// Start Server(s) on Home's line: starts what the update stopped and ends the line.
    internal async Task StartServersStoppedForUpdateAsync()
    {
        DismissInstalledNotice();
        foreach (var server in await StillStoppedAsync())
        {
            try
            {
                await Hosting.StartAsync(server, Setup.DataPath);
                if (Hosting.IsActive(server.Id))
                    Record(new(UsageKind.HostingStarted,
                        server.Reach == HostedReach.Listed && !Hosting.LoopbackOnly ? 1 : 0, (int)server.Engine));
                else
                    ShowError(UsageProblem.Hosting);
            }
            catch (Exception error) when (error is IOException or UnauthorizedAccessException or LaunchPlanException)
            {
                ShowError(UsageProblem.Hosting);
                throw;
            }
        }
    }
}
