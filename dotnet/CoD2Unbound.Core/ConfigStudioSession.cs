using System.Collections.Immutable;
using System.Text;
using System.Text.Json;
using System.Text.Json.Serialization;

namespace CoD2Unbound.Core;

public sealed record ConfigStudioDraft(string ProfileId, ConfigProfileVersion Expected, ConfigDocument Document);
public sealed record ConfigStudioReadProblem(string? ProfileId, string Message);
public sealed record ConfigStudioState(ImmutableArray<ConfigProfile> Profiles, ConfigProfileRead? Current,
    ImmutableArray<ConfigHistoryEntry> History, ConfigStudioDraft? Draft, bool ReadOnly, bool LaunchReserved,
    string? FocusedProfileId, ConfigTransactionRecovery? Recovery)
{
    public ConfigStudioReadProblem? ReadProblem { get; init; }
}

/// <summary>Coordinates Studio state on the launcher's serialized command queue.</summary>
public sealed partial class ConfigStudioSession
{
    public const string ArchivePath = "main/players/.studio-game-session.json";
    private readonly IConfigProfileFiles files;
    private readonly Func<bool> verifiedGameRunning;
    private readonly TimeProvider clock;
    private readonly Func<Guid> newIdentifier;
    private readonly Func<ConfigHardware?>? hardware;
    private ConfigProfileStore store;
    private ConfigStudioArchive? archive;
    private bool reserved;
    private ImmutableHashSet<GameProcessIdentity> games = ImmutableHashSet<GameProcessIdentity>.Empty;
    private ImmutableArray<ConfigProfile> profiles = [];
    private ConfigProfileRead? current;
    private ImmutableArray<ConfigHistoryEntry> history = [];
    private ConfigStudioDraft? draft;
    private string? focused;
    private ConfigTransactionRecovery? recovery;
    private ConfigStudioReadProblem? readProblem;
    private string? settingOperation;

    public ConfigStudioSession(IConfigProfileFiles files, ConfigDialect dialect, Func<bool> verifiedGameRunning, TimeProvider clock,
        Func<Guid>? newIdentifier = null, Func<ConfigHardware?>? hardware = null)
    {
        this.files = files;
        this.hardware = hardware;
        this.verifiedGameRunning = verifiedGameRunning;
        this.clock = clock;
        this.newIdentifier = newIdentifier ?? Guid.NewGuid;
        store = Open(dialect);
        ReloadArchive();
    }

    public bool IsReadOnly => reserved || !games.IsEmpty || verifiedGameRunning();
    public ConfigDialect Dialect => store.Dialect;
    public bool IsTemporaryServerLoadout => archive?.ConnectionSelection?.DisposableProfileId is not null;
    public ConfigStudioState State => new(profiles, current, history, draft, IsReadOnly, reserved, focused, recovery)
        { ReadProblem = readProblem };

    public void ChangeDialect(ConfigDialect dialect)
    {
        if (store.Dialect == dialect)
            return;
        store = Open(dialect);
        if (draft is not null)
            draft = draft with { Document = new(draft.Document.Serialized.AsSpan(), dialect) };
        Refresh();
    }

