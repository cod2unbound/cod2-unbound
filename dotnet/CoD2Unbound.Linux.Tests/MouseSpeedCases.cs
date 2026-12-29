using System.Collections.Immutable;
using System.Globalization;
using CoD2Unbound.Core;

namespace CoD2Unbound.Linux.Tests;

internal static class MouseSpeedCases
{
    internal static async Task RunAsync()
    {
        if (!OperatingSystem.IsLinux()) throw new PlatformNotSupportedException();
        var sandbox = Directory.CreateTempSubdirectory("launcher-mouse-");
        try
        {
            var catalog = ConfigCatalog.LoadBundled();
            var rules = ConfigRules.LoadBundled();
            foreach (var edition in new[] { GameEdition.Original, GameEdition.Cod2x })
                await Task.Run(() => Exercise(Path.Join(sandbox.FullName, edition.ToString()), edition, catalog, rules));
        }
        finally { sandbox.Delete(recursive: true); }
        Console.WriteLine("PASS Linux Guided mouse speed, per-loadout DPI, turn distance, cancel, locks and stale saves");
    }

    private static void Exercise(string home, GameEdition edition, ConfigCatalog catalog, ConfigRules rules)
    {
        bool running = false;
        var configs = new LinuxConfigStudio(home, () => running);
        var studio = configs.Open(edition);
        var model = new ConfigStudioModel(catalog,
            edition == GameEdition.Original ? ConfigCatalogMode.Stock : ConfigCatalogMode.Cod2x, CultureInfo.InvariantCulture);
        var spec = model.Specs.Single(setting => setting.Name == "sensitivity");
        ImmutableArray<string> policies = [];
        LinuxMouseSpeed Open() => new(studio, model, rules, () => policies);
        ConfigProfileRead Current() => studio.State.Current!;
        var main = studio.Create("Main", "Main");
        studio.Select("Main");
        var defaults = Open();
        Check(defaults.Sensitivity == 5 && defaults.Dpi is null && defaults.Centimetres is null, "stock defaults");
        Check(defaults.EditDpi("800") && Near(defaults.Centimetres, MouseDistance.Centimetres(800, 5)!.Value),
            "default yaw and sensitivity");
        defaults.Cancel();
        Check(!defaults.CanSave && !defaults.Save() && Current().Version.Matches(main.Version), "cancel default edits");

        const string id = "Practice";
        studio.Create(id, id, new ConfigDocument("// preserve\r\nseta sensitivity 2\r\nseta m_yaw -0.03\r\n"u8, studio.Dialect));
        studio.Focus(id);
        ConfigExpertEdits.EditMetadata(studio, Current(), spec, null, "practice note");
        var original = Current();
        var count = studio.State.History.Length;
        var edit = Open();
        Check(edit.EditDpi("800") && Near(edit.Centimetres, 19.05) &&
            edit.DistanceRange is { } range && Near(range.Min, 1.27) && Near(range.Max, 3810), "negative yaw and slider");
        Check(edit.EditDistance("9.525") && edit.Sensitivity == 4 && edit.CanSave &&
            original.Version.Matches(studio.ReadProfile(id).Version), "distance edit is staged");
        edit.Cancel();
        Check(!edit.HasChanges && edit.Dpi is null && edit.Sensitivity == 2 && studio.State.History.Length == count,
            "cancel both values");
        Check(edit.EditDpi("800") && edit.EditDistance("9.525") && edit.Save(), "combined save");
        Check(studio.State.History.Length == count + 1 && Current().Metadata.Dpi == 800 &&
            Current().Metadata.Notes["sensitivity"] == "practice note" && Current().Document.EffectiveSetting("sensitivity") == "4" &&
            Current().Document.EffectiveSetting("m_yaw") == "-0.03" && !edit.HasChanges &&
            studio.ReadProfile("Main").Version.Matches(main.Version), "one history entry on the focused profile");
        Check(edit.EditSensitivity("4.000") && !edit.Save() && studio.State.History.Length == count + 1, "no redundant save");
        var bytes = Current().Version.Config;
        Check(edit.EditDpi("") && edit.Centimetres is null && edit.Save() && Current().Metadata.Dpi is null &&
            bytes.AsSpan().SequenceEqual(Current().Version.Config.AsSpan()), "clear DPI without touching game bytes");

        foreach (var text in new[] { "-5", "0", "NaN", "Infinity", "12dpi", "100001", "800\0" })
            Check(!edit.EditDpi(text) && edit.Problem is not null && !edit.CanSave && !edit.Save(), "reject invalid DPI");
        Check(edit.EditDpi("1600"), "correct DPI");
        foreach (var text in new[] { "", ".001", "101", "NaN", "1.5x", "1e999" })
            Check(!edit.EditSensitivity(text) && !edit.CanSave && !edit.Save(), "reject invalid sensitivity");
        Check(!edit.EditDistance("0") && !edit.EditDistance("Infinity") &&
            edit.EditSensitivity("50") && edit.DistanceRange is { } expanded && Near(expanded.Min, 0.381),
            "keep valid speed outside slider range");
        policies = ["unknown"];
        Check(edit.SpeedBlock is not null && !edit.CanSave && !edit.Save(), "recheck rules before commit");
        policies = [];
        running = true;
        Check(edit.DpiBlock is not null && !edit.EditDpi("400") && !edit.CanSave, "read-only while playing");
        Reject(edit, ConfigProfileFailure.GameRunning);
        running = false;
        studio.SetDraft(Current().Document.SetSetting("m_filter", "1"));
        Reject(edit, ConfigProfileFailure.Conflict);
        studio.DiscardDraft();
        studio.Focus("Main");
        Reject(edit, ConfigProfileFailure.Conflict);
        studio.Focus(id);

        ConfigExpertEdits.EditMetadata(studio, Current(), spec, true, null);
        Reject(edit, ConfigProfileFailure.Conflict);
        var locked = Open();
        Check(locked.SpeedBlock is not null && !locked.EditSensitivity("3") && locked.EditDpi("1200") &&
            !locked.EditDistance("10") && locked.Save() && Current().Metadata.Dpi == 1200 &&
            Current().Document.EffectiveSetting("sensitivity") == "4", "DPI is independent of locked game setting");

        var stale = Open();
        Check(stale.EditDpi("2400"), "stage before external edit");
        var store = configs.Store(edition);
        var latest = store.Read(id);
        store.Update(id, latest.Document.SetSetting("m_yaw", "0"), latest.Version, null, "External edit");
        Reject(stale, ConfigProfileFailure.Conflict);
        studio.Refresh();
        var zero = Open();
        Check(zero.Dpi == 1200 && zero.Centimetres is null && zero.DistanceRange is null,
            "stale save retained newer yaw and zero yaw disables distance");
    }

    private static bool Near(double? actual, double expected) => actual is { } value && Math.Abs(expected - value) < 0.00001;

    private static void Reject(LinuxMouseSpeed editor, ConfigProfileFailure failure)
    {
        try { editor.Save(); }
        catch (ConfigProfileException error) when (error.Failure == failure) { return; }
        throw new InvalidOperationException("Expected mouse editor refusal.");
    }

    private static void Check(bool success, string reason)
    {
        if (!success) throw new InvalidOperationException(reason);
    }
}
