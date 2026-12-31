using System.Collections.Immutable;
using System.Diagnostics;
using System.Text;
using System.Text.Json;
using CoD2Unbound.Core;

namespace CoD2Unbound.Core.Tests;

internal static partial class Program
{
    private static void RecordingCases()
    {
        using var document = Fixtures("recordings");
        var fixture = document.RootElement;
        foreach (var row in fixture.GetProperty("pages").EnumerateArray())
        {
            string? file = row.OptionalString("file");
            Check($"the page of a recording matches the Mac: {file ?? row.String("id")}", () =>
                SamePage(row, new(file is null ? Encoding.UTF8.GetBytes(row.String("output")!) : RecordingSample(file), row.Int("status"))));
        }
        Check("recording rows, names, times and weapons match the Mac", () =>
        {
            foreach (var row in fixture.GetProperty("headers").EnumerateArray())
            {
                var header = RecordingHeader.From(new(Encoding.UTF8.GetBytes(row.String("output")!), row.Int("status")));
                Equal(row.String("place"), header is null ? null : RecordingText.Place(header.Map, header.Mode));
                if (header is not null)
                    Sequence(ColorRuns(row.GetProperty("server")), RecordingText.Runs(header.Server));
            }
            foreach (var row in fixture.GetProperty("texts").EnumerateArray())
                Sequence(ColorRuns(row.GetProperty("runs")), RecordingText.Runs(row.String("text")!));
            foreach (var row in fixture.GetProperty("times").EnumerateArray())
                Equal((row.String("shown"), row.String("spoken")), (RecordingText.Time(row.Int("milliseconds")), RecordingText.SpokenTime(row.Int("milliseconds"))));
            foreach (var row in fixture.GetProperty("weapons").EnumerateArray())
                Equal(row.String("shown"), WeaponNames.Shown(row.String("file")!));
            var words = fixture.GetProperty("words");
            Sequence([words.String("stopsEarly"), words.String("tooLong"), words.String("cannotBeRead"), words.String("otherVersion"),
                    words.String("killCams"), words.String("nobodyKilled"), words.String("noScoreboard"), words.String("roundsNote")],
                [RecordingPage.StopsEarly("13:44"), RecordingPage.TooLong("13:44"), RecordingPage.CannotBeRead, RecordingPage.OtherVersion("1.0"),
                    RecordingPage.KillCamNote, RecordingPage.NobodyKilled, RecordingPage.NoScoreboardNote, RecordingPage.RoundsNote]);
            var save = fixture.GetProperty("save");
            var kinds = save.GetProperty("kinds").EnumerateArray().ToArray();
            Sequence([save.String("title"), save.String("message"), save.String("note"), kinds[0].String("name"), kinds[1].String("detail"), kinds[1].String("name")],
                [RecordingExport.SheetTitle, RecordingExport.SheetMessage("Toujane · Search & Destroy"), RecordingExport.Note, RecordingExport.FileName("toujane.sd_1110.dm_1", json: false),
                    RecordingExport.JsonDetail, RecordingExport.FileName("toujane.sd_1110.dm_1", json: true)]);
            // Numbers is a program of the Mac.
            Equal(kinds[0].String("detail")!.Replace("Numbers, ", ""), RecordingExport.TableDetail);
            foreach (var row in save.GetProperty("cells").EnumerateArray())
                Equal(row.String("cell"), RecordingExport.Cell(row.String("text")!));
        });
        Check("a recording is watched from a time after its name and from nowhere else", () =>
        {
            ImmutableArray<string> Arguments(string demo, long? time) => GameLaunchPlan.Client(
                new(GameEdition.Original, new(), "/Game", "/Home") { Demo = demo, DemoTime = time }).Arguments;
            foreach (var row in fixture.GetProperty("launches").EnumerateArray())
            {
                var arguments = Arguments("round.one-2", row.NullableInt("time"));
                Sequence(row.Strings("arguments"), arguments.Skip(arguments.IndexOf("+demo")));
            }
            Equal(false, Arguments("round.one-2", -5).Contains("-5"));
            foreach (string name in new[] { "a +quit", "a;quit", "a\nquit", "a\"b", "a b" })
                Equal(true, Stops<LaunchPlanException>(() => Arguments(name, 1000)));
        });
        Check("an answer with holes is no answer", () =>
        {
            string whole = Encoding.UTF8.GetString(RecordingSample("cod2x-sd.json"));
            foreach (var (from, to) in new[] { ("\"rounds\":[", "\"rounds\":[null,"), ("\"kills\":[", "\"kills\":[null,"), ("\"players\":[", "\"players\":[null,"),
                ("\"rows\":[", "\"rows\":[null,"), ("\"parts\":[", "\"parts\":[null,"), ("\"map\":\"", "\"map\":null,\"other\":\"") })
            {
                Equal(true, whole.Contains(from));
                Equal(RecordingState.CannotBeRead, RecordingReading.From(new(Encoding.UTF8.GetBytes(whole.Replace(from, to)), 0)).State);
            }
            Equal(RecordingState.CannotBeRead, RecordingReading.From(new([.. Encoding.UTF8.GetBytes(whole), .. "x"u8], 0)).State);
            Equal(RecordingState.CannotBeRead, RecordingReading.From(null).State);
        });
        RecordingMapCases(fixture.GetProperty("map"));
        Check("recording rows are read once, one at a time, and remembered", () => RecordingRowsAsync().GetAwaiter().GetResult());
        if (OperatingSystem.IsWindows())
            Check("the recording reader takes a large answer and ends a program that hangs, floods, crashes or is no longer wanted",
                () => RecordingReaderAsync().GetAwaiter().GetResult());
    }

