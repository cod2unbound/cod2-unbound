#if UPDATE_FIXTURES
using CoD2Unbound.Windows.Platform;

namespace CoD2Unbound.Windows.Views;

/// Fixture builds only: COD2_UNBOUND_TEST_SETTINGS_VIEW = downloads-review or downloads-confirm opens the
/// Server downloads list, or its Remove All question, once Game Data has read the list.
internal static class SettingsFixture
{
    /// COD2_UNBOUND_TEST_GAME_FILES = never, checking, waiting, stopped, damaged, damaged-one or clean: what the Game files
    /// row, its banner and Home's chip say, without checking any files.
    internal static void ShowGameFiles(CoD2Unbound.Core.GameFilesChecker files, string folder)
    {
        if (!WindowsLauncherSession.HasFixtureHome || Environment.GetEnvironmentVariable("COD2_UNBOUND_TEST_GAME_FILES") is not { Length: > 0 } view)
            return;
        const long bytes = 3_693_000_000;
        var checkedAt = new DateTimeOffset(new DateTime(2026, 12, 22, 14, 2, 0, DateTimeKind.Local));
        CoD2Unbound.Core.GameFilesResult Result(params string[] damaged) => new(folder, [], [.. damaged], checkedAt);
        files.Preview(folder, view switch
        {
            "damaged" => Result("main/iw_09.iwd", "main/iw_12.iwd"),
            "damaged-one" => Result("main/iw_09.iwd"),
            "clean" => Result(),
            _ => null
        }, view is "checking" or "waiting" ? new("main/iw_07.iwd", 1_690_000_000, bytes) : null, bytes, view == "waiting",
            view == "stopped" ? new(CoD2Unbound.Core.GameFilesStop.File, "main/iw_09.iwd") : null);
    }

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
