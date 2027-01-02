using System.Collections.Concurrent;
using System.Collections.Immutable;
using System.Diagnostics;
using System.Text.Json;
using CoD2Unbound.Core;

namespace CoD2Unbound.Core.Tests;

internal static partial class Program
{
    private static void GameFilesCases()
    {
        Check("setup checks the destination separately from the game and remembers skips", () =>
        {
            var game = new GameFilesLook([], [], [new GameFile("main/localized_french_iw00.iwd", 1, default)]);
            SetupCheck Look(bool system = true, bool graphics = true, bool write = true, long free = 1_048_576) =>
                SetupCheck.Inspect(system, graphics, write, free, game);
            Equal("French", Look().Language);
            Equal(true, Look(system: false).Problem is not null && Look(graphics: false).Problem is not null);
            Equal(true, Look(write: false).Problem is not null && Look(free: 1).Problem is not null);
            Equal(true, SetupCheck.Inspect(true, true, true, long.MaxValue, null).Problem is not null);
            Equal(true, SetupProgress.Completed(new SetupProgress("game", false).Encode()));
            var saved = new SetupProgress("C:/chosen copy", true);
            Equal(saved, SetupProgress.Read(saved.Encode()));
            Equal(false, SetupProgress.Completed(new SetupProgress("bad\npath", true).Encode()));
            Equal(true, SetupProgress.Completed([.. "prepared\n"u8]));
            Equal(false, SetupProgress.Completed([.. "partial"u8]));
            Equal(false, SetupProgress.Completed(null));
        });
        if (OperatingSystem.IsWindows())
            Check("setup checks a deep writable destination without creating a test file", () =>
            {
                var root = Directory.CreateTempSubdirectory("cod2-destination-");
                try
                {
                    string path = root.FullName;
                    for (int i = 0; i < 4; i++)
                        path = Path.Join(path, new string('d', 100));
                    Directory.CreateDirectory(path);
                    Equal(true, Windows.Platform.WindowsFiles.CanSave(path));
                    Equal(true, Windows.Platform.WindowsFiles.CanSave(path, directory: true));
                    Equal(true, Windows.Platform.WindowsFiles.CanSave(Path.Join(path, "missing")));
                    Equal(false, Directory.EnumerateFileSystemEntries(path).Any());
                    string file = Path.Join(path, "file");
                    File.WriteAllText(file, "occupied");
                    Equal(false, Windows.Platform.WindowsFiles.CanSave(Path.Join(file, "missing")));
                }
                finally { root.Delete(recursive: true); }
            });
        if (OperatingSystem.IsWindows() && Environment.GetEnvironmentVariable("COD2_TEST_CDFS_ROOT") is { } cd)
            Check("Windows reads a cabinet from a mounted ISO without requiring reparse tags", () =>
            {
                var drive = new DriveInfo(cd);
                Equal(DriveType.CDRom, drive.DriveType);
                Equal("CDFS", drive.DriveFormat);
                using var file = Windows.Platform.WindowsFiles.Open(cd, "data1.cab", FileShare.Read);
                Equal(true, file.ReadByte() >= 0);
                Equal(true, Directory.Exists(Path.Join(cd, "main")));
                Equal(false, new Windows.Platform.WindowsFiles().IsRegularFile(cd, "main"));
            });
        using var document = Fixtures("game-files");
        var fixture = document.RootElement;
        byte[] whole = fixture.GetProperty("archives").EnumerateArray().First().Bytes("bytes");
        DiscInstallCases(whole);
        foreach (var row in fixture.GetProperty("archives").EnumerateArray())
            Check($"game file check matches the Mac: {row.String("name")}", () =>
                Equal((row.GetProperty("look").GetBoolean(), row.GetProperty("full").GetBoolean()), Verdict(row.Bytes("bytes"), whole)));

        Check("game file check matches the Mac for every changed byte of the table of contents", () =>
        {
            foreach (var row in fixture.GetProperty("changes").EnumerateArray())
            {
                byte[] data = [.. whole];
                data[row.Int("at")] ^= 0x10;
                var answer = Verdict(data, whole);
                if (answer != (row.GetProperty("look").GetBoolean(), row.GetProperty("full").GetBoolean()))
                    throw new InvalidDataException($"byte {row.Int("at")}: {answer}");
            }
        });
        Check("the files Launch names as gone match the Mac", () =>
        {
            foreach (var row in fixture.GetProperty("gone").EnumerateArray())
            {
                var folder = new MemoryPlatform("C:/data");
                foreach (string name in Names(row, "there"))
                    folder.PutFile(name);
                var gone = GameArchives.Gone(folder, "C:/data");
                Sequence(Names(row, "gone"), gone);
                Equal(row.String("problem"), GameFilesWords.Problem(new(gone, [], [])));
                Equal(gone.IsEmpty ? LaunchRecoveryKind.Folder : LaunchRecoveryKind.Files, LaunchRecovery.Classify("C:/data", false, true, "error", gone).Kind);
            }
        });
        Check("game file check finds a copy that stopped at any place", () =>
        {
            for (int length = 0; length < whole.Length; length += 97)
                Equal((false, false), Verdict(whole[..length], whole));
        });

        Check("game file sentences match the Mac", () =>
        {
            foreach (var row in fixture.GetProperty("words").EnumerateArray())
            {
                var damaged = Names(row, "damaged");
                var look = new GameFilesLook(Names(row, "missing"), damaged, []);
                Equal(row.String("problem"), GameFilesWords.Problem(look));
                Equal(row.String("row"), GameFilesWords.Row(look));
                Equal(row.String("title"), GameFilesWords.BannerTitle(damaged));
                Equal(row.String("text"), GameFilesWords.BannerText(damaged));
                Equal(row.String("status"), GameFilesWords.Status(damaged.Length));
                Equal(row.String("attention"), GameFilesWords.Attention(damaged.Length));
                Equal(row.String("checked"), GameFilesWords.Checked(damaged.Length, "22 Dec at 14:02"));
            }
            foreach (var row in fixture.GetProperty("progress").EnumerateArray())
            {
                var progress = new GameFilesProgress("main/iw_07.iwd", row.GetProperty("done").GetInt64(), row.GetProperty("total").GetInt64());
                Equal(row.String("checking"), GameFilesWords.Checking(progress));
                Equal(row.String("waiting"), GameFilesWords.Waiting(progress));
            }
            GameFilesStopped[] stops = [new(GameFilesStop.File, "main/iw_09.iwd"), new(GameFilesStop.Folder), new(GameFilesStop.Changed)];
            Sequence(fixture.GetProperty("stopped").EnumerateArray().Select(row => row.String("text")), stops.Select(GameFilesWords.Stopped));
            foreach (var row in fixture.GetProperty("never").EnumerateArray())
                Equal(row.String("text"), GameFilesWords.NeverChecked(row.GetProperty("bytes").GetInt64()));
            Equal(@"main\iw_04.iwd and main\iw_15.iwd", GameFilesWords.Shown("main/iw_04.iwd and main/iw_15.iwd"));
        });

        Check("download waits and the hosting page's sentences match the Mac", () =>
        {
            foreach (var row in fixture.GetProperty("waits").EnumerateArray())
                Equal((row.String("words")!, row.GetProperty("under").GetBoolean()), HostingCustom.Wait(row.GetProperty("bytes").GetInt64()));
            foreach (var row in fixture.GetProperty("addresses").EnumerateArray())
            {
                long bytes = row.GetProperty("bytes").GetInt64();
                var server = HostedServer.New("one", "Harbour") with
                {
                    Rules = row.GetProperty("zpam").GetBoolean() ? HostedRules.Zpam : HostedRules.Public,
                    AllowDownload = row.GetProperty("allow").GetBoolean(), DownloadAddress = row.String("address")!
                };
                var content = new HostedContent(bytes == 0 ? [] :
                    [new HostedFile(HostedFileKind.Map, "harbour.iwd", ["harbour.iwd"], ["mp_harbour"], ["harbour.iwd"], bytes, bytes)]);
                Equal(row.String("detail"), HostingCustom.AddressDetail(server, content));
                Equal(row.String("downloads"), HostingCustom.DownloadsLine(server, content));
                Equal(row.String("running"), HostingCustom.RunningLine(server, content));
            }
        });

        Check("the faster checksum gives the ZIP one", () =>
        {
            byte[] data = [.. Enumerable.Range(0, 4_099).Select(value => (byte)(value * 37 ^ value >> 3))];
            Equal(0xCBF43926u, ZipCrc32.Of("123456789"u8));
            for (int split = 0; split < data.Length; split += 61)
                Equal(ZipCrc32.Of(data), ZipCrc32.Append(ZipCrc32.Of(data.AsSpan(0, split)), data.AsSpan(split)));
        });

        Check("the quick look names missing files, follows no custom archive and calls no localized one missing", () =>
        {
            var game = new MadeUpGame(whole);
            Equal(17, GameFilesCheck.Look(game, "game").Files.Length);
            game.Contents["main/z_custom.iwd"] = [1, 2, 3];
            var look = GameFilesCheck.Look(game, "game");
            Equal((17, 0, 0), (look.Files.Length, look.Missing.Length, look.Damaged.Length));
            // A localized archive that is cut off never stops Setup, and the full check names it.
            game.Contents["main/localized_english_iw00.iwd"] = whole[..(whole.Length / 2)];
            Equal(true, GameFilesCheck.Look(game, "game").Damaged.IsEmpty);
            Sequence(["main/localized_english_iw00.iwd"], GameFilesCheck.Full(game, "game", new(), TimeProvider.System).Damaged);
            game.Contents.Remove("main/localized_english_iw00.iwd");
            game.Contents.Remove("main/iw_15.iwd");
            Sequence(["main/iw_15.iwd"], GameFilesCheck.Look(game, "game").Missing);
            game.Refused = "main/iw_09.iwd";
            Equal(true, GameFilesCheck.Look(game, "game").Damaged.IsEmpty);
            Equal(new(GameFilesStop.File, "main/iw_09.iwd"), Stopped(game, "game"));
            Equal(new(GameFilesStop.Folder), Stopped(game, "gone"));
        });

        Check("the full check gives no answer when files change under it and ends within a second on Cancel", () =>
        {
            var game = new MadeUpGame(whole);
            long last = -1;
            GameFilesCheck.Full(game, "game", new(), TimeProvider.System, progress =>
            {
                Equal(true, progress.Done >= last && progress.Done <= progress.Total);
                last = progress.Done;
            });
            Equal(new(GameFilesStop.Changed), Stopped(game, "game", progress =>
            {
                if (progress.File == "main/iw_05.iwd")
                    game.Contents["main/iw_06.iwd"] = [];
            }));
            // A read that fails in the middle names the file; with the folder gone too, it is the folder.
            game.Contents["main/iw_06.iwd"] = whole;
            game.Failing = "main/iw_06.iwd";
            Equal(new(GameFilesStop.File, "main/iw_06.iwd"), Stopped(game, "game"));
            Equal(new(GameFilesStop.Folder), Stopped(game, "game", progress => game.Gone = progress.File == "main/iw_06.iwd"));
            (game.Failing, game.Gone) = (null, false);
            game.Contents["main/iw_06.iwd"] = whole;
            var control = new GameFilesControl();
            control.Wait(true);
            int pieces = 0;
            var check = Task.Run(() => Stops<OperationCanceledException>(() => GameFilesCheck.Full(game, "game", control, TimeProvider.System, _ => pieces++)));
            Equal(false, check.Wait(TimeSpan.FromMilliseconds(300)));
            Equal(0, pieces);
            control.Cancel();
            Equal(true, check.Wait(TimeSpan.FromSeconds(1)) && check.Result);
        });

        Check("the game files row checks an accepted folder, remembers it and forgets it when a file changes", () => CheckerAsync(whole).GetAwaiter().GetResult());

        Check("setup's quick look holds Continue until Check Again finds the folder whole", () =>
        {
            GameFilesLook? found = new(["main/iw_15.iwd"], [], []);
            var setup = new SetupSession(new ArchiveChoices(), new MemoryPlatform("home"), new TestSecrets(), "old", true, deferWrites: true, look: _ => found);
            setup.ContinueAsync().AsTask().GetAwaiter().GetResult();
            var choice = setup.ChooseData("old", picked: true);
            Equal(SetupDataState.Damaged, choice.State);
            Equal(false, setup.ContinueAsync().AsTask().GetAwaiter().GetResult());
            Equal(SetupStep.Data, setup.Step);
            Equal("15 of 16 game archives found", GameFilesWords.Row(choice.Look!));
            Equal(GameFilesWords.Problem(found), choice.Problem);
            found = null;
            Equal((SetupDataState.Found, null), (setup.CheckDataAgain().State, setup.Data.Look));
            Equal(true, setup.ContinueAsync().AsTask().GetAwaiter().GetResult());
            Equal(SetupStep.Key, setup.Step);
            // Without the look, as in Settings, the folder is taken as before.
            var settings = new SetupSession(new ArchiveChoices(), new MemoryPlatform("home"), new TestSecrets(), "old", true);
            Equal(SetupDataState.Found, settings.ChooseData("old").State);
        });
    }

