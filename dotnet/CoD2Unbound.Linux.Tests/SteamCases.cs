using CoD2Unbound.Core;
using System.Collections.Immutable;
using System.IO.Compression;
using System.Runtime.CompilerServices;
using System.Text;

namespace CoD2Unbound.Linux.Tests;

internal static class SteamCases
{
    internal static async Task RunAsync()
    {
        var temp = Directory.CreateTempSubdirectory("launcher-download-");
        try { await ExerciseAsync(temp.FullName); }
        finally { temp.Delete(recursive: true); }
        Console.WriteLine("PASS: synthetic Linux Steam destination, space, progress, resume, archive verification and setup");
    }

    private static async Task ExerciseAsync(string scratch)
    {
        var state = new LinuxSettingsFolder(Path.Join(scratch, "state"));
        string games = Path.Join(scratch, "Games"), folder = Path.Join(games, "CoD2");
        const SteamLanguage language = SteamLanguage.French;
        var simulation = new Simulation();
        long needed = new SteamDownloadProgress(language).RoomNeeded;
        long room = needed - 1;
        LinuxSteamInstall Session() => new(games, state, simulation, _ => room);
        var install = Session();
        var offer = await install.OfferAsync(folder, language);
        Check(!offer.HasRoom && !offer.Resume && offer.RoomNeeded == needed, "Offer uses Core depot sizes");
        var progress = new Trace();
        var shortfall = await install.RunAsync(folder, language, progress);
        Check(shortfall.Phase == SteamPhase.Offer && simulation.Starts == 0 && !Directory.Exists(games),
            "No side effects in the game folder when there isn't space");
        Check((await new LinuxSteamInstall(games, state, simulation).OfferAsync(folder, language)).FreeBytes >= 0,
            "Free space on nearest existing parent");
        room = needed;
        string existing = Path.Join(games, "Existing"), link = Path.Join(games, "Link");
        Directory.CreateDirectory(Path.Join(existing, ".DepotDownloader"));
        string witness = Path.Join(existing, "unchanged.txt");
        File.WriteAllText(witness, "fixture");
        Directory.CreateSymbolicLink(link, existing);
        await Refused(() => install.RunAsync(existing, language, progress));
        await Refused(() => install.RunAsync(link, language, progress));
        await Refused(() => install.RunAsync(Path.Join(games, "../outside"), language, progress));
        string parent = Path.Join(scratch, string.Join('/', Enumerable.Repeat(new string('p', 200), 4)));
        string destination = Path.Join(parent, new string('a', 928 - Encoding.UTF8.GetByteCount(parent) - 1));
        var deep = new LinuxSteamInstall(parent, state, simulation, _ => room);
        Check((await deep.OfferAsync(destination, language)).HasRoom, "Full-length download folder");
        await Refused(() => deep.RunAsync(destination + "b", language, progress));
        Check(!Directory.Exists(parent), "An overlong destination leaves no folders behind");
        var library = Path.Join(scratch, "steamapps", "common");
        await Refused(() => new LinuxSteamInstall(library, state, simulation, _ => room)
            .RunAsync(Path.Join(library, "CoD2"), language, progress));
        Check(simulation.Starts == 0 && !Directory.Exists(library) && File.ReadAllText(witness) == "fixture",
            "Existing folders, links and Steam libraries cannot be claimed");

        using var stop = new CancellationTokenSource();
        var halted = await install.RunAsync(folder, language, new Trace(stop), stop.Token);
        Check(halted.Phase == SteamPhase.Stopped && simulation.Stops == 1 && simulation.Disposals == 1,
            "User stop retains a resumable destination");
        string marker = Path.Join(folder, ".DepotDownloader");
        File.WriteAllText(Path.Join(marker, "part"), "saved");
        var reopened = Session();
        Check(await reopened.ReadRecoveryAsync() == new SteamDownloadNote(folder, "french") &&
            (await reopened.OfferAsync(folder, language)).Resume, "Recover folder and language after a restart");
        await Refused(() => reopened.RunAsync(Path.Join(games, "Other"), language, progress));
        Directory.Move(marker, marker + "-old");
        Directory.CreateDirectory(marker);
        Check(await reopened.ReadRecoveryAsync() is null, "Replaced marker invalidates ownership");
        await Refused(() => reopened.RunAsync(folder, language, progress));
        Directory.Delete(marker);
        Directory.Move(marker + "-old", marker);

        string main = Path.Join(folder, "main");
        Directory.CreateDirectory(main);
        string french = Path.Join(main, "localized_french_iw00.iwd");
        foreach (string name in GameArchives.Required.Skip(1)) Archive(Path.Join(folder, name));
        Archive(Path.Join(main, "localized_english_iw00.iwd"));
        Check((await reopened.RunAsync(folder, language, progress)).Phase == SteamPhase.Stopped,
            "A missing archive keeps the marker");
        Archive(Path.Join(folder, GameArchives.Required[0]));
        Check((await reopened.RunAsync(folder, language, progress)).Phase == SteamPhase.Stopped,
            "Wrong language cannot finish the install");
        File.WriteAllBytes(french, new byte[512]);
        await Refused(() => reopened.RunAsync(folder, language, progress));
        Check(LinuxGameDiscovery.SteamDownloadUnfinished(folder), "Preallocated archive is still unfinished");
        File.Delete(french);
        Archive(french);
        var files = await LinuxSteamFiles.LoadAsync(games, state, default);
        var game = new LinuxGameFiles();
        string first = Path.Join(folder, GameArchives.Required[0]);
        Check(GameArchives.Survey(game, folder).IsComplete, "Initial survey found every stock archive");
        File.Move(first, first + ".moved");
        var snapshot = GameFilesCheck.Full(game, folder, new(), TimeProvider.System);
        var reviewed = LinuxSteamFiles.Review(snapshot, language);
        Check(reviewed.ValidatedRoot is null && reviewed.HasLocalizedArchive &&
            reviewed.Archives.Missing.Single() == GameArchives.Required[0],
            "A stock archive lost between survey and full verification prevents completion");
        File.Move(first + ".moved", first);

        Check((await files.CheckAsync(folder, language, default)).ValidatedRoot == folder, "Valid archive set");
        File.Move(french, french + ".moved");
        await Refused(() => files.CompleteAsync(folder, default).AsTask());
        Check(Directory.Exists(marker), "A language archive lost after verification keeps the marker");
        File.Move(french + ".moved", french);
        Check((await files.CheckAsync(folder, language, default)).ValidatedRoot == folder, "Repaired archive set");
        Directory.Move(folder, folder + "-saved");
        Directory.CreateDirectory(marker);
        await Refused(() => files.CompleteAsync(folder, default).AsTask());
        Check(Directory.Exists(marker), "Replacement folder remains untouched");
        Directory.Delete(marker);
        Directory.Delete(folder);
        Directory.Move(folder + "-saved", folder);

        var done = await reopened.RunAsync(folder, language, progress);
        Check(done.Phase == SteamPhase.Done && done.DoneBytes == done.TotalBytes && done.DownloadedBytes > 0 &&
            progress.Phases.Contains(SteamPhase.Checking) && progress.SawFile, "Real Core progress and completion");
        Check(await reopened.ReadRecoveryAsync() is null && !LinuxGameDiscovery.SteamDownloadUnfinished(folder),
            "Successful check clears the unfinished state");
        string retired = Directory.EnumerateDirectories(folder, ".cod2-completed-*").Single();
        Check(File.ReadAllText(Path.Join(retired, "part")) == "saved" && File.ReadAllText(witness) == "fixture",
            "Downloader metadata is retained and unrelated data stays untouched");
        Check(LinuxSteamInstall.Choose(LinuxSetup.CreateTrial(), done).State == SetupDataState.Found,
            "Setup rechecks completed data");
        using var timeout = new CancellationTokenSource(TimeSpan.FromSeconds(5));
        Check((await LinuxSteamInstall.WaitForSteamAsync(new Discovery(existing, folder), TimeSpan.FromMilliseconds(10),
            timeout.Token)).DataPath == folder, "Local discovery ignores unfinished Steam installs");
        Check(simulation.Starts == simulation.Disposals, "Every simulated run is disposed");
    }

