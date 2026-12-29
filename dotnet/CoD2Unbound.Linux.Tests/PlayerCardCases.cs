using CoD2Unbound.Core;

namespace CoD2Unbound.Linux.Tests;

internal static class PlayerCardCases
{
    internal static async Task RunAsync()
    {
        var temp = Directory.CreateTempSubdirectory("linux-player-card-");
        try
        {
            foreach (var edition in new[] { GameEdition.Original, GameEdition.Cod2x })
                await CheckAsync(LinuxFolders.Resolve(Path.Join(temp.FullName, edition.ToString())).Data, edition);
        }
        finally { temp.Delete(recursive: true); }
        Console.WriteLine("PASS: Linux player card, colours, validation, loadout selection and stale edits in both editions");
    }

    private static async Task CheckAsync(LinuxSettingsFolder home, GameEdition edition)
    {
        bool running = false;
        var configs = new LinuxConfigStudio(home.Root, () => running, () => new GameSettings { Engine = edition });
        var store = configs.Store(edition);
        store.Create("Main", "Main", new("seta name Rook\r\nseta sensitivity 2\r\n"u8, store.Dialect));
        store.Create("Scout", "Scout", new("seta name ^3Scout\n"u8, store.Dialect));
        string? Read(string id) => store.Read(id).Document.EffectiveSetting("name");
        var card = new LinuxPlayerCard(home, configs, () => edition, () => running);
        await card.LoadAsync();
        Check(card.Active is null && card.Choices.Length == 2 && !card.Edit("Unselected"), "Choose a loadout first");
        await card.SelectAsync("Main");
        Check(card.CanEdit && card.Active?.Id == "Main" && card.Name == "Rook", "Adopt existing loadout");
        int before = store.History("Main").Length;
        card.Edit("RoXXok");
        Check(card.InsertColor(2, 0) == 2 && card.InsertColor(7, 4, 2) == 6, "Colour insertion and selection replacement");
        Check(card.Preview.SequenceEqual([new ColorRun("Ro", 2), new ColorRun("ok", 7)]) &&
            card.Name == "^2Ro^7ok" && card.Tag == "ROOK" && card.HasChanges && Read("Main") == "Rook", "Unsaved preview");
        await card.SaveAsync();
        await card.SaveAsync();
        Check(!card.HasChanges && store.History("Main").Length == before + 1 &&
            store.Read("Main").Document.EffectiveSetting("sensitivity") == "2" && Read("Main") == "^2Ro^7ok", "One isolated history entry");

        foreach (var invalid in new[] { "bad;name", "a+b", "a\"b", "a\\b", "a\nb", new string('x', 513), "不" })
        {
            card.Edit(invalid);
            Check(card.Problem is not null, "Explain invalid edits");
            try { await card.SelectAsync("Scout"); throw new InvalidDataException("Invalid entry switched loadouts."); }
            catch (ArgumentException) { }
        }
        Check(Read("Main") == "^2Ro^7ok" && store.ActiveSelection().ProfileId == "Main", "Reject invalid edits before writing");
        card.Edit("  ^9Ranger  ");
        await card.SelectAsync("Scout");
        Check(Read("Main") == "^9Ranger" && card.Name == "^3Scout" && card.Active?.Id == "Scout", "Flush the old loadout before switching");
        card.Edit(" ");
        await card.SaveAsync();
        Check(card.Name == "" && card.Preview.Single().Text == SetupPlayer.Unknown && Read("Scout") == SetupPlayer.Unknown,
            "Blank name restores Unknown Soldier");

        card.Edit("Draft");
        running = true;
        Check(card.ReadOnly && !card.CanEdit && !card.Edit("Ignored") && card.Name == "Draft", "Read-only while playing");
        await RejectAsync(() => card.SaveAsync(), ConfigProfileFailure.GameRunning);
        await RejectAsync(() => card.SelectAsync("Main"), ConfigProfileFailure.GameRunning);
        Check(Read("Scout") == SetupPlayer.Unknown && card.HasChanges, "Keep unsaved edits after a failed save");
        running = false;

        store.SavePlayerName("Scout", "Newer");
        await RejectAsync(() => card.SaveAsync(), ConfigProfileFailure.Conflict);
        Check(Read("Scout") == "Newer", "Do not replace an external edit to this name");
        await card.LoadAsync();
        card.Edit("Outdated");
        Task saving;
        await using (await LinuxGameSession.OpenLeaseAsync(home.Root, ".launcher-start.lock", default))
        {
            saving = card.SaveAsync();
            store.Select("Main", store.ActiveSelection().OriginalBytes);
        }
        await RejectAsync(() => saving, ConfigProfileFailure.Conflict);
        Check(Read("Scout") == "Newer" && Read("Main") == "^9Ranger", "Recheck active selection after waiting on a launch");
        await card.LoadAsync();
        card.Edit("Draft");
        await home.WriteAsync("main/players/active.txt", [.. "Main\n"u8], default);
        await RejectAsync(() => card.SaveAsync(), ConfigProfileFailure.Conflict);
        Check(Read("Main") == "^9Ranger", "Match the complete selection record");

        await card.LoadAsync();
        card.Edit("Different dialect");
        edition = edition == GameEdition.Original ? GameEdition.Cod2x : GameEdition.Original;
        await RejectAsync(() => card.SaveAsync(), ConfigProfileFailure.Conflict);
        await card.LoadAsync();
        Check(!card.Busy && !card.HasChanges && card.Name == "^9Ranger", "Reload after an edition switch");
    }

    private static async Task RejectAsync(Func<Task> work, ConfigProfileFailure expected)
    {
        try { await work(); }
        catch (ConfigProfileException error) when (error.Failure == expected) { return; }
        throw new InvalidDataException("Expected " + expected);
    }

    private static void Check(bool success, string reason)
    {
        if (!success) throw new InvalidDataException("Linux player card: " + reason);
    }
}
