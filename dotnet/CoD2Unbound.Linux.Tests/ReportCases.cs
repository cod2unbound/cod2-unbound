using System.IO.Compression;
using System.Runtime.InteropServices;
using System.Text;
using CoD2Unbound.Core;

namespace CoD2Unbound.Linux.Tests;

internal static class ReportCases
{
    internal static async Task RunAsync()
    {
        if (!OperatingSystem.IsLinux())
            throw new PlatformNotSupportedException();
        var now = new DateTimeOffset(2026, 12, 19, 14, 2, 0, TimeSpan.Zero);
        var settings = new GameSettings
        {
            Engine = GameEdition.Original, Resolution = "1280x720", Fullscreen = "windowed",
            Fps = 144, Advanced = "fixture-only", WindowsMonitor = "fixture-only"
        };
        var check = new GameFilesResult("/fixture-only/folder",
            [new("MAIN/IW_00.IWD", 123, now), new("main/fixture-only.iwd", 456, now)],
            ["main/iw_00.iwd", "main/fixture-only.iwd"], now);
        var report = LinuxProblemReport.Create("v0.7.0", settings, check, "AMD Radeon RX 6800 XT", new Version(6, 8, 1), Architecture.X64);
        Check(report.Facts[ReportFact.App] == "0.7.0 for Linux" && report.Facts[ReportFact.Window] == "1280 × 720 windowed" &&
            report.Facts[ReportFact.System] == "Linux 6.8.1 · x64" &&
            report.Facts[ReportFact.Graphics].Contains("AMD Radeon RX 6800 XT", StringComparison.Ordinal) &&
            report.Details.Contains("CoD2x " + Cod2xFiles.Version + " · Original 1.3", StringComparison.Ordinal), "Linux version and display details");

        var draft = report.Draft with
        {
            What = "Window closed on 192.0.2.7:28960", Before = "Opened /home/fixture-only/map",
            Place = ReportPlace.Game, Facts = report.Facts.Remove(ReportFact.Graphics).SetItem(ReportFact.System, "fixture-only")
        };
        var (preview, problems) = report.Preview(draft);
        Check(problems.IsEmpty && !preview.Written().Contains("192.0.2.7", StringComparison.Ordinal) &&
            !preview.Written().Contains("fixture-only", StringComparison.Ordinal) &&
            !preview.Facts.ContainsKey(ReportFact.Graphics) && preview.Facts[ReportFact.System] == report.Facts[ReportFact.System],
            "Core preview cleaning and fact selections");
        Check(report.Preview(report.Draft).Problems.ContainsKey(ReportWords.What), "empty written report");
        var reviewed = report.ReviewDescription(draft with
        {
            Expected = "Stay open\r\nContact person@example.invalid", Often = ReportOften.Sometimes
        });
        Check(reviewed.Text is { } copy && reviewed.Problems.IsEmpty &&
            copy.Contains("Where: In the game", StringComparison.Ordinal) &&
            copy.Contains("How often: Sometimes", StringComparison.Ordinal) &&
            copy.Contains("Stay open\nContact [e-mail address omitted]", StringComparison.Ordinal) &&
            copy.Contains(report.Facts[ReportFact.System], StringComparison.Ordinal) &&
            !copy.Contains("fixture-only", StringComparison.Ordinal) &&
            !copy.Contains("192.0.2.7", StringComparison.Ordinal) &&
            !copy.Contains("example.invalid", StringComparison.Ordinal) &&
            !copy.Contains("Radeon", StringComparison.Ordinal) && !copy.Contains("GitHub", StringComparison.Ordinal) &&
            report.ReviewDescription(reviewed.Clean).Text == copy, "only reviewed, selected text can be copied");
        var minimal = report.ReviewDescription(new() { What = "Window closed" });
        Check(minimal.Text == "What happened\nWindow closed", "optional description fields and facts can all be omitted");
        Check(report.ReviewDescription(report.Draft).Text is null, "empty descriptions cannot be copied");
        var longText = report.ReviewDescription(draft with { Expected = new string('a', PlayerReport.Limit(ReportWords.Expected) + 1) });
        Check(longText.Text is null && longText.Problems.ContainsKey(ReportWords.Expected), "overlong description blocked");
        var expanded = report.ReviewDescription(draft with { Before = string.Concat(Enumerable.Repeat("a@b.co ", 150)) });
        Check(expanded.Text is null && expanded.Problems.ContainsKey(ReportWords.Before), "recheck length after cleaning");
        var entries = Read(report.Gather(now));
        Check(entries.Count == 3 && entries.ContainsKey(ProblemReportWords.AboutName) &&
            entries["facts.txt"].Contains("main/iw_00.iwd  123 bytes · damaged", StringComparison.Ordinal) &&
            entries["facts.txt"].Contains("main/iw_15.iwd  missing", StringComparison.Ordinal) &&
            entries["settings/launcher.txt"].Contains("144 fps", StringComparison.Ordinal), "archive inventory and checked metadata");
        Check(entries.Values.All(text => !text.Contains("fixture-only", StringComparison.Ordinal) &&
            !text.Contains("Window closed", StringComparison.Ordinal) && !text.Contains("Windows", StringComparison.Ordinal)),
            "no game paths, custom names, private options, draft or Windows labels");

        var bad = LinuxProblemReport.Create("fixture-only", settings with
        {
            Fullscreen = "fixture-only", Resolution = "fixture-only", Fps = -1
        }, adapter: "fixture-only", kernel: new Version(6, 8), architecture: Architecture.X64);
        Check(!bad.Details.Contains("fixture-only", StringComparison.Ordinal) &&
            Read(bad.Gather(now))["facts.txt"].Contains("No game file check result", StringComparison.Ordinal),
            "unsupported facts and incomplete setup");

        var sandbox = Directory.CreateTempSubdirectory("launcher-report-");
        try
        {
            string target = Path.Join(sandbox.FullName, ProblemReportWords.FileName(ProblemReportWords.Stamp(now)));
            int size = await report.SaveAsync(target, now);
            byte[] saved = File.ReadAllBytes(target);
            Check(saved.Length == size && Read(saved)["facts.txt"] == entries["facts.txt"] &&
                File.GetUnixFileMode(target) == (UnixFileMode.UserRead | UnixFileMode.UserWrite), "owner-only verified ZIP");
            await Refused(() => bad.SaveAsync(target, now));
            Check(File.ReadAllBytes(target).SequenceEqual(saved), "existing file preserved");
            string link = Path.Join(sandbox.FullName, "link");
            Directory.CreateSymbolicLink(link, sandbox.FullName);
            await Refused(() => report.SaveAsync(Path.Join(link, "other.zip"), now));
            try
            {
                await report.SaveAsync(Path.Join(sandbox.FullName, "canceled.zip"), now, new CancellationToken(canceled: true));
                throw new InvalidOperationException("Canceled report was written");
            }
            catch (OperationCanceledException) { }
            Check(Directory.EnumerateFiles(sandbox.FullName).Single() == target, "cancellation and failure cleanup");
            await LastMinuteAsync(sandbox.FullName, now);
        }
        finally { sandbox.Delete(recursive: true); }
        Console.WriteLine("PASS Linux local problem report facts, preview, ZIP privacy and exclusive saving");
    }