    private static byte[] RecordingSample(string file) => File.ReadAllBytes(Path.Combine(AppContext.BaseDirectory, "Fixtures", "recordings", file));

    private static IEnumerable<ColorRun> ColorRuns(JsonElement runs) => runs.EnumerateArray().Select(run => new ColorRun(run.String("text")!, run.Int("code")));

    private static void SamePage(JsonElement row, RecordingAnswer answer)
    {
        var reading = RecordingReading.From(answer);
        string state = reading.State.ToString();
        Equal(row.String("state"), char.ToLowerInvariant(state[0]) + state[1..]);
        Equal(row.OptionalString("version") ?? "", reading.Version);
        Equal(row.TryGetProperty("page", out var expected), reading.Facts is not null);
        if (reading.Facts is null)
            return;
        var page = new RecordingPage(reading.Facts, whole: reading.State != RecordingState.TooLong);
        Equal((expected.String("map"), expected.String("title"), expected.String("server"), expected.String("facts"), expected.String("length")),
            (page.Map, page.Title, page.Server, page.Facts, page.Length));
        Equal((expected.GetProperty("killCams").GetBoolean(), expected.String("killsTitle")), (page.HasKillCams, page.KillsTitle(null)));
        var parts = expected.GetProperty("parts").EnumerateArray().ToArray();
        Equal(parts.Length, page.Parts.Length);
        foreach (var (want, part) in parts.Zip(page.Parts))
        {
            Equal((want.String("map"), want.GetProperty("scoreboard").GetBoolean()), (part.MapName, part.HasScoreboard));
            Sequence(want.GetProperty("rounds").EnumerateArray().Select(round => (round.Int("number"), round.String("score")!, round.String("length")!,
                    round.String("spoken")!, (long)round.Int("start"), round.String("title")!, round.String("why")!, round.String("ended")!)),
                part.Rounds.Select(round => (round.Id.Number, round.Score, round.Length, round.Spoken, round.Start, page.KillsTitle(round.Id), round.Why, round.Ended)));
            Sequence(want.GetProperty("kills").EnumerateArray().Select(kill => (kill.String("time")!, kill.NullableInt("round"), kill.OptionalString("player"),
                    kill.String("weapon")!, kill.GetProperty("weaponMissing").GetBoolean(), kill.OptionalString("killed"), kill.String("spoken")!)),
                part.Kills.Select(kill => (kill.Time, kill.Round, kill.Player, kill.Weapon, kill.WeaponMissing, kill.Killed, kill.Spoken)));
            Sequence(want.GetProperty("kills").EnumerateArray().Select(kill => (long)kill.Int("start")), part.Kills.Select(kill => kill.Start));
            Equal(want.String("note"), RecordingPage.PlayersNote(part));
            var columns = RecordingPage.Columns(part);
            Sequence(want.GetProperty("columns").EnumerateArray().Select(column => (column[0].GetString()!, column[1].GetString()!)), columns.Select(column => (column.Title, column.Short)));
            var teams = want.GetProperty("teams").EnumerateArray().ToArray();
            Sequence(teams.Select(team => (team.OptionalString("name"), team.GetProperty("players").GetArrayLength())), part.Teams.Select(team => (team.Name, team.Players.Length)));
            foreach (var (one, player) in teams.SelectMany(team => team.GetProperty("players").EnumerateArray()).Zip(part.Teams.SelectMany(team => team.Players)))
            {
                Equal((one.String("name"), one.GetProperty("madeRecording").GetBoolean(), one.String("about"), one.String("spoken")),
                    (player.Name, player.MadeRecording, RecordingPage.About(player), RecordingPage.Spoken(player)));
                Sequence(one.GetProperty("row").EnumerateArray().Select(value => value.ValueKind == JsonValueKind.Null ? (int?)null : value.GetInt32()), columns.Select(column => column.Value(player)));
                Sequence(one.GetProperty("figures").EnumerateArray().Select(figure => (figure[0].GetString()!, figure[1].GetString()!)), RecordingPage.Figures(player));
                Sequence(one.Strings("rounds"), player.Statistics.Rounds.Select(round => round.Spoken));
                Sequence(one.GetProperty("weapons").EnumerateArray().Select(weapon => new RecordingStatistics.Weapon(weapon.String("name")!, weapon.Int("kills"))), player.Statistics.Weapons);
                Equal((one.String("weaponsNote"), one.String("shotsTitle"), one.String("shotsNote")),
                    (RecordingPage.WeaponsNote(player), RecordingPage.ShotsTitle(player), RecordingPage.ShotsNote(player, part)));
            }
        }
        if (row.TryGetProperty("saved", out var saved))
        {
            var line = new RecordingFacts.ChatLine(100, true, "local chat");
            var chat = reading with { Facts = reading.Facts! with { Chat = [line] } };
            using var exported = JsonDocument.Parse(RecordingExport.Json(chat, page, "file", includeChat: true));
            Equal("local chat", exported.RootElement.GetProperty("chat")[0].GetProperty("text").GetString());
            Equal(false, RecordingExport.Json(chat, page, "file").Contains("local chat", StringComparison.Ordinal));
            Equal(saved.String("table"), RecordingExport.Table(page));
            Equal(saved.String("json"), RecordingExport.Json(reading, page, "round \"one\".dm_1"));
        }
    }

