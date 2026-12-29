using CoD2Unbound.Core;

namespace CoD2Unbound.Linux.Tests;

internal static class ConfigCheckerCases
{
    internal static async Task RunAsync()
    {
        if (!OperatingSystem.IsLinux()) throw new PlatformNotSupportedException();
        var sandbox = Directory.CreateTempSubdirectory("launcher-check-config-");
        try { await CheckAsync(sandbox.FullName); }
        finally { sandbox.Delete(recursive: true); }
        Console.WriteLine("PASS: Linux Check a Config, paste, file and loadout review, individual and batch fixes, undo and import handoff");
    }

    private static async Task CheckAsync(string root)
    {
        const ConfigDialect stock = ConfigDialect.Stock, cod2x = ConfigDialect.Cod2x;
        const string input = "seta cl_maxpackets 999\r\nseta snaps 99\r\nseta sensitivity 2.5\r\n";
        var copy = await LinuxConfigChecker.PasteAsync(input, stock);
        Check(copy.CommandCount == 3 && copy.Fixable.Length == 2, "game limits");
        var fixedLine = copy.Fixable.First(f => f.Line == 2);
        copy.Fix(fixedLine.Id);
        Check(copy.AppliedCount == 1 && copy.Fixable.Length == 1 &&
            copy.Lines(true).Any(line => line.Id == 2 && line.Mark == ConfigCheckMark.Changed), "fix one");
        try { copy.Fix(fixedLine.Id); throw new InvalidDataException("Stale fix accepted"); }
        catch (InvalidOperationException) { }
        copy.FixAll();
        Check(copy.AppliedCount == 2 && copy.Fixable.IsEmpty, "apply remaining changes");
        var review = await copy.ReviewImportAsync(stock);
        var checkedDocument = review.Review.Bundle.Files.Single().Document;
        Check(checkedDocument.EffectiveSetting("snaps") == "30" && checkedDocument.EffectiveSetting("sensitivity") == "2.5" &&
            review.Target is ConfigImportTarget.NewLoadout && review.DestinationPlatform == ConfigImportPlatform.Linux,
            "edited copy reaches a new-loadout review");
        copy.Undo();
        var original = await copy.ReviewImportAsync(stock);
        Check(original.Review.Bundle.Files.Single().Document.Serialized.AsSpan().SequenceEqual(ConfigDocument.Encode(input)) &&
            checkedDocument.EffectiveSetting("snaps") == "30", "byte-exact undo and independent import snapshot");
        var changed = await copy.RecheckAsync(cod2x, "public-cod2x");
        changed.FixAll();
        Check((await changed.ReviewImportAsync(cod2x)).Review.Bundle.Files.Single().Document.EffectiveSetting("snaps") == "40",
            "another edition uses its own limits");
        await Reject<InvalidOperationException>(() => copy.RecheckAsync(stock, "public-cod2x"));

        var note = await LinuxConfigChecker.PasteAsync("seta cl_maxpacets \"95\"\n", stock);
        note.FixAll();
        Check(note.AppliedCount == 0 && note.Findings.Single().Fix?.Label == "Rename", "notes need individual review");
        note.Fix(note.Findings.Single().Id);
        Check(note.AppliedCount == 1, "manual rename");
        var redacted = await LinuxConfigChecker.PasteAsync("password \"synthetic-private\"; seta snaps 99\n", stock);
        redacted.FixAll();
        Check(redacted.Lines(false).All(line => !line.Text.Contains("synthetic-private", StringComparison.Ordinal)) &&
            redacted.Findings.Any(item => item.Fix is null), "redacted preview after same-line edit");
        var protectedReview = await redacted.ReviewImportAsync(stock);
        Check(protectedReview.Rows.Any(row => row.Candidate.Reasons.Contains(ConfigImportRisk.Credential) &&
            !protectedReview.SelectedIds.Contains(row.Id)), "import retains protection");

        string path = Path.Join(root, "A local config.cfg");
        await File.WriteAllTextAsync(path, input + "exec helper.cfg\n");
        await File.WriteAllTextAsync(Path.Join(root, "helper.cfg"), "seta sensitivity 3\n");
        var selected = await LinuxConfigChecker.FileAsync(path, stock);
        selected.FixAll();
        var local = await selected.ReviewImportAsync(stock);
        Check(local.Review.Bundle.Files.Length == 1 && local.Review.Bundle.Unresolved.Length == 1 &&
            await File.ReadAllTextAsync(path) == input + "exec helper.cfg\n", "selected file only, source unchanged");
        await File.WriteAllTextAsync(path, "seta sensitivity 7\n");
        var again = await selected.RecheckAsync(stock, null);
        Check(again.Fixable.Length == 2 && again.AppliedCount == 0, "selection retained despite later replacement");
        string link = Path.Join(root, "link.cfg");
        File.CreateSymbolicLink(link, path);
        await Reject<ConfigImportException>(() => LinuxConfigChecker.FileAsync(link, stock));
        await Reject<ConfigImportException>(() => LinuxConfigChecker.FileAsync("relative.cfg", stock));
        await Reject<ConfigImportException>(() => LinuxConfigChecker.FileAsync(Path.Join(root, "cdkey.cfg"), stock));
        await Reject<IOException>(() => LinuxConfigChecker.PasteAsync(" \t", stock));
        var large = new string('x', 65_536);
        await Reject<ConfigImportException>(() => LinuxConfigChecker.PasteAsync(large, stock));
        await File.WriteAllTextAsync(path, large);
        await Reject<ConfigImportException>(() => LinuxConfigChecker.FileAsync(path, stock));
        await Reject<OperationCanceledException>(() => LinuxConfigChecker.FileAsync(path, stock, token: new CancellationToken(true)));

        var studio = new LinuxConfigStudio(Path.Join(root, "home"), () => false).Open(GameEdition.Original);
        var source = studio.Create("Practice", "Practice", new ConfigDocument("seta snaps 99\n"u8, stock));
        var loadout = await LinuxConfigChecker.LoadoutAsync(source, stock);
        loadout.FixAll();
        var destination = await loadout.ReviewImportAsync(cod2x);
        Check(destination.Dialect == cod2x && destination.Target is ConfigImportTarget.NewLoadout &&
            studio.ReadProfile("Practice").Version.Matches(source.Version), "actual import edition and original loadout retained");
    }

    private static async Task Reject<T>(Func<Task> action) where T : Exception
    {
        try { await action(); }
        catch (T) { return; }
        throw new InvalidOperationException($"Expected config checker refusal ({typeof(T).Name})");
    }

    private static void Check(bool success, string scenario)
    {
        if (!success) throw new InvalidOperationException($"Linux config checker failed for {scenario}");
    }
}
