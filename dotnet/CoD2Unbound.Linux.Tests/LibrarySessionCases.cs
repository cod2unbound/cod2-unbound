using CoD2Unbound.Core;

namespace CoD2Unbound.Linux.Tests;

internal static class LibrarySessionCases
{
    internal static async Task RunAsync()
    {
        if (!OperatingSystem.IsLinux())
            throw new PlatformNotSupportedException();
        var sandbox = Directory.CreateTempSubdirectory("launcher-library-session-");
        try
        {
            string home = sandbox.FullName;
            var files = new LinuxMediaFiles(home);
            var records = new LinuxSettingsFolder(Path.Join(home, "state"));
            var reader = new Reader();
            bool running = false;
            using var session = new LinuxLibrarySession(files, new(files), records, () => running, reader, TimeZoneInfo.Utc);
            string demos = files.Folder(MediaKind.Demo);
            var stamp = new DateTime(2026, 12, 19, 14, 2, 0, DateTimeKind.Utc);
            void Write(string name, byte[] bytes, int minutes)
            {
                string path = Path.Join(demos, name);
                File.WriteAllBytes(path, bytes);
                File.SetLastWriteTimeUtc(path, stamp.AddMinutes(minutes));
            }

            // The synthetic compressed game state and two snapshots from Core.Tests/ActivationCases.
            Write("Café.dm_1", Convert.FromHexString(
                "0a0000002c000000000000005b15a9c71ef11432f03c821d7b54889d9d05f6e261801d2b3c9acdce3e9ec53c363c7cc05f55f507" +
                "0b000000090000000000000090245bf5070c0000001000000000000000866e350bcbcb0a014c53fd01ffffffffffffffff"), 1);
            Write("other.dm_1", [1], 0);
            Write("broken.dm_1", [2], 0);
            await session.RefreshAsync(MediaKind.Demo);
            await session.HeadersReady;
            Check(session.Rows.Select(row => row.Name).SequenceEqual(["Café.dm_1", "broken.dm_1", "other.dm_1"]),
                "newest first with ordinal tie-break");
            Check(session.Rows[0].DemoDetail == "Toujane · Search & Destroy · Fixture" &&
                session.Rows[1].DemoDetail == "Recorded match", "header and fallback");
            await session.FilterAsync(" CAFE ");
            Check(session.Rows.Single().Name == "Café.dm_1", "portable filename search");
            session.Select("Café.dm_1");
            Check(await session.PreviewDurationAsync() == TimeSpan.FromMilliseconds(1450), "snapshot duration");
            var watch = await session.PrepareWatchAsync();
            Check(watch == (GameEdition.Original, "Café"), "edition from the file and original name for temporary playback");
            running = true;
            Check(!session.CanWatch, "playing blocks another game");
            running = false;
            await session.OpenRecordingAsync();
            Check(session.Recording is { State: RecordingState.Facts, Page: { HasRounds: true, KillCount: 0 } } &&
                session.Recording.Page.Parts[0].Rounds[0].Start == 200, "recording facts and seek time");
            Check(session.Recording is { Reading: { } reading, Page: { } page } &&
                RecordingExport.Json(reading, page, "Café.dm_1").Contains("mp_toujane", StringComparison.Ordinal),
                "statistics export uses the opened recording");
            await session.RefreshAsync(MediaKind.Demo);
            await session.HeadersReady;
            Check(reader.Headers == 3 && session.Recording?.Page is not null, "search does not evict headers or change selection");
            session.CloseRecording();

            reader.Wait = true;
            Task delayed = session.OpenRecordingAsync();
            Check(session.Recording is { State: RecordingState.Loading, Reading: null }, "no stale export while reading");
            session.Select(null);
            await delayed;
            Check(reader.Stopped && session.Recording is null, "leaving details cancels the read");
            reader.Wait = false;
            await session.FilterAsync("");
            session.Select("broken.dm_1");
            await session.OpenRecordingAsync();
            Check(session.Recording?.Notice == RecordingPage.CannotBeRead && session.CanWatch, "unreadable details");
            session.Select("other.dm_1");
            await session.OpenRecordingAsync();
            Check(session.Recording?.State == RecordingState.OtherVersion && !session.CanWatch, "unsupported version");

            session.Select("Café.dm_1");
            await session.RenameSelectedAsync("first-round");
            await session.HeadersReady;
            Check(session.Selected?.Name == "first-round.dm_1", "follow rename");
            await session.RecycleSelectedAsync();
            await session.HeadersReady;
            Check(session.CanUndo && session.Selected is null, "undo available");
            await session.UndoAsync();
            await session.HeadersReady;
            Check(session.Selected?.Name == "first-round.dm_1" && !session.CanUndo, "restore selection");

            string shots = files.Folder(MediaKind.Screenshot);
            File.WriteAllBytes(Path.Join(shots, "mp_toujane.TGA"), [0,0,2,0,0,0,0,0,0,0,0,0,1,0,1,0,24,0,5,4,3]);
            File.WriteAllBytes(Path.Join(shots, "fixture.jpg"), [42]);
            await session.RefreshAsync(MediaKind.Screenshot);
            Check(session.Selected is null && session.Search == "" && !session.CanWatch, "section change clears selection");
            session.Select(session.Rows[0].Name);
            Check(!session.StepScreenshot(-1) && session.StepScreenshot(1) && !session.StepScreenshot(1), "gallery bounds");
            Check(session.Rows.Single(row => row.Name == "mp_toujane.TGA").ScreenshotTitle == "Toujane", "map title");
            int pixel = await session.ReadScreenshotAsync("mp_toujane.TGA", image => (int)image.Bgra[0], (_, _) => -1);
            int codec = await session.ReadScreenshotAsync("fixture.jpg", _ => -1, (stream, size) => stream.ReadByte() + size, 900);
            Check(pixel == 5 && codec == 942, "Core TGA and host image decoder");
            CheckScreenshotBounds();
            CheckMatches(home);
        }
        finally { sandbox.Delete(recursive: true); }
        Console.WriteLine("PASS Linux Library ordering, search, headers, recording details, watch, gallery and match history");
    }

