using CoD2Unbound.Core;

namespace CoD2Unbound.Linux.Tests;

internal static class MatchHistoryCases
{
    internal static async Task RunAsync()
    {
        if (!OperatingSystem.IsLinux()) throw new PlatformNotSupportedException();
        var sandbox = Directory.CreateTempSubdirectory("launcher-matches-");
        try
        {
            var home = new LinuxSettingsFolder(Path.Join(sandbox.FullName, "home"), allowNestedWrites: true);
            bool enabled = false, running = false;
            var history = new LinuxMatchHistory(home, () => enabled, () => running);
            var empty = await history.ReviewAsync();
            Check(empty.State == MatchLibraryState.Off && !await history.DeleteAsync(empty, confirmed: true) &&
                !Directory.Exists(home.Root), "no history leaves the home absent");

            const string match = """
                {"schemaVersion":1,"map":"mp_toujane","mode":"sd","durationSeconds":90,"endedAt":"2026-12-19T14:02:00Z","endReason":"","serverAddress":"","ruleHints":{},"frameCount":0,"capSampleFrames":0,"capFPS":0,"pingSamples":0,"snapshotsReceived":0,"packetsReceived":0,"packetsLost":0}
                """;
            string first = match + "\n";
            string second = first.Replace("toujane", "fixture", StringComparison.Ordinal);
            string stats = Directory.CreateDirectory(Path.Join(home.Root, "main", "stats")).FullName;
            string path = Path.Join(stats, "matches.jsonl");
            string sibling = Path.Join(stats, "matches.backup");
            File.WriteAllText(sibling, "leave this alone");
            File.WriteAllText(path, first + second + "{");
            var review = await history.ReviewAsync();
            Check(review.State == MatchLibraryState.OffWithHistory && review.Matches.Length == 2 &&
                review.Matches[0].Map == "mp_fixture" && review.CanDelete(false), "review even after recording is disabled");
            Check(!await history.DeleteAsync(review, confirmed: false) && File.Exists(path), "declined confirmation");
            await Refused(() => history.DeleteAsync(review with { }, confirmed: true));
            var newer = await history.ReviewAsync();
            await Refused(() => history.DeleteAsync(review, confirmed: true));

            running = true;
            await Refused(() => history.DeleteAsync(newer, confirmed: true));
            running = false;
            enabled = true;
            review = await history.ReviewAsync();
            Check(review.State == MatchLibraryState.Ready, "recording enabled");
            Task<bool> waiting;
            await using (await LinuxGameSession.OpenLeaseAsync(home.Root, ".launcher-start.lock", default))
            {
                waiting = history.DeleteAsync(review, confirmed: true);
                Check(!waiting.IsCompleted, "serialize with launch");
                running = true;
            }
            await Refused(() => waiting);
            running = false;
            Check(File.ReadAllText(path) == first + second + "{", "launch during confirmation");

            File.WriteAllText(path, first);
            review = await history.ReviewAsync();
            await using (await LinuxGameSession.OpenLeaseAsync(home.Root, "main/stats/.matches.lock", default))
            {
                waiting = history.DeleteAsync(review, confirmed: true);
                Check(!waiting.IsCompleted, "serialize with native match writer");
                File.Move(path, Path.Join(sandbox.FullName, "earlier"));
                File.WriteAllText(path, first);
            }
            await Refused(() => waiting);
            Check(File.ReadAllText(path) == first, "replacement with identical data");
            review = await history.ReviewAsync();
            File.AppendAllText(path, second);
            await Refused(() => history.DeleteAsync(review, confirmed: true));
            Check(File.ReadAllText(path) == first + second, "new match after review");

            string outside = Path.Join(sandbox.FullName, "outside");
            review = await history.ReviewAsync();
            File.Move(path, outside);
            File.CreateSymbolicLink(path, outside);
            await Refused(() => history.DeleteAsync(review, confirmed: true));
            Check((await history.ReviewAsync()).State == MatchLibraryState.Unavailable &&
                File.ReadAllText(outside) == first + second, "refuse linked history");
            File.Move(path, Path.Join(sandbox.FullName, "file-link"));
            File.Move(outside, path);
            review = await history.ReviewAsync();
            Directory.Move(stats, outside);
            Directory.CreateSymbolicLink(stats, outside);
            await Refused(() => history.DeleteAsync(review, confirmed: true));
            Check(File.Exists(Path.Join(outside, "matches.jsonl")), "refuse linked ancestor");
            Directory.Move(stats, Path.Join(sandbox.FullName, "folder-link"));
            Directory.Move(outside, stats);

            enabled = false;
            review = await history.ReviewAsync();
            Check(await history.DeleteAsync(review, confirmed: true), "confirmed deletion");
            Check(!File.Exists(path) && File.ReadAllText(sibling) == "leave this alone" &&
                File.Exists(Path.Join(stats, ".matches.lock")) && !Directory.EnumerateFiles(stats, ".delete-*").Any(),
                "delete only the reviewed history");
            Check((await history.ReviewAsync()).State == MatchLibraryState.Off, "no change to recording setting");
            enabled = true;
            Check((await history.ReviewAsync()).State == MatchLibraryState.Empty, "empty history");
        }
        finally { sandbox.Delete(recursive: true); }
        Console.WriteLine("PASS Linux match history review, confirmation, launch and writer exclusion, stale and linked paths");
    }

    private static async Task Refused(Func<Task> action)
    {
        try { await action(); }
        catch (IOException) { return; }
        throw new InvalidOperationException("Expected history deletion to be refused.");
    }

    private static void Check(bool success, string reason)
    {
        if (!success) throw new InvalidOperationException(reason);
    }
}