    private static async Task RecordingRowsAsync()
    {
        var reader = new MadeUpReader();
        var records = new MemoryPlatform("home");
        MediaFile File(string name, int day) => new(name, new DateTimeOffset(2026, 11, 1, 10, 0, 0, TimeSpan.Zero).AddMinutes(-day), 1000 + day);
        ImmutableArray<MediaFile> files = [.. Enumerable.Range(0, 200).Select(number => File($"match{number}.dm_1", number))];
        files = files.Add(File("bad.dm_1", 500)).Add(File("silent.dm_1", 501));
        int changes = 0;
        var rows = new RecordingHeaders(reader, records, name => "demos/" + name);
        rows.Changed += () => changes++;
        await rows.UpdateAsync(files);
        Equal((202, 1, true), (reader.Paths.Count, reader.MostAtOnce, changes is > 0 and < 100));
        Equal("demos/match0.dm_1", reader.Paths[0]);
        Equal("^1Harbour", rows.Of(files[7])!.Server);
        Equal(true, rows.Of(files[200]) is null && rows.Of(files[201]) is null);
        // Nothing is asked twice, not even the one that didn't answer.
        await rows.UpdateAsync(files);
        Equal(202, reader.Paths.Count);

        // The next start knows the rows; only the one without an answer is asked again. A changed file is read again, a gone one forgotten.
        var next = new RecordingHeaders(reader, records, name => "demos/" + name);
        reader.Paths.Clear();
        await next.UpdateAsync(files);
        Sequence(["demos/silent.dm_1"], reader.Paths);
        Equal("^1Harbour", next.Of(files[7])!.Server);
        var changed = files[7] with { Bytes = 5 };
        Equal(true, next.Of(changed) is null);
        await next.UpdateAsync([changed]);
        Equal(("demos/match7.dm_1", 2), (reader.Paths[^1], reader.Paths.Count));
        reader.Paths.Clear();
        await new RecordingHeaders(reader, records, name => "demos/" + name).UpdateAsync([changed, files[8]]);
        Sequence(["demos/match8.dm_1"], reader.Paths);

        // A broken record is no record, and without the program the rows stay as they were.
        await records.WriteAsync(RecordingHeaders.RecordFile, [.. "{\"format\":1,\"entries\":[null]}"u8], default);
        reader.Paths.Clear();
        reader.Available = false;
        var last = new RecordingHeaders(reader, records, name => "demos/" + name);
        await last.UpdateAsync(files);
        Equal((0, true), (reader.Paths.Count, last.Of(files[7]) is null));
    }

    private sealed class MadeUpReader : IRecordingReader
    {
        private int running;
        internal List<string> Paths { get; } = [];
        internal int MostAtOnce { get; private set; }
        public bool Available { get; set; } = true;
        public Task<RecordingAnswer?> ReadPlacesAsync(string recording, CancellationToken cancellationToken) => Task.FromResult<RecordingAnswer?>(null);

