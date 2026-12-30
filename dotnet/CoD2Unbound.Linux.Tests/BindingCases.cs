using System.IO.Compression;
using CoD2Unbound.Core;

namespace CoD2Unbound.Linux.Tests;

internal static class BindingCases
{
    internal static void Run()
    {
        Input();
        var catalog = ConfigCatalog.LoadBundled();
        var root = Directory.CreateTempSubdirectory("linux-bindings-");
        try
        {
            string main = root.CreateSubdirectory("main").FullName;
            using (var zip = ZipFile.Open(Path.Join(main, "iw_00.iwd"), ZipArchiveMode.Create))
            using (var entry = zip.CreateEntry("default_mp.cfg").Open())
                entry.Write("bind w +forward\n"u8);

            foreach (var edition in new[] { GameEdition.Original, GameEdition.Cod2x })
                Editor(root.FullName, edition, catalog);
        }
        finally { root.Delete(recursive: true); }
        Console.WriteLine("PASS: Linux SDL keyboard, mouse, wheel and Configs binding edits in both editions");
    }

    private static void Input()
    {
        const int scan = 1 << 30;
        Check(LinuxBindings.Key(';') is { } semicolon && LinuxBindings.Label(semicolon) == ";" &&
            semicolon.Spelling == "semicolon", "Show the printed key on the keyboard and keep the config-safe name");
        Check(LinuxBindings.Key('Z') == EngineKey.Parse("z") && LinuxBindings.Key('y', 29) == EngineKey.Parse("y"),
            "Use the layout key, not the physical letter");
        Check(LinuxBindings.Key(scan | 74) == EngineKey.Parse("HOME") &&
            LinuxBindings.Key(scan | 95) == EngineKey.Parse("KP_HOME") &&
            LinuxBindings.Label(new(182)) == "Numpad 7", "Dedicated and keypad navigation");
        Check(LinuxBindings.Key(scan | 228) == LinuxBindings.Key(scan | 224) &&
            LinuxBindings.Key(scan | 106) == EngineKey.Parse("F15") &&
            LinuxBindings.Key(scan | 227) == EngineKey.Parse("COMMAND") &&
            LinuxBindings.Label(new(150)) == "Super", "Modifiers and function keys");
        Check(LinuxBindings.Key('ö') == new EngineKey(143) && LinuxBindings.Label(new(143)) == "ö" &&
            LinuxBindings.Key('é') == new EngineKey(138) && LinuxBindings.Key(255) == new EngineKey(255),
            "Native Latin-1 key aliases and fallback");
        Check(LinuxBindings.Capture(LinuxBindings.Key('ё', 53)) == LinuxBindCapture.Reserved &&
            LinuxBindings.Capture(LinuxBindings.Key(27)) == LinuxBindCapture.Cancelled &&
            LinuxBindings.Capture(LinuxBindings.Key('ц', 26)) == LinuxBindCapture.Unsupported,
            "Physical console, cancellation and unsupported layout symbols");
        Check(LinuxBindings.Button(2) == EngineKey.Parse("MOUSE3") &&
            LinuxBindings.Button(3) == EngineKey.Parse("MOUSE2") &&
            LinuxBindings.Button(5) == EngineKey.Parse("MOUSE5") && LinuxBindings.Button(6) is null,
            "SDL mouse button order");
        Check(LinuxBindings.Wheel(-0.2, 1) == EngineKey.Parse("MWHEELDOWN") &&
            LinuxBindings.Wheel(0, 1) == EngineKey.Parse("MWHEELUP") &&
            LinuxBindings.Wheel(double.NaN) is null && LinuxBindings.Wheel(0) is null, "Vertical wheel precedence");
    }