    [DllImport("libc", EntryPoint = "link")]
    private static extern int HardLink(string source, string destination);

    private static async Task LastMinuteAsync(string sandbox, DateTimeOffset now)
    {
        const string header = "The last minute of the game, form 1\nedition original\nstarted 2026-12-19 14:02:00 UTC\n";
        const string error = header + "state active since 0.042\nlast frame 5.000\n" +
            "0.001 state loading\n0.002 map load\n0.003 download web\n0.004 download end bytes=5 of=5\n" +
            "0.042 state active load=40\n1.000 slow-frames count=1 longest=100 window=shown\n" +
            "2.000 players joined=1 left=0 now=1\n" +
            "5.000 connection seconds=4.958 snapshots=90 rate=18.2 late=2 dropped=0 clock=-5 ping=20 players=1\n" +
            "5.000 error drop reason=server-silent\n";
        string crash = header.Replace("original", "cod2x", StringComparison.Ordinal) + "crash\n";
        string freeze = header + "last frame 1.000\n1.000 state playing-recording\nfreeze\n";
        Check(LinuxLastMinute.MatchesForm(freeze), "freeze without state summary");
        string full = header + string.Concat(Enumerable.Repeat("0.001 map load\n", 256));
        Check(LinuxLastMinute.MatchesForm(full + "crash\n") &&
            !LinuxLastMinute.MatchesForm(full + "0.002 map load\ncrash\n"), "native ring capacity");
        foreach (string malformed in new[]
        {
            crash[..^1], crash.Replace("12-19", "02-31"), crash.Replace("form 1", "form 2"),
            error.Replace("server-silent", "fixture-only"), error.Replace("ping=20", "ping=20 fixture-only"),
            error.Replace("since 0.042", "since 0.04"), error.Replace("clock=-5", "clock=2147483648"),
            error.Replace("load=40", "load=+40"), error.Replace("players=1", "players=1/fixture-only"),
            error.Replace("last frame", "last frame 1.000\nlast frame"), error.Replace("window=shown", "window=hidden\0"),
            header + "0.000 map load\n", header + "0.000 error server reason=other\nfixture-only\n"
        })
            Check(!LinuxLastMinute.MatchesForm(malformed), "strict last-minute form");

        string home = Path.Join(sandbox, "fixture-only"), logs = Path.Join(home, "logs");
        string Slot(int n) => Path.Join(logs, $"last-minute-{n}.log");
        Directory.CreateDirectory(logs);
        File.WriteAllText(Slot(1), error);
        File.WriteAllText(Slot(2), error.Replace("0.002 map load", "0.002 map load\nfixture-only"));
        File.CreateSymbolicLink(Slot(3), Slot(1));
        File.WriteAllText(Slot(4), crash + new string('x', 50000));
        File.WriteAllText(Slot(5), crash);
        File.WriteAllText(Slot(6), freeze);
        File.WriteAllText(Path.Join(logs, "game.log"), error);
        var report = LinuxProblemReport.Create("0.7.0", new GameSettings(), home: home);
        Check(Read(report.Gather(now)).Count == 3, "no diagnostics in preview");
        async Task<Dictionary<string, string>> Save(string name)
        {
            string target = Path.Join(sandbox, name);
            await report.SaveAsync(target, now);
            return Read(File.ReadAllBytes(target));
        }
        var entries = await Save("minutes.zip");
        const string prefix = "logs/last-minute/last-minute-";
        Check(entries.Count == 5 && entries[prefix + "1.log"] == error && entries[prefix + "5.log"] == crash &&
            entries[ProblemReportWords.AboutName].Contains("2 of up to 5", StringComparison.Ordinal) &&
            entries.Values.All(text => !text.Contains("fixture-only", StringComparison.Ordinal)),
            "save includes only complete, bounded form-1 files from slots 1 to 5");
        Check(HardLink(Slot(1), Path.Join(sandbox, "copy")) == 0, "synthetic hard link");
        File.WriteAllText(Slot(5), freeze);
        entries = await Save("changed.zip");
        Check(entries.Count == 4 && entries[prefix + "5.log"] == freeze, "fresh save excludes linked files");
        string moved = Path.Join(sandbox, "moved");
        Directory.Move(logs, moved);
        Directory.CreateSymbolicLink(logs, moved);
        Check((await Save("linked.zip")).Count == 3, "no linked logs folder");
        Console.WriteLine("PASS Linux opt-in last-minute diagnostics, strict format, size and link checks");
    }

    private static Dictionary<string, string> Read(byte[] data)
    {
        using var zip = new ZipArchive(new MemoryStream(data), ZipArchiveMode.Read);
        return zip.Entries.ToDictionary(entry => entry.FullName, entry =>
        {
            using var reader = new StreamReader(entry.Open(), Encoding.UTF8);
            return reader.ReadToEnd();
        }, StringComparer.Ordinal);
    }

    private static async Task Refused(Func<Task> action)
    {
        try { await action(); }
        catch (IOException) { return; }
        throw new InvalidOperationException("Expected a report save refusal");
    }

    private static void Check(bool success, string scenario)
    {
        if (!success) throw new InvalidOperationException($"Linux problem report failed for {scenario}");
    }
}
