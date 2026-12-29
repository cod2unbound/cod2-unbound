using System.Collections.Immutable;
using CoD2Unbound.Core;

namespace CoD2Unbound.Linux;

internal sealed record LinuxCheckupApplied(string Title, ConfigCheckupReceipt Receipt, bool CanUndo);

internal sealed record LinuxCheckupReview(ConfigCheckupReport Report, ConfigCheckupMatch Match,
    ImmutableArray<MatchSummary> Matches, MatchLibraryState MatchState, ImmutableArray<ConfigRuleset> Rules,
    string RulesTitle, ConfigCheckupStanding Standing, ImmutableArray<ConfigCheckupGauge> Gauges,
    bool CanApply, ImmutableArray<LinuxCheckupApplied> Applied, int DismissedCount);

/// <summary>One instance per Studio. Review follows the focused loadout, which can differ
/// from the active one or the one used for a recorded match. The UI serializes edits.</summary>
internal sealed class LinuxCheckup(string home, ConfigStudioSession studio)
{
    private sealed record Resources(ConfigCatalog Catalog, ConfigRules Rules, ConfigCheckup Engine);
    private sealed record Scope(string Profile, ConfigCatalogMode Mode, string Policies, ConfigTuneFor Tune);
    private static readonly Lazy<Resources> Bundled = new(() =>
    {
        var catalog = ConfigCatalog.LoadBundled();
        var rules = ConfigRules.LoadBundled();
        return new(catalog, rules, new(catalog, rules, ConfigOptimizer.LoadBundled()));
    });

    private readonly Dictionary<Scope, HashSet<string>> dismissed = [];
    private readonly List<(string Title, ConfigCheckupReceipt Receipt)> applied = [];
    private LinuxCheckupReview? current;
    private ConfigCheckupReport? original;
    private int generation;

    private ConfigCatalogMode Mode => studio.Dialect == ConfigDialect.Cod2x ? ConfigCatalogMode.Cod2x : ConfigCatalogMode.Stock;

    internal async Task<LinuxCheckupReview> ReviewAsync(bool matchSummariesEnabled, string? matchId = null,
        ConfigTuneFor tune = ConfigTuneFor.Competitive, ImmutableArray<string>? rulesetIds = null, CancellationToken token = default)
    {
        token.ThrowIfCancellationRequested();
        if (!Enum.IsDefined(tune)) throw new ArgumentOutOfRangeException(nameof(tune));
        int request = ++generation;
        current = null;
        var profile = studio.State.Current ?? throw new ConfigProfileException(ConfigProfileFailure.MissingProfile);
        var mode = Mode;
        var (resources, library) = await Task.Run(() =>
            (Bundled.Value, LinuxLibrarySession.ReadMatches(home, matchSummariesEnabled)), token);
        token.ThrowIfCancellationRequested();

        var policies = resources.Rules.Rulesets.Where(policy => policy.Mode == mode).ToImmutableArray();
        var initial = policies.FirstOrDefault(policy => policy.Id == "public-cod2x") ?? policies.FirstOrDefault();
        ImmutableArray<string> defaults = initial is null ? [] : [initial.Id];
        var ids = rulesetIds ?? defaults;
        if (ids.IsDefault || ids.Distinct(StringComparer.Ordinal).Count() != ids.Length ||
            (!ids.IsEmpty && !resources.Rules.KnowsSelection(ids, mode)))
            throw new InvalidOperationException("Choose rules for the selected game version.");
        string title = ids.IsEmpty ? "No rules" : string.Join(" + ", ids.Select(id => resources.Rules.RuleSet(id)!.Title));
        var scope = Selection(profile.Profile.Id, mode, ids, tune);
        var hidden = dismissed.GetValueOrDefault(scope)?.ToHashSet(StringComparer.Ordinal);

        // The Library displays newest first. Core selects the last chronological
        // record, including as the fallback when the requested match has expired.
        var match = ConfigCheckupMatch.Select([.. library.Matches.Reverse()], matchId);
        var report = await Task.Run(() => resources.Engine.Evaluate(profile, ids, tune, mode, match.Measurements, hidden), token);
        token.ThrowIfCancellationRequested();
        var state = studio.State;
        if (generation != request || Mode != mode || !ReferenceEquals(state.Current, profile))
            throw new ConfigProfileException(ConfigProfileFailure.Conflict);

        bool editable = !state.ReadOnly && state.Draft is null;
        var receipts = applied.Where(item => item.Receipt.ProfileId == report.ProfileId)
            .Select(item => new LinuxCheckupApplied(item.Title, item.Receipt,
                editable && !ids.IsEmpty && item.Receipt.AfterVersion.Matches(profile.Version) &&
                state.History.Any(entry => entry.Id == item.Receipt.HistoryEntry.Id))).ToImmutableArray();
        // Core rechecks the exact advice and evidence on apply. Keep that report
        // separate from the desktop wording shown in suggestion cards.
        original = report;
        var display = report with { Suggestions = [.. report.Suggestions.Select(ForDisplay)] };
        return current = new(display, match, library.Matches, library.State, policies, title,
            ConfigCheckupStanding.For(report, title),
            [match.Movement(), ConfigCheckupPresentation.Aim(profile, resources.Catalog, mode), match.Connection(),
                ConfigCheckupPresentation.Visibility(report, resources.Catalog, title)],
            editable && !report.Suggestions.IsEmpty, receipts, hidden?.Count ?? 0);
    }

