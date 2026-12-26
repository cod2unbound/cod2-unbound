using System.Globalization;
using CoD2Unbound.Core;

namespace CoD2Unbound.Linux.Tests;

internal static class ExpertSettingsCases
{
    internal static Task RunAsync()
    {
        var root = Directory.CreateTempSubdirectory("launcher-expert-");
        try
        {
            foreach (var edition in new[] { GameEdition.Original, GameEdition.Cod2x })
                Exercise(Path.Join(root.FullName, edition.ToString()), edition);
        }
        finally { root.Delete(recursive: true); }
        Console.WriteLine("PASS: Expert comparison, single-setting edits, locks, notes, defaults and stale sources in both editions");
        return Task.CompletedTask;
    }

    private static void Exercise(string home, GameEdition edition)
    {
        bool running = false;
        var configs = new LinuxConfigStudio(home, () => running);
        var studio = configs.Open(edition);
        var model = new ConfigStudioModel(ConfigCatalog.LoadBundled(),
            edition == GameEdition.Original ? ConfigCatalogMode.Stock : ConfigCatalogMode.Cod2x, CultureInfo.InvariantCulture);
        var spec = model.Specs.Single(s => s.Name == "sensitivity");
        var rules = ConfigRules.LoadBundled();
        studio.Create("Main", "Main", new("seta sensitivity 2\nseta m_filter 1\n"u8, studio.Dialect));
        studio.Create("Other", "Other", new("seta sensitivity 4\nseta m_filter 0\n"u8, studio.Dialect));
        studio.Create("Invalid", "Invalid", new("seta sensitivity 9x\n"u8, studio.Dialect));
        studio.Select("Main");
        ConfigProfileRead Current() => studio.State.Current!;
        LinuxExpertSettings Open() => new(studio, model, Current());
        ConfigSettingState Setting() => ConfigStudioModel.State(spec, Current().Document, Current().Metadata);
        var other = studio.ReadProfile("Other");
        var editor = Open();
        Require(editor.Compare(spec, Current()) is null && editor.Compare(spec, studio.ReadProfile("Invalid")) is null);
        var selected = editor.Compare(spec, other)!;
        Require(selected.Source == "Other");
        Reject<ConfigProfileException>(() => editor.Take(selected with { }, rules, []));
        editor.Lock(spec, true);
        Reject<ConfigProfileException>(() => editor.Take(selected, rules, []));
        editor = Open();
        selected = editor.Compare(spec, other)!;
        Reject<InvalidOperationException>(() => editor.Take(selected, rules, []));
        Require(Setting().Locked && Setting().Value == "2");
        Open().Note(spec, "Practice only");
        Require(Setting().Note == "Practice only");
        Reject<InvalidDataException>(() => Open().Note(spec, "password fictional"));
        Open().Note(spec, "");
        Require(Setting().Note is null);
        Open().Lock(spec, false);
        editor = Open();
        selected = editor.Compare(spec, other)!;
        editor.Take(selected, rules, []);
        Require(Setting().Value == "4" && Current().Document.EffectiveSetting("m_filter") == "1");
        Require(other.Version.Matches(studio.ReadProfile("Other").Version));
        Open().Reset(spec);
        Require(Setting().Raw is null);
        running = true;
        Reject<ConfigProfileException>(() => Open().Note(spec, "Playing"));
        running = false;
        editor = Open();
        selected = editor.Compare(spec, other)!;
        configs.Store(edition).Update("Other", other.Document.SetSetting(spec.Name, "7"), other.Version, null, "Another edit");
        Reject<ConfigProfileException>(() => editor.Take(selected, rules, []));
        Require(Setting().Raw is null);
    }

    private static void Require(bool ok)
    {
        if (!ok) throw new InvalidOperationException("Unexpected Expert setting.");
    }

    private static void Reject<T>(Action action) where T : Exception
    {
        try { action(); }
        catch (T) { return; }
        throw new InvalidOperationException($"Expected {typeof(T).Name}.");
    }
}
