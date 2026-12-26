using System.Collections.Immutable;
using CoD2Unbound.Core;

namespace CoD2Unbound.Windows.Views;

/// Fixture builds only: Settings › Updates and Home with an update offered while made-up servers run, pictured
/// without a real server or a real update. COD2_UNBOUND_TEST_UPDATE_VIEW names the servers (none, one, two, or
/// unknown for a server whose player count is unavailable), then optional steps separated by colons: home (stay on
/// Home), ask (click Install and leave the question open), stopping (confirmed, and the servers never finish
/// stopping), failed (stopping fails), cancelled (Cancel while stopping), game (a game is running), handover (Install
/// closes the launcher as if Setup had started; nothing is downloaded or run). With real in
/// place of the servers, the server the Hosting fixture started is used as it is: ask, or confirm (stop it for
/// real; the download then fails in the offline guest). The offer comes from the release list in
/// COD2_UNBOUND_TEST_RELEASES. Public builds compile the empty half.
internal static class UpdateFixture
{
#if UPDATE_FIXTURES
    internal static readonly string[] Steps = Platform.WindowsLauncherSession.HasFixtureHome &&
        Environment.GetEnvironmentVariable("COD2_UNBOUND_TEST_UPDATE_VIEW") is { Length: > 0 } view ? view.Split(':') : [];
    internal static bool Active => Steps is ["none" or "one" or "two" or "unknown", ..];
    internal static bool Driven => Active || Steps is ["real", ..];
    private static bool stopped;

    internal static (LauncherActivity Activity, ImmutableArray<UpdateHostedServer> Servers) Observe(LauncherActivity real,
        ImmutableArray<UpdateHostedServer> servers)
    {
        if (!Active)
            return (real, servers);
        ImmutableArray<UpdateHostedServer> made = stopped ? [] : Steps[0] switch
        {
            "one" => [new("fixture-scrim", "Sunday Rifles · Scrim", 3)],
            "two" => [new("fixture-scrim", "Sunday Rifles · Scrim", 3), new("fixture-practice", "Juniper Practice", 0)],
            "unknown" => [new("fixture-scrim", "^3Sunday ^7Rifles · Scrim", null)],
            _ => []
        };
        return (new(real.GameRunning || Steps.Contains("game"), real.ServersRunning || !made.IsEmpty), made);
    }

    internal static Func<string, Task> StopServer(Func<string, Task> real) => Active ? StopAsync : real;

    // The picture build runs from a stage folder, not an installed copy, so the folder check would refuse every
    // install before the servers stop. Setup itself still checks the folder, and the guest cannot download.
    internal static IWindowsLauncherUpdate Adapter(IWindowsLauncherUpdate real) => Driven ? new AnyFolder(real) : real;

    private sealed class AnyFolder(IWindowsLauncherUpdate real) : IWindowsLauncherUpdate
    {
        public void CheckInstallLocation() { }
        public ValueTask<IStagedLauncherUpdate> DownloadAsync(ReleaseOffer offer, Action<long> progress,
            CancellationToken cancellationToken) => Steps.Contains("handover")
                ? ValueTask.FromResult<IStagedLauncherUpdate>(new NoSetup()) : real.DownloadAsync(offer, progress, cancellationToken);
        public ValueTask<IUpdateInstallLease> AcquireInstallLeaseAsync(CancellationToken cancellationToken) =>
            real.AcquireInstallLeaseAsync(cancellationToken);
    }

    private sealed class NoSetup : IStagedLauncherUpdate
    {
        public ValueTask VerifyAsync(CancellationToken cancellationToken) => ValueTask.CompletedTask;
        public ValueTask InstallAsync(CancellationToken cancellationToken)
        {
            StartupTrace.Mark("update fixture stands in for Setup");
            return ValueTask.CompletedTask;
        }
        public ValueTask DisposeAsync() => ValueTask.CompletedTask;
    }

    private static async Task StopAsync(string id)
    {
        StartupTrace.Mark($"update fixture stopping {id}");
        if (Steps.Contains("stopping"))
            await Task.Delay(Timeout.Infinite);
        await Task.Delay(Steps.Contains("cancelled") ? 1500 : 300);
        if (Steps.Contains("failed"))
            throw new IOException("The made-up server did not stop.");
        stopped = true;
    }
#else
    internal static (LauncherActivity Activity, ImmutableArray<UpdateHostedServer> Servers) Observe(LauncherActivity real,
        ImmutableArray<UpdateHostedServer> servers) => (real, servers);

    internal static Func<string, Task> StopServer(Func<string, Task> real) => real;

    internal static IWindowsLauncherUpdate Adapter(IWindowsLauncherUpdate real) => real;
#endif
}