    private static void Editor(string root, GameEdition edition, ConfigCatalog catalog)
    {
        bool running = false;
        var configs = new LinuxConfigStudio(Path.Join(root, edition.ToString()), () => running);
        var studio = configs.Open(edition);
        var defaults = LinuxBindings.ReadGameKeys(root, studio.Dialect);
        studio.Create("Main", "Main", new("bind f \"+smoke; +activate\"\nbind x +talk\nbind s \"say fixture\"\n"u8, studio.Dialect));
        studio.Select("Main");
        ConfigProfileRead Current() => studio.State.Current!;
        LinuxBindings Read() => new(Current(), catalog, defaults);
        var editor = Read();
        var forward = editor.Rows("+forward").Single(row => row.Action.Name == "+forward");
        Check(forward.Primary == new EngineKey('w') && editor.GameKeyWords(forward) is not null,
            "Default key from a synthetic game archive");
        Check(editor.Describe(new('s')) == "Custom binding" && editor.Describe(new('x')) == "Voice chat",
            "Custom commands stay private");
        var shared = editor.Shared.Single();
        Check(shared.HasReleaseTail && shared.Actions.Select(item => item.Name).SequenceEqual(["+smoke", "+activate"]),
            "Shared action order and release");
        var first = Current();
        var protectedProfile = first with { Metadata = first.Metadata with { Locks = ["action:+activate", "action:+forward"] } };
        var protectedEditor = new LinuxBindings(protectedProfile, catalog, defaults);
        foreach (var key in new[] { shared.Key, new EngineKey('w') })
        {
            try { protectedEditor.Clear(key); Fail("Locked inherited or shared action"); }
            catch (ConfigBindingException error) when (error.Failure == ConfigBindingFailure.Locked) { }
        }
        var change = editor.Set(shared.Key, "+activate");
        Check(change.Conflict is not null, "Replacing a shared bind needs review");
        try { editor.Apply(studio, change); Fail("Unreviewed conflict"); }
        catch (ConfigBindingException error) when (error.Failure == ConfigBindingFailure.ConflictNeedsReview) { }
        Check(editor.Apply(studio, change, replaceConflict: true) is not null &&
            Current().Document.EffectiveBind("f") == "+activate", "Approved change and history");
        try { editor.Apply(studio, change, replaceConflict: true); Fail("Stale approval"); }
        catch (ConfigProfileException error) when (error.Failure == ConfigProfileFailure.Conflict) { }

        editor = Read();
        try { editor.Assign("+forward", ConfigBindingSlot.Secondary, new('w')); Fail("Duplicate action key"); }
        catch (ConfigBindingException error) when (error.Failure == ConfigBindingFailure.DuplicateActionKey) { }
        try { editor.Set(new('~'), "+forward"); Fail("Console assignment"); }
        catch (ConfigBindingException error) when (error.Failure == ConfigBindingFailure.ReservedKey) { }
        var add = editor.Assign("+forward", ConfigBindingSlot.Secondary, new(203));
        running = true;
        try { editor.Apply(studio, add); Fail("Edit during play"); }
        catch (ConfigProfileException error) when (error.Failure == ConfigProfileFailure.GameRunning) { }
        running = false;
        editor.Apply(studio, add);
        editor = Read();
        editor.Apply(studio, editor.Set(new(204), "+forward"));
        editor = Read();
        Check(editor.Rows("Mouse 5").Single(row => row.Action.Name == "+forward").Additional.Single() == new EngineKey(204), "Search and extra key");
        editor.Apply(studio, editor.Move(new(204), new(206)));
        editor = Read();
        editor.Apply(studio, editor.Clear(new('w')));
        Check(Read().Entries.All(entry => entry.Key != new EngineKey('w')) &&
            Current().Document.EffectiveBind("mwheelup") == "+forward", "Move and suppress inherited key");
        var profile = Current();
        var locked = profile with { Metadata = profile.Metadata with { Locks = ["action:+talk"] } };
        try { new LinuxBindings(locked, catalog, defaults).Clear(new('x')); Fail("Action lock"); }
        catch (ConfigBindingException error) when (error.Failure == ConfigBindingFailure.Locked) { }

        var draft = ConfigChainDraft.New([]);
        draft.Key = new EngineKey('j');
        var preview = ConfigChainPreview.Create(draft, profile, catalog,
            edition == GameEdition.Original ? ConfigCatalogMode.Stock : ConfigCatalogMode.Cod2x);
        studio.Mutate("Main", store => ConfigChains.Apply(preview.Edit, store));
        editor = Read();
        Check(editor.Describe(new('j')) == "Advanced bind", "Identify advanced binding");
        try { editor.Move(new('j'), new('k')); Fail("Move from an advanced bind"); }
        catch (InvalidOperationException) { }
        try { editor.Set(new('j'), "+forward"); Fail("Overwrite an advanced bind"); }
        catch (InvalidOperationException) { }
        Check(studio.State.History.Any(entry => entry.Summary == change.Summary), "Persist binding history");
    }

    private static void Check(bool success, string reason)
    {
        if (!success) Fail(reason);
    }

    private static void Fail(string reason) => throw new InvalidDataException("Linux bindings: " + reason);
}
