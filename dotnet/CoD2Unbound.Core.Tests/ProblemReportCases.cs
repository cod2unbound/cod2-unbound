using System.Collections.Immutable;
using System.Text.Json;

namespace CoD2Unbound.Core.Tests;

internal static partial class Program
{
    private static void ProblemReportCases()
    {
        const ProblemReportPlatform mac = ProblemReportPlatform.Mac, windows = ProblemReportPlatform.Windows;
        using var fixture = Fixtures("problem-report");
        var reference = fixture.RootElement;
        string release = reference.String("release")!, system = reference.String("system")!;

        Check("The problem report's words match the Swift reference", () =>
        {
            var words = reference.GetProperty("words");
            var ours = new Dictionary<string, string>
            {
                ["action"] = ProblemReportWords.Action, ["title"] = ProblemReportWords.Title, ["message"] = ProblemReportWords.Message,
                ["inTitle"] = ProblemReportWords.InTitle, ["outTitle"] = ProblemReportWords.OutTitle, ["save"] = ProblemReportWords.Save,
                ["staysIn"] = ProblemReportWords.StaysIn, ["savingTitle"] = ProblemReportWords.SavingTitle, ["savingMessage"] = ProblemReportWords.SavingMessage,
                ["savedTitle"] = ProblemReportWords.SavedTitle, ["show"] = ProblemReportWords.Show(mac), ["done"] = ProblemReportWords.Done,
                ["failedTitle"] = ProblemReportWords.FailedTitle, ["tryAgain"] = ProblemReportWords.TryAgain, ["checkFailed"] = ProblemReportWords.CheckFailed,
                ["rowTitle"] = ProblemReportWords.RowTitle, ["rowDetail"] = ProblemReportWords.RowDetail, ["aboutName"] = ProblemReportWords.AboutName
            };
            Sequence(words.EnumerateObject().Select(word => word.Name).Order(StringComparer.Ordinal), ours.Keys.Order(StringComparer.Ordinal));
            foreach (var word in words.EnumerateObject())
                Equal(word.Value.GetString(), ours[word.Name]);
        });

        Check("The problem report's rows and steps match the Swift reference", () =>
        {
            Sequence(Rows("inRows"), ProblemReportWords.InRows(mac, release, system));
            Sequence(Rows("outRows"), ProblemReportWords.OutRows(mac));
            Sequence(reference.GetProperty("steps").EnumerateArray().Select(step => step.GetString()!),
                Enumerable.Range(0, ProblemReportWords.Steps.Length).Select(ProblemReportWords.Step));

            IEnumerable<ProblemReportRow> Rows(string name) =>
                reference.GetProperty(name).EnumerateArray().Select(row => new ProblemReportRow(row[0].GetString()!, row[1].GetString()!));
        });

        Check("The saved line, the failure reasons and the file name match the Swift reference", () =>
        {
            foreach (var row in reference.GetProperty("saved").EnumerateArray())
                Equal(row.String("text"), ProblemReportWords.Saved(row.String("folder"), row.String("size")!));
            foreach (var row in reference.GetProperty("noSpace").EnumerateArray())
                Equal(row.String("text"), ProblemReportWords.NoSpace(mac, row.String("volume")!, row.GetProperty("bytes").GetInt64()));
            var refused = reference.GetProperty("cannotWrite");
            Equal(refused.String("text"), ProblemReportWords.CannotWrite(refused.String("folder")!));
            foreach (var row in reference.GetProperty("stamps").EnumerateArray())
                Equal(row.String("stamp"), ProblemReportWords.Stamp(DateTimeOffset.FromUnixTimeSeconds(row.GetProperty("seconds").GetInt64())));
            Equal(reference.String("fileName"), ProblemReportWords.FileName("2026-12-19 14.02"));
        });

        foreach (var row in reference.GetProperty("abouts").EnumerateArray())
            Check("about-this-report.txt matches the Swift reference", () =>
            {
                int[] counts = [.. row.GetProperty("blanked").EnumerateArray().Select(count => count.GetInt32())];
                var contents = new ProblemReportContents(new(counts[0], counts[1], counts[2], counts[3], counts[4]), List("files"))
                {
                    Shortened = List("shortened"), Unread = List("unread"), Withheld = List("withheld")
                };
                Equal(row.String("text"), ProblemReportWords.About(mac, row.String("stamp")!, row.String("release")!, row.String("system")!, contents));

                ImmutableArray<string> List(string name) => [.. row.GetProperty(name).EnumerateArray().Select(file => file.GetString()!)];
            });

        Check("The problem report says what Windows has where the platforms differ", () =>
        {
            var goesIn = ProblemReportWords.InRows(windows, "CoD2 Unbound 0.5.2", "Windows 11 24H2");
            Equal("The game’s last 10 sessions, what led up to its last 5 errors, crashes or freezes, your hosted servers’ last sessions, crash reports and the launcher’s update logs.", goesIn[0].Detail);
            Equal("Direct3D 9 or DirectX 7, your graphics adapters and display, and the game’s last graphics start record.", goesIn[2].Detail);
            Equal("CoD2 Unbound 0.5.2, both game versions and your Windows version.", goesIn[4].Detail);
            Equal("Your Windows user name in folder paths, and your name in the game, are blanked.", ProblemReportWords.OutRows(windows)[2].Detail);
            Equal("Show in Folder", ProblemReportWords.Show(windows));
            Equal("There isn’t enough space on drive C:. Free up 2 MB, or choose another place.", ProblemReportWords.NoSpace(windows, "drive C:", 1_800_000));
            string about = ProblemReportWords.About(windows, "2026-12-19 14.02", "CoD2 Unbound 0.5.2", "", new(new(), ["facts.txt"]));
            Equal(false, about.Contains("Mac", StringComparison.Ordinal));
        });
    }
}
