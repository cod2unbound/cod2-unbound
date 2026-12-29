using CoD2Unbound.Core;

namespace CoD2Unbound.Linux.Tests;

internal static class CheckupCases
{
    private const string Smoothing = "unfiltered-aim";

    internal static async Task RunAsync()
    {
        if (!OperatingSystem.IsLinux()) throw new PlatformNotSupportedException();
        var sandbox = Directory.CreateTempSubdirectory("launcher-checkup-");
        try { await ExerciseAsync(sandbox.FullName); }
        finally { sandbox.Delete(recursive: true); }
        Console.WriteLine("PASS: Linux Check-up measurements, rules, saved changes, undo and stale reviews");
    }

    private static async Task ExerciseAsync(string home)
    {
        bool running = false;
        var configs = new LinuxConfigStudio(home, () => running);
        var studio = configs.Open(GameEdition.Cod2x);
        var initial = studio.Create("Practice", "Practice",
            new ConfigDocument("// preserve\r\nseta m_filter \"1\"\r\nseta com_maxfps \"85\"\r\n"u8, studio.Dialect));
        studio.Focus(initial.Profile.Id);
        var model = new LinuxCheckup(home, studio);
        var first = await model.ReviewAsync(false);
        Check(first.MatchState == MatchLibraryState.Off && first.Match.Shown is null &&
            first.Report.RulesetIds.SequenceEqual(["public-cod2x"]) && first.CanApply &&
            first.Report.Suggestions.Any(item => item.Id == Smoothing), "public defaults without measurements");

        string path = Path.Join(Directory.CreateDirectory(Path.Join(home, "main", "stats")).FullName, "matches.jsonl");
        await File.WriteAllTextAsync(path, Record("2026-01-01", "mp_carentan", 17, 25) +
            "malformed\n" + Record("2026-01-02", "mp_toujane", 100, 40) + "{");
        var latest = await model.ReviewAsync(false);
        Check(latest.MatchState == MatchLibraryState.OffWithHistory && latest.Matches.Length == 2 &&
            latest.Match.Shown?.Map == "mp_toujane" && latest.Match.Measurements.PingMS == 40 &&
            latest.Match.Measurements.FrameTimeP99MS is null, "off retains history and capped timing stays unknown");
        var older = await model.ReviewAsync(true, latest.Matches[1].Id);
        Check(older.MatchState == MatchLibraryState.Ready && older.Match.Latest?.Map == "mp_toujane" &&
            older.Match.Shown?.Map == "mp_carentan" && older.Match.Measurements.FrameTimeP99MS == 17 &&
            older.Match.Measurements.PingMS == 25 && older.Gauges.Length == 4, "older match and four gauges");
        var missing = await model.ReviewAsync(true, "removed");
        Check(missing.Match.RequestedMissing && missing.Match.Shown == missing.Match.Latest, "missing match fallback");
        Reject<ConfigProfileException>(() => model.Apply(older, [Smoothing]));
        model.Dismiss(missing, Smoothing);
        Check(!(await model.ReviewAsync(true)).Report.Suggestions.Any(item => item.Id == Smoothing), "dismiss for this scope");
        var balanced = await model.ReviewAsync(true, tune: ConfigTuneFor.Balanced);
        Check(balanced.DismissedCount == 0 && balanced.Report.Suggestions.Any(item => item.Id == Smoothing), "independent tuning");
        var hidden = await model.ReviewAsync(true);
        Check(hidden.DismissedCount == 1, "dismissal survives tuning round trip");
        model.RestoreDismissed(hidden);

        var review = await model.ReviewAsync(true, rulesetIds: ["cod2x-competitive"]);
        Check(review.Report.Suggestions.Any(item => item.Id == "competitive-frame-cap") &&
            review.Report.Suggestions.All(item => !item.Notice.Contains("your Mac", StringComparison.OrdinalIgnoreCase)),
            "competitive advice with desktop wording");
        Reject<ConfigProfileException>(() => model.Apply(review, [Smoothing, "not-reviewed"]));
        Check(studio.ReadProfile("Practice").Version.Matches(initial.Version), "unknown choice applies nothing");
        var receipt = model.Apply(review, [Smoothing]);
        var saved = studio.ReadProfile("Practice");
        Check(receipt.HistoryEntry.Source == ConfigHistorySource.Checkup && saved.Document.EffectiveSetting("m_filter") == "0" &&
            saved.Document.EffectiveSetting("com_maxfps") == "85", "only selected change saved to history");
        Reject<ConfigProfileException>(() => model.Apply(review, [Smoothing]));
        var changed = await model.ReviewAsync(true);
        Check(changed.Applied is [{ CanUndo: true }], "receipt can undo");
        model.Undo(changed, receipt);
        Check(studio.ReadProfile("Practice").Version.Matches(initial.Version), "undo restores original bytes");

        var batch = await model.ReviewAsync(true, rulesetIds: ["cod2x-competitive"]);
        var multiple = model.Apply(batch, [Smoothing, "competitive-frame-cap"]);
        Check(multiple.Changes.Length == 2 && studio.ReadProfile("Practice").Document.EffectiveSetting("com_maxfps") == "250",
            "two suggestions in one history entry");
        model.Undo(await model.ReviewAsync(true), multiple);
        var stale = await model.ReviewAsync(true);
        running = true;
        Reject<ConfigProfileException>(() => model.Apply(stale, [Smoothing]));
        Check(!(await model.ReviewAsync(true)).CanApply, "read-only while playing");
        running = false;
        studio.SetDraft(initial.Document.SetSetting("sensitivity", "6"));
        Check(!(await model.ReviewAsync(true)).CanApply, "pending draft stays untouched");
        studio.DiscardDraft();

        var diskReview = await model.ReviewAsync(true);
        var store = configs.Store(GameEdition.Cod2x);
        store.Update("Practice", initial.Document.SetSetting("sensitivity", "8"), initial.Version, null, "Another edit");
        Reject<ConfigProfileException>(() => model.Apply(diskReview, [Smoothing]));
        Check(studio.ReadProfile("Practice").Document.EffectiveSetting("sensitivity") == "8", "stale disk review rejected");
        studio.ChangeDialect(ConfigDialect.Stock);
        var stock = await model.ReviewAsync(true);
        Check(stock.Report.RulesetIds.SequenceEqual(["stock-1.3"]) &&
            stock.Rules.All(rule => rule.Mode == ConfigCatalogMode.Stock), "Original rules follow edition");
        var noRules = await model.ReviewAsync(true, rulesetIds: []);
        Check(!noRules.CanApply && noRules.Report.Suggestions.IsEmpty, "no policy means no advice");
        File.Delete(path);
        File.CreateSymbolicLink(path, Path.Join(home, "unrelated"));
        Check((await model.ReviewAsync(true)).MatchState == MatchLibraryState.Unavailable, "linked summaries rejected");
    }

    private static string Record(string ended, string map, int frame, int ping) =>
        $$"""{"schemaVersion":1,"endedAt":"{{ended}}","endReason":"quit","map":"{{map}}","mode":"dm","durationSeconds":20,"serverAddress":"127.0.0.1:28960","ruleHints":{},"frameCount":40,"frameTimeP50MS":8,"frameTimeP99MS":{{frame}},"frameTimeMaxMS":120,"frameTimeHistogramLimitMS":100,"capSampleFrames":0,"capFPS":125,"pingAverageMS":{{ping}},"pingMaximumMS":50,"pingSamples":5,"packetsReceived":0,"packetsLost":0,"snapshotsReceived":5}""" + "\n";

    private static void Reject<T>(Action action) where T : Exception
    {
        try { action(); }
        catch (T) { return; }
        throw new InvalidOperationException($"Expected Check-up to reject {typeof(T).Name}");
    }

    private static void Check(bool success, string scenario)
    {
        if (!success) throw new InvalidOperationException($"Linux Check-up failed for {scenario}");
    }
}
