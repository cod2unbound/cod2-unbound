namespace CoD2Unbound.Core.Tests;

internal static partial class Program
{
    private static void SetupCases()
    {
        using var fixture = Fixtures("setup");
        foreach (var row in fixture.RootElement.GetProperty("cases").EnumerateArray())
        {
            Check("setup archive acceptance", () =>
            {
                var files = new ArchiveFiles();
                var indices = row.GetProperty("indices").EnumerateArray().Select(value => value.GetInt32()).ToArray();
                foreach (int index in indices)
                    files.Present.Add(("root", FormattableString.Invariant($"main/iw_{index:D2}.iwd")));
                var result = GameArchives.Survey(files, "root");
                Equal(row.GetProperty("accepted").GetBoolean(), result.IsComplete);
                Equal(indices.Length, result.Found);
            });
        }

        foreach (var row in fixture.RootElement.GetProperty("rememberedSteam").EnumerateArray())
        {
            int count = row.GetProperty("count").GetInt32();
            bool complete = row.GetProperty("setupComplete").GetBoolean();
            Check($"Steam marker with {count} archives (setup completed: {complete})", () =>
            {
                var files = new ArchiveFiles();
                foreach (string archive in GameArchives.Required.Take(count))
                    files.Present.Add(("root", archive));
                var choice = complete ? SetupDiscovery.InspectRemembered(files, "root", _ => true) : SetupDiscovery.Inspect(files, "root", _ => true);
                Equal(row.GetProperty("accepted").GetBoolean(), choice.State == SetupDataState.Found);
            });
        }

        foreach (var row in fixture.RootElement.GetProperty("steamNotes").EnumerateArray())
            Check($"The download tool's record: {row.GetProperty("name").GetString()}", () =>
                Equal(row.GetProperty("finished").GetBoolean(), SteamToolNotes.RecordFinished(row.GetProperty("record").GetBytesFromBase64(),
                    [.. row.GetProperty("names").EnumerateArray().Select(name => name.GetString()!)])));

        Check("A finished game is taken with the download tool's folder still in it, an unfinished one is not", () =>
        {
            string game = Directory.CreateTempSubdirectory("cod2-steam-notes-").FullName;
            try
            {
                string notes = Path.Combine(game, SteamToolNotes.Folder), record = Path.Combine(notes, "depot.config");
                var finished = fixture.RootElement.GetProperty("steamNotes").EnumerateArray().First(row => row.GetProperty("finished").GetBoolean());
                var working = fixture.RootElement.GetProperty("steamNotes").EnumerateArray()
                    .First(row => row.GetProperty("name").GetString() == "one part under way");
                Directory.CreateDirectory(notes);
                Directory.CreateDirectory(Path.Combine(game, "main"));
                foreach (string archive in GameArchives.Required.Append("main/localized_english_iw00.iwd"))
                    File.WriteAllBytes(Path.Combine(game, archive), []);
                foreach (var name in finished.GetProperty("names").EnumerateArray())
                    File.WriteAllBytes(Path.Combine(notes, name.GetString()!), []);
                File.Delete(record);
                Equal(false, SteamToolNotes.Finished(game));
                File.WriteAllBytes(record, working.GetProperty("record").GetBytesFromBase64());
                Equal(false, SteamToolNotes.Finished(game));
                File.WriteAllBytes(record, finished.GetProperty("record").GetBytesFromBase64());
                Equal(true, SteamToolNotes.Finished(game));
                File.Delete(Path.Combine(game, "main/localized_english_iw00.iwd"));
                Equal(false, SteamToolNotes.Finished(game));
                File.WriteAllBytes(Path.Combine(game, "main/localized_english_iw00.iwd"), []);
                File.Delete(Path.Combine(game, GameArchives.Required[7]));
                Equal(false, SteamToolNotes.Finished(game));
            }
            finally
            {
                Directory.Delete(game, recursive: true);
            }
        });

        Check("data preflight checks all sixteen readable archives and preserves a working selection", () =>
        {
            var files = new ArchiveFiles();
            var saved = "d:/archive";
            var discovered = "c:/games";
            for (int i = 0; i < 16; i++)
                files.Present.Add((discovered, FormattableString.Invariant($"main/iw_{i:D2}.iwd")));
            files.Present.Add((saved, "main/iw_00.iwd"));
            var partial = GameArchives.Survey(files, saved);
            Equal(1, partial.Found);
            Equal("main/iw_01.iwd", partial.Missing[0]);
            Equal(15, partial.Missing.Length);
            Equal(discovered, GameArchives.RecoverSelection(files, saved, [discovered]));
            Equal(discovered, GameArchives.RecoverSelection(files, discovered, [saved]));
            Equal(null, GameArchives.RecoverSelection(files, saved, []));
            Equal(true, GameArchives.Survey(files, discovered).IsComplete);
        });
    }

    private sealed class ArchiveFiles : IGameFiles
    {
        public HashSet<(string Root, string Path)> Present { get; } = [];
        public bool IsRegularFile(string root, string relativePath) => Present.Contains((root, relativePath));
    }
}
