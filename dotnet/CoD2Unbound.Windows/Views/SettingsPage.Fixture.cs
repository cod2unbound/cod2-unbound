#if UPDATE_FIXTURES
using CoD2Unbound.Windows.Platform;

namespace CoD2Unbound.Windows.Views;

/// Fixture builds only: COD2_UNBOUND_TEST_SETTINGS_VIEW = downloads-review or downloads-confirm opens the
/// Server downloads list, or its Remove All question, once Game Data has read the list.
internal static class SettingsFixture
{
    private static bool done;

    internal static async Task DownloadsReadyAsync(SettingsPage page)
    {
        if (done || !WindowsLauncherSession.HasFixtureHome)
            return;
        string? view = Environment.GetEnvironmentVariable("COD2_UNBOUND_TEST_SETTINGS_VIEW");
        if (view is not ("downloads-review" or "downloads-confirm" or "downloads-running"))
            return;
        done = true;
        for (int wait = 0; page.XamlRoot is null && wait < 100; wait++)
            await Task.Delay(100);
        StartupTrace.Mark($"settings fixture view={view}");
        try { await page.ReviewServerDownloadsAsync(confirmFirst: view == "downloads-confirm"); }
        catch (Exception error) when (error is InvalidOperationException or IOException)
        {
            StartupTrace.Mark($"settings fixture failed: {error.Message}");
        }
    }
}
#endif
