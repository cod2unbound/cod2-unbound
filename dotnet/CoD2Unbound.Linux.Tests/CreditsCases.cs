using System.Text;
using CoD2Unbound.Core;

namespace CoD2Unbound.Linux.Tests;

internal static class CreditsCases
{
    internal static Task RunAsync()
    {
        var entries = LinuxCredits.Entries;
        Check(entries.Select(item => item.Name).Distinct().Count() == entries.Length, "distinct components");
        var texts = new Dictionary<string, byte[]>();
        var credits = new LinuxCredits(name => texts.TryGetValue(name, out var value) ? new MemoryStream(value) : null);
        for (int i = 0; i < entries.Length; i++)
        {
            Check(!credits.Read(i).Complete, "missing notice");
            foreach (string key in entries[i].Resources)
                texts.Add("Credits." + key + ".txt", Encoding.UTF8.GetBytes($"\ufeff{key}\r\n© test"));
            var document = credits.Read(i);
            Check(document.Complete && document.Entry == entries[i] &&
                document.Text == string.Join("\n\n", entries[i].Resources.Select(key => key + "\n© test")),
                "complete notices retain order and Unicode");
        }
        int runtime = entries.IndexOf(entries.Single(item => item.Name == ".NET"));
        texts["Credits.dotnet-third-party.txt"] = [0xff];
        Check(credits.Read(runtime) is { Complete: false, Text: "dotnet\n© test" }, "partial notice remains visible");
        foreach (var invalid in new byte[][] { [], [0], [0xfe], new byte[512 * 1024 + 1] })
        {
            texts["Credits.unbound.txt"] = invalid;
            Check(credits.Read(0) is { Complete: false, Text.Length: 0 }, "invalid text rejected");
        }
        Check(LinuxCredits.Notes(new(), new()).IsEmpty, "no invented release history");
        var library = new LauncherLibrary
        {
            Releases = [new("2", "unused", [new("New", "Full notes", "Saved")]), new("1", null, []),
                new("2", null, [new("New", "Duplicate", "")])]
        };
        var state = new LauncherUpdateState(AvailableVersion: "3", Notes: [new("Fixed", "Local update", "")]);
        var notes = LinuxCredits.Notes(state, library);
        Check(notes is [{ Version: "3" }, { Version: "2", Link: null }], "saved versions only, without action links");
        Check(LinuxCredits.Notes(state with { AvailableVersion = "2" }, library).Single().Notes.Single().Title == "Full notes",
            "prefer complete saved text");
        Console.WriteLine("PASS: Linux credits, missing and malformed resources, multi-part notices and offline release history");
        return Task.CompletedTask;
    }

    private static void Check(bool success, string scenario)
    {
        if (!success) throw new InvalidOperationException($"Linux credits failed for {scenario}");
    }
}