    private static async Task CheckerAsync(byte[] whole)
    {
        var game = new MadeUpGame(whole);
        var records = new MemoryPlatform("home");
        var news = new BlockingCollection<Action>();
        GameFilesChecker Checker() => new(game, records, TimeProvider.System, news.Add);
        void Until(GameFilesChecker checker, Func<bool> ready)
        {
            while (!ready())
                (news.TryTake(out var run, TimeSpan.FromSeconds(10)) ? run : throw new TimeoutException($"The row says: {checker.Detail}"))();
        }

        var first = Checker();
        await first.RefreshAsync("game");
        Equal(true, first.Detail.StartsWith("Not checked yet. The check reads every file, about 1 MB, and usually takes about a minute.", StringComparison.Ordinal));
        byte[] broken = [.. whole];
        broken[90] ^= 0x10;
        game.Contents["main/iw_09.iwd"] = broken;
        first.Accept("game");
        Equal(true, first.IsChecking);
        Until(first, () => !first.IsChecking);
        Sequence(["main/iw_09.iwd"], first.Result!.Damaged);

        // The next start knows the answer, and an accepted folder with a remembered one isn't read again.
        var next = Checker();
        await next.RefreshAsync("game");
        Equal(1, next.Damaged);
        string before = next.Detail;
        Equal(true, before.StartsWith("Checked on ", StringComparison.Ordinal));
        int opened = game.Opened;
        next.Accept("GAME");
        Until(next, () => !next.IsChecking);
        Equal((opened, 1), (game.Opened, next.Damaged));

        // The check waits while the game runs, and Cancel brings back what the row said.
        next.SetGameRuns(true);
        next.Verify();
        await Task.Delay(200);
        Equal((true, opened), (next.IsChecking, game.Opened));
        next.Cancel();
        Equal((false, before), (next.IsChecking, next.Detail));
        next.SetGameRuns(false);

        // A check that stops by itself says why: the earlier answer stands, and nothing else is called damaged.
        async Task StopsWith(string line)
        {
            next.Verify();
            Until(next, () => !next.IsChecking);
            Equal(("The check stopped: " + line, 1), (next.Detail, next.Damaged));
            await next.RefreshAsync("game");
            Equal("The check stopped: " + line, next.Detail);
        }
        game.Refused = "main/iw_03.iwd";
        await StopsWith("main/iw_03.iwd couldn’t be read. Verify again; if it stops there again, copy that file again.");
        game.Refused = null;
        game.Failing = "main/iw_04.iwd";
        await StopsWith("main/iw_04.iwd couldn’t be read. Verify again; if it stops there again, copy that file again.");
        game.Failing = null;
        game.Gone = true;
        await StopsWith("the game folder couldn’t be read. Connect its drive, then verify again.");
        game.Gone = false;
        var unchanged = game.Modified;
        game.Opening = () => game.Modified = unchanged.AddSeconds(1);
        next.Verify();
        Until(next, () => !next.IsChecking);
        Equal(("The check stopped: the game files changed while it ran. Verify again.", 1), (next.Detail, next.Damaged));
        (game.Opening, game.Modified) = (null, unchanged);
        // The next check takes the line away, and Cancel puts none in its place. A restart knows nothing of it.
        next.SetGameRuns(true);
        next.Verify();
        next.Cancel();
        await Task.Delay(200);
        while (news.TryTake(out var late))
            late();
        Equal(before, next.Detail);
        next.SetGameRuns(false);
        game.Refused = "main/iw_03.iwd";
        next.Verify();
        Until(next, () => !next.IsChecking);
        var restarted = Checker();
        await restarted.RefreshAsync("game");
        Equal(before, restarted.Detail);
        await next.RefreshAsync("elsewhere");
        Equal("Not checked yet.", next.Detail);
        game.Refused = null;
        await next.RefreshAsync("game");

        // Put right: the old answer is forgotten, the new one is clean. Another folder starts with no answer.
        game.Contents["main/iw_09.iwd"] = whole;
        game.Modified = game.Modified.AddSeconds(1);
        await next.RefreshAsync("game");
        Equal((0, true), (next.Damaged, next.Result is null));
        next.Verify();
        Until(next, () => !next.IsChecking);
        Equal(true, next.Detail.StartsWith("Every file is complete. Checked on ", StringComparison.Ordinal));
        await next.RefreshAsync("elsewhere");
        Equal(true, next.Result is null);

        // A broken record is no record.
        await records.WriteAsync(GameFilesChecker.RecordFile, [.. "{"u8], default);
        var last = Checker();
        await last.RefreshAsync("game");
        Equal(true, last.Result is null && last.Bytes > 0);
    }

