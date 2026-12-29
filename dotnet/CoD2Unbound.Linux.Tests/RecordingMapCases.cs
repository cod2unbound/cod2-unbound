using System.Text;
using CoD2Unbound.Core;

namespace CoD2Unbound.Linux.Tests;

internal static class RecordingMapCases
{
    internal static async Task RunAsync()
    {
        if (!OperatingSystem.IsLinux()) throw new PlatformNotSupportedException();
        var sandbox = Directory.CreateTempSubdirectory("launcher-recording-map-");
        try
        {
            string root = sandbox.FullName;
            string home = sandbox.CreateSubdirectory("game home").FullName;
            string data = sandbox.CreateSubdirectory("my copy").FullName;
            string main = Directory.CreateDirectory(Path.Join(data, "MaIn")).FullName;
            foreach (string name in new[] { "iw_01.iwd", "IW_15.IWD", "localized_english_iw00.iwd", "localized_french_iw00.iwd", ".hidden.iwd" })
                File.WriteAllText(Path.Join(main, name), name);

            var media = new LinuxMediaFiles(home);
            string demos = media.Folder(MediaKind.Demo);
            string demo = Path.Join(demos, "match.dm_1");
            // Core's synthetic Original 1.3 game state and two snapshots.
            byte[] recording = Convert.FromHexString(
                "0a0000002c000000000000005b15a9c71ef11432f03c821d7b54889d9d05f6e261801d2b3c9acdce3e9ec53c363c7cc05f55f507" +
                "0b000000090000000000000090245bf5070c0000001000000000000000866e350bcbcb0a014c53fd01ffffffffffffffff");
            File.WriteAllBytes(demo, recording);
            File.WriteAllText(Path.Join(home, "main/sent.iwd"), "sent");
            File.WriteAllText(Path.Join(home, "main/private.iwd"), "other");
            File.WriteAllText(Path.Join(home, "server-downloads.txt"), "cod2-unbound-downloads 1\n4 main/sent.iwd\n");

            string facts = Path.Join(root, "demofacts"), mapplan = Path.Join(root, "mapplan");
            foreach (string file in new[] { facts, mapplan })
            {
                File.WriteAllText(file, Path.GetFileName(file));
                File.SetUnixFileMode(file, UnixFileMode.UserRead | UnixFileMode.UserExecute);
            }
            int places = 0, drawings = 0;
            Child? wait = null;
            var reader = new LinuxRecordingReader(facts, spawn: info =>
            {
                Check(!info.UseShellExecute && info.Environment.Count == 0 &&
                    File.ReadAllText(info.FileName) == "demofacts" &&
                    File.ReadAllBytes(info.ArgumentList[^1]).SequenceEqual(recording), "pinned demo");
                if (info.ArgumentList.Count == 1) return new Child(Facts);
                if (info.ArgumentList[0] == "--header")
                    return new Child("""{"format":1,"readable":true,"stopped":"header","map":"mp_mill"}""");
                Check(info.ArgumentList.Count == 2 && info.ArgumentList[0] == "--places", "places switch");
                places++;
                return wait ?? new Child(Places);
            });
            var drawer = new LinuxRecordingReader(mapplan, spawn: info =>
            {
                Check(!info.UseShellExecute && info.Environment.Count == 0 &&
                    File.ReadAllText(info.FileName) == "mapplan" && info.ArgumentList[0] == "maps/mp/mp_mill.d3dbsp",
                    "map name and packaged tool");
                string[] files = [.. info.ArgumentList.Skip(1).Select(File.ReadAllText)];
                Check(files.SequenceEqual(["IW_15.IWD", drawings == 0 ? "iw_01.iwd" : "changed", "localized_english_iw00.iwd", "sent"]),
                    "archive precedence, language and ledger");
                drawings++;
                return new Child(Plan);
            });
            string current = data;
            using var session = new LinuxLibrarySession(media, new(media), new LinuxSettingsFolder(Path.Join(root, "state")),
                () => false, reader, dataPath: () => current, home: home, drawer: drawer);
            await session.RefreshAsync(MediaKind.Demo);
            await session.HeadersReady;
            session.Select("match.dm_1");
            await Refused(() => session.PrepareWatchAsync(milliseconds: 1));
            await session.OpenRecordingAsync();
            var parts = session.Recording!.Reading!.Facts!.Parts;
            Check(places == 0 && drawings == 0, "lazy helpers");
            Check(RecordingPlaces.Read(await session.ReadPlacesAsync(), parts) is { Length: 1 } all &&
                all[0].Players[1].Times.Single() == 0 && places == 1, "decoded places");
            Check((await session.PrepareWatchAsync(milliseconds: 700)) == (GameEdition.Original, "match"), "watch from map");
            await Refused(() => session.PrepareWatchAsync(milliseconds: -1));
            await Refused(() => session.PrepareWatchAsync(milliseconds: 1451));
            Check(await session.ReadMapPlanAsync("../mp_mill") is null &&
                await session.ReadMapPlanAsync("mp_other") is null && drawings == 0, "map belongs to recording");
            Check(await session.ReadMapPlanAsync("MP_Mill") is { Width: 1, Height: 1 } &&
                await session.ReadMapPlanAsync("mp_mill") is not null && drawings == 1, "case and cached plan");
            string cache = Path.Join(home, MapPlans.Folder);
            Check(Directory.GetFiles(cache, "*.json").Length == 1, "drawing kept in private home");
            File.WriteAllText(Path.Join(main, "iw_01.iwd"), "changed");
            Check(await session.ReadMapPlanAsync("mp_mill") is not null && drawings == 2, "changed archives");
            string alias = Path.Join(root, "alias");
            Directory.CreateSymbolicLink(alias, data);
            current = alias;
            Check(await session.ReadMapPlanAsync("mp_mill") is null, "data path link");
            current = "";
            Check(await session.ReadMapPlanAsync("mp_mill") is null, "missing data path");
            current = data;
            string link = Path.Join(main, "linked.iwd");
            File.CreateSymbolicLink(link, Path.Join(main, "iw_01.iwd"));
            Check(await session.ReadMapPlanAsync("mp_mill") is null && drawings == 2, "archive link");
            File.Delete(link);
            string plan = Directory.EnumerateFiles(cache).First();
            string partial = plan + ".part";
            File.CreateSymbolicLink(partial, demo);
            Check(await session.ReadMapPlanAsync("mp_mill") is not null && drawings == 3 &&
                File.ReadAllBytes(demo).SequenceEqual(recording), "unexpected cache entry disables writes");
            wait = new Child("", delayed: true);
            Task<RecordingAnswer?> pending = session.ReadPlacesAsync();
            session.CloseRecording();
            Check(await pending is null && wait.Stopped && places == 2, "closing cancels active places helper");
            await session.OpenRecordingAsync();
            File.AppendAllText(demo, "changed");
            Check(await session.ReadPlacesAsync() is null && places == 2, "stale recording rejected");
            await Refused(() => session.PrepareWatchAsync(milliseconds: 100));
        }
        finally { sandbox.Delete(true); }
        Console.WriteLine("PASS: Linux recording places, map plans, mixed-case archives, cache, cancellation and watch times");
    }

