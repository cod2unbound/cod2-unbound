using System.Collections.Immutable;
using System.Text;

namespace CoD2Unbound.Core;

public abstract record ConfigMigrationSource
{
    private ConfigMigrationSource() { }

    public sealed record EmptyHome : ConfigMigrationSource;
    public sealed record FlattenedLegacy : ConfigMigrationSource;
    public sealed record Profile(string Id) : ConfigMigrationSource;
}

public sealed class ConfigPersonalValues
{
    public ConfigPersonalValues(IEnumerable<(string Name, string Value)> effectiveLauncherDvars, double dpi)
    {
        if (!double.IsFinite(dpi) || dpi <= 0)
            throw new ConfigProfileException(ConfigProfileFailure.InvalidMetadata);
        Dpi = dpi;
        var selected = new List<(string Name, string Value)>();
        foreach (var (name, value) in effectiveLauncherDvars)
        {
            string lower = name.ToLowerInvariant();
            if (GameSettings.MachineDvarNames.Contains(lower) || lower == "r_rendererpreference" ||
                ConfigFetchRequest.CredentialName(lower))
                continue;
            selected.RemoveAll(item => item.Name.Equals(name, StringComparison.OrdinalIgnoreCase));
            selected.Add((name, value));
        }
        Settings = [.. selected];
    }

    public ImmutableArray<(string Name, string Value)> Settings { get; }
    public double Dpi { get; }
}

public sealed record ConfigMigrationInput(ConfigMigrationSource Source, ImmutableArray<byte> ExpectedOriginal, ConfigPersonalValues PersonalValues);
public sealed record ConfigMigrationResult(string ProfileId, bool AlreadyCompleted);
internal sealed record ConfigMigrationRecord(ConfigMigrationSource Source, ImmutableArray<byte> Original, string TargetId,
    ImmutableArray<byte>? ExpectedActive, ConfigProfileVersion Target, bool Completed);

public sealed partial class ConfigProfileStore
{
    private const string MigrationBackup = Players + "/.studio-migration/original.cfg";
    private const string MigrationJournal = Players + "/.studio-migration/migration.json";

    public ImmutableArray<byte>? OriginalMigrationBackup()
    {
        using var lease = files.Acquire(default);
        return files.Read(MigrationBackup);
    }

    public ConfigMigrationResult Migrate(ConfigMigrationInput input)
    {
        using var lease = files.Acquire(default);
        CheckWritable();
        var record = files.Read(MigrationJournal) is { } saved ? ConfigProfileFormat.Migration(saved) : StartMigration(input);
        return CompleteMigration(record);
    }

    internal ConfigMigrationResult? MigrateLegacySettings(GameSettings settings)
    {
        using var lease = files.Acquire(default);
        CheckWritable();
        if (files.Read(MigrationJournal) is { } saved)
        {
            // A migration that finished earlier says nothing about the loadout chosen today.
            var completed = CompleteMigration(ConfigProfileFormat.Migration(saved));
            return AdoptLocked(null) ?? completed;
        }

        var selection = Selection();
        ConfigProfileRead? profile = selection.ProfileId is { } id ? ReadLocked(id) : null;
        // The native launcher could already create Studio loadouts before first-run migration was wired.
        if (profile?.Version.Metadata is not null)
            return null;

        var dvars = settings.Dvars();
        if (Dialect == ConfigDialect.Stock && dvars.Any(pair => pair.Name == "fs_game" && pair.Value.Length != 0))
            throw new ConfigProfileException(ConfigProfileFailure.InvalidMigration);
        var personal = new ConfigPersonalValues(dvars, settings.Dpi);
        ConfigMigrationInput input;
        if (Dialect == ConfigDialect.Cod2x && files.Read("main" + ConfigName) is { } flat)
            input = new(new ConfigMigrationSource.FlattenedLegacy(), flat, personal);
        else if (profile is not null)
            input = new(new ConfigMigrationSource.Profile(profile.Profile.Id), profile.Version.Config, personal);
        else if (AdoptLocked(null) is { } adopted)
            return adopted;
        else
            input = new(new ConfigMigrationSource.EmptyHome(), [], personal);
        return CompleteMigration(StartMigration(input));
    }

    /// <summary>The player's choice when several loadouts are there and none is chosen. Null: one is chosen by now.</summary>
    internal ConfigMigrationResult? Adopt(string id)
    {
        using var lease = files.Acquire(default);
        CheckWritable();
        return AdoptLocked(id);
    }

