using System.Collections.Immutable;
using System.IO.Compression;
using CoD2Unbound.Core;

namespace CoD2Unbound.Linux.Tests;

internal static class SteamWatchCases
{
    internal static async Task RunAsync()
    {
        if (!OperatingSystem.IsLinux()) throw new PlatformNotSupportedException();
        var sandbox = Directory.CreateTempSubdirectory("launcher-watch-");
        try { await Exercise(sandbox.FullName); }
        finally { sandbox.Delete(recursive: true); }
        Console.WriteLine("PASS Linux Steam watch, local rediscovery, pending installs, folder changes, Back, cancel and finish");
    }

    private static async Task Exercise(string root)
    {
        using var limit = new CancellationTokenSource(TimeSpan.FromSeconds(15));
        var token = limit.Token;
        string original = Path.Join(root, "manual");
        string installation = Path.Join(root, "app");
        string apps = Path.Join(root, ".local/share/Steam/steamapps");
        string copy = Path.Join(apps, "common/Call of Duty 2");
        string manifest = Path.Join(apps, "appmanifest_2630.acf");
        void Manifest(int state) => File.WriteAllText(manifest,
            $"\"appid\" \"2630\"\n\"installdir\" \"Call of Duty 2\"\n\"StateFlags\" \"{state}\"\n");
        Archives(original);
        Archives(installation);
        var paths = LinuxFolders.Resolve(root);
        var discovery = new Discovery(new LinuxGameDiscovery(root, [original]), installation);
        var app = new LinuxLauncherSession(paths, installation, [], new SessionCases.Unavailable(), action => action(), discovery);
        LinuxSteamWatch Watch() => app.StartSteamWatch(TimeSpan.FromMilliseconds(15));
        async Task Stopped(LinuxSteamWatch pending)
        {
            try { await pending.Completion.WaitAsync(token); }
            catch (OperationCanceledException) when (pending.Completion.IsCanceled && !token.IsCancellationRequested) { return; }
            throw new InvalidOperationException("Watch ignored stop.");
        }
        async Task<LinuxSteamWatch> Found()
        {
            var pending = Watch();
            Check((await pending.Completion.WaitAsync(token)).DataPath == copy, "only new Steam copies");
            return pending;
        }

        try
        {
            await app.InitializeAsync(false, token);
            Check(await app.Setup.ContinueAsync() && app.Setup.Data.Path == original, "manual copy selected");
            int baseline = discovery.Scans;
            var first = Watch();
            Directory.CreateDirectory(apps);
            Manifest(1026);
            Archives(copy);
            int afterCreation = discovery.Scans;
            while (discovery.Scans < afterCreation + 2) await Task.Delay(10, token);
            Check(discovery.Scans > baseline && !first.Completion.IsCompleted && app.Setup.Data.Path == original,
                "do not propose partial installs");
            app.StopSteamWatch();
            await Stopped(first);
            Check(app.SteamWatch is null && !app.ApplySteamWatch(first), "cancel on stop or quit");

            var next = Watch();
            Manifest(4);
            Check((await next.Completion.WaitAsync(token)).DataPath == copy && app.Setup.Data.Path == original,
                "worker only reports result");
            app.Setup.ChooseData(original, picked: true);
            Check(!app.ApplySteamWatch(next) && app.Setup.DataWasPicked && app.Copies.Length == 1,
                "even picking the same folder outranks a stale result");
            var former = await Found();
            var back = await Found();
            Check(!app.ApplySteamWatch(former) && app.SteamWatch == back, "new watch supersedes old result");
            app.Setup.Back();
            Check(!app.ApplySteamWatch(back) && app.Setup.Step == SetupStep.Welcome, "discard result on Back");
            await app.Setup.ContinueAsync();
            var interrupted = await Found();
            Manifest(1026);
            Check(!app.ApplySteamWatch(interrupted) && app.Setup.Data.Path == original, "recheck pending status");

            Manifest(4);
            var ready = await Found();
            Check(app.ApplySteamWatch(ready) && app.SteamWatch is null && app.Setup.Step == SetupStep.Data &&
                app.Setup.Data is { State: SetupDataState.Found } && app.Setup.Data.Path == copy &&
                app.Copies.Select(item => item.DataPath).SequenceEqual([copy, original]) &&
                !File.Exists(Path.Join(paths.Config.Root, SetupSession.DataPathFile)), "propose without saving");
            var accepted = Watch();
            Check(await app.AcceptFolderAsync(token) && app.SteamWatch is null && !app.ApplySteamWatch(accepted),
                "accepting folder cancels polling");
            await Stopped(accepted);
            while (app.Check.IsChecking) await Task.Delay(10, token);
            Check(app.Setup.SkipKey() && app.Setup.ReviewPersonalization(null) && await app.FinishAsync(token) &&
                app.Ready && app.Setup.DataPath == copy && !app.ApplySteamWatch(ready), "late results after finish");
            await app.ReviewAsync(token);
            await app.Setup.ContinueAsync();
            var cancel = Watch();
            Check(app.CancelReview() && app.Ready && app.SteamWatch is null && !app.ApplySteamWatch(cancel),
                "cancel rerun keeps previous copy");
            await Stopped(cancel);
            Check(File.ReadAllText(manifest).Contains("\"StateFlags\" \"4\"", StringComparison.Ordinal),
                "Steam metadata unchanged");
        }
        finally
        {
            app.StopSteamWatch();
            app.Check.Cancel();
        }
    }

    private static void Archives(string folder)
    {
        Directory.CreateDirectory(Path.Join(folder, "main"));
        foreach (string archive in GameArchives.Required)
        {
            using var zip = ZipFile.Open(Path.Join(folder, archive), ZipArchiveMode.Create);
            using var output = zip.CreateEntry("sample.txt").Open();
            output.Write("sample"u8);
        }
    }

    private sealed class Discovery(IGameDiscovery inner, string own) : IGameDiscovery
    {
        private int scans;
        internal int Scans => Volatile.Read(ref scans);
        public async ValueTask<ImmutableArray<GameInstallation>> DiscoverAsync(CancellationToken token)
        {
            var results = await inner.DiscoverAsync(token);
            Interlocked.Increment(ref scans);
            return results.Insert(0, new(own, [], GameInstallSource.Steam));
        }
    }

    private static void Check(bool success, string reason)
    {
        if (!success) throw new InvalidOperationException(reason);
    }
}