    private const string Facts = """
        {"format":1,"readable":true,"stopped":"end","edition":"original","version":"1.3","length":1450,
         "players":[{"id":1,"name":"Fixture"}],"parts":[{"map":"mp_mill","mode":"sd","server":"","start":0,"end":1450,
         "rounds":[],"kills":[],"killCams":[]}]}
        """;
    private const string Places = """
        {"format":1,"readable":true,"stopped":"end","parts":[{"start":0,"tracks":[{"player":1,"places":"AAAAAAA="}],
         "stays":[],"flights":[],"kills":[],"objectives":[],"planted":[],"killCams":[]}]}
        """;
    private const string Plan = """
        {"format":1,"left":0,"top":0,"unit":8,"width":1,"height":1,"low":0,"high":1,"levels":31,
         "kinds":["earth","grass","wood","stone","sand","snow","metal","water"],"ground":"AAI="}
        """;

    private sealed class Child : ILinuxChild
    {
        private readonly TaskCompletionSource<int> status = new(TaskCreationOptions.RunContinuationsAsynchronously);
        public GameProcessIdentity Identity => new(123, DateTimeOffset.UnixEpoch);
        public Task<int> Exited => status.Task;
        public Stream Input => Stream.Null;
        public Stream Error => Stream.Null;
        public Stream Output { get; }
        internal bool Stopped { get; private set; }

        internal Child(string json, bool delayed = false)
        {
            Output = new MemoryStream(Encoding.UTF8.GetBytes(json));
            if (!delayed) status.SetResult(0);
        }

        public void Kill() { Stopped = true; status.TrySetResult(137); }
        public void Dispose() => Output.Dispose();
    }

    private static async Task Refused(Func<Task> action)
    {
        try { await action(); }
        catch (IOException) { return; }
        throw new InvalidOperationException("Unexpected recording time accepted.");
    }

    private static void Check(bool success, string scenario)
    {
        if (!success) throw new InvalidOperationException(scenario);
    }
}