    /// <summary>--game-files: both checks over a real copy, read only, with their times.</summary>
    private static int MeasureGameFiles(string folder)
    {
        IGameFileSource source = OperatingSystem.IsWindows() ? new Windows.Platform.WindowsFiles() : new PlainGame();
        for (int run = 0; run < 3; run++)
        {
            long began = Stopwatch.GetTimestamp();
            var look = GameFilesCheck.Look(source, folder);
            Console.WriteLine($"quick look: {Stopwatch.GetElapsedTime(began).TotalMilliseconds:F0} ms, {look.Files.Length} archives, {look.Bytes} bytes, " +
                $"missing [{string.Join(", ", look.Missing)}], damaged [{string.Join(", ", look.Damaged)}]");
        }
        long start = Stopwatch.GetTimestamp();
        var result = GameFilesCheck.Full(source, folder, new(), TimeProvider.System);
        Console.WriteLine($"full check: {Stopwatch.GetElapsedTime(start).TotalSeconds:F1} s, damaged [{string.Join(", ", result.Damaged)}]");
        return 0;
    }

    private static ImmutableArray<string> Names(JsonElement row, string name) =>
        [.. row.GetProperty(name).EnumerateArray().Select(value => value.GetString()!)];

    private static (bool Look, bool Full) Verdict(byte[] data, byte[] whole)
    {
        var game = new MadeUpGame(whole) { Contents = { ["main/iw_09.iwd"] = data } };
        var answer = (GameFilesCheck.Look(game, "game").Damaged, GameFilesCheck.Full(game, "game", new(), TimeProvider.System).Damaged);
        Equal(true, answer.Item1.Concat(answer.Item2).All(name => name == "main/iw_09.iwd"));
        return (answer.Item1.IsEmpty, answer.Item2.IsEmpty);
    }

