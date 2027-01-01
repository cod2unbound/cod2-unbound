using System.Collections.Immutable;
using System.Globalization;
using CoD2Unbound.Core;

namespace CoD2Unbound.Linux;

internal sealed record LinuxHistoryRow(int Index, DateTimeOffset Date, ConfigHistorySource Source, string Title,
    bool HasBefore);

internal sealed record LinuxHistoryPreview(LinuxHistoryRow Row, ConfigSnapshotRevision Revision,
    ImmutableArray<ConfigChange> Changes, bool IsCurrent);

// Keep the actual revisions behind the presenter. Entry summaries, names, notes,
// bindings and unknown command text are user input, not display strings.
internal sealed class LinuxHistoryReview
{
    internal const string EffectsOn = "Turned on picture effects";
    internal const string EffectsOff = "Turned off picture effects";

    private readonly ConfigStudioSession studio;
    private readonly ConfigProfileRead profile;
    private readonly ImmutableArray<ConfigHistoryEntry> history;
    private readonly ConfigCatalog catalog;
    private readonly ConfigDialect dialect;
    private readonly ImmutableDictionary<int, string> keys;
    private readonly ImmutableArray<LinuxHistoryRow> rows;

    internal LinuxHistoryPreview? Preview { get; private set; }
    internal int Count => rows.Length;
    internal bool CanEdit => studio.State is { ReadOnly: false, Draft: null, ReadProblem: null };
    internal bool CanRestore => Preview is { IsCurrent: false } && CanEdit;

    internal LinuxHistoryReview(ConfigStudioSession studio, ConfigCatalog catalog, ImmutableDictionary<int, string>? keys = null)
    {
        this.studio = studio;
        this.catalog = catalog;
        this.keys = keys ?? GameKeys.None;
        dialect = studio.Dialect;
        var state = studio.State;
        profile = state.Current ?? throw new ConfigProfileException(ConfigProfileFailure.MissingProfile);
        history = state.History;
        rows = [.. history.Select((entry, index) => new LinuxHistoryRow(index, entry.Date, entry.Source, Title(entry),
            ConfigHistoryFilters.HasEarlierRevision(entry, history)))];
    }

    internal bool Matches(ConfigStudioSession session, ConfigProfileRead current)
    {
        if (studio != session || dialect != session.Dialect || profile.Profile.Id != current.Profile.Id ||
            !profile.Version.Matches(current.Version)) return false;
        var latest = session.State.History;
        return latest.Length == history.Length && history.Zip(latest).All(pair => Same(pair.First, pair.Second));
    }

    private static bool Same(ConfigHistoryEntry a, ConfigHistoryEntry b) =>
        a.Id == b.Id && a.Source == b.Source && a.Date == b.Date && a.Before.Matches(b.Before) && a.After.Matches(b.After);

    internal ImmutableArray<LinuxHistoryRow> Rows(ConfigHistoryFilter filter) =>
        [.. rows.Where(row => filter.Includes(row.Source))];

    internal void Close() => Preview = null;

    internal LinuxHistoryPreview Select(LinuxHistoryRow row, ConfigSnapshotRevision revision = ConfigSnapshotRevision.After)
    {
        if ((uint)row.Index >= rows.Length || !ReferenceEquals(row, rows[row.Index]) ||
            revision is not (ConfigSnapshotRevision.Before or ConfigSnapshotRevision.After) ||
            revision == ConfigSnapshotRevision.Before && !row.HasBefore)
            throw new ConfigProfileException(ConfigProfileFailure.InvalidHistory);
        var entry = history[row.Index];
        var target = revision == ConfigSnapshotRevision.Before ? entry.Before : entry.After;
        return Preview = new(row, revision, Differences(target, profile.Version), target.Matches(profile.Version));
    }

    internal void SaveSnapshot()
    {
        RequireCurrent();
        studio.SaveSnapshot(profile);
        Close();
    }

