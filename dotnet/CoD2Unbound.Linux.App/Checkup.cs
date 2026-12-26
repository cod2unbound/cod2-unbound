using CoD2Unbound.Core;
using System.Collections.Immutable;

namespace CoD2Unbound.Linux;

internal sealed partial class Window
{
    LinuxCheckup? checkup;
    LinuxCheckupReview? checkupReview;
    ConfigTuneFor checkupTune = ConfigTuneFor.Competitive;
    ImmutableArray<string>? checkupRules;
    string? checkupMatchId;
    bool checkupShowRules, checkupFailed, checkupReadOnly, checkupDetails;

    void InvalidateCheckupMatches()
    {
        checkupMatchId = null;
        checkupReview = null;
        checkup = null;
        checkupFailed = false;
    }

    async Task OpenCheckupForMatchAsync(MatchSummary match)
    {
        var studio = OpenStudio();
        installedProfiles = null;
        checkupMatchId = match.Id;
        configTab = 5;
        configOffset = 0;
        Navigate(LinuxPage.Configs);
        await ReadCheckupAsync(studio);
    }

    async Task ReadCheckupAsync(ConfigStudioSession studio)
    {
        checkupReview = null;
        checkupFailed = false;
        if (studio.State.Current is null) return;
        checkup ??= new LinuxCheckup(app.Home, studio);
        try
        {
            checkupReview = await checkup.ReviewAsync(app.Settings.MatchSummariesEnabled, checkupMatchId, checkupTune, checkupRules);
            checkupReadOnly = studio.IsReadOnly;
        }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException or InvalidOperationException or
            System.Text.Json.JsonException or InvalidDataException)
        {
            checkupFailed = true;
        }
    }

    static string CheckupStyle(ConfigCheckupTone tone) => tone switch
    {
        ConfigCheckupTone.Caution or ConfigCheckupTone.Negative => "warning",
        ConfigCheckupTone.Positive => "success",
        _ => "muted"
    };

    nint CheckupPage(ConfigStudioSession studio, ConfigProfileRead profile)
    {
        if (checkupFailed)
            return Card(Text("Couldn’t review this loadout. Refresh the loadout and try again.", "warning"),
                Button("Retry Check-up", () => ReadCheckupAsync(OpenStudio())));
        if (checkupReview is not { } review || checkup is not { } model || checkupReadOnly != studio.IsReadOnly ||
            review.Report.ProfileId != profile.Profile.Id || !review.Report.ExpectedVersion.Matches(profile.Version))
        {
            Queue(() => ReadCheckupAsync(studio), clear: false);
            return Card(Text("Reviewing this loadout…", "muted"));
        }

        async Task Edit(Action action)
        {
            try { action(); }
            catch (Exception error) when (error is IOException or InvalidOperationException or UnauthorizedAccessException)
            {
                Notice("The loadout changed or couldn’t be saved. Check the refreshed advice before trying again.");
            }
            await ReadCheckupAsync(OpenStudio());
        }

        var report = review.Report;
        var tunes = Enum.GetValues<ConfigTuneFor>();
        var title = Row(Text("Tune for"), Select([.. tunes.Select(ConfigCheckupStanding.TuneTitle)],
            Array.IndexOf(tunes, report.TuneFor), index =>
            {
                checkupTune = tunes[index];
                return ReadCheckupAsync(studio);
            }), Space(), Button(checkupShowRules ? "Hide Rules" : "Show Rules", () =>
            {
                checkupShowRules = !checkupShowRules;
                return Task.CompletedTask;
            }), Button("Refresh Matches", () => ReadCheckupAsync(studio)));
        var rows = new List<nint> { title, Text(review.RulesTitle, "muted") };
        if (review.Standing.Status is { } statusText)
            rows.Add(Text(statusText, CheckupStyle(review.Standing.Tone)));
        if (checkupShowRules)
        {
            var rules = new List<nint> { Text("Rules for this game version", "heading") };
            foreach (var policy in review.Rules)
            {
                rules.Add(Toggle(policy.Title, report.RulesetIds.Contains(policy.Id), enabled =>
                {
                    checkupRules = enabled ? report.RulesetIds.Add(policy.Id) : report.RulesetIds.Remove(policy.Id);
                    return ReadCheckupAsync(studio);
                }));
            }
            foreach (var item in report.Policy)
                rules.Add(Stack(Row(Text(item.Setting, "code"), Text(item.Value ?? "Not set", "muted"), Space(),
                    Text(ConfigCheckupPresentation.RuleStatus(item.Status),
                        CheckupStyle(ConfigCheckupPresentation.RuleTone(item.Status)))), Text(item.Reason, "muted")));
            foreach (var note in report.Limitations) rules.Add(Text(note, "muted"));
            rows.Add(Card([.. rules]));
        }

        if (review.DismissedCount != 0)
            rows.Add(Row(Text($"Set aside for this review · {review.DismissedCount}", "muted"), Space(),
                Button("Show Again", () => Edit(() => model.RestoreDismissed(review)))));
        if (report.UnresolvedScripts)
            rows.Add(Text("Scripts or external files can change these settings. Resolve them before applying advice.", "warning"));
        foreach (var item in review.Applied)
            rows.Add(Card(Row(Text(item.Title, "heading"), Space(),
                Button("Undo", () => Edit(() => model.Undo(review, item.Receipt)), enabled: item.CanUndo)),
                Text("Saved to this loadout’s history.", "success")));
        foreach (var suggestion in report.Suggestions)
        {
            var card = new List<nint> { Text(suggestion.Title, "heading"), Text(suggestion.Why) };
            foreach (var change in suggestion.Changes)
                card.Add(Text($"{change.Setting}    {change.OldValue ?? "Not set"}  →  {change.NewValue}", "code"));
            card.Add(Text(suggestion.Notice, "muted"));
            if (suggestion.Evidence.FirstOrDefault(e => e.Kind == ConfigEvidenceKind.Inference) is { } evidence)
                card.Add(Text(evidence.Detail, "muted"));
            card.Add(Row(Button("Apply", () => Edit(() => model.Apply(review, [suggestion.Id])), "primary", review.CanApply),
                Button("Not now", () => Edit(() => model.Dismiss(review, suggestion.Id)), "quiet")));
            rows.Add(Card([.. card]));
        }
        if (report.Suggestions.IsEmpty && review.Applied.IsEmpty && review.DismissedCount == 0 && !report.UnresolvedScripts)
            rows.Add(Card(Text(review.Standing.EmptyTitle, "heading"), Text(review.Standing.EmptyDetail, "muted")));
        rows.Add(CheckupMeasurements(studio, review));
        return Stack([.. rows]);
    }

    nint CheckupMeasurements(ConfigStudioSession studio, LinuxCheckupReview review)
    {
        var match = review.Match;
        List<nint> rows = [Text("Match measurements", "heading")];
        if (match.Shown is { } shown)
        {
            string Label(MatchSummary item) => ServerShort($"{MapCatalog.DisplayName(item.Map)} · {GameModes.Long(item.Mode)} · {item.EndedAt}", 58);
            rows.Add(Select([.. review.Matches.Select(Label)], review.Matches.IndexOf(shown), index =>
            {
                checkupMatchId = index == 0 ? null : review.Matches[index].Id;
                return ReadCheckupAsync(studio);
            }));
            rows.Add(Text("The game measured this match locally. It may have used a different loadout. Suggestions use your saved settings and selected rules.", "muted"));
            if (match.RequestedMissing)
                rows.Add(Text("The selected match is no longer recorded. Showing your last match.", "warning"));
            if (checkupMatchId is not null)
                rows.Add(Row(Button("Show Last Match", () =>
                {
                    checkupMatchId = null;
                    return ReadCheckupAsync(studio);
                })));
            if (shown.FreezeSummary is { } freezes) rows.Add(Text(freezes, "warning"));
            if (shown.FreezeTimes is { } times) rows.Add(Text(times, "muted"));
        }
        if (review.MatchState != MatchLibraryState.Ready)
            rows.Add(Text(review.MatchState switch
            {
                MatchLibraryState.Unavailable => "Your match history couldn’t be read.",
                MatchLibraryState.OffWithHistory => "Summaries are off. Previous matches are still available.",
                MatchLibraryState.Off => "Enable local match summaries in Settings › Privacy to see measurements from future games.",
                _ => "Finish a match to see its measurements."
            }, "muted"));
        foreach (var gauge in review.Gauges)
        {
            rows.Add(Row(Text(gauge.Area.ToString()), Space(), Text(gauge.Value, "code"), Text(gauge.Status, CheckupStyle(gauge.Tone))));
            if (checkupDetails)
            {
                rows.Add(Text(gauge.Detail, "muted"));
                if (gauge.Figures is { } figures) rows.Add(Text(figures, "muted"));
            }
        }
        rows.Add(Row(Button(checkupDetails ? "Hide Details" : "Show Details", () =>
        {
            checkupDetails = !checkupDetails;
            return Task.CompletedTask;
        }, "quiet")));
        return Card([.. rows]);
    }
}
