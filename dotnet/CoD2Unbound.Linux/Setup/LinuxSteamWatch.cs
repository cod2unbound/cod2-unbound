using System.Collections.Immutable;
using CoD2Unbound.Core;

namespace CoD2Unbound.Linux;

// Poll only for new Steam copies. The worker never writes to the wizard or
// advances a step. The presenter publishes the result on its serialized queue.
internal sealed class LinuxSteamWatch : IDisposable
{
    private readonly SetupSession wizard;
    private readonly SetupDataChoice selection;
    private readonly CancellationTokenSource stop = new();
    internal Task<GameInstallation> Completion { get; }

    internal LinuxSteamWatch(SetupSession setup, IGameDiscovery discovery, ImmutableArray<GameInstallation> copies,
        Func<string, bool> excluded, TimeSpan interval)
    {
        if (interval <= TimeSpan.Zero) throw new ArgumentOutOfRangeException(nameof(interval));
        wizard = setup;
        selection = setup.Data;
        var known = copies.Where(copy => copy.Source == GameInstallSource.Steam)
            .Select(copy => copy.DataPath).ToHashSet(StringComparer.Ordinal);
        var source = new Libraries(discovery, path => known.Contains(path) || excluded(path));
        var token = stop.Token;
        Completion = Task.Run(() => LinuxSteamInstall.WaitForSteamAsync(source, interval, token), token);
    }

    internal bool IsCurrent(SetupSession setup) => ReferenceEquals(wizard, setup) && setup.Step == SetupStep.Data &&
        ReferenceEquals(selection, setup.Data) && !stop.IsCancellationRequested;

    private sealed class Libraries(IGameDiscovery discovery, Func<string, bool> excluded) : IGameDiscovery
    {
        public async ValueTask<ImmutableArray<GameInstallation>> DiscoverAsync(CancellationToken token)
        {
            var found = await discovery.DiscoverAsync(token).ConfigureAwait(false);
            token.ThrowIfCancellationRequested();
            return [.. found.Where(copy => copy.Source == GameInstallSource.Steam && !excluded(copy.DataPath))];
        }
    }

    public void Dispose()
    {
        if (stop.IsCancellationRequested) return;
        stop.Cancel();
        stop.Dispose();
    }
}

internal sealed partial class LinuxLauncherSession
{
    internal LinuxSteamWatch? SteamWatch { get; private set; }

    internal LinuxSteamWatch StartSteamWatch(TimeSpan? interval = null)
    {
        StopSteamWatch();
        if (Setup.Step != SetupStep.Data) throw new InvalidOperationException("Open game data setup first.");
        return SteamWatch = new(Setup, discovery, Copies, OwnFolder, interval ?? TimeSpan.FromSeconds(3));
    }

    internal void StopSteamWatch()
    {
        var watch = SteamWatch;
        SteamWatch = null;
        watch?.Dispose();
    }

    internal bool ApplySteamWatch(LinuxSteamWatch watch)
    {
        if (watch != SteamWatch || !watch.Completion.IsCompleted) return false;
        try
        {
            if (!watch.IsCurrent(Setup) || !watch.Completion.IsCompletedSuccessfully) return false;
            var found = watch.Completion.GetAwaiter().GetResult();
            if (OwnFolder(found.DataPath)) return false;
            // Do not trust a copy which disappeared or resumed downloading while
            // the picker was open. A long path can still be explained by Setup.
            var choice = SetupDiscovery.Inspect(files, found.DataPath, LinuxGameDiscovery.SteamDownloadUnfinished);
            if (choice.State is not (SetupDataState.Found or SetupDataState.PathTooLong)) return false;
            if (Setup.ChooseData(found.DataPath).State == SetupDataState.Found)
                Copies = [found, .. Copies.Where(copy => copy.DataPath != found.DataPath)];
            return true;
        }
        finally { StopSteamWatch(); }
    }
}
