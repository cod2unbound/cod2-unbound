using System.Collections.Immutable;
using System.Globalization;
using CoD2Unbound.Core;

namespace CoD2Unbound.Linux;

internal sealed record LinuxAdvancedBinding(string Id, EngineKey Key, string Title, ChainEditorKind Kind);

internal sealed record LinuxBindingReview(string Description, string Lines, ImmutableArray<string> Warnings,
    bool Blocked, bool HasChanges)
{
    internal bool NeedsApproval => HasChanges && !Blocked && !Warnings.IsEmpty;
}

/// <summary>One draft for the focused loadout, on the Studio command queue. Only Save and Delete write.</summary>
internal sealed class LinuxBindingEditor
{
    private readonly ConfigStudioSession studio;
    private readonly ConfigCatalog catalog;
    private readonly ConfigCatalogMode mode;
    private readonly ImmutableDictionary<int, string> gameKeys;
    private ConfigProfileRead profile;
    private (LinuxBindingReview Review, ConfigChainEdit Edit)? pending;

    internal ConfigChainDraft Draft { get; }
    internal ImmutableArray<ConfigSettingSpec> Settings { get; }
    internal ImmutableArray<ConfigBindingAction> Actions { get; }
    internal bool IsSaved { get; private set; }
    private bool edited;

    internal void MarkEdited() => edited = true;

    // Cancel leaves the same editor and review in place. The owner releases
    // them only after the user approves leaving the draft.
    internal Task<bool> CanLeaveAsync(Func<Task<bool>> confirmDiscard) =>
        edited ? confirmDiscard() : Task.FromResult(true);

    internal static ImmutableArray<LinuxAdvancedBinding> Entries(ConfigProfileRead profile) =>
        [.. ConfigChains.OwnedChains(profile).Select(chain =>
        {
            var draft = ConfigChainDraft.From(chain);
            string title = string.IsNullOrWhiteSpace(draft.Name) || Private(draft.Name) ? draft.Kind.ToString() : draft.Name;
            return new LinuxAdvancedBinding(chain.Id, draft.Key ?? throw new ConfigEditException(ConfigEditFailure.InvalidKey),
                title, draft.Kind);
        })];

    internal LinuxBindingEditor(ConfigStudioSession studio, ConfigCatalog catalog,
        ImmutableDictionary<int, string> gameKeys, string? id = null)
    {
        this.studio = studio;
        this.catalog = catalog;
        this.gameKeys = gameKeys;
        profile = studio.State.Current ?? throw new ConfigProfileException(ConfigProfileFailure.MissingProfile);
        mode = studio.Dialect == ConfigDialect.Stock ? ConfigCatalogMode.Stock : ConfigCatalogMode.Cod2x;
        var chains = ConfigChains.OwnedChains(profile);
        Draft = id is null ? ConfigChainDraft.New(chains) :
            ConfigChainDraft.From(chains.FirstOrDefault(chain => chain.Id == id) ??
                throw new ConfigProfileException(ConfigProfileFailure.Conflict));
        IsSaved = id is not null;
        if (PrivateDraft()) throw new InvalidDataException("This bind contains private text and can’t be edited here.");

        Actions = ConfigBindingDetails.ForWindows(profile.Document, catalog, mode).Actions;
        Settings = [.. new ConfigStudioModel(catalog, mode, CultureInfo.CurrentCulture).Specs
            .Where(spec => !spec.LauncherOwned && (spec.Type is "bool" or "enum" ||
                spec.Name.Equals(Draft.Setting, StringComparison.OrdinalIgnoreCase)))];
    }

    internal void ChooseSetting(string name)
    {
        var spec = Settings.FirstOrDefault(spec => spec.Name.Equals(name, StringComparison.OrdinalIgnoreCase))
            ?? throw new InvalidDataException("Choose a setting that belongs to this loadout.");
        if (spec.Name == Draft.Setting) return;
        Draft.Setting = spec.Name;
        Draft.Values.Clear();
        Draft.Values.AddRange(spec.Type == "enum" && spec.Choices.Length >= 2 ? spec.Choices : ["1", "0"]);
    }

