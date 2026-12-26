using CoD2Unbound.Core;

namespace CoD2Unbound.Linux.Tests;

internal static class ConfigCases
{
    internal static void Run()
    {
        var temp = Directory.CreateTempSubdirectory("linux-config-");
        try { CheckAsync(temp.FullName).GetAwaiter().GetResult(); }
        finally { temp.Delete(recursive: true); }
        Console.WriteLine("PASS: Linux Config Studio migration, edits, recovery, trash, launch reservations and local import review");
    }

    private static async Task CheckAsync(string root)
    {
        if (!OperatingSystem.IsLinux())
            throw new PlatformNotSupportedException();
        string home = Path.Join(root, "game home");
        var settings = new GameSettings { Sensitivity = 4, IntroFilmsPlayed = true };
        bool running = false;
        var configs = new LinuxConfigStudio(home, () => running, () => settings);
        var files = configs.Profiles;
        byte[] legacy = "// original\r\nseta sensitivity 3\r\n"u8.ToArray();
        files.WriteAtomic("main/config_mp.cfg", [.. legacy]);
        var studio = configs.Open(GameEdition.Cod2x);
        var store = configs.Store(GameEdition.Cod2x);
        studio.Refresh();
        Check(configs.MigrationProblem is null && studio.State.Current?.Profile.Id == "Main", "Legacy selection");
        Check(store.OriginalMigrationBackup()!.Value.AsSpan().SequenceEqual(legacy), "Preserved legacy bytes");
        const string main = "main/players/Main/config_mp.cfg";
        Check(File.GetUnixFileMode(Path.Join(home, main)) == (UnixFileMode.UserRead | UnixFileMode.UserWrite), "Private config");
        Check(configs.Open(GameEdition.Original).Dialect == ConfigDialect.Stock, "Stock dialect");

        var old = studio.ReadProfile("Main");
        studio.SetDraft(old.Document.SetSetting("sensitivity", "6"));
        studio.SaveDraft("Change sensitivity");
        Check(store.History("Main").Any(entry => entry.Summary == "Change sensitivity"), "Save and snapshot");
        Reject<ConfigProfileException>(() => store.Update("Main", old.Document, old.Version, null, "Stale edit"));
        running = true;
        Reject<ConfigProfileException>(() => studio.Create("Blocked", "Blocked"));
        running = false;

        studio.Duplicate("Copy", "Copy");
        var handle = studio.Trash("Copy", files);
        var reopened = new LinuxConfigProfiles(home);
        Check(reopened.Trashed().Single() == ("Copy", handle), "Recoverable after restart");
        Reject<ConfigProfileException>(() => files.Restore(handle, "main/players/Other"));
        studio.RestoreTrash("Copy", handle, reopened);
        Check(studio.ReadProfile("Copy").Document.EffectiveSetting("sensitivity") == "6", "Trash restore");
        Reject<ConfigProfileException>(() => studio.Trash("Main", files));
        Reject<ConfigProfileException>(() => files.DeleteOwnedDirectory("main/players/Main"));

        // Exercise the real two-lock reservation with no process start and no inventory lookups.
        var engine = new GameBinary(settings.Engine, EngineRole.Client, Path.Join(root, "unused"));
        var processes = new LinuxProcessSupervisor([engine], Path.Join(root, "logs"));
        var host = new LinuxGameSession(processes, home, () => ValueTask.CompletedTask, configs.Open, () => settings);
        var request = new ClientLaunchRequest(settings.Engine, settings, Path.Join(root, "synthetic"), home);
        await using (var launch = await host.ReserveAsync(request, default))
            Check(files.Read(ConfigStudioSession.ArchivePath) is not null, "Launch archive");
        Check(files.Read(ConfigStudioSession.ArchivePath) is null, "Cancelled launch rolls back");
        await using (var launch = await host.ReserveAsync(request, default))
            await launch.CommitAsync(new(111, DateTimeOffset.UtcNow), false, default);
        files.WriteAtomic(main, [.. "seta sensitivity 7\n"u8]);
        var after = configs.Open(settings.Engine);
        after.ReconcileGames([]);
        Check(store.History("Main").Count(entry => entry.Source == ConfigHistorySource.GameSession) == 1 &&
            files.Read(ConfigStudioSession.ArchivePath) is null, "Recovered completed game exactly once");

        string outside = Path.Join(root, "outside");
        Directory.CreateDirectory(outside);
        string sentinel = Path.Join(outside, "sentinel");
        File.WriteAllText(sentinel, "intact");
        Directory.CreateSymbolicLink(Path.Join(home, "main/players/Link"), outside);
        Check(!files.ListDirectories("main/players").Contains("Link"), "No linked profiles");
        Reject<IOException>(() => files.WriteAtomic("main/players/Link/sentinel", [0]));
        Reject<IOException>(() => files.DeleteFile("../outside/sentinel"));
        string stage = "main/players/.studio-create-" + Guid.NewGuid().ToString("N");
        files.WriteAtomic(stage + "/config_mp.cfg", []);
        Directory.CreateDirectory(Path.Join(home, "main/players/Existing"));
        Reject<ConfigProfileException>(() => files.PublishDirectory(stage, "main/players/Existing"));
        Directory.CreateSymbolicLink(Path.Join(home, stage, "nested"), outside);
        files.DeleteOwnedDirectory(stage);
        Check(File.ReadAllText(sentinel) == "intact" && !files.DirectoryExists(stage), "No traversal during cleanup");

        string folder = Directory.CreateDirectory(Path.Join(root, "config bundle")).FullName;
        File.WriteAllText(Path.Join(folder, "input.cfg"), "seta sensitivity 2.4\nexec second.cfg\nexec linked.cfg\n");
        File.WriteAllText(Path.Join(folder, "second.cfg"), "seta m_yaw 0.011\n");
        File.CreateSymbolicLink(Path.Join(folder, "linked.cfg"), sentinel);
        var local = new LinuxConfigImportFiles();
        var input = new ConfigImportInput.File(new Uri(Path.Join(folder, "input.cfg")));
        var review = await LinuxConfigImportFiles.ReviewAsync(input, after.Dialect, "Reviewed");
        Check(review.DestinationPlatform == ConfigImportPlatform.Linux, "Linux-specific import review");
        Check(review.Review.Bundle.Files.Length == 2 &&
            review.Review.Bundle.Unresolved.Single().Failure == ConfigImportFailure.OutsideRoot, "Bounded dependency review");
        Check(after.State.Profiles.Length == 2, "Review writes nothing");
        review.ReplaceSelection([review.Rows.First(row => row.CanSelect && row.SourceLine?.Contains("sensitivity") == true).Id]);
        var receipt = await LinuxConfigImportFiles.ApplyAsync(review, after);
        Check(after.ReadProfile(receipt.ProfileId).Document.EffectiveSetting("sensitivity") == "2.4" &&
            after.ReadActive()?.Profile.Id == "Main", "Applied selected settings without changing active loadout");
        try
        {
            await local.ReadAsync(new Uri(folder), "input.cfg", 4, default);
            throw new InvalidOperationException("Accepted an oversized import");
        }
        catch (ConfigImportException error) when (error.Failure == ConfigImportFailure.TooLarge) { }
    }

    private static void Reject<T>(Action action) where T : Exception
    {
        try { action(); }
        catch (T) { return; }
        throw new InvalidOperationException($"Expected {typeof(T).Name}");
    }

    private static void Check(bool success, string message)
    {
        if (!success) throw new InvalidOperationException(message);
    }
}