    private static void CheckScreenshotBounds()
    {
        const int original = LinuxScreenshot.Original;
        Check(LinuxScreenshot.Fit(16, 9, original, original) == (16, 9) &&
            LinuxScreenshot.Fit(3840, 2160, original, original) == (3840, 2160) &&
            LinuxScreenshot.Fit(9000, 1000, original, original) == (9000, 1000),
            "image copy preserves native dimensions without resampling");
        Check(LinuxScreenshot.Fit(3840, 2160, 96, 96) == (96, 54) &&
            LinuxScreenshot.Fit(1080, 1920, 320, 160) == (90, 160) &&
            LinuxScreenshot.Fit(1, 2000, 96, 96) == (1, 96) &&
            LinuxScreenshot.Fit(1, 1, 96, 96) == (1, 1), "thumbnail bounds and aspect");
        Check(LinuxScreenshot.Fit(8192, 4096, 96, 96) == (96, 48) &&
            LinuxScreenshot.Fit(8192, 4097, original, original) == (0, 0) &&
            LinuxScreenshot.Fit(int.MaxValue, 2, 96, 96) == (0, 0) &&
            LinuxScreenshot.Fit(1, 0, 96, 96) == (0, 0), "invalid or excessive pixel counts rejected");
        Check(LinuxScreenshot.Codec(Convert.FromHexString("89504E470D0A1A0A0000000D49484452")) == "png" &&
            LinuxScreenshot.Codec([255, 216, 255, 224]) == "jpeg", "specific raster codecs");
        foreach (byte[] bytes in new byte[][] { [], [255, 216], "<svg/>"u8.ToArray(), "GIF89a"u8.ToArray() })
        {
            try { LinuxScreenshot.Codec(bytes); }
            catch (IOException) { continue; }
            throw new InvalidOperationException("Unexpected file accepted as a screenshot.");
        }
    }

    private static void CheckMatches(string home)
    {
        Check(LinuxLibrarySession.ReadMatches(home, false).State == MatchLibraryState.Off, "no matches");
        string folder = Directory.CreateDirectory(Path.Join(home, "main/stats")).FullName;
        const string row = """
            {"schemaVersion":1,"map":"mp_toujane","mode":"sd","durationSeconds":90,"endedAt":"2026-12-19T14:02:00Z","endReason":"","serverAddress":"","ruleHints":{},"frameCount":0,"capSampleFrames":0,"capFPS":0,"pingSamples":0,"snapshotsReceived":0,"packetsReceived":0,"packetsLost":0}
            """;
        File.WriteAllText(Path.Join(folder, "matches.jsonl"), row + "\n" + row.Replace("toujane", "harbor", StringComparison.Ordinal) + "\n{");
        var history = LinuxLibrarySession.ReadMatches(home, false);
        Check(history.State == MatchLibraryState.OffWithHistory && history.Matches.Length == 2 &&
            history.Matches[0].Map == "mp_harbor", "recent first, incomplete final row ignored");
    }

    private sealed class Reader : IRecordingReader
    {
        public bool Available => true;
        internal int Headers { get; private set; }
        internal bool Wait { get; set; }
        internal bool Stopped { get; private set; }

        public Task<RecordingAnswer?> ReadPlacesAsync(string recording, CancellationToken cancellationToken) =>
            Task.FromResult<RecordingAnswer?>(null);

        public async Task<RecordingAnswer?> ReadAsync(string recording, bool header, CancellationToken cancellationToken)
        {
            if (header)
                Headers++;
            if (recording.EndsWith("broken.dm_1", StringComparison.Ordinal))
                return new([], 1);
            if (recording.EndsWith("other.dm_1", StringComparison.Ordinal))
                return new("""{"format":1,"readable":false,"stopped":"otherVersion","version":"1.0"}"""u8.ToArray(), 1);
            if (header)
                return new("""{"format":1,"readable":true,"stopped":"header","map":"mp_toujane","mode":"sd","server":"^1Fixture"}"""u8.ToArray(), 0);
            if (Wait)
            {
                try { await Task.Delay(Timeout.InfiniteTimeSpan, cancellationToken); }
                finally { Stopped = true; }
            }
            return new("""
                {"format":1,"readable":true,"stopped":"end","edition":"original","version":"1.3","length":1450,
                 "players":[],"parts":[{"map":"mp_toujane","mode":"sd","server":"Fixture","start":0,"end":1450,
                 "rounds":[{"number":1,"start":200,"until":1450}],"kills":[],"killCams":[]}]}
                """u8.ToArray(), 0);
        }
    }

    private static void Check(bool success, string scenario)
    {
        if (!success) throw new InvalidOperationException($"Linux Library session failed for {scenario}");
    }
}
