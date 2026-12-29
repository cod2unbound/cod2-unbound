using CoD2Unbound.Core;

namespace CoD2Unbound.Linux;

internal sealed record LinuxSteamOffer(string Folder, SteamLanguage Language, long FreeBytes, long RoomNeeded, bool Resume)
{
    internal bool HasRoom => FreeBytes >= RoomNeeded;
}

// The caller supplies the games directory and a process adapter. Watching an existing Steam
// library is always read-only and needs neither a downloader nor a launcher-managed destination.
internal sealed class LinuxSteamInstall(string games, ISettingsFolder state, ISteamDownloadProcess process,
    Func<string, long>? available = null, TimeProvider? clock = null)
{
    private readonly string parent = LinuxGameFiles.NormalizeFolder(games);

    internal static Task<GameInstallation> WaitForSteamAsync(IGameDiscovery discovery, TimeSpan interval,
        CancellationToken token) => SetupDiscovery.WaitForSteamAsync(new LinuxGameFiles(), discovery.DiscoverAsync,
            interval, token, LinuxGameDiscovery.SteamDownloadUnfinished);

    internal static SetupDataChoice Choose(SetupSession setup, SteamDownloadState result)
    {
        if (setup.Step != SetupStep.Data || result is not { Phase: SteamPhase.Done, ValidatedRoot: { Length: > 0 } folder })
            throw new InvalidOperationException("Finish checking the download before choosing the game folder.");
        return setup.ChooseData(folder, picked: true);
    }

    private SteamDownload Download(LinuxSteamFiles files) => new(new GuardedStart(process, files),
        files, state, clock ?? TimeProvider.System);

    internal async Task<SteamDownloadNote?> ReadRecoveryAsync(CancellationToken token = default)
    {
        var files = await LinuxSteamFiles.LoadAsync(parent, state, token);
        var note = await Download(files).ReadRecoveryAsync(token);
        return note is not null && Enum.GetNames<SteamLanguage>().Any(language =>
            string.Equals(language, note.Language, StringComparison.OrdinalIgnoreCase)) ? note : null;
    }

    internal async Task<LinuxSteamOffer> OfferAsync(string folder, SteamLanguage language, CancellationToken token = default)
    {
        var files = await LinuxSteamFiles.LoadAsync(parent, state, token);
        return await Task.Run(() => Inspect(files, folder, language), token);
    }

    private LinuxSteamOffer Inspect(LinuxSteamFiles files, string folder, SteamLanguage language)
    {
        bool resume = files.Inspect(folder);
        string probe = folder;
        while (true)
        {
            try
            {
                using var directory = LinuxGameFiles.OpenDirectory(probe);
                long free = available is null ? new DriveInfo(LinuxGameFiles.Descriptor(directory)).AvailableFreeSpace
                    : available(probe);
                if (free < 0) throw new IOException("Couldn’t check free space for this folder.");
                return new(folder, language, free, new SteamDownloadProgress(language).RoomNeeded, resume);
            }
            catch (FileNotFoundException) when (Path.GetDirectoryName(probe) is { } existing) { probe = existing; }
        }
    }

    internal async Task<SteamDownloadState> RunAsync(string folder, SteamLanguage language,
        IProgress<SteamDownloadState> updates, CancellationToken stop = default, CancellationToken token = default)
    {
        stop.ThrowIfCancellationRequested();
        await using var lease = await LinuxGameSession.OpenLeaseAsync(state.Root, ".steam-install.lock", token);
        var files = await LinuxSteamFiles.LoadAsync(parent, state, token);
        var offer = await Task.Run(() => Inspect(files, folder, language), token);
        stop.ThrowIfCancellationRequested();
        if (offer.HasRoom && !offer.Resume)
            await files.ReserveAsync(folder, token);
        return await Download(files).RunAsync(folder, language, offer.FreeBytes, updates, stop, token);
    }

    private sealed class GuardedStart(ISteamDownloadProcess inner, LinuxSteamFiles files) : ISteamDownloadProcess
    {
        public ValueTask<ISteamDownloadRun> StartAsync(string folder, SteamLanguage language, CancellationToken cancellationToken)
        {
            cancellationToken.ThrowIfCancellationRequested();
            if (!files.HasUnfinishedMarker(folder))
                throw new IOException("The download folder changed. Choose a new folder.");
            return inner.StartAsync(folder, language, cancellationToken);
        }
    }
}
