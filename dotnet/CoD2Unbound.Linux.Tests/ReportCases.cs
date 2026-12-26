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
            report.Details.Contains("CoD2x 1.4.6.8 · Original 1.3", StringComparison.Ordinal), "Linux version and display details");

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
        }
        finally { sandbox.Delete(recursive: true); }
        Console.WriteLine("PASS Linux local problem report facts, preview, ZIP privacy and exclusive saving");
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
