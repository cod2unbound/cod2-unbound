using System.Collections.Immutable;
using CoD2Unbound.Core;

namespace CoD2Unbound.Linux.Tests;

internal static class SettingsSessionCases
{
    internal static async Task RunAsync()
    {
        var temp = Directory.CreateTempSubdirectory("launcher-settings-");
        try { await CheckAsync(temp.FullName); }
        finally { temp.Delete(recursive: true); }
        Console.WriteLine("PASS: Linux settings choices, edition switch, drafts, display, reset, storage and retry");
    }

    private static async Task CheckAsync(string root)
    {
        var paths = LinuxFolders.Resolve(root);
        var folder = new RecordingFolder(paths.Config);
        var storage = new GameSettingsStorage(folder);
        var binaries = ImmutableArray.Create(
            new GameBinary(GameEdition.Cod2x, EngineRole.Client, Path.Join(root, "first")),
            new GameBinary(GameEdition.Original, EngineRole.Client, Path.Join(root, "second")),
            new GameBinary(GameEdition.Original, EngineRole.Dedicated, Path.Join(root, "server")));
        LinuxSettingsSession Edit(GameSettings saved) =>
            new(saved, storage, paths.Data, () => Path.Join(root, "synthetic data"), binaries);
        var settings = Edit(await storage.ReadAsync());
        Check(!settings.HasUnsavedChanges && settings.Editions.SequenceEqual([GameEdition.Cod2x, GameEdition.Original]),
            "Only client editions");
        var changes = new List<GameSettings>();
        settings.Changed += changes.Add;
        settings.SwitchEdition(GameEdition.Original);
        settings.Replace(settings.Working with
        {
            Appearance = LauncherAppearance.Dark, HideWhilePlaying = false, RefreshServersOnOpen = true,
            CheckUpdatesAutomatically = false, Fullscreen = "windowed", Resolution = "1280x720", LastSettingsPane = 5
        });
        Check(changes.Last().Appearance == LauncherAppearance.Dark && settings.Saved.Appearance == LauncherAppearance.System &&
            folder.Writes == 0 && settings.HasUnsavedChanges, "Immediate preview while editing");
        settings.RememberServerVersion();
        await settings.SaveAfterQuietAsync();
        Check(folder.Writes == 1 && !settings.HasUnsavedChanges, "One coalesced write");
        settings = Edit(await storage.ReadAsync());
        Check(settings.Working is { Engine: GameEdition.Original, Appearance: LauncherAppearance.Dark, LastSettingsPane: 5,
            RefreshServersOnOpen: true, HideWhilePlaying: false, CheckUpdatesAutomatically: false } &&
            settings.AlwaysUseServerVersion, "Reopen preferences");
        settings.ResetWarnings();
        Check(!settings.AlwaysUseServerVersion, "Restore warning");
        settings.Discard();
        Check(settings.AlwaysUseServerVersion && !settings.HasUnsavedChanges, "Discard edits");
        foreach (var invalid in new[]
        {
            settings.Working with { Dpi = double.NaN }, settings.Working with { Fullscreen = "spaces" },
            settings.Working with { Appearance = (LauncherAppearance)123 }, settings.Working with { LastSettingsPane = 7 },
            settings.Working with { Resolution = "320x200" }, settings.Working with { Fps = 1001 }
        })
            Reject(() => settings.Replace(invalid));
        Check(!settings.HasUnsavedChanges, "Invalid choices keep working values");
        var onlyOriginal = new LinuxSettingsSession(settings.Saved, storage, paths.Data, () => "", [binaries[1]]);
        Reject(() => onlyOriginal.SwitchEdition(GameEdition.Cod2x));
        onlyOriginal.Reset();
        Check(onlyOriginal.Working.Engine == GameEdition.Original, "Reset respects single-client packages");

        var invalidDraft = await settings.EditAdvancedAsync("cg_drawFPS 1\r\nfs_homepath elsewhere");
        Check(invalidDraft.Problem?.Contains("Line 2") == true && settings.AdvancedProblem == invalidDraft.Problem &&
            settings.AdvancedDraft.Contains('\n') && settings.HasUnsavedChanges && settings.Working.Advanced == "",
            "Retain invalid draft outside the launch settings");
        await settings.FlushAsync();
        Check((await storage.ReadAsync()).Advanced == "" && settings.HasUnsavedChanges, "Invalid editor text cannot be flushed");
        var tooMany = string.Join('\n', Enumerable.Range(0, 18).Select(index => $"option{index} 1"));
        Check((await settings.EditAdvancedAsync(tooMany)).Problem is not null, "Engine command budget");
        settings.Discard();
        var legacy = await settings.DisplayAsync(new(1920, 1080), [new(1280, 720)]);
        Check(!legacy.UsesLoadout && legacy.Fitting == new DisplayResolution(1280, 720), "Display before loadouts");
        await settings.ResetDisplayAsync();
        Check(settings.Working.Fullscreen == "borderless" && settings.Working.Resolution == "1920x1080" &&
            settings.CanUndoDisplayReset, "Display defaults");
        settings.UndoDisplayReset();
        Check(settings.Working.Fullscreen == "windowed" && settings.Working.Resolution == "1280x720" &&
            !settings.CanUndoDisplayReset, "Restore previous display");

        await paths.Data.WriteAsync("main/players/active.txt", [.. "Player"u8], default);
        const string config = "main/players/Player/config_mp.cfg";
        byte[] source = "seta r_mode 1600x900\nseta sensitivity 2\n"u8.ToArray();
        await paths.Data.WriteAsync(config, [.. source], default);
        var display = await settings.DisplayAsync(new(1920, 1080), [new(1600, 900)]);
        Check(display.UsesLoadout && display.RequestedResolution == "1600x900" &&
            display.Fitting == new DisplayResolution(1600, 900), "Loadout controls resolution");
        await settings.ResetDisplayAsync();
        Check(settings.Working.Resolution == "1280x720", "Keep legacy fallback with active loadout");
        var valid = await settings.EditAdvancedAsync("sensitivity 8\r\nr_borderless 1");
        Check(valid.Candidate is not null && settings.LoadoutOwnedLines.SequenceEqual([1]) &&
            settings.Working.Advanced == "sensitivity 8\nr_borderless 1", "Loadout-owned line and normalized text");
        settings.SwitchEdition(GameEdition.Cod2x);
        await settings.FlushAsync();
        Check((await paths.Data.ReadAsync(config, default))!.Value.AsSpan().SequenceEqual(source), "Edition switch preserves loadout bytes");

        folder.Refuse = true;
        settings.Replace(settings.Working with { Appearance = LauncherAppearance.Light });
        try { await settings.FlushAsync(); throw new InvalidOperationException("The failing save succeeded"); }
        catch (IOException) { }
        Check(settings.HasUnsavedChanges && settings.SaveProblem is not null &&
            settings.Saved.Appearance == LauncherAppearance.Dark, "Editor save failure can retry");
        try { await settings.SaveAsync(settings.Working with { IntroFilmsPlayed = true }); throw new InvalidOperationException("Expected direct commit failure"); }
        catch (IOException) { }
        Check(!settings.Working.IntroFilmsPlayed && settings.Working.Appearance == LauncherAppearance.Light, "Roll back only the failed direct edit");
        folder.Refuse = false;
        await settings.FlushAsync();
        Check(settings.SaveProblem is null && (await storage.ReadAsync()).Appearance == LauncherAppearance.Light, "Retry persists choice");
        await settings.SaveAsync(settings.Working with { IntroFilmsPlayed = true, CrashReportsAsked = true, UsageConsent = UsageConsent.No });
        settings.Reset();
        await settings.FlushAsync();
        Check(await storage.ReadAsync() is { IntroFilmsPlayed: true, CrashReportsAsked: true, UsageConsent: UsageConsent.No,
            LastSettingsPane: 5, Appearance: LauncherAppearance.System, Advanced: "" }, "Reset keeps setup state");
    }

    private static void Reject(Action action)
    {
        try { action(); }
        catch (LaunchPlanException) { return; }
        throw new InvalidOperationException("Settings accepted an invalid choice.");
    }

    private static void Check(bool success, string scenario)
    {
        if (!success) throw new InvalidOperationException($"Linux settings failed: {scenario}");
    }

    private sealed class RecordingFolder(ISettingsFolder files) : ISettingsFolder
    {
        internal int Writes { get; private set; }
        internal bool Refuse { get; set; }
        public string Root => files.Root;
        public ValueTask<ImmutableArray<byte>?> ReadAsync(string name, CancellationToken token) => files.ReadAsync(name, token);
        public ValueTask DeleteAsync(string name, CancellationToken token) => files.DeleteAsync(name, token);
        public ValueTask WriteAsync(string name, ImmutableArray<byte> bytes, CancellationToken token)
        {
            if (Refuse) throw new IOException("Synthetic read-only folder.");
            Writes++;
            return files.WriteAsync(name, bytes, token);
        }
    }
}