        public async Task<RecordingAnswer?> ReadAsync(string recording, bool header, CancellationToken cancellationToken)
        {
            Paths.Add(recording);
            MostAtOnce = Math.Max(MostAtOnce, ++running);
            await Task.Yield();
            running--;
            return recording.Contains("silent") ? null
                : recording.Contains("bad") ? new("{\"format\":1,\"readable\":false,\"stopped\":\"notARecording\"}"u8.ToArray(), 1)
                : new("{\"format\":1,\"readable\":true,\"stopped\":\"header\",\"map\":\"mp_toujane\",\"mode\":\"sd\",\"server\":\"^1Harbour\"}"u8.ToArray(), 0);
        }
    }

    // MARK: the program itself, on Windows

    private const string StandIn = "recording-stand-in-";

    /// <summary>This test program plays a recording reader that misbehaves.</summary>
    private static int RecordingStandIn(string part)
    {
        using var output = Console.OpenStandardOutput();
        switch (part)
        {
            case "large":
                output.Write(new byte[5 << 20]);
                return 1;
            case "flood":
                while (true)
                    output.Write(new byte[1 << 16]);
            case "crash":
                output.Write("{\"format\":1"u8);
                output.Flush();
                Process.GetCurrentProcess().Kill();
                return 0;
            case "child":
                using (var child = Process.Start(new ProcessStartInfo(Environment.ProcessPath!, StandIn + "hang") { UseShellExecute = false })!)
                    output.Write(Encoding.UTF8.GetBytes(FormattableString.Invariant($"{child.Id} ")));
                output.Flush();
                Thread.Sleep(Timeout.Infinite);
                return 0;
            case "deaf":
                output.Close();
                Thread.Sleep(Timeout.Infinite);
                return 0;
            default:
                Thread.Sleep(Timeout.Infinite);
                return 0;
        }
    }

    private static async Task RecordingReaderAsync()
    {
        string tool = Path.ChangeExtension(typeof(Program).Assembly.Location, ".exe");
        if (Environment.ProcessPath is { } host && Path.GetFileNameWithoutExtension(host).Equals("dotnet", StringComparison.OrdinalIgnoreCase))
            Environment.SetEnvironmentVariable("DOTNET_ROOT", Path.GetDirectoryName(host));
        int Running() => Process.GetProcessesByName(Path.GetFileNameWithoutExtension(tool)).Count(process => process.Id != Environment.ProcessId);
        var reader = new Windows.Platform.WindowsRecordingReader(tool, TimeSpan.FromSeconds(8));
        Equal(0, Running());
        var large = await reader.ReadAsync(StandIn + "large", header: true, default);
        Equal((5 << 20, 1), (large!.Output.Length, large.Status));
        var crash = await reader.ReadAsync(StandIn + "crash", header: false, default);
        Equal(RecordingState.CannotBeRead, RecordingReading.From(crash).State);
        Equal(true, await reader.ReadAsync(StandIn + "flood", header: false, default) is null);
        foreach (string part in new[] { "hang", "deaf", "child" })
        {
            long began = Stopwatch.GetTimestamp();
            Equal(true, await reader.ReadAsync(StandIn + part, header: false, default) is null);
            Equal(true, Stopwatch.GetElapsedTime(began).TotalSeconds is > 7 and < 12);
        }
        // Leaving the page ends it at once.
        using var left = new CancellationTokenSource();
        long start = Stopwatch.GetTimestamp();
        var answer = reader.ReadAsync(StandIn + "hang", header: false, left.Token);
        left.CancelAfter(1500);
        Equal(true, await answer is null && Stopwatch.GetElapsedTime(start).TotalSeconds < 4);
        Equal(true, await new Windows.Platform.WindowsRecordingReader(tool + ".gone").ReadAsync("x", header: false, default) is null);
        await Task.Delay(500);
        Equal(0, Running());
    }

    /// <summary>--recordings: the real program over real recordings, each answer the same as its sample.</summary>
    private static int CompareRecordings(string tool, string folder)
    {
        var reader = new Windows.Platform.WindowsRecordingReader(tool);
        foreach (string path in Directory.GetFiles(folder, "*.dm_1", SearchOption.AllDirectories).Order(StringComparer.Ordinal))
        {
            string name = Path.GetFileNameWithoutExtension(path);
            Check(name, () =>
            {
                long began = Stopwatch.GetTimestamp();
                var answer = reader.ReadAsync(path, header: false, default).GetAwaiter().GetResult() ?? throw new InvalidDataException("no answer");
                Console.WriteLine($"{name}: exit {answer.Status}, {answer.Output.Length} bytes, {Stopwatch.GetElapsedTime(began).TotalMilliseconds:F0} ms");
                Equal(true, answer.Output.AsSpan().SequenceEqual(RecordingSample(name + ".json")));
                Equal(true, RecordingHeader.From(reader.ReadAsync(path, header: true, default).GetAwaiter().GetResult()) is not null);
            });
        }
        Console.WriteLine($"{passed} passed, {failed} failed");
        return failed == 0 && passed > 0 ? 0 : 1;
    }
}
