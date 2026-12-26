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
