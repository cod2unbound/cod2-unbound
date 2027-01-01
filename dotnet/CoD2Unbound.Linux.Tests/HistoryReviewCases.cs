using CoD2Unbound.Core;

namespace CoD2Unbound.Linux.Tests;

internal static class HistoryReviewCases
{
    internal static async Task RunAsync()
    {
        if (!OperatingSystem.IsLinux()) throw new PlatformNotSupportedException();
        var sandbox = Directory.CreateTempSubdirectory("launcher-history-");
        try
        {
            var catalog = ConfigCatalog.LoadBundled();
            foreach (var edition in new[] { GameEdition.Original, GameEdition.Cod2x })
                await Task.Run(() => Exercise(Path.Join(sandbox.FullName, edition.ToString()), edition, catalog));
        }
        finally { sandbox.Delete(recursive: true); }
        Console.WriteLine("PASS Linux history filters, private previews, confirmation, before/after restore and stale reviews");
    }

    private static void Exercise(string home, GameEdition edition, ConfigCatalog catalog)
    {
        bool running = false;
        var configs = new LinuxConfigStudio(home, () => running);
        var studio = configs.Open(edition);
        var store = configs.Store(edition);
        const string id = "Practice";
        var first = studio.Create(id, id, new ConfigDocument("seta m_filter 1\n"u8, studio.Dialect));
        studio.Focus(id);
        var initial = new LinuxHistoryReview(studio, catalog);
        var created = initial.Rows(ConfigHistoryFilter.All).Single();
        Check(!created.HasBefore && initial.Select(created).IsCurrent && !initial.CanRestore, "initial snapshot");
        Reject(() => initial.Select(created, ConfigSnapshotRevision.Before), ConfigProfileFailure.InvalidHistory);
        initial.SaveSnapshot();

        // Synthetic free-form text is deliberately present in each category that
        // must never become a visible title, setting value or binding description.
        var edited = new ConfigDocument("""
            seta m_filter 0
            seta sensitivity "SAMPLE_TEXT"
            seta name SAMPLE_TEXT
            seta history_helper SAMPLE_TEXT
            bind x "say SAMPLE_TEXT"
            """u8, studio.Dialect);
        var entry = store.Update(id, edited, first.Version, first.Metadata with { DisplayName = "SAMPLE_TEXT" },
            "SAMPLE_TEXT", ConfigHistorySource.Checkup);
        var imported = store.Update(id, edited.SetSetting("m_filter", "1"), entry.After, first.Metadata,
            "SAMPLE_TEXT", ConfigHistorySource.Import);
        store.RecordGameSession(id, imported.After, recordUnchanged: true);
        studio.Refresh();
        var model = new LinuxHistoryReview(studio, catalog);
        var all = model.Rows(ConfigHistoryFilter.All);
        Check(all.Length == 5 && model.Rows(ConfigHistoryFilter.You).Length == 2 &&
            model.Rows(ConfigHistoryFilter.Imports).Single().Source == ConfigHistorySource.Import &&
            model.Rows(ConfigHistoryFilter.Game).Single().Source == ConfigHistorySource.GameSession,
            "all source filters");
        Reject(() => model.Select(created), ConfigProfileFailure.InvalidHistory);
        var row = model.Rows(ConfigHistoryFilter.Checkup).Single();
        var before = model.Select(row, ConfigSnapshotRevision.Before);
        Check(before.Changes.Any(change => change.Id == "binds") &&
            before.Changes.Any(change => change.Id == "other"), "aggregate bindings and unknown settings");
        foreach (var version in all)
        {
            var shown = model.Select(version);
            Check(!version.ToString().Contains("SAMPLE_TEXT", StringComparison.Ordinal) &&
                shown.Changes.All(change => !change.ToString().Contains("SAMPLE_TEXT", StringComparison.Ordinal)), "private text");
        }
        var preview = model.Select(row);
        Check(preview.Changes.Any(change => change is { Id: "m_filter", Before: "Off", After: "On" }) &&
            model.CanRestore, "saved state compared with now");
        Check(!model.Restore(confirmed: false) && store.History(id).Length == all.Length &&
            store.Read(id).Version.Matches(imported.After), "declined restore");
        running = true;
        Check(!model.CanEdit && !model.CanRestore, "read-only while playing");
        Reject(() => model.Restore(true), ConfigProfileFailure.GameRunning);
        running = false;
        studio.SetDraft(studio.State.Current!.Document.SetSetting("m_filter", "0"));
        Reject(() => model.Restore(true), ConfigProfileFailure.Conflict);
        studio.DiscardDraft();
        Check(model.Restore(true) && store.Read(id).Version.Matches(entry.After), "restore full saved revision");
        var restored = new LinuxHistoryReview(studio, catalog);
        var restoreRow = restored.Rows(ConfigHistoryFilter.You).Single(item => item.Source == ConfigHistorySource.Restore);
        restored.Select(restoreRow, ConfigSnapshotRevision.Before);
        Check(restored.Restore(true) && store.Read(id).Version.Matches(imported.After), "restore previous revision");

        var stale = new LinuxHistoryReview(studio, catalog);
        stale.Select(stale.Rows(ConfigHistoryFilter.Checkup).Single());
        var latest = store.Read(id);
        var changed = store.Update(id, latest.Document.SetSetting("sensitivity", "4"), latest.Version, null, "External edit");
        Reject(() => stale.Restore(true), ConfigProfileFailure.Conflict);
        Check(store.Read(id).Version.Matches(changed.After), "newer disk version retained");

        studio.Refresh();
        var count = studio.State.History.Length;
        foreach (bool on in new[] { false, true })
        {
            studio.SetDraft(PictureEffects.Set(studio.State.Current!, on)!);
            string title = on ? "Turned on picture effects" : "Turned off picture effects";
            studio.SaveSettingDraft(title);
            var review = new LinuxHistoryReview(studio, catalog);
            Check(review.Count == ++count && review.Rows(ConfigHistoryFilter.You).First().Title == title,
                "one named history entry for the whole picture edit");
        }
        studio.SetDraft(studio.State.Current!.Document.SetSetting("sensitivity", "6"));
        studio.SaveSettingDraft("Turned on picture effects SAMPLE_TEXT");
        Check(new LinuxHistoryReview(studio, catalog).Rows(ConfigHistoryFilter.You).First().Title == "Edited loadout",
            "a free-form summary cannot supply a title");
    }

    private static void Reject(Action action, ConfigProfileFailure expected)
    {
        try { action(); }
        catch (ConfigProfileException error) when (error.Failure == expected) { return; }
        throw new InvalidOperationException("Expected history refusal.");
    }

    private static void Check(bool success, string reason)
    {
        if (!success) throw new InvalidOperationException(reason);
    }
}