    internal LinuxBindingReview Review()
    {
        pending = null;
        CheckCurrent();
        if (PrivateDraft()) return Blocked();
        if (Draft.Key is { } key && LinuxBindings.Capture(key) != LinuxBindCapture.Accepted)
            throw new ConfigEditException(ConfigEditFailure.InvalidKey);
        if (Draft.Kind == ChainEditorKind.Toggle && !Settings.Any(spec =>
            spec.Name.Equals(Draft.Setting, StringComparison.OrdinalIgnoreCase)))
            throw new InvalidDataException("Choose a setting that belongs to this loadout.");

        var preview = ConfigChainPreview.Create(Draft, profile, catalog, mode);
        if (preview.Blocked || GameSessionLog.Filter(preview.Lines, [], "") != preview.Lines)
            return Blocked();

        var warnings = ImmutableArray.CreateBuilder<string>();
        var bindings = new LinuxBindings(profile, catalog, gameKeys);
        foreach (var spelling in preview.Edit.ConflictingKeys)
            if (EngineKey.Parse(spelling) is { } conflict)
                warnings.Add($"Saving replaces {bindings.Describe(conflict)} on {LinuxBindings.Label(conflict)}.");

        // Core's chain compiler sees the profile file. The game may also supply a default key
        // before that file runs. Check its action locks and show the same replacement warning.
        if (bindings.Entries.FirstOrDefault(entry => entry.Key == Draft.Key && entry.FromGame) is { } inherited)
        {
            _ = bindings.Clear(inherited.Key);
            if (preview.Edit.Document.EffectiveBind(inherited.Key.Spelling) != gameKeys[inherited.Key.Number])
                warnings.Add($"Saving replaces the game’s {inherited.Title} binding on {LinuxBindings.Label(inherited.Key)}.");
        }
        foreach (string risk in preview.Risks)
            warnings.Add(risk == ConfigImportRisk.FileWrite.Summary() ? "Writes files on this computer" : risk);
        var review = new LinuxBindingReview(preview.Description, preview.Lines, warnings.ToImmutable(), false, preview.Edit.HasChanges);
        pending = (review, preview.Edit);
        return review;

        static LinuxBindingReview Blocked() => new("", "", ["Remove private or blocked commands before saving."], true, false);
    }

    internal ConfigHistoryEntry? Save(LinuxBindingReview review, bool approved = false)
    {
        if (review.Blocked) throw new InvalidDataException("This bind cannot be saved.");
        if (pending is not { } shown || !ReferenceEquals(shown.Review, review))
            throw new ConfigProfileException(ConfigProfileFailure.Conflict);
        if (review.NeedsApproval && !approved) throw new ConfigChainException(ConfigChainFailure.ConflictNeedsReview);
        CheckCurrent();
        // Text edits can change the draft while the previous preview is still on screen.
        // Match the exact definitions, including the name, before authorizing that preview.
        if (PrivateDraft() || ConfigChainPreview.Create(Draft, profile, catalog, mode).Edit.Metadata.ChainDefinitions is not { } now ||
            shown.Edit.Metadata.ChainDefinitions is not { } before || !now.AsSpan().SequenceEqual(before.AsSpan()))
            throw new ConfigProfileException(ConfigProfileFailure.Conflict);
        if (!review.HasChanges) return null;
        return Apply(shown.Edit, approved);
    }

    internal ConfigHistoryEntry? Delete(bool confirmed)
    {
        if (!confirmed || !IsSaved) return null;
        CheckCurrent();
        var remaining = ConfigChains.OwnedChains(profile).Where(chain => chain.Id != Draft.Id);
        return Apply(ConfigChains.Prepare([.. remaining], profile), false);
    }

    private ConfigHistoryEntry Apply(ConfigChainEdit edit, bool approved)
    {
        var result = studio.Mutate(profile.Profile.Id, store => ConfigChains.Apply(edit, store, approved));
        edited = false;
        pending = null;
        IsSaved = edit.Chains.Any(chain => chain.Id == Draft.Id);
        // Keep the exact committed version even if another writer raced Studio's refresh.
        profile = new(profile.Profile, edit.Document, edit.Metadata, result.After);
        return result;
    }

    private void CheckCurrent()
    {
        if (studio.Dialect != profile.Document.Dialect || studio.State.Current?.Profile.Id != profile.Profile.Id ||
            !profile.Version.Matches(studio.ReadProfile(profile.Profile.Id).Version))
            throw new ConfigProfileException(ConfigProfileFailure.Conflict);
    }

    private bool PrivateDraft() => Private(Draft.Name) || Private(Draft.Setting) || Draft.Values.Any(Private) ||
        Draft.Several.Concat(Draft.Cycle).Any(step => Private(step.Text));

    private static bool Private(string text) => GameSessionLog.Filter(text, [], "") != text ||
        PlayerReport.Clean(text) != text.Trim();
}