    private sealed class Discovery(string partial, string complete) : IGameDiscovery
    {
        public ValueTask<ImmutableArray<GameInstallation>> DiscoverAsync(CancellationToken cancellationToken) =>
            ValueTask.FromResult<ImmutableArray<GameInstallation>>(
                [new(partial, [], GameInstallSource.Steam), new(complete, [], GameInstallSource.Steam)]);
    }

    private sealed class Trace(CancellationTokenSource? stop = null) : IProgress<SteamDownloadState>
    {
        internal HashSet<SteamPhase> Phases { get; } = [];
        internal bool SawFile { get; private set; }
        public void Report(SteamDownloadState value)
        {
            Phases.Add(value.Phase);
            if (value.Phase == SteamPhase.Downloading && value.CurrentFile == "main/iw_00.iwd" &&
                value.DoneBytes > 0 && value.DoneBytes < value.TotalBytes)
            {
                SawFile = true;
                stop?.Cancel();
            }
        }
    }

    private sealed class Simulation : ISteamDownloadProcess
    {
        internal int Starts, Stops, Disposals;
        public ValueTask<ISteamDownloadRun> StartAsync(string folder, SteamLanguage language, CancellationToken cancellationToken)
        {
            Starts++;
            return ValueTask.FromResult<ISteamDownloadRun>(new Run(this, folder, language));
        }

        private sealed class Run(Simulation source, string folder, SteamLanguage language) : ISteamDownloadRun
        {
            public long BytesWritten => 0;
            public Task<int> Exited => Task.FromResult(0);
            public async IAsyncEnumerable<SteamProcessEvent> ReadEventsAsync([EnumeratorCancellation] CancellationToken token)
            {
                await Task.CompletedTask;
                token.ThrowIfCancellationRequested();
                yield return new(SteamSignal.SignedIn);
                yield return new(SteamSignal.Depot, DepotId: SteamDownloadProgress.Depots(language)[1].Id);
                yield return new(SteamSignal.File, Path.Join(folder, "main/iw_00.iwd"), Percent: 50);
                yield return new(SteamSignal.Finished);
            }
            public ValueTask StopAsync() { source.Stops++; return ValueTask.CompletedTask; }
            public ValueTask DisposeAsync() { source.Disposals++; return ValueTask.CompletedTask; }
        }
    }

    private static void Archive(string name)
    {
        using var zip = ZipFile.Open(name, ZipArchiveMode.Create);
        using var stream = zip.CreateEntry("fixture.txt").Open();
        stream.Write("synthetic"u8);
    }

    private static async Task Refused(Func<Task> action)
    {
        try { await action(); }
        catch (IOException) { return; }
        throw new InvalidOperationException("The install should have been refused.");
    }

    private static void Check(bool success, string message)
    {
        if (!success) throw new InvalidOperationException(message);
    }
}
