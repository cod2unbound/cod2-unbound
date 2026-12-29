using CoD2Unbound.Core;
using System.IO.Compression;
using System.Text;
using System.Threading.Channels;

namespace CoD2Unbound.Linux.Tests;

internal static class DataRepairCases
{
    internal static async Task RunAsync()
    {
        var temp = Directory.CreateTempSubdirectory("launcher-repair-");
        try { await ExerciseAsync(temp.FullName); }
        finally { temp.Delete(recursive: true); }
        Console.WriteLine("PASS: game data repair, broken and replaced archives, atomic re-selection and explicit retry");
    }

    private static async Task ExerciseAsync(string root)
    {
        var paths = LinuxFolders.Resolve(root);
        string installation = Path.Join(root, "app");
        string first = Path.Join(root, "Games", "Game");
        string other = Path.Join(root, "Games", "game");
        LinuxLauncherSession Open() => new(paths, installation, [], new SessionCases.Unavailable(), action => action(),
            new LinuxGameDiscovery(root, []));
        ValueTask Save(string path) => paths.Config.WriteAsync(SetupSession.DataPathFile,
            [.. Encoding.UTF8.GetBytes(path + "\n")], default);
        string Saved() => File.ReadAllText(Path.Join(paths.Config.Root, SetupSession.DataPathFile)).TrimEnd('\n');

        CreateCopy(first);
        CreateCopy(other);
        await VerifyFeedbackAsync(root, first);
        var app = Open();
        await app.InitializeAsync(false);
        await Refused(() => app.Repair.ProposeAsync(first));
        await Save(first);
        await paths.Config.WriteAsync(SetupSession.CompletionFile, [.. "prepared\n"u8.ToArray()], default);
        app = Open();
        await app.InitializeAsync(false);
        var repair = app.Repair;
        Check(app.Ready && app.Setup.DataPath == first && !repair.CanRetry, "Complete setup is required");
        Check((await repair.DiscoverAsync()).Select(item => item.DataPath).SequenceEqual([first, other]),
            "Current path first and case-sensitive alternatives");
        Check((await repair.ProposeAsync(installation)).State == SetupDataState.InOwnFolder &&
            (await repair.ProposeAsync(app.Home)).State == SetupDataState.InOwnFolder &&
            (await repair.ProposeAsync(root)).State == SetupDataState.InOwnFolder, "Protect application folders and ancestors");
        Check((await repair.ProposeAsync("relative")).State == SetupDataState.Missing, "Reject relative paths");
        string marker = Path.Join(other, ".DepotDownloader");
        Directory.CreateDirectory(marker);
        Check((await repair.ProposeAsync(other)).State == SetupDataState.UnfinishedSteam, "Reject unfinished downloads");
        Directory.Delete(marker);
        Check((await repair.CheckAgainAsync()).State == SetupDataState.Found && repair.CanApply &&
            !repair.CanRetry && app.Setup.DataPath == first && Saved() == first, "A proposal is not applied on sight");
        repair.Cancel();
        await Refused(() => repair.ApplyAsync());
        Check(!repair.CanApply && !repair.CanRetry && Saved() == first, "Cancel leaves original intact");

        string newest = Path.Join(other, GameArchives.Required[^1]);
        File.Delete(newest);
        var missing = await repair.ProposeAsync(other);
        Check(missing is { State: SetupDataState.Damaged, Look.Missing.Length: 1 } &&
            missing.Problem!.Contains("1.3", StringComparison.Ordinal), "Missing patch archive");
        File.WriteAllBytes(newest, []);
        Check((await repair.CheckAgainAsync()).Look?.Damaged.Length == 1, "Quick look rejects a broken table");
        File.Delete(newest);
        Archive(newest);
        string main = Path.Join(other, "main");
        Archive(Path.Join(main, "localized_english_iw08.iwd"));
        Archive(Path.Join(main, "localized_english_iw10.iwd"));
        Check((await repair.CheckAgainAsync()).Look?.Missing.Single() == "main/localized_english_iw09.iwd",
            "A language gap would also have blocked launching");
        Archive(Path.Join(main, "localized_english_iw09.iwd"));
        Check((await repair.CheckAgainAsync()).State == SetupDataState.Found, "Valid quick look before damage");
        byte[] zip = File.ReadAllBytes(newest);
        int start = zip.AsSpan().IndexOf("fictional contents"u8);
        Check(start >= 0, "Uncompressed test archive");
        zip[start] ^= 1;
        File.WriteAllBytes(newest, zip);
        var damaged = await repair.ApplyAsync();
        Check(damaged is { State: SetupDataState.Damaged, Look.Damaged.Length: 1 } && !repair.CanApply &&
            !repair.CanRetry && app.Setup.DataPath == first && Saved() == first, "Payload damage blocks publication");
        File.Delete(newest);
        Archive(newest);
        await repair.CheckAgainAsync();
        await Save(other);
        await Refused(() => repair.ApplyAsync());
        Check(Saved() == other && app.Setup.DataPath == first, "Never overwrite another launcher's selection");
        await Save(first);
        using var cancel = new CancellationTokenSource();
        cancel.Cancel();
        try { await repair.ApplyAsync(cancel.Token); throw new InvalidOperationException("Expected cancellation."); }
        catch (OperationCanceledException) { }
        Check(Saved() == first && !repair.CanRetry, "Cancellation leaves the previous choice intact");

        string detached = Path.Join(root, "disconnected");
        Directory.Move(first, detached);
        Check((await repair.DiagnoseAsync(GameEdition.Original)).Kind == LaunchRecoveryKind.Folder,
            "An absent drive calls for choosing a folder");
        Directory.Move(detached, first);
        string lost = Path.Join(first, GameArchives.Required[0]);
        File.Delete(lost);
        Check((await repair.DiagnoseAsync(GameEdition.Original)).Kind == LaunchRecoveryKind.Files,
            "A missing archive calls for a file repair");
        Archive(lost);
        Check((await repair.CheckAgainAsync()).State == SetupDataState.Found, "Check the restored selection");
        Check((await repair.ApplyAsync()).State == SetupDataState.Found && repair.CanRetry && !app.Game.State.Running,
            "Recheck permits but never initiates a retry");
        Check(repair.TakeRetry() && !repair.TakeRetry(), "Only one explicit retry");
        await Settled(app);
        await repair.ProposeAsync(other);
        Check((await repair.ApplyAsync()).State == SetupDataState.Found && Saved() == other && app.Setup.DataPath == other &&
            app.Check.Folder == other && app.Ready && !app.Game.State.Running, "Case-only replacement and checker handoff");
        await Settled(app);
        var reopened = Open();
        await reopened.InitializeAsync(false);
        Check(reopened.Ready && reopened.Setup.DataPath == other && !reopened.Repair.CanRetry,
            "Persist folder only, without retrying on restart");
    }