    private static GameFilesStopped? Stopped(MadeUpGame game, string folder, Action<GameFilesProgress>? progress = null)
    {
        try { GameFilesCheck.Full(game, folder, new(), TimeProvider.System, progress); }
        catch (GameFilesUnreadableException error) { return error.Stopped; }
        return null;
    }

    private static bool Stops<T>(Action run) where T : Exception
    {
        try { run(); }
        catch (T) { return true; }
        return false;
    }

    /// <summary>The sixteen archives and a localized one, in memory.</summary>
    private sealed class MadeUpGame : IGameFileSource
    {
        internal MadeUpGame(byte[] whole)
        {
            foreach (string name in GameArchives.Required.Append("main/localized_english_iw00.iwd"))
                Contents[name] = whole;
        }

        internal Dictionary<string, byte[]> Contents { get; } = [];
        internal string? Refused { get; set; }
        /// <summary>Opens, but a read past its table of contents fails, as on a bad sector.</summary>
        internal string? Failing { get; set; }
        internal bool Gone { get; set; }
        internal Action? Opening { get; set; }
        internal DateTimeOffset Modified { get; set; } = new(2026, 12, 1, 10, 0, 0, TimeSpan.Zero);
        internal int Opened;

        public ImmutableArray<GameFile> List(string root) => !Gone && root.Equals("game", StringComparison.OrdinalIgnoreCase)
            ? [.. Contents.Select(file => new GameFile(file.Key, file.Value.Length, Modified))] : throw new DirectoryNotFoundException();

        public Stream Open(string root, string relativePath)
        {
            Interlocked.Increment(ref Opened);
            Opening?.Invoke();
            return Gone ? throw new DirectoryNotFoundException() : relativePath == Refused ? throw new UnauthorizedAccessException()
                : relativePath == Failing ? new BadSector(Contents[relativePath]) : new MemoryStream(Contents[relativePath], writable: false);
        }
    }

    private sealed class BadSector(byte[] data) : MemoryStream(data, writable: false)
    {
        public override int Read(Span<byte> buffer) => Position == 0 ? throw new IOException("bad sector") : base.Read(buffer);
        public override int Read(byte[] buffer, int offset, int count) => Read(buffer.AsSpan(offset, count));
    }

    private sealed class PlainGame : IGameFileSource
    {
        public ImmutableArray<GameFile> List(string root) => [.. new DirectoryInfo(Path.Combine(root, "main")).EnumerateFiles("*.iwd")
            .Select(file => new GameFile("main/" + file.Name, file.Length, file.LastWriteTimeUtc))];
        public Stream Open(string root, string relativePath) => File.OpenRead(Path.Combine(root, relativePath));
    }
}
