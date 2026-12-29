using CoD2Unbound.Core;

namespace CoD2Unbound.Linux;

internal sealed class LinuxConfigStudio(string home, Func<bool> clientRunning, Func<GameSettings>? settings = null,
    Func<ConfigHardware?>? hardware = null)
{
    internal LinuxConfigProfiles Profiles { get; } = new(home);
    internal bool NeedsLoadoutChoice { get; private set; }
    internal string? MigrationProblem { get; private set; }
    private bool migrated;

    internal ConfigProfileStore Store(GameEdition edition, FileStream? lease = null) =>
        new(Files(lease), Dialect(edition), clientRunning, hardware: hardware);

    // Launcher pages take their own short profile locks. A launch reservation holds one across
    // preparation, game creation and commit. Core operations borrow that lease without releasing it.
    internal ConfigStudioSession Open(GameEdition edition, FileStream? lease = null)
    {
        var files = Files(lease);
        var studio = new ConfigStudioSession(files, Dialect(edition), clientRunning, TimeProvider.System, hardware: hardware);
        if (settings is null || migrated || studio.IsReadOnly || new LinuxGameFiles().IsRegularFile(home, ConfigStudioSession.ArchivePath))
            return studio;
        try
        {
            studio.MigrateLegacySettings(settings());
            migrated = true;
            NeedsLoadoutChoice = false;
            MigrationProblem = null;
        }
        catch (ConfigProfileException error) when (error.Failure == ConfigProfileFailure.ChooseLoadout)
        {
            NeedsLoadoutChoice = true;
            MigrationProblem = error.Message;
        }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException or LaunchPlanException)
        {
            MigrationProblem = $"Couldn’t move existing settings into a loadout. {error.Message}";
        }
        return studio;
    }

    internal void Select(ConfigStudioSession studio, string id)
    {
        if (!NeedsLoadoutChoice || studio.AdoptLoadout(id) is null)
            studio.Select(id);
        NeedsLoadoutChoice = false;
        MigrationProblem = null;
        migrated = true;
    }

    private LinuxConfigProfiles Files(FileStream? lease) => lease is null ? Profiles : new(home, lease);

    private static ConfigDialect Dialect(GameEdition edition) =>
        edition == GameEdition.Cod2x ? ConfigDialect.Cod2x : ConfigDialect.Stock;
}
