using System.Collections.Immutable;
using System.Runtime.InteropServices;
using CoD2Unbound.Core;
using Microsoft.Win32.SafeHandles;

namespace CoD2Unbound.Linux;

internal sealed class LinuxGameSession(LinuxProcessSupervisor processes, string home, Func<ValueTask> saveIntro,
    Func<GameEdition, FileStream, ConfigStudioSession>? openStudio = null, Func<GameSettings>? settings = null) : IGameSessionHost
{
#if COD2_CODX_147
    internal string? TranslationSettingsPath { get; set; }
#endif
    private WeakReference<LinuxGameProcess>? owned;
    private string? latestLog;
    private bool reserving;
    private ImmutableHashSet<GameProcessIdentity>? reconciled;
    private GameEdition edition = GameEdition.Cod2x;
    private const string LaunchLease = ".launcher-start.lock", StudioLease = "main/players/.studio.lock";

    public ValueTask<ImmutableArray<GameProcessIdentity>> FindClientsAsync(CancellationToken cancellationToken) =>
        ValueTask.FromResult(processes.FindRunning(EngineRole.Client, cancellationToken));

    public GameProcessIdentity IdentityOf(IEngineProcess process)
    {
        var client = (LinuxGameProcess)process;
        owned = new(client);
        latestLog = client.LogPath;
        return client.Identity;
    }

    private LinuxGameProcess? Client(GameProcessIdentity target) =>
        owned?.TryGetTarget(out var process) == true && process.Identity == target ? process : null;

    public async ValueTask<GameLinkDelivery> DeliverAsync(GameProcessIdentity target, LaunchLink link, CancellationToken cancellationToken)
    {
        cancellationToken.ThrowIfCancellationRequested();
        // Both components come from Core's validated link. Clear the last server's password on a public join.
        string text = $"set password \"{link.Password}\"\nconnect {link.Address}\n";
        return Client(target) is { } process &&
            await process.SendAsync(text, cancellationToken, link.Password).ConfigureAwait(false)
            ? GameLinkDelivery.Delivered : GameLinkDelivery.Failed;
    }

    public ValueTask<bool> RequestQuitAsync(GameProcessIdentity target, bool force, CancellationToken cancellationToken)
    {
        cancellationToken.ThrowIfCancellationRequested();
        if (Client(target) is not { } process)
            return ValueTask.FromResult(false);
        return force ? ValueTask.FromResult(process.ForceQuit()) : process.SendAsync("quit\n", cancellationToken);
    }

    public (string? Log, string? Crash) FindExitFiles(DateTimeOffset since)
    {
        using var root = LinuxGameFiles.OpenDirectory(home);
        var reports = new DirectoryInfo(LinuxGameFiles.Descriptor(root)).EnumerateFiles()
            .Where(item => CrashFiles.IsReportName(item.Name) && new LinuxGameFiles().IsRegularFile(home, item.Name))
            .Select(item => new CrashFile(item.Name, Path.Join(home, item.Name), item.LastWriteTimeUtc));
        return (latestLog, CrashFiles.Since(reports, since).LastOrDefault()?.Path);
    }

#if COD2_CODX_147
    internal static WindowsLaunchPlan ClientPlan(ClientLaunchRequest request, GameBinary binary, string? settingsPath = null)
#else
    internal static WindowsLaunchPlan ClientPlan(ClientLaunchRequest request, GameBinary binary)
#endif
    {
        if (binary.Role != EngineRole.Client || binary.Edition != request.Edition)
            throw new LaunchPlanException("The selected game executable does not match this edition.");
        if (!Path.IsPathFullyQualified(request.DataPath) || !Path.IsPathFullyQualified(request.HomePath))
            throw new LaunchPlanException("Choose the full game and home folder paths.", "launch.absolutePathRequired");
        if (request.Demo is not null && request.Link is not null)
            throw new LaunchPlanException("Choose either a demo or a server.", "launch.conflictingActions");

        var plan = GameLaunchPlan.Client(request, new LinuxGameFiles());
        var arguments = plan.Arguments;
        if (plan.Link is { Password.Length: 0 } link)
            arguments = [.. arguments, "+connect", link.Address];
        if (EngineCommandLine.Problem(arguments, request.Edition) is { } problem)
            throw new LaunchPlanException(problem);

        bool consent = request.Edition == GameEdition.Cod2x && request.Settings.SendCoD2xReports;
        var explicitValues = request.Loadout?.WithComparers(StringComparer.OrdinalIgnoreCase);
        string keep = explicitValues is null ? "" : string.Join(' ', WindowsLaunchPlan.ConfigureGraphicsDvars.Where(explicitValues.ContainsKey));
        var start = new EngineProcessStart(binary.Path, request.HomePath, request.HomePath, arguments, [])
        {
            EnvironmentChanges = ImmutableDictionary<string, string?>.Empty.Add(CrashReporting.ConsentVariable, consent ? "1" : null)
#if COD2_CODX_147
                .WithTranslationConsent(request, settingsPath)
#endif
                .Add(WindowsLaunchPlan.ServerJoinVariable, null).Add("COD2_CAPTURE_SERVER_CONSOLE", null)
                .Add("COD2_PROFILE_CHOSEN", request.Studio is null ? null : "1")
                .Add("COD2_UNBOUND_CONFIGURE_KEEP", keep.Length == 0 ? null : keep)
        };
        // IGameLaunchReservation uses this pair of values on every platform. Don't convert POSIX paths to drive paths.
        return new(start, plan.PlaysIntroFilms);
    }

    public async ValueTask<IGameLaunchReservation> ReserveAsync(ClientLaunchRequest request, CancellationToken cancellationToken)
    {
        if (request.HomePath != home)
            throw new LaunchPlanException("The selected game home changed. Choose it again.");
        var binary = processes.Binaries.FirstOrDefault(b => b.Role == EngineRole.Client && b.Edition == request.Edition)
            ?? throw new IOException("The selected game executable is missing. Reinstall CoD2 Unbound.");
        var lease = await OpenLeaseAsync(home, LaunchLease, cancellationToken).ConfigureAwait(false);
        FileStream? profile = null;
        ConfigStudioSession? studio = null;
        try
        {
            edition = request.Edition;
            if (openStudio is not null)
            {
                profile = await OpenLeaseAsync(home, StudioLease, cancellationToken).ConfigureAwait(false);
                studio = openStudio(edition, profile);
                request = studio.PrepareClientLaunch(request);
            }
#if COD2_CODX_147
            var plan = ClientPlan(request, binary, TranslationSettingsPath);
#else
            var plan = ClientPlan(request, binary);
#endif
            // The start lease is held. Prepare only the private client home, never a server or the game data.
            Cod2xFiles.Prepare(new LinuxCod2xStorage(home, request.DataPath), request.Edition, request.DataPath);
            reserving = true;
            return new Reservation(this, plan, lease, profile, studio, saveIntro,
                request.Link is { Password.Length: > 0 } link ? link : null);
        }
        catch
        {
            try { if (studio?.State.LaunchReserved == true) studio.CancelLaunch(); }
            finally
            {
                profile?.Dispose();
                lease.Dispose();
            }
            throw;
        }
    }

    public async ValueTask ReconcileProfilesAsync(ImmutableArray<GameProcessIdentity> games, CancellationToken cancellationToken)
    {
        if (openStudio is null || reserving || reconciled?.SetEquals(games) == true)
            return;
        await using var lease = await OpenLeaseAsync(home, LaunchLease, cancellationToken).ConfigureAwait(false);
        await using var profile = await OpenLeaseAsync(home, StudioLease, cancellationToken).ConfigureAwait(false);
        var verified = games.ToImmutableHashSet().Union(processes.FindRunning(EngineRole.Client, cancellationToken));
        openStudio(settings?.Invoke().Engine ?? edition, profile).ReconcileGames([.. verified]);
        reconciled = verified;
    }

    [DllImport("libc", EntryPoint = "flock", SetLastError = true)]
    private static extern int Lock(SafeFileHandle file, int operation);

    internal static async ValueTask<FileStream> OpenLeaseAsync(string home, string name, CancellationToken token)
    {
        token.ThrowIfCancellationRequested();
        var parts = LinuxGameFiles.RelativeNames(name);
        using var parent = LinuxGameFiles.CreatePrivateDirectory(Path.GetDirectoryName(Path.Join(home, name))!);
        string path = Path.Join(LinuxGameFiles.Descriptor(parent), parts[^1]);
        const int exclusive = 2, nonblocking = 4;
        for (int attempt = 0; ; attempt++)
        {
            token.ThrowIfCancellationRequested();
            try
            {
                FileStream file;
                try { file = LinuxGameFiles.Open(parent, parts[^1]); }
                catch (FileNotFoundException) { file = LinuxGameFiles.CreatePrivateFile(path, FileShare.ReadWrite); }
                if (Lock(file.SafeFileHandle, exclusive | nonblocking) == 0)
                    return file;
                file.Dispose();
            }
            catch (IOException error) when ((error.HResult & 0xffff) is 11 or 17) { } // EAGAIN or concurrent creation
            if (attempt >= 40)
                throw new IOException("Another launcher is using this game home. Close it and try again.");
            await Task.Delay(50, token).ConfigureAwait(false);
        }
    }

    private sealed class Reservation(LinuxGameSession host, WindowsLaunchPlan plan, FileStream lease, FileStream? profile,
        ConfigStudioSession? studio, Func<ValueTask> saveIntro, LaunchLink? privateJoin) : IGameLaunchReservation
    {
        public WindowsLaunchPlan Plan => plan;

        public async ValueTask CommitAsync(GameProcessIdentity game, bool playedIntro, CancellationToken cancellationToken)
        {
            if (privateJoin is not null &&
                await host.DeliverAsync(game, privateJoin, cancellationToken).ConfigureAwait(false) != GameLinkDelivery.Delivered)
                throw new IOException("The game closed before it could receive the server connection.");
            if (playedIntro)
                await saveIntro().ConfigureAwait(false);
            studio?.CommitLaunch(game);
            host.reconciled = ImmutableHashSet.Create(game);
        }

        public ValueTask DisposeAsync()
        {
            try
            {
                if (studio?.State.LaunchReserved == true)
                {
                    host.reconciled = null;
                    studio.CancelLaunch();
                }
            }
            finally
            {
                host.reserving = false;
                profile?.Dispose();
                lease.Dispose();
            }
            return ValueTask.CompletedTask;
        }
    }
}