    public void Refresh()
    {
        var failures = new Dictionary<string, Exception>(StringComparer.OrdinalIgnoreCase);
        string? id = focused;
        current = null;
        history = [];
        readProblem = null;
        try
        {
            profiles = ManagedProfiles((failedId, error) => failures.Add(failedId, error));
            if (id is not null && !profiles.Any(profile => SameId(profile.Id, id)))
                focused = id = null;
            id ??= profiles.FirstOrDefault(profile => profile.IsActive)?.Id;
            if (id is null)
                return;
            if (failures.TryGetValue(id, out var failure))
            {
                readProblem = new(id, failure.Message);
                return;
            }
            var read = store.Read(id);
            history = store.History(id);
            current = read;
        }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException)
        {
            readProblem = new(id, error.Message);
        }
    }

    public void Focus(string? id)
    {
        if (draft is not null)
            throw new ConfigProfileException(ConfigProfileFailure.Conflict);
        if (id is not null && !ManagedProfiles(static (_, _) => { }).Any(profile => SameId(profile.Id, id)))
            throw new ConfigProfileException(ConfigProfileFailure.MissingProfile);
        focused = id;
        Refresh();
    }

    public ConfigProfileRead ReadProfile(string id) => store.Read(id);
    public ConfigProfileRead? ReadActive()
    {
        if (store.ActiveSelection().ProfileId is not { } id || SameId(id, archive?.ConnectionSelection?.DisposableProfileId))
            return null;
        try { return store.Read(id); }
        catch (ConfigProfileException error) when (error.Failure == ConfigProfileFailure.MissingProfile) { return null; }
    }

    public void Select(string id)
    {
        CheckWritable(rejectDraft: true);
        store.Select(id, store.ActiveSelection().OriginalBytes);
        Refresh();
    }

    public void SetDraft(ConfigDocument document)
    {
        CheckWritable(rejectDraft: false);
        if (document.Dialect != Dialect)
            throw new ConfigProfileException(ConfigProfileFailure.Conflict);
        var selected = current ?? throw new ConfigProfileException(ConfigProfileFailure.MissingProfile);
        draft = draft is { } existing ? existing with { Document = document } : new(selected.Profile.Id, selected.Version, document);
    }

    public void DiscardDraft()
    {
        Refresh();
        draft = null;
        settingOperation = null;
        recovery = null;
    }

    public void RebaseDraft(ConfigProfileVersion on)
    {
        CheckWritable(rejectDraft: false);
        var changed = draft ?? throw new ConfigProfileException(ConfigProfileFailure.MissingProfile);
        if (!store.Read(changed.ProfileId).Version.Matches(on))
            throw new ConfigProfileException(ConfigProfileFailure.Conflict);
        draft = changed with { Expected = on };
    }

    public ConfigHistoryEntry SaveDraft(string summary, ConfigStudioMetadata? metadata = null)
    {
        CheckWritable(rejectDraft: false);
        var changed = draft ?? throw new ConfigProfileException(ConfigProfileFailure.MissingProfile);
        var result = store.Update(changed.ProfileId, changed.Document, changed.Expected, metadata, summary);
        draft = null;
        Refresh();
        return result;
    }

    public void SaveSettingDraft(string summary)
    {
        CheckWritable(rejectDraft: false);
        var pending = draft ?? throw new ConfigProfileException(ConfigProfileFailure.MissingProfile);
        settingOperation ??= newIdentifier().ToString("D");
        store.SaveSetting(pending, summary, settingOperation);
        settingOperation = null;
        draft = null;
        Refresh();
    }

    public void DiscardSettingDraft()
    {
        CheckWritable(rejectDraft: false);
        if (draft is { } pending && settingOperation is { } operation)
            store.DiscardSetting(pending.ProfileId, operation);
        DiscardDraft();
    }

    public ConfigProfileRead Create(string id, string name, ConfigDocument? document = null)
    {
        CheckWritable(rejectDraft: true);
        var result = store.Create(id, name, document ?? new([], Dialect));
        Refresh();
        return result;
    }

    public ConfigProfileRead Duplicate(string id, string name)
    {
        CheckWritable(rejectDraft: true);
        var selected = current ?? throw new ConfigProfileException(ConfigProfileFailure.MissingProfile);
        return Duplicate(selected, id, name);
    }

    public ConfigProfileRead Duplicate(ConfigProfileRead source, string id, string name)
    {
        CheckWritable(rejectDraft: true);
        var result = store.Duplicate(source.Profile.Id, id, name, source.Version);
        Refresh();
        return result;
    }

    public void UndoImport(ConfigImportReceipt receipt, bool created, IConfigProfileTrash trash)
    {
        CheckWritable(rejectDraft: true);
        if (created)
        {
            store.MoveToTrash(receipt.ProfileId, receipt.HistoryEntry.After, trash, receipt.HistoryEntry.Id);
            if (SameId(focused, receipt.ProfileId))
                focused = null;
        }
        else
            store.Restore(receipt.ProfileId, receipt.HistoryEntry.Id, receipt.HistoryEntry.After, ConfigSnapshotRevision.Before);
        Refresh();
    }

    public ConfigProfileTrashHandle Trash(string id, IConfigProfileTrash trash)
    {
        CheckWritable(rejectDraft: true);
        var result = store.MoveToTrash(id, store.Read(id).Version, trash);
        Refresh();
        return result;
    }

    public void RestoreTrash(string id, ConfigProfileTrashHandle handle, IConfigProfileTrash trash)
    {
        CheckWritable(rejectDraft: true);
        store.RestoreFromTrash(handle, id, trash);
        Focus(id);
    }

    public void InspectRecovery(string id) => recovery = store.InspectRecovery(id);

    public void KeepDiskVersion()
    {
        CheckWritable(rejectDraft: false);
        var inspected = recovery ?? throw new ConfigProfileException(ConfigProfileFailure.MissingProfile);
        store.KeepDiskVersion(inspected);
        recovery = null;
        Refresh();
    }

    public ConfigHistoryEntry SaveSnapshot(ConfigProfileRead profile) =>
        Mutate(profile.Profile.Id, store => store.SaveSnapshot(profile.Profile.Id, profile.Version));

    public TResult Mutate<TResult>(string id, Func<ConfigProfileStore, TResult> edit)
    {
        CheckWritable(rejectDraft: true);
        if (!SameId(id, current?.Profile.Id))
            throw new ConfigProfileException(ConfigProfileFailure.Conflict);
        var result = edit(store);
        Refresh();
        return result;
    }

    public ConfigProfileRead ReadImportTarget(string id)
    {
        CheckWritable(rejectDraft: true);
        return store.Read(id);
    }

    public async ValueTask<ConfigImportReceipt> CommitReviewedImportAsync(ConfigImportWrite write, CancellationToken cancellationToken = default)
    {
        CheckWritable(rejectDraft: true);
        var result = await store.CommitReviewedAsync(write, cancellationToken).ConfigureAwait(false);
        Refresh();
        return result;
    }

    public ConfigMigrationResult Migrate(ConfigMigrationInput input)
    {
        CheckWritable(rejectDraft: true);
        var result = store.Migrate(input);
        Refresh();
        return result;
    }

    public ConfigMigrationResult? MigrateLegacySettings(GameSettings settings)
    {
        CheckWritable(rejectDraft: true);
        var result = store.MigrateLegacySettings(settings);
        if (result is { AlreadyCompleted: false })
            Refresh();
        return result;
    }

    /// <summary>The player's choice after <see cref="ConfigProfileFailure.ChooseLoadout"/>. Null: one is chosen by now.</summary>
    public ConfigMigrationResult? AdoptLoadout(string id)
    {
        CheckWritable(rejectDraft: true);
        var result = store.Adopt(id);
        if (result is not null)
            Refresh();
        return result;
    }

    // The adapter holds a cross-process launch/activation lease across PrepareLaunch and process
    // creation. Keep the lease through commit or cancel and use the same lease for recovery.
    public ConfigStudioLaunch? PrepareLaunch(LaunchLink? link = null, string? connectionProfileId = null,
        ConfigConnectionLaunch? connection = null, ConfigProfileVersion? expected = null, ImmutableArray<byte>? reviewedChain = null)
    {
        CheckWritable(rejectDraft: true);
        ReloadArchive();
        FinishSession();
        bool disposable = connection is { Values.Count: > 0 };
        if (disposable)
        {
            if (link is null)
                throw new ConfigProfileException(ConfigProfileFailure.Conflict);
            _ = connection!.ArgumentsFor(link).ToArray();
        }

        var active = store.ActiveSelection();
        var launch = active.ProfileId is { } id ? store.Read(id) : null;
        if (disposable || connectionProfileId is not null)
        {
            var chosen = connectionProfileId is { } alternate ? store.Read(alternate) :
                launch ?? throw new ConfigProfileException(ConfigProfileFailure.MissingProfile);
            if (disposable && (!chosen.Version.Matches(expected) || !SameBytes(chosen.Version.Chain, reviewedChain)))
                throw new ConfigProfileException(ConfigProfileFailure.Conflict);
            if (disposable || !SameId(active.ProfileId, chosen.Profile.Id))
            {
                var before = active.OriginalBytes ?? throw new ConfigProfileException(ConfigProfileFailure.MissingProfile);
                string targetId = disposable ? "csconn" + newIdentifier().ToString("N") : chosen.Profile.Id;
                Archive();
                if (disposable && archive!.Before.Keys.Any(id => SameId(id, targetId)))
                    throw new ConfigProfileException(ConfigProfileFailure.AlreadyExists);
                var selection = new ConfigStudioConnectionArchive(before.ToArray(), Encoding.UTF8.GetBytes(targetId),
                    disposable ? chosen.Profile.Id : null, disposable ? targetId : null);
                WriteArchive(archive! with { ConnectionSelection = selection });
                launch = disposable ? store.Duplicate(chosen.Profile.Id, targetId, chosen.Profile.DisplayName, chosen.Version) : chosen;
                store.Select(targetId, before);
            }
            else
                launch = chosen;
        }
        Archive();
        reserved = true;
        if (launch is null)
            return null;
        return new(launch.Profile.Id, launch.Version.Chain is not null ? ConfigStudioLaunch.ChainBasename(launch.Profile.Id) : null,
            disposable);
    }

    public ClientLaunchRequest PrepareClientLaunch(ClientLaunchRequest request)
    {
        var choice = request.ServerLoadout;
        var launch = PrepareLaunch(request.Link, choice?.ProfileId, choice?.Connection, choice?.Expected, choice?.Chain);
        return launch is null ? request : request with
        {
            Studio = launch,
            Connection = choice?.Connection ?? request.Connection,
            Loadout = ConfigProfileStore.LauncherValues(store.Read(launch.ProfileId).Document)
        };
    }

    public void ProtectLaunchDisplay(string profileId, DisplayResolution? resolution, int? monitor)
    {
        if (!reserved || archive is null)
            throw new ConfigProfileException(ConfigProfileFailure.Conflict);
        // A disposable connection profile is already isolated and discarded at exit.
        if (archive.Before.ContainsKey(profileId))
            WriteArchive(archive with { DisplayOverride = new(profileId, resolution?.ToString(), monitor) });
    }

    public void CommitLaunch(GameProcessIdentity game)
    {
        if (!reserved)
            throw new ConfigProfileException(ConfigProfileFailure.Conflict);
        MarkDisposableGameStarted();
        games = games.Add(game);
        reserved = false;
    }

    public void CancelLaunch()
    {
        reserved = false;
        if (!IsReadOnly)
            FinishSession();
        Refresh();
    }

    public void ReconcileGames(ImmutableArray<GameProcessIdentity> observed)
    {
        bool starting = games.IsEmpty && !observed.IsEmpty;
        games = observed.ToImmutableHashSet();
        if (starting && archive is null)
        {
            ReloadArchive();
            Archive();
        }
        if (starting && archive?.ConnectionSelection is { DisposableProfileId: not null } connection &&
            store.ActiveSelection().OriginalBytes is { } active && active.AsSpan().SequenceEqual(connection.Applied))
            MarkDisposableGameStarted();
        if (!IsReadOnly)
        {
            ReloadArchive();
            FinishSession();
        }
        Refresh();
    }

    private ConfigProfileStore Open(ConfigDialect dialect) => new(files, dialect, () => IsReadOnly, () => draft is not null, clock, hardware);

    internal ImmutableArray<ConfigProfile> ManagedProfiles(Action<string, Exception>? onUnreadable = null) =>
        [.. store.List(onUnreadable).Where(profile => !SameId(profile.Id, archive?.ConnectionSelection?.DisposableProfileId))];

    private void CheckWritable(bool rejectDraft)
    {
        if (IsReadOnly)
            throw new ConfigProfileException(ConfigProfileFailure.GameRunning);
        if (rejectDraft && draft is not null)
            throw new ConfigProfileException(ConfigProfileFailure.Conflict);
    }

    private void Archive()
    {
        if (archive is not null)
            return;
        var snapshots = ManagedProfiles().ToDictionary(profile => profile.Id, profile =>
        {
            var version = store.Read(profile.Id).Version;
            return new ConfigStudioVersionArchive(version.Config.ToArray(), version.Metadata?.ToArray(), version.Chain?.ToArray());
        }, StringComparer.OrdinalIgnoreCase);
        WriteArchive(new(newIdentifier().ToString("D"), snapshots));
    }

    private void MarkDisposableGameStarted()
    {
        if (archive is { ConnectionSelection: { DisposableProfileId: not null, GameStarted: false } connection } saved)
            WriteArchive(saved with { ConnectionSelection = connection with { GameStarted = true } });
    }

    private void FinishSession()
    {
        if (archive is not { } saved)
            return;
        foreach (var profile in ManagedProfiles())
        {
            var original = saved.Before.FirstOrDefault(pair => SameId(pair.Key, profile.Id)).Value;
            var version = original is null ? new ConfigProfileVersion([], null) : original.Version();
            var change = saved.DisplayOverride;
            bool disposableGame = saved.ConnectionSelection is { GameStarted: true, SourceProfileId: { } sourceId } &&
                SameId(sourceId, profile.Id);
            store.RecordGameSession(profile.Id, version, disposableGame ? "Played with temporary server settings" : "Game session",
                sessionId: saved.Id, displayOverride: change is not null && SameId(change.ProfileId, profile.Id) ? change : null,
                recordUnchanged: disposableGame);
        }
        if (saved.ConnectionSelection is { } selection)
        {
            _ = store.RestoreConnectionSelection([.. selection.Before], [.. selection.Applied]);
            if (selection.DisposableProfileId is { } id && selection.SourceProfileId is { } source)
                store.DiscardConnectionProfile(id, source, [.. selection.Applied]);
        }
        files.DeleteFile(ArchivePath);
        archive = null;
    }

    private void ReloadArchive() => archive = files.Read(ArchivePath) is { } bytes ? ReadArchive(bytes) : null;

    internal static ConfigStudioArchive ReadArchive(ImmutableArray<byte> bytes)
    {
        try
        {
            var saved = JsonSerializer.Deserialize(bytes.AsSpan(), StudioArchiveJson.Default.ConfigStudioArchive);
            if (saved is null || !Guid.TryParseExact(saved.Id, "D", out _) || saved.Before is null ||
                saved.Before.Any(pair => pair.Value is null || pair.Value.Config is null) ||
                saved.Before.Keys.Distinct(StringComparer.OrdinalIgnoreCase).Count() != saved.Before.Count)
                throw InvalidArchive();
            foreach (string id in saved.Before.Keys)
                ConfigStudioLaunch.ValidateProfileId(id);
            if (saved.ConnectionSelection is { } selection)
            {
                if (selection.Before is null || selection.Applied is null)
                    throw InvalidArchive();
                var before = ConfigDocument.Tokenize(selection.Before, ConfigDialect.Stock).Tokens;
                if (before.IsEmpty)
                    throw InvalidArchive();
                ConfigStudioLaunch.ValidateProfileId(before[0].Text);
                string target = Encoding.UTF8.GetString(selection.Applied);
                ConfigStudioLaunch.ValidateProfileId(target);
                if (selection.DisposableProfileId is { } disposable)
                {
                    if (target != disposable || disposable.Length != 38 || !disposable.StartsWith("csconn", StringComparison.Ordinal) ||
                        !disposable[6..].All(char.IsAsciiHexDigitLower) || selection.SourceProfileId is not { } source ||
                        saved.Before.Keys.Any(id => SameId(id, disposable)))
                        throw InvalidArchive();
                    ConfigStudioLaunch.ValidateProfileId(source);
                }
            }
            if (saved.DisplayOverride is { } display &&
                (display.ProfileId is null || !saved.Before.ContainsKey(display.ProfileId) ||
                 (display.Resolution is not null && !DisplayResolution.TryParse(display.Resolution, out _)) ||
                 display.Monitor is < 1 or > WindowsDisplays.MaxMonitor))
                throw InvalidArchive();
            return saved;
        }
        catch (Exception error) when (error is JsonException or LaunchPlanException)
        {
            throw InvalidArchive();
        }
    }

    private void WriteArchive(ConfigStudioArchive value)
    {
        files.WriteAtomic(ArchivePath, [.. JsonSerializer.SerializeToUtf8Bytes(value, StudioArchiveJson.Default.ConfigStudioArchive)]);
        archive = value;
    }

    private static bool SameId(string? a, string? b) => a is not null && a.Equals(b, StringComparison.OrdinalIgnoreCase);
    private static bool SameBytes(ImmutableArray<byte>? a, ImmutableArray<byte>? b) =>
        a.HasValue == b.HasValue && (a is not { } value || value.AsSpan().SequenceEqual(b!.Value.AsSpan()));

    private static ConfigProfileException InvalidArchive() => new(ConfigProfileFailure.InvalidHistory);
}