    internal bool Restore(bool confirmed)
    {
        if (!confirmed) return false;
        if (Preview is not { IsCurrent: false } preview)
            throw new ConfigProfileException(ConfigProfileFailure.InvalidHistory);
        RequireCurrent();
        var entry = history[preview.Row.Index];
        string id = profile.Profile.Id;
        studio.Mutate(id, store =>
        {
            if (!store.History(id).Any(saved => Same(entry, saved)))
                throw new ConfigProfileException(ConfigProfileFailure.Conflict);
            return store.Restore(id, entry.Id, profile.Version, preview.Revision);
        });
        Close();
        return true;
    }

    private void RequireCurrent()
    {
        if (studio.IsReadOnly) throw new ConfigProfileException(ConfigProfileFailure.GameRunning);
        if (!CanEdit || studio.State.Current is not { } current || !Matches(studio, current))
            throw new ConfigProfileException(ConfigProfileFailure.Conflict);
    }

    private static string Title(ConfigHistoryEntry entry) => entry.Source switch
    {
        ConfigHistorySource.You when entry.Summary == EffectsOn => EffectsOn,
        ConfigHistorySource.You when entry.Summary == EffectsOff => EffectsOff,
        ConfigHistorySource.GameSession => entry.Before.Matches(entry.After) ? "Game session" : "Changed while you played",
        ConfigHistorySource.Import => "Imported settings",
        ConfigHistorySource.Checkup => "Applied Check-up changes",
        ConfigHistorySource.Migration => "Brought over launcher settings",
        ConfigHistorySource.Restore => "Restored a snapshot",
        _ => entry.Before.Matches(entry.After) ? "Saved a snapshot" : "Edited loadout"
    };

    private ImmutableArray<ConfigChange> Differences(ConfigProfileVersion before, ConfigProfileVersion after)
    {
        var old = new ConfigDocument(before.Config.AsSpan(), dialect);
        var now = new ConfigDocument(after.Config.AsSpan(), dialect);
        var mode = dialect == ConfigDialect.Stock ? ConfigCatalogMode.Stock : ConfigCatalogMode.Cod2x;
        return [.. ConfigDiff.Changes(before, after, dialect, catalog, keys).Select(Safe)];

        ConfigChange Safe(ConfigChange change)
        {
            if (change.ConsoleName is not { } name)
                return change.Id is "binds" or "other" or "chain" or "dpi" ? change
                    : change with { Before = "", After = "Changed" };
            if (catalog.Setting(name) is not { } setting || ConfigSettingSpec.Create(setting, mode) is not { } spec ||
                spec.Type is not ("bool" or "float" or "int" or "enum"))
                return new("private", "Other setting", null, "", "Changed");
            string label = change.Id switch
            {
                "com_maxfps" => "Game timing setting",
                "cg_drawfps" => "Timing display",
                _ => spec.Title
            };
            return change with { Label = label, Before = Value(old), After = Value(now) };

            string Value(ConfigDocument document)
            {
                string? value = document.EffectiveSetting(name) ?? spec.DefaultText;
                if (value is null) return "Not set";
                // Core's normal formatter can fall back to verbatim text. Only pass
                // known enum choices or complete, valid numeric values through.
                if (spec.Type == "enum") return spec.Choices.FirstOrDefault(choice =>
                    choice.Equals(value, StringComparison.OrdinalIgnoreCase)) ?? "Hidden";
                if (spec.Type == "bool" && value is not ("0" or "1")) return "Hidden";
                if (!double.TryParse(value, NumberStyles.Float, CultureInfo.InvariantCulture, out double number) ||
                    !double.IsFinite(number) || number < spec.Minimum || number > spec.Maximum ||
                    spec.Type == "int" && !int.TryParse(value, NumberStyles.Integer, CultureInfo.InvariantCulture, out _) ||
                    spec.Type == "float" && !float.IsFinite((float)number)) return "Hidden";
                return ConfigValues.Display(spec, ConfigValues.Format(number, spec.Type is "int" or "bool"));
            }
        }
    }
}