    internal ConfigCheckupReceipt Apply(LinuxCheckupReview review, IEnumerable<string> suggestionIds)
    {
        var ids = suggestionIds.ToHashSet(StringComparer.Ordinal);
        var report = RequireCurrent(review);
        if (!review.CanApply)
            throw new InvalidOperationException("Refresh Check-up after finishing any edits and closing the game.");
        var receipt = studio.Mutate(report.ProfileId, store => Bundled.Value.Engine.Apply(report, ids, store));
        string title = string.Join(", ", review.Report.Suggestions.Where(item => ids.Contains(item.Id)).Select(item => item.Title));
        applied.Insert(0, (title, receipt));
        current = null;
        return receipt;
    }

    internal ConfigHistoryEntry Undo(LinuxCheckupReview review, ConfigCheckupReceipt receipt)
    {
        var report = RequireCurrent(review);
        if (!review.Applied.Any(item => ReferenceEquals(receipt, item.Receipt) && item.CanUndo))
            throw new ConfigProfileException(ConfigProfileFailure.Conflict);
        var entry = studio.Mutate(report.ProfileId, store =>
            Bundled.Value.Engine.Undo(receipt, report.RulesetIds, store, report.Mode));
        applied.RemoveAll(item => ReferenceEquals(item.Receipt, receipt));
        current = null;
        return entry;
    }

    internal void Dismiss(LinuxCheckupReview review, string suggestionId)
    {
        var report = RequireCurrent(review);
        if (!report.Suggestions.Any(item => item.Id == suggestionId))
            throw new InvalidOperationException("Choose a suggestion from this review.");
        var scope = Selection(report.ProfileId, report.Mode, report.RulesetIds, report.TuneFor);
        if (!dismissed.TryGetValue(scope, out var set))
            dismissed.Add(scope, set = new(StringComparer.Ordinal));
        set.Add(suggestionId);
        current = null;
    }

    internal void RestoreDismissed(LinuxCheckupReview review)
    {
        var report = RequireCurrent(review);
        dismissed.Remove(Selection(report.ProfileId, report.Mode, report.RulesetIds, report.TuneFor));
        current = null;
    }

    private static Scope Selection(string profile, ConfigCatalogMode mode, ImmutableArray<string> ids, ConfigTuneFor tune) =>
        new(profile, mode, string.Join(",", ids.Order(StringComparer.Ordinal)), tune);

    private ConfigCheckupReport RequireCurrent(LinuxCheckupReview review)
    {
        if (!ReferenceEquals(current, review) || original is not { } report || report.Mode != Mode ||
            studio.State.Current is not { } profile || profile.Profile.Id != report.ProfileId ||
            !profile.Version.Matches(report.ExpectedVersion))
            throw new ConfigProfileException(ConfigProfileFailure.Conflict);
        return report;
    }

    private static ConfigCheckupSuggestion ForDisplay(ConfigCheckupSuggestion suggestion)
    {
        static string Text(string text) => text
            .Replace("Your frame cap becomes 250 fps. Your Mac’s actual frame rate may be lower.",
                "The saved timing limit becomes 250. Actual performance depends on this computer.", StringComparison.Ordinal)
            .Replace("125–250 frames per second", "timing limits from 125 to 250", StringComparison.Ordinal)
            .Replace("Your frame rate also affects how often they are sent.", "Game timing also affects when updates are sent.", StringComparison.Ordinal)
            .Replace("frame rate cap", "game timing setting", StringComparison.OrdinalIgnoreCase)
            .Replace("frame cap", "timing limit", StringComparison.OrdinalIgnoreCase)
            .Replace("your Mac", "this computer", StringComparison.OrdinalIgnoreCase);
        return suggestion with
        {
            Title = Text(suggestion.Title), Why = Text(suggestion.Why), Notice = Text(suggestion.Notice),
            Evidence = [.. suggestion.Evidence.Select(item =>
                item.Kind == ConfigEvidenceKind.Inference ? item with { Detail = Text(item.Detail) } : item)]
        };
    }
}