internal sealed record ConfigStudioVersionArchive(byte[] Config, byte[]? Metadata, byte[]? Chain)
{
    public ConfigProfileVersion Version() => new([.. Config], Metadata is null ? null : [.. Metadata], Chain is null ? null : [.. Chain]);
}
internal sealed record ConfigStudioConnectionArchive(byte[] Before, byte[] Applied,
    [property: JsonPropertyName("sourceProfileID")] string? SourceProfileId,
    [property: JsonPropertyName("disposableProfileID")] string? DisposableProfileId,
    [property: JsonIgnore(Condition = JsonIgnoreCondition.WhenWritingDefault)] bool GameStarted = false);
public sealed record ConfigStudioDisplayOverride(string ProfileId, string? Resolution, int? Monitor);
internal sealed record ConfigStudioArchive(string Id, Dictionary<string, ConfigStudioVersionArchive> Before,
    ConfigStudioConnectionArchive? ConnectionSelection = null, ConfigStudioDisplayOverride? DisplayOverride = null);

[JsonSourceGenerationOptions(PropertyNamingPolicy = JsonKnownNamingPolicy.CamelCase,
    DefaultIgnoreCondition = JsonIgnoreCondition.WhenWritingNull)]
[JsonSerializable(typeof(ConfigStudioArchive))]
internal sealed partial class StudioArchiveJson : JsonSerializerContext;
