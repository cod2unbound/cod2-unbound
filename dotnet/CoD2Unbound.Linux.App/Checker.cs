using CoD2Unbound.Core;

namespace CoD2Unbound.Linux;

internal sealed partial class Window
{
    LinuxConfigChecker? checker;
    ConfigImportSession? checkerImport;
    ConfigDialect? checkerDialect;
    string? checkerRule;
    int checkerFindingPage, checkerLinePage;
    bool checkerMarked;

    Task CloseCheckerImportAsync()
    {
        checkerImport = null;
        configImportOffset = 0;
        return Task.CompletedTask;
    }

    Task CheckPastedConfigAsync(string text) => ReadCheckerAsync(() =>
        LinuxConfigChecker.PasteAsync(text, checkerDialect ?? OpenStudio().Dialect, checkerRule));

    Task CheckLocalConfigAsync(string path) => ReadCheckerAsync(() =>
        LinuxConfigChecker.FileAsync(path, checkerDialect ?? OpenStudio().Dialect, checkerRule));

    async Task ReadCheckerAsync(Func<Task<LinuxConfigChecker>> read)
    {
        try
        {
            var result = await read();
            checker = result;
            checkerDialect = result.Dialect;
            checkerRule = result.Rule;
            checkerFindingPage = checkerLinePage = 0;
            checkerMarked = false;
        }
        catch (ConfigImportException error) when (error.Failure == ConfigImportFailure.TooLarge)
        {
            Notice("Choose a config of 65,535 bytes or less.");
        }
        catch (ConfigEditException)
        {
            Notice("This text contains characters outside the game’s character set.");
        }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException or InvalidOperationException or
            InvalidDataException or System.Text.Json.JsonException)
        {
            Notice("Couldn’t check that config. Select a readable local text file or paste plain config text.");
        }
    }

    async Task ChangeCheckerTargetAsync(ConfigDialect dialect, string? rule)
    {
        if (checker is { } copy)
        {
            if (copy.AppliedCount != 0 && !await AskAsync("Recheck the original?",
                "This will clear fixes in the working copy. Your original stays unchanged.", "Recheck")) return;
            await ReadCheckerAsync(() => copy.RecheckAsync(dialect, rule));
        }
        else
        {
            checkerDialect = dialect;
            checkerRule = rule;
        }
    }

    nint CheckerPage(ConfigStudioSession studio)
    {
        if (checkerImport is { } review && review.Dialect == studio.Dialect)
            return ConfigReview(studio, review, "Checked copy");
        checkerImport = null;

        var dialect = checkerDialect ??= studio.Dialect;
        var policies = LinuxConfigChecker.Policies;
        int selected = Array.FindIndex(policies.ToArray(), policy => policy.Id == checkerRule);
        var rows = new List<nint>
        {
            Row(Text("Check for"), Select(["Original 1.3", "CoD2x"], dialect == ConfigDialect.Cod2x ? 1 : 0, index =>
            {
                var next = index == 0 ? ConfigDialect.Stock : ConfigDialect.Cod2x;
                return ChangeCheckerTargetAsync(next, next == dialect ? checkerRule : null);
            }), Space(), Select(["No server rules", .. policies.Select(r => r.Title)], selected + 1, index =>
            {
                if (index == 0) return ChangeCheckerTargetAsync(dialect, null);
                var rule = policies[index - 1];
                return ChangeCheckerTargetAsync(rule.Mode == ConfigCatalogMode.Stock ? ConfigDialect.Stock : ConfigDialect.Cod2x, rule.Id);
            }))
        };
        if (policies.IsEmpty) rows.Add(Text("Only the game’s limits are available. Server rules couldn’t be loaded.", "warning"));
        if (checker is not { } copy)
        {
            string paste = "";
            var profile = studio.State.Current;
            rows.Add(Card(Text("Check a Config", "heading"),
                Text("Check a local copy for unknown settings, invalid values and conflicting lines. No commands run and the original stays unchanged."),
                Row(Button("Choose a File…", async () =>
                {
                    if (await dialogs.OpenFileAsync("Choose a config file", [".cfg", ".bak", ".txt"]) is { } path)
                        await CheckLocalConfigAsync(path);
                }, "primary"), Button("Check Loadout", () => ReadCheckerAsync(() =>
                    LinuxConfigChecker.LoadoutAsync(profile!, dialect, checkerRule)), enabled: profile is not null)),
                Separator(), Text("Paste config text here. The field hides the text to protect private settings.", "muted"),
                Row(Entry("", "Paste config text", value => paste = value, secret: true),
                    Button("Check Text", () => CheckPastedConfigAsync(paste)))));
            return Stack([.. rows]);
        }

        Task Change(Action edit)
        {
            edit();
            checkerFindingPage = checkerLinePage = 0;
            return Task.CompletedTask;
        }

        var findings = copy.Findings;
        int remaining = findings.Select(finding => finding.Line).Distinct().Count();
        string result = remaining == 0 ? "No remaining findings" :
            remaining == 1 ? "1 line needs review" : $"{remaining} lines need review";
        var controls = new List<nint>
        {
            Row(Text(ServerShort(copy.Name, 46), "heading"), Space(),
                Button("Check Another", async () =>
                {
                    if (copy.AppliedCount != 0 && !await AskAsync("Discard these fixes?",
                        "Keep this copy by importing it as a new loadout first.", "Discard")) return;
                    checker = null;
                }, "quiet")),
            Text($"{result}  ·  {copy.CommandCount} commands  ·  {copy.AppliedCount} fixes staged",
                remaining == 0 ? "success" : "muted"),
            Row(Button("Fix All", () => Change(copy.FixAll), enabled: !copy.Fixable.IsEmpty),
                Button("Undo Fixes", () => Change(copy.Undo), enabled: copy.AppliedCount > 0),
                Space(), Button("Save as Loadout…", async () =>
                {
                    checkerImport = await copy.ReviewImportAsync(studio.Dialect);
                    configImportOffset = 0;
                }, "primary", !studio.IsReadOnly && studio.State.Draft is null)),
            Text("Fix All leaves notes for individual review. Saving opens import review for the current game version.", "muted")
        };
        if (copy.Dialect != studio.Dialect)
            controls.Add(Text("You’re checking a different game version. Import will check this copy again for " +
                (studio.Dialect == ConfigDialect.Stock ? "Original 1.3." : "CoD2x."), "warning"));
        rows.Add(Card([.. controls]));

        const int pageSize = 8;
        if (findings.Length > pageSize)
            rows.Add(CheckerPages(findings.Length, checkerFindingPage, page => checkerFindingPage = page));
        foreach (var item in findings.Skip(checkerFindingPage * pageSize).Take(pageSize))
        {
            var detail = new List<nint>
            {
                Text($"Line {item.Line}  ·  {item.Kind}", item.Kind == ConfigCheckSeverity.Note ? "muted" : "warning"),
                Text(item.Title, "heading"), Text(item.Detail)
            };
            if (item.Fix is { } fix)
                detail.Add(Row(Text(fix.Label, "code"), Space(), Button("Fix", () =>
                {
                    copy.Fix(item.Id);
                    checkerFindingPage = Math.Min(checkerFindingPage, Math.Max(0, copy.Findings.Length - 1) / pageSize);
                    checkerLinePage = checkerMarked ? 0 : (item.Line - 1) / pageSize;
                    return Task.CompletedTask;
                })));
            rows.Add(Card([.. detail]));
        }

        var lines = copy.Lines(checkerMarked);
        checkerLinePage = Math.Min(checkerLinePage, Math.Max(0, lines.Length - 1) / pageSize);
        var preview = new List<nint>
        {
            Row(Text("Working copy", "heading"), Space(), Toggle("Marked lines only", checkerMarked, enabled =>
            {
                checkerMarked = enabled;
                checkerLinePage = 0;
                return Task.CompletedTask;
            }))
        };
        if (lines.Length > pageSize)
            preview.Add(CheckerPages(lines.Length, checkerLinePage, page => checkerLinePage = page));
        foreach (var line in lines.Skip(checkerLinePage * pageSize).Take(pageSize))
        {
            preview.Add(Text($"{line.Id,4}   {line.Text}", "code"));
            if (line.Mark is { } mark)
                preview.Add(Text(line.Note, mark is ConfigCheckMark.Changed or ConfigCheckMark.Removed ? "success" : "muted"));
        }
        if (lines.IsEmpty) preview.Add(Text("No lines to show.", "muted"));
        rows.Add(Card([.. preview]));
        return Stack([.. rows]);
    }

    nint CheckerPages(int count, int page, Action<int> set)
    {
        const int size = 8;
        Task Move(int next)
        {
            set(next);
            return Task.CompletedTask;
        }
        return Row(Text($"{1 + page * size}–{Math.Min(count, (page + 1) * size)} of {count}", "muted"), Space(),
            Button("Previous", () => Move(page - 1), "quiet", page > 0),
            Button("Next", () => Move(page + 1), "quiet", (page + 1) * size < count));
    }
}
