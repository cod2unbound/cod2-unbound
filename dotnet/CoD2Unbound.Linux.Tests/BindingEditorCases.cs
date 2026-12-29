using CoD2Unbound.Core;

namespace CoD2Unbound.Linux.Tests;

internal static class BindingEditorCases
{
    internal static async Task RunAsync()
    {
        var root = Directory.CreateTempSubdirectory("linux-advanced-binds-");
        try
        {
            var catalog = ConfigCatalog.LoadBundled();
            foreach (var edition in new[] { GameEdition.Original, GameEdition.Cod2x })
                await Exercise(Path.Join(root.FullName, edition.ToString()), edition, catalog);
        }
        finally { root.Delete(recursive: true); }
        Console.WriteLine("PASS: Linux advanced bind drafts, approvals, locks, history and deletion in both editions");
    }

    private static async Task Exercise(string home, GameEdition edition, ConfigCatalog catalog)
    {
        bool running = false;
        var configs = new LinuxConfigStudio(home, () => running);
        var studio = configs.Open(edition);
        var defaults = GameKeys.None.Add('w', "+forward");
        studio.Create("Main", "Main", new("bind n +talk\nbind x \"say fixture\"\n"u8, studio.Dialect));
        studio.Select("Main");
        ConfigProfileRead Current() => studio.State.Current!;
        LinuxBindingEditor Open(string? id = null) => new(studio, catalog, defaults, id);
        var editor = Open();
        var original = Current().Version;
        Check(await editor.CanLeaveAsync(() => throw new InvalidOperationException("Prompt for unedited bind")),
            "No discard prompt before editing");
        Check(!editor.IsSaved && editor.Actions.Any(action => action.Name == "+forward") &&
            editor.Settings.Length > 0 && editor.Settings.All(spec => !spec.LauncherOwned), "Catalog choices");
        Reject<InvalidDataException>(() => editor.Review(), "Missing key");
        foreach (var key in new EngineKey[] { new(27), new('~') })
        {
            editor.Draft.Key = key;
            Reject<ConfigEditException>(() => editor.Review(), "Reserved key");
        }
        editor.Draft.Key = new('w');
        var inherited = editor.Review();
        Check(inherited.NeedsApproval && inherited.Warnings.Any(text => text.Contains("Forward")), "Inherited key");
        Reject<ConfigChainException>(() => editor.Save(inherited), "Inherited key without approval");
        editor.Draft.Key = new('x');
        var custom = editor.Review();
        Check(custom.NeedsApproval && !string.Join(" ", custom.Warnings).Contains("fixture"), "Private conflict text");
        editor.Draft.Key = new('n');
        editor.Draft.Name = "Jump";
        var first = editor.Review();
        Check(first.NeedsApproval && first.Lines.Contains("bind n \"+gostand\"") &&
            first.Warnings.Any(text => text.Contains("Voice chat")), "Preview and replacement");
        Reject<ConfigChainException>(() => editor.Save(first), "Conflict without approval");
        Reject<ConfigProfileException>(() => editor.Save(custom, true), "Superseded preview");
        editor.Draft.Name = "Jump now";
        editor.MarkEdited();
        Check(!await editor.CanLeaveAsync(() => Task.FromResult(false)) && editor.Draft.Name == "Jump now" &&
            original.Matches(Current().Version), "Cancel preserves the draft without touching the loadout");
        Check(await editor.CanLeaveAsync(() => Task.FromResult(true)) && original.Matches(Current().Version),
            "Discard permits leaving without saving");
        Reject<ConfigProfileException>(() => editor.Save(first, true), "Draft changed after review");
        Check(studio.ReadProfile("Main").Version.Matches(original), "No writes on preview or refusal");

        var approved = editor.Review();
        running = true;
        Reject<ConfigProfileException>(() => editor.Save(approved, true), "Game running");
        running = false;
        Check(editor.Save(approved, true) is not null && editor.IsSaved, "Approved advanced bind");
        Check(await editor.CanLeaveAsync(() => throw new InvalidOperationException("Prompt after save")),
            "Committed bind no longer needs a prompt");
        Reject<ConfigProfileException>(() => editor.Save(approved, true), "Approval already used");
        Check(editor.Save(editor.Review()) is null, "No duplicate history for an unchanged draft");
        var entry = LinuxBindingEditor.Entries(Current()).Single();
        Check(entry.Title == "Jump now" && entry.Key == new EngineKey('n') && entry.Kind == ChainEditorKind.Several,
            "List saved binds");

        editor = Open(entry.Id);
        editor.Draft.Key = new('k');
        editor.Draft.Kind = ChainEditorKind.Toggle;
        var setting = editor.Settings.First(spec => spec.Type == "bool");
        editor.ChooseSetting(setting.Name);
        var toggle = editor.Review();
        Check(toggle.Lines.Contains("toggle " + setting.Name) && !toggle.Blocked, "Toggle preview");
        editor.Save(toggle, true);
        Check(string.IsNullOrEmpty(Current().Document.EffectiveBind("n")) &&
            Open(entry.Id).Draft.Values.SequenceEqual(["1", "0"]), "Move and round-trip toggle");

        editor.Draft.Kind = ChainEditorKind.Cycle;
        editor.Draft.Cycle[0] = new(ChainStepKind.Action, "+forward");
        editor.Draft.Cycle[1] = new(ChainStepKind.Action, "weapprev");
        Reject<ConfigChainException>(() => editor.Review(), "Held action in a cycle");
        editor.Draft.Cycle[0] = new(ChainStepKind.Action, "weapnext");
        var cycle = editor.Review();
        Check(!cycle.Blocked && cycle.Lines.Contains("vstr ") && cycle.Lines.Contains("weapnext"), "Cycle preview");
        editor.Save(cycle, true);
        var saved = Current();
        Check(saved.Version.Chain is { IsEmpty: false } && Open(entry.Id).Draft.Kind == ChainEditorKind.Cycle,
            "Saved companion script");
        var changed = saved with { Version = saved.Version with { Chain = [.. "echo changed"u8] } };
        Reject<ConfigChainException>(() => LinuxBindingEditor.Entries(changed), "Substituted companion script");

        var next = Open();
        next.Draft.Key = new('k');
        Reject<ConfigChainException>(() => next.Review(), "Duplicate advanced key");
        next.Draft.Key = new('j');
        next.Draft.Several[0] = new(ChainStepKind.Say, "Ready");
        var chat = next.Review();
        Check(chat.NeedsApproval && !chat.Blocked, "Chat warning");
        Reject<ConfigChainException>(() => next.Save(chat), "Chat requires explicit approval");
        next.Draft.Several[0] = new(ChainStepKind.Console, "login");
        var blocked = next.Review();
        Check(blocked.Blocked && blocked.Description == "" && blocked.Lines == "", "Hide private commands");
        Reject<InvalidDataException>(() => next.Save(blocked, true), "Approval cannot override a block");

        Check(editor.Delete(false) is null && Current().Version.Matches(saved.Version), "Cancel delete");
        Check(editor.Delete(true) is not null && !editor.IsSaved && Current().Version.Chain is null &&
            LinuxBindingEditor.Entries(Current()).IsEmpty && Current().Document.EffectiveBind("x") == "say fixture",
            "Remove owned bind and script only");

        editor = Open();
        editor.Draft.Key = new('j');
        var stale = editor.Review();
        studio.Create("Other", "Other");
        studio.Focus("Other");
        Reject<ConfigProfileException>(() => editor.Save(stale, true), "Wrong focused loadout");
        studio.Focus("Main");
        var current = Current();
        studio.Mutate("Main", store => store.Update("Main", current.Document, current.Version,
            current.Metadata with { Locks = ["action:+forward", "bind:j"] }, "Fixture locks"));
        Reject<ConfigProfileException>(() => editor.Save(stale, true), "Changed metadata");
        editor = Open();
        editor.Draft.Key = new('j');
        Reject<ConfigChainException>(() => editor.Review(), "Key lock");
        editor.Draft.Key = new('w');
        Reject<ConfigBindingException>(() => editor.Review(), "Inherited action lock");
        Check(studio.State.History.Any(item => item.Summary == "Changed advanced binds"), "History");
    }

    private static void Reject<T>(Action action, string reason) where T : Exception
    {
        try { action(); }
        catch (T) { return; }
        throw new InvalidDataException("Advanced bind accepted unexpectedly: " + reason);
    }

    private static void Check(bool success, string reason)
    {
        if (!success) throw new InvalidDataException("Linux advanced binds: " + reason);
    }
}
