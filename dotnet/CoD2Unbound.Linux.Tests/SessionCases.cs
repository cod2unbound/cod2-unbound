using CoD2Unbound.Core;
using System.IO.Compression;
using System.Text.Json;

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
            await using var launcher = await LinuxLauncher.OpenAsync(app, "0.7.0", new("Managed by your distribution."),
                hasStoredKey: false, loopbackOnly: true);
            Check(!app.Ready && app.Setup.Step == SetupStep.Welcome, "First run");
            var desktop = launcher.Desktop;
            var notices = new List<string>();
            int raises = 0;
            desktop.RaiseWindow += () => ++raises;
            desktop.Notice += notices.Add;
            desktop.Receive(new LinuxActivation.Demo("/tmp/demo.dm_1"));
            desktop.Receive(LinuxActivation.Parse(["cod2://localhost"]));
            Check(raises == 2 && notices.Count == 1 && desktop.Page == LinuxPage.Setup &&
                !desktop.Navigate(LinuxPage.Library) && !await desktop.OpenNextAsync(), "Desktop waits for setup");
            Check(await launcher.LaunchAsync() == GameStartState.NeedsSetup, "Launch waits for setup");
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
            desktop.Receive(LinuxActivation.Paste("seta sensitivity 3.25\n"));
            Check(await desktop.OpenNextAsync() && desktop.Page == LinuxPage.Configs &&
                desktop.Review is LinuxActivation.Pasted && desktop.Import is { IsEmpty: false } &&
                !desktop.Navigate(LinuxPage.Home), "Paste enters import review without navigating or applying");
            desktop.CloseReview();
            Check(desktop.Import is null, "Closing paste review clears the import");
            Check(desktop.Navigate(LinuxPage.Home), "Return to home");
            var library = new LauncherLibrary { Favorites = ["localhost:28960"] };
            Check(desktop.Search("localhost", library, [], [], _ => false).Single().Group == JumpGroup.Servers &&
                desktop.Search("", library, [], [], command => command == ShellCommand.Launch).Single().Keys == "Ctrl+Enter",
                "Jump to saved server and available command");
            library = library with { Recent = ["invalid address", .. Enumerable.Range(1, 10).Select(n => $"localhost:{28960 + n}")] };
            var suggestions = desktop.Search(" ", library, [], [], _ => true);
            Check(suggestions.Length == 9 && suggestions.Take(3).Select(item => item.Id).SequenceEqual(library.Recent.Skip(1).Take(3))
                && suggestions.Skip(3).All(item => item.Group == JumpGroup.Actions), "Recent servers before commands");
            Check(desktop.Search("localhost", library, [], [], _ => false).Length == 6, "Limit server results");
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
            Check(!launcher.Updates.CanCheck && !launcher.ConnectionContext().HasStoredKey &&
                launcher.ConnectionContext().Installed.Count == 0, "Isolated launcher does not invent an edition or key");
            var snapshot = await launcher.ReadHomeAsync();
            Check(!snapshot.CanLaunch && snapshot.NeedsKey && snapshot.Display == "Windowed", "Home reflects completed setup");
            Check(launcher.ProblemReport().Details.Contains("0.7.0 for Linux", StringComparison.Ordinal), "Report version");
            await launcher.Library.RefreshAsync(MediaKind.Demo);
            Check(launcher.Library.Rows.IsEmpty, "New Library");
            var ready = launcher.CheckServer(GameEdition.Cod2x);
            Check(ready.State.Address is null, "Offline readiness opens without a server");
            Check(!await launcher.CloseGameAsync(new(1, DateTimeOffset.UtcNow)), "Unknown process left alone");
            await KeyReviewAsync(root, install, paths);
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

    // Exercise the same synthetic case as the portable setup tests. Never call
    // a desktop service, retain the supplied value or include it in diagnostics.
    private sealed class FixtureStore(string expected) : ISecretStore
    {
        internal int Saves, Removals;
        internal bool Deny;

        public ValueTask<string?> ReadAsync(string name, CancellationToken token) =>
            throw new InvalidOperationException("The launcher should only need the presence flag.");

        public ValueTask WriteAsync(string name, string? value, CancellationToken token)
        {
            token.ThrowIfCancellationRequested();
            Check(name == SetupSession.KeySecret, "Only the game entry can change");
            if (Deny) throw new UnauthorizedAccessException();
            if (value is null) ++Removals;
            else
            {
                Check(value == expected, "Normalized synthetic input");
                ++Saves;
            }
            return ValueTask.CompletedTask;
        }
    }

    private static async Task KeyReviewAsync(string root, string install, LinuxFolders paths)
    {
        using var fixture = JsonDocument.Parse(await File.ReadAllBytesAsync(Path.Join(AppContext.BaseDirectory, "setup.json")));
        var valid = fixture.RootElement.GetProperty("keys").EnumerateArray().First(row => row.GetProperty("valid").GetBoolean());
        string input = valid.GetProperty("input").GetString()!;
        var store = new FixtureStore(valid.GetProperty("normalized").GetString()!);
        var app = new LinuxLauncherSession(paths, install, [], store, f => f(), new LinuxGameDiscovery(root, []));
        await app.InitializeAsync(false);
        async Task BeginAsync()
        {
            await app.ReviewAsync();
            Check(await app.Setup.ContinueAsync() && await app.AcceptFolderAsync() &&
                app.Setup.Step == SetupStep.Key, "Review reaches key step");
        }

        await BeginAsync();
        Check(!await app.ReviewKeyAsync("") && !await app.ReplaceKeyAsync(input), "Invalid draft and direct edit during setup");
        Check(await app.ReviewKeyAsync(input) && app.HasKeyDraft && !app.DraftReplacesKey && store.Saves == 0,
            "New entry deferred");
        Check(app.Setup.Back(), "Return to draft");
        app.DiscardKeyDraft();
        Check(!app.HasKeyDraft && !app.Setup.HasStoredKey && app.Setup.SkipKey() && app.Setup.Back(),
            "Discard restores skip");
        Check(await app.ReviewKeyAsync(input) && app.CancelReview() && app.Ready &&
            !app.HasKeyDraft && !app.Setup.HasStoredKey && store.Saves == 0, "Cancel abandons pending entry");

        await BeginAsync();
        Check(await app.ReviewKeyAsync(input) && app.Setup.ReviewPersonalization(null) && store.Saves == 0 &&
            await app.FinishAsync() && app.Ready && app.Setup.HasStoredKey && !app.HasKeyDraft &&
            store.Saves == 1, "Finish saves once");
        await BeginAsync();
        app.Setup.ReplaceKey();
        Check(await app.ReviewKeyAsync(input) && app.DraftReplacesKey && app.Setup.Back(), "Replacement staged");
        app.DiscardKeyDraft();
        Check(app.Setup.HasStoredKey && !app.HasKeyDraft && await app.ReviewKeyAsync("") &&
            app.Setup.ReviewPersonalization(null) && await app.FinishAsync() && store.Saves == 1 &&
            store.Removals == 0, "Keep saved entry after discarding replacement");

        Check(!await app.ReplaceKeyAsync("") && await app.ReplaceKeyAsync(input) && store.Saves == 2 &&
            !await app.RemoveKeyAsync(false) && store.Removals == 0, "Validate edits and require removal confirmation");
        await using (var lease = await LinuxGameSession.OpenLeaseAsync(app.Home, ".launcher-start.lock", default))
        {
            using var cancel = new CancellationTokenSource();
            var blocked = app.RemoveKeyAsync(true, cancel.Token);
            cancel.Cancel();
            try { await blocked; throw new InvalidOperationException("Edit bypassed launch reservation"); }
            catch (OperationCanceledException) when (cancel.IsCancellationRequested) { }
        }

        // Treat this test runner as a client. No child is started or signalled.
        var running = new LinuxLauncherSession(paths, install,
            [new(GameEdition.Original, EngineRole.Client, Environment.ProcessPath!)], store,
            f => f(), new LinuxGameDiscovery(root, []));
        await running.InitializeAsync(true);
        Check(running.Ready && running.Processes.FindRunning(EngineRole.Client, default).Any(p => p.Id == Environment.ProcessId) &&
            !await running.ReplaceKeyAsync(input) && !await running.RemoveKeyAsync(true) &&
            store.Saves == 2 && store.Removals == 0, "Running client prevents edits and removal");

        store.Deny = true;
        try { await app.RemoveKeyAsync(true); throw new InvalidOperationException("Unexpected removal"); }
        catch (UnauthorizedAccessException) { }
        store.Deny = false;
        Check(app.Setup.HasStoredKey && await app.RemoveKeyAsync(true) && !app.Setup.HasStoredKey &&
            !await app.RemoveKeyAsync(true) && store.Removals == 1, "Failed write preserves status and removal clears it once");
        Console.WriteLine("PASS: synthetic key drafts, discard, cancel, save, replacement, launch guard and confirmed removal");
    }

    private static void Check(bool value, string what)
    {
        if (!value) throw new InvalidOperationException("Linux session failed: " + what);
    }
}
