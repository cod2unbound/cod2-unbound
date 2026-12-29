using CoD2Unbound.Core;

namespace CoD2Unbound.Linux;

internal sealed partial class Window
{
    LinuxHistoryReview? historyReview;
    ConfigHistoryFilter historyFilter;
    int historyOffset;
    bool historyConfirming;
    string historyFeedback = "";

    nint HistoryPanel(ConfigStudioSession studio, ConfigProfileRead current)
    {
        if (historyReview is null || !historyReview.Matches(studio, current))
        {
            if (historyReview is not null)
                historyFeedback = historyReview.Preview is null ? "" : "The loadout changed. Choose a snapshot again.";
            var defaults = bindingDefaults;
            historyReview = new(studio, configCatalog.Value,
                defaults is { } known && known.Folder == app.Setup.DataPath && known.Dialect == studio.Dialect
                    ? known.Keys : GameKeys.None);
            historyConfirming = false;
            configOffset = historyOffset = 0;
        }
        var review = historyReview;
        Task Done(string feedback = "")
        {
            historyFeedback = feedback;
            historyConfirming = false;
            historyOffset = 0;
            return Task.CompletedTask;
        }
        Task Filter(ConfigHistoryFilter filter)
        {
            review.Close();
            historyFilter = filter;
            configOffset = 0;
            return Done();
        }
        Task Pick(LinuxHistoryRow row, ConfigSnapshotRevision revision)
        {
            review.Select(row, revision);
            return Done();
        }
        Task Saved(bool restore)
        {
            try
            {
                if (restore)
                {
                    if (!historyConfirming) return Task.CompletedTask;
                    review.Restore(confirmed: true);
                }
                else review.SaveSnapshot();
                historyFilter = ConfigHistoryFilter.All;
                historyReview = null;
                return Done(restore ? "Restored. Your previous state is saved as a snapshot." : "Snapshot saved.");
            }
            catch (Exception error) when (error is IOException or UnauthorizedAccessException)
            {
                historyReview = null;
                return Done("Couldn’t save this change. Check the loadout and try again.");
            }
        }

        if (review.Preview is { } preview)
        {
            var row = preview.Row;
            bool before = preview.Revision == ConfigSnapshotRevision.Before;
            List<nint> details = [
                Row(Text("Compare with now", "heading"), Space(),
                    Button("Back to History", () => { review.Close(); return Done(); }, "quiet")),
                Text($"{row.Title}  ·  {row.Date.ToLocalTime():g}", "muted")];
            if (historyConfirming)
            {
                details.Add(Text("Restore this loadout?", "heading"));
                details.Add(Text(before ? "Restore the state before this change?" : "Restore the state saved in this snapshot?"));
                details.Add(Text("This restores the whole loadout, including hidden values and bindings. Your current state is saved in history first.", "muted"));
                details.Add(Row(Button("Cancel Restore", () => Done()), Space(),
                    Button("Confirm Restore", () => Saved(true), "primary", review.CanRestore)));
                return Card([.. details]);
            }
            details.Add(Row(Button("Before", () => Pick(row, ConfigSnapshotRevision.Before),
                    before ? "selected" : "quiet", row.HasBefore),
                Button("After", () => Pick(row, ConfigSnapshotRevision.After), before ? "quiet" : "selected"),
                Space(), Button("Restore This Snapshot", () => { historyConfirming = true; return Task.CompletedTask; },
                    "primary", review.CanRestore)));
            if (preview.IsCurrent) details.Add(Text("This is the current version.", "muted"));
            else if (preview.Changes.IsEmpty)
                details.Add(Text("The files differ, but there are no setting changes to show.", "muted"));
            else
            {
                details.Add(Text("Then → Now", "eyebrow"));
                const int size = 8;
                if (preview.Changes.Length > size)
                    details.Add(Row(Button("Previous", () => { historyOffset -= size; return Task.CompletedTask; },
                            "quiet", historyOffset > 0),
                        Text($"{historyOffset + 1}–{Math.Min(historyOffset + size, preview.Changes.Length)} of {preview.Changes.Length}", "muted"),
                        Button("Next", () => { historyOffset += size; return Task.CompletedTask; },
                            "quiet", historyOffset + size < preview.Changes.Length)));
                foreach (var change in preview.Changes.Skip(historyOffset).Take(size))
                    details.Add(Row(Text(change.Label), Space(),
                        Text(change.Before.Length == 0 ? change.After : $"{change.Before} → {change.After}", "code")));
            }
            return Card([.. details]);
        }

        nint From(string label, ConfigHistoryFilter value) => Button(label, () => Filter(value),
            historyFilter == value ? "selected" : "quiet");
        List<nint> rows = [Row(Text("Loadout history", "heading"), Space(),
                Button("Save Snapshot", () => Saved(false), enabled: review.CanEdit)),
            Text($"{review.Count} of {ConfigProfileStore.HistoryRetention} snapshots kept for this loadout.", "muted"),
            Row(From("All", ConfigHistoryFilter.All), From("You", ConfigHistoryFilter.You),
                From("Imports", ConfigHistoryFilter.Imports), From("Game", ConfigHistoryFilter.Game),
                From("From Check-up", ConfigHistoryFilter.Checkup))];
        if (historyFeedback.Length != 0) rows.Add(Text(historyFeedback, "muted"));
        var shown = review.Rows(historyFilter);
        if (shown.IsEmpty) rows.Add(Text(review.Count == 0 ? "Saved changes will appear here." :
            "No snapshots match this filter.", "muted"));
        else rows.Add(ConfigPages(shown.Length));
        foreach (var row in shown.Skip(configOffset).Take(8))
            rows.Add(Row(Stack(Text(row.Title, "heading"), Text($"{row.Date.ToLocalTime():g}", "muted")),
                Space(), Button("Preview", () => Pick(row, ConfigSnapshotRevision.After))));
        return Card([.. rows]);
    }
}