    private static async Task VerifyFeedbackAsync(string root, string game)
    {
        // Drain the worker's posts in order, just as GTK would, without relying
        // on the fixture being large enough to catch a progress callback in time.
        var updates = Channel.CreateUnbounded<Action>();
        using var timeout = new CancellationTokenSource(TimeSpan.FromSeconds(10));
        var check = new GameFilesChecker(new LinuxGameFiles(), new LinuxSettingsFolder(Path.Join(root, "verify")),
            TimeProvider.System, action => updates.Writer.TryWrite(action));
        await check.RefreshAsync(game);
        LinuxGameFilesStatus Read() => LinuxGameFilesStatus.Read(check);
        async Task<LinuxGameFilesStatus> Verify()
        {
            check.Verify();
            while (check.IsChecking) (await updates.Reader.ReadAsync(timeout.Token))();
            return Read();
        }

        Check(Read().Status is null, "Unchecked files are not marked complete");
        bool advanced = false;
        check.Changed += () =>
        {
            if (Read().Fraction is > 0 and < 1) advanced = true;
        };
        Check((await Verify()).Status == "Complete" && advanced, "Full check reports progress and completion");
        string newest = Path.Join(game, GameArchives.Required[^1]);
        var original = File.ReadAllBytes(newest);
        File.Delete(newest);
        var missing = await Verify();
        Check(missing is { Status: "1 missing", Attention: not null } &&
            missing.Detail.Contains("iw_15.iwd", StringComparison.Ordinal), "A missing patch cannot report complete");
        var damaged = original.ToArray();
        int index = damaged.AsSpan().IndexOf("fictional contents"u8);
        Check(index >= 0, "Test payload is stored uncompressed");
        damaged[index] ^= 1;
        File.WriteAllBytes(newest, damaged);
        var broken = await Verify();
        Check(broken.Status == "1 damaged" && broken.Warning?.Contains("iw_15.iwd", StringComparison.Ordinal) == true &&
            broken.Repair?.Contains("1.3", StringComparison.Ordinal) == true, "Identify damage and give repair steps");
        check.SetGameRuns(true);
        check.Verify();
        Check(Read() is { Fraction: 0, Status: null, Detail: "Waits while the game runs." },
            "A paused check must not repeat the last result as current progress");
        check.Cancel();
        (await updates.Reader.ReadAsync(timeout.Token))(); // Late Finish from the cancelled worker.
        Check(!check.IsChecking && Read() == broken, "Cancel keeps the prior report");
        check.SetGameRuns(false);
        File.WriteAllBytes(newest, original);
        Check(await Verify() is { Status: "Complete", Warning: null, Repair: null, Attention: null },
            "A successful recheck clears the warning");
        string detached = Path.Join(root, "detached-verify");
        Directory.Move(game, detached);
        try { Check((await Verify()).Status == "Check stopped", "Unreadable drive hides the old Complete label"); }
        finally { Directory.Move(detached, game); }
        Console.WriteLine("PASS: game file verification progress, missing and damaged files, paused cancellation and repair");
    }

    private static async Task Settled(LinuxLauncherSession app)
    {
        using var timeout = new CancellationTokenSource(TimeSpan.FromSeconds(10));
        while (app.Check.IsChecking) await Task.Delay(10, timeout.Token);
        Check(app.Check.Result?.Folder == app.Setup.DataPath && app.Check.Damaged == 0, "Check belongs to active folder");
    }

    private static void CreateCopy(string folder)
    {
        Directory.CreateDirectory(Path.Join(folder, "main"));
        foreach (string file in GameArchives.Required) Archive(Path.Join(folder, file));
    }

    private static void Archive(string name)
    {
        using var zip = ZipFile.Open(name, ZipArchiveMode.Create);
        using var entry = zip.CreateEntry("sample.txt", CompressionLevel.NoCompression).Open();
        entry.Write("fictional contents"u8);
    }

    private static async Task Refused(Func<Task> action)
    {
        try { await action(); }
        catch (InvalidOperationException) { return; }
        throw new InvalidOperationException("Expected the selection to be refused.");
    }

    private static void Check(bool success, string message)
    {
        if (!success) throw new InvalidOperationException(message);
    }
}
