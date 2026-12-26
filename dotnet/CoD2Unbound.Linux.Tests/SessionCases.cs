using CoD2Unbound.Core;
using System.IO.Compression;

namespace CoD2Unbound.Linux.Tests;

internal static class SessionCases
{
    internal sealed class Unavailable : ISecretStore
    {
        public ValueTask<string?> ReadAsync(string name, CancellationToken token) =>
            throw new InvalidOperationException("Setup should not read credentials.");
        public ValueTask WriteAsync(string name, string? value, CancellationToken token) =>
            throw new InvalidOperationException("Skip should not save credentials.");
    }

    internal static async Task RunAsync()
    {
        var temp = Directory.CreateTempSubdirectory("launcher-");
        try
        {
            string root = temp.FullName, game = Path.Join(root, "Games", "Call of Duty 2");
            string install = Path.Join(root, "app");
            Directory.CreateDirectory(Path.Join(game, "main"));
            for (int i = 0; i < 16; ++i)
            {
                using var zip = ZipFile.Open(Path.Join(game, "main", $"iw_{i:00}.iwd"), ZipArchiveMode.Create);
                using var file = zip.CreateEntry("sample.txt").Open();
                file.Write("sample"u8);
            }
            var paths = LinuxFolders.Resolve(root);
            LinuxLauncherSession Open() => new(paths, install, [], new Unavailable(), f => f(),
                new LinuxGameDiscovery(root, []), reports: true, usage: true);
            var app = Open();
            await app.InitializeAsync(false);
            Check(!app.Ready && app.Setup.Step == SetupStep.Welcome, "First run");
            var desktop = new LinuxDesktop(app);
            var notices = new List<string>();
            int raises = 0;
            desktop.RaiseWindow += () => ++raises;
            desktop.Notice += notices.Add;
            desktop.Receive(new LinuxActivation.Demo("/tmp/demo.dm_1"));
            desktop.Receive(LinuxActivation.Parse(["cod2://localhost"]));
            Check(raises == 2 && notices.Count == 1 && desktop.Page == LinuxPage.Setup &&
                !desktop.Navigate(LinuxPage.Library) && !await desktop.OpenNextAsync(), "Desktop waits for setup");
            Check(await app.StartAsync() == GameStartState.NeedsSetup, "Launch waits for setup");
            Check(await app.Setup.ContinueAsync(), "Welcome");
            Check(app.Setup.Data.Path == game && app.Setup.Data.State == SetupDataState.Found, "Detected game");
            Check(await app.AcceptFolderAsync() && app.Setup.SkipKey(), "Continue without credentials");
            Check(app.Setup.ReviewPersonalization(new("Player", "windowed")), "Personalization");
            Check(app.Setup.Step == SetupStep.CrashReports, "Crash question");
            app.Setup.ReviewPrivacy(false);
            Check(app.Setup.Step == SetupStep.UsageData, "Usage question");
            app.Setup.ReviewPrivacy(false);
            Check(!File.Exists(Path.Join(paths.Config.Root, SetupSession.CompletionFile)), "Wait for Finish");
            Check(await app.FinishAsync() && app.Ready, "Finish");
            Check(await desktop.OpenNextAsync() && desktop.Page == LinuxPage.Servers && !app.Game.State.Running &&
                desktop.Review is LinuxActivation.Connect { Link.Edition: GameEdition.Original }, "Review without joining");
            string cfg = Path.Join(root, "Player 2.cfg");
            File.WriteAllText(cfg, "seta sensitivity 2.4\n");
            desktop.Receive(LinuxActivation.Parse([cfg]));
            Check(!await desktop.OpenNextAsync() && !desktop.Navigate(LinuxPage.Home), "No overlapping reviews");
            desktop.CloseReview();
            Check(await desktop.OpenNextAsync() && desktop.Page == LinuxPage.Configs &&
                desktop.Import is { IsEmpty: false } && File.ReadAllText(cfg) == "seta sensitivity 2.4\n",
                "Open a local config for review only");
            desktop.CloseReview();
            desktop.Receive(new LinuxActivation.Config(Path.Join(root, "missing.cfg")));
            desktop.Receive(new LinuxActivation.Demo("/tmp/demo.dm_1"));
            Check(!await desktop.OpenNextAsync() && notices.Count == 2 && desktop.Import is null, "Unreadable config");
            Check(await desktop.OpenNextAsync() && desktop.Page == LinuxPage.Library, "Continue after failed import");
            desktop.CloseReview();
            Check(desktop.Navigate(LinuxPage.Home), "Return to home");
            var library = new LauncherLibrary { Favorites = ["localhost:28960"] };
            Check(desktop.Search("localhost", library, [], [], _ => false).Single().Group == JumpGroup.Servers &&
                desktop.Search("", library, [], [], command => command == ShellCommand.Launch).Single().Keys == "Ctrl+Enter",
                "Jump to saved server and available command");
            Check(await desktop.RunAsync(async () =>
            {
                Check(desktop.Busy && !await desktop.RunAsync(() => Task.CompletedTask), "Ignore repeated action");
                Check(!await desktop.RequestCloseAsync(() => Task.FromResult(true)), "Wait for pending edits");
            }), "Command executed");
            Check(!await desktop.RequestCloseAsync(() =>
            {
                desktop.Receive(null);
                return Task.FromResult(true);
            }) && desktop.Navigate(LinuxPage.Settings), "Reopening cancels a close in progress");
            Check(await desktop.RequestCloseAsync(() => Task.FromResult(true)) && !desktop.Navigate(LinuxPage.Home),
                "No more actions after close");
            using var timeout = new CancellationTokenSource(TimeSpan.FromSeconds(10));
            while (app.Check.IsChecking) await Task.Delay(20, timeout.Token);
            Check(app.Check.Result?.Files.Length == 16 && app.Check.Damaged == 0, "Full check");
            var reopened = Open();
            await reopened.InitializeAsync(false);
            Check(reopened.Ready && reopened.Setup.DataPath == game, "Restore accepted path");
            Check(reopened.Settings is { Fullscreen: "windowed", UsageConsent: UsageConsent.No,
                CrashReportsAsked: true, SendCrashReports: false }, "Restore answers");
            await reopened.ReviewAsync();
            Check(reopened.CancelReview() && reopened.Ready, "Cancel review");
            Directory.Move(game, Path.Join(root, "detached"));
            Check(await reopened.StartAsync() == GameStartState.MissingData, "Unmounted after setup");
            Console.WriteLine("PASS: setup through Finish, background check, settings restoration, review and missing drive");
        }
        finally { temp.Delete(recursive: true); }
    }

    private static void Check(bool value, string what)
    {
        if (!value) throw new InvalidOperationException("Linux session failed: " + what);
    }
}