    /// <summary>Loadouts that are there while none is chosen for the next game, as after their folders were
    /// copied in by hand. The only one is taken as it is; of several, <paramref name="id"/> is the player's
    /// choice. This writes the selection and, before the first migration, its receipt; never a loadout. Null
    /// when one is chosen already, when there are none, or when an interrupted migration has to be resumed first.</summary>
    private ConfigMigrationResult? AdoptLocked(string? id)
    {
        var saved = files.Read(MigrationJournal) is { } journal ? ConfigProfileFormat.Migration(journal) : null;
        var active = Selection();
        if (saved is { Completed: false } || active.ProfileId is not null)
            return null;
        string[] there = [.. files.ListDirectories(Players).Where(name =>
            ValidIdentifier(name) && files.Read(DirectoryName(name) + ConfigName) is not null)];
        if (there.Length == 0)
            return null;
        string chosen = id ?? (there.Length == 1 ? there[0] : throw new ConfigProfileException(ConfigProfileFailure.ChooseLoadout));
        var read = ReadLocked(chosen);
        var original = read.Version.Config;
        if (saved is null)
        {
            if (files.Read(MigrationBackup) is { } backup)
                original = backup;
            else
                Write(MigrationBackup, original);
        }
        Write(Active, ImmutableArray.Create(Encoding.UTF8.GetBytes(chosen)));
        if (saved is null)
            Write(MigrationJournal, ConfigProfileFormat.Encode(new ConfigMigrationRecord(new ConfigMigrationSource.Profile(chosen), original,
                chosen, active.OriginalBytes, new(read.Version.Config, read.Version.Metadata ?? ConfigProfileFormat.Encode(read.Metadata)), true)));
        return new(chosen, saved is not null);
    }

    private ConfigMigrationResult CompleteMigration(ConfigMigrationRecord record)
    {
        if (!SameBytes(files.Read(MigrationBackup), record.Original) || !ValidIdentifier(record.TargetId))
            throw new ConfigProfileException(ConfigProfileFailure.InvalidMigration);
        if (record.Completed)
            return new(record.TargetId, true);

        CheckSource();
        string directory = DirectoryName(record.TargetId);
        if (files.DirectoryExists(directory))
        {
            if (!ReadLocked(record.TargetId).Version.Matches(record.Target))
                throw Conflict();
        }
        else
        {
            ConfigProfileFormat.Metadata(record.Target.Metadata, record.TargetId);
            CreateLocked(record.TargetId, record.Target, ConfigHistorySource.Migration, "Imported existing launcher settings",
                before: new(record.Original, null));
        }
        CheckSource();
        var chosen = Selection().OriginalBytes;
        var desired = ImmutableArray.Create(Encoding.UTF8.GetBytes(record.TargetId));
        if (!SameBytes(chosen, record.ExpectedActive) && !SameBytes(chosen, desired))
            throw Conflict();
        if (!SameBytes(chosen, desired))
            Write(Active, desired);
        Write(MigrationJournal, ConfigProfileFormat.Encode(record with { Completed = true }));
        return new(record.TargetId, false);

        void CheckSource()
        {
            if (!SameBytes(MigrationSourceBytes(record.Source, record.TargetId), record.Original))
                throw Conflict();
        }
    }

    private ConfigMigrationRecord StartMigration(ConfigMigrationInput input)
    {
        var original = MigrationSourceBytes(input.Source);
        if (!SameBytes(original, input.ExpectedOriginal))
            throw Conflict();
        if (files.Read(MigrationBackup) is { } backup)
        {
            if (!SameBytes(backup, original))
                throw Conflict();
        }
        else
        {
            Write(MigrationBackup, original);
        }
        if (!SameBytes(MigrationSourceBytes(input.Source), original))
            throw Conflict();

        var document = new ConfigDocument(original.AsSpan(), Dialect);
        foreach (var (name, value) in input.PersonalValues.Settings)
            document = document.SetSetting(name, value);
        document = WithHardware(document);
        var names = files.ListDirectories(Players).ToHashSet(StringComparer.OrdinalIgnoreCase);
        string id = "Main";
        for (int suffix = 2; names.Contains(id); suffix++)
            id = FormattableString.Invariant($"Main_{suffix}");
        var metadata = new ConfigStudioMetadata("Main")
        {
            Dpi = input.PersonalValues.Dpi,
            Origin = new(ConfigOriginKind.Migration, input.Source switch
            {
                ConfigMigrationSource.EmptyHome => "New installation",
                ConfigMigrationSource.FlattenedLegacy => "main/config_mp.cfg",
                ConfigMigrationSource.Profile profile => $"players/{profile.Id}/config_mp.cfg",
                _ => throw new ConfigProfileException(ConfigProfileFailure.InvalidMigration)
            })
        };
        var version = new ConfigProfileVersion(document.Serialized, ConfigProfileFormat.Encode(metadata));
        var record = new ConfigMigrationRecord(input.Source, original, id, Selection().OriginalBytes, version, false);
        Write(MigrationJournal, ConfigProfileFormat.Encode(record));
        return record;
    }

    private ImmutableArray<byte> MigrationSourceBytes(ConfigMigrationSource source, string? excluded = null)
    {
        if (source is ConfigMigrationSource.Profile profile)
            return files.Read(DirectoryName(profile.Id) + ConfigName) ?? throw Conflict();
        if (source is ConfigMigrationSource.FlattenedLegacy)
            return files.Read("main" + ConfigName) ?? throw Conflict();

        if (source is not ConfigMigrationSource.EmptyHome || files.Read("main" + ConfigName) is not null)
            throw Conflict();
        foreach (string name in files.ListDirectories(Players))
        {
            if (name.StartsWith(".studio-", StringComparison.OrdinalIgnoreCase) ||
                name.Equals(excluded, StringComparison.OrdinalIgnoreCase))
                continue;
            if (!ValidIdentifier(name) || files.Read(DirectoryName(name) + ConfigName) is not null)
                throw Conflict();
        }
        return [];
    }
}
