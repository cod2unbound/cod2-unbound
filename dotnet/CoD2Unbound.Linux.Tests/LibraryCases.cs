using CoD2Unbound.Core;

namespace CoD2Unbound.Linux.Tests;

internal static class LibraryCases
{
    internal static async Task CheckRecordingAsync(string recording, string map)
    {
        var reader = new LinuxRecordingReader(LinuxRecordingReader.InstalledTool);
        if (!reader.Available) throw new IOException("Missing recording helper.");
        var header = RecordingHeader.From(await reader.ReadAsync(recording, header: true, default));
        if (header?.Map != map) throw new InvalidDataException("The recording header did not match the expected map.");
        var detail = RecordingReading.From(await reader.ReadAsync(recording, header: false, default));
        if (detail.Facts is null) throw new InvalidDataException($"Missing recording details ({detail.State}).");
        Console.WriteLine($"PASS: recording header map verified, detailed reading {detail.State}");
    }

    internal static async Task RunAsync()
    {
        if (!OperatingSystem.IsLinux())
            throw new PlatformNotSupportedException();
        var sandbox = Directory.CreateTempSubdirectory("launcher-library-");
        try
        {
            string root = sandbox.FullName;
            string home = Path.Join(root, "game home");
            var files = new LinuxMediaFiles(home);
            var library = new MediaLibrary(files);
            Check(library.List(MediaKind.Demo).IsEmpty && !Directory.Exists(home), "no side effects on first list");
            string demos = files.Folder(MediaKind.Demo);
            string shots = files.Folder(MediaKind.Screenshot);
            string main = files.Folder(MediaKind.Config);
            File.WriteAllText(Path.Join(main, "practice.cfg"), "test");
            File.WriteAllText(Path.Join(main, "launcher.cfg"), "");
            File.WriteAllText(Path.Join(main, "config_mp.cfg"), "");
            File.CreateSymbolicLink(Path.Join(main, "linked.cfg"), Path.Join(main, "practice.cfg"));
            Check(library.List(MediaKind.Config).Single().Name == "practice.cfg", "player configs only");
            using (var config = files.OpenConfig("practice.cfg"))
                Check(config.Length == 4, "config reader");
            await Refused(() => Task.FromResult(files.Existing(MediaKind.Config, "launcher.cfg")));

            File.WriteAllBytes(Path.Join(shots, "Toujane.TGA"),
                [0, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 1, 0, 24, 0, 3, 2, 1]);
            Directory.CreateDirectory(Path.Join(shots, "folder.png"));
            File.CreateSymbolicLink(Path.Join(shots, "linked.jpg"), Path.Join(shots, "Toujane.TGA"));
            var shot = library.List(MediaKind.Screenshot, "toujane").Single();
            Check(shot.Bytes == 21 && shot.Modified is not null && files.List(MediaKind.Screenshot).Length == 1,
                "regular screenshots only");
            using (var picture = files.OpenScreenshot(shot.Name))
                Check(TgaThumbnail.Read(picture, 1440).Bgra.SequenceEqual(new byte[] { 3, 2, 1, 255 }), "TGA reader");

            string source = Path.Join(root, "My demo.DM_1");
            byte[] data = new byte[65537];
            data[^1] = 1;
            File.WriteAllBytes(source, data);
            File.CreateSymbolicLink(Path.Join(demos, "MY_DEMO.DM_1"), source);
            Directory.CreateDirectory(Path.Join(demos, "My_demo-2.dm_1"));
            string staged = await files.StageOpenedDemoAsync(source);
            Check(staged == Path.Join(demos, "My_demo-3.dm_1") && await files.StageOpenedDemoAsync(source) == staged,
                "case-insensitive collision, directory and identical import");
            Check(File.GetUnixFileMode(staged) == (UnixFileMode.UserRead | UnixFileMode.UserWrite), "private import");
            data[^1] = 2;
            File.WriteAllBytes(source, data);
            Check(await files.StageOpenedDemoAsync(source) == Path.Join(demos, "My_demo-4.dm_1"),
                "same size but different final block");
            Check(!Directory.EnumerateFiles(demos, ".import-*").Any(), "temporary cleanup");
            string link = Path.Join(root, "link.dm_1");
            File.CreateSymbolicLink(link, source);
            await Refused(() => files.StageOpenedDemoAsync(link));
            await Refused(() => files.PublishDemoAsync(new Uri(source), "../escape.dm_1", default).AsTask());

            string original = Path.Join(demos, "harbor night.dm_1");
            File.WriteAllText(original, "synthetic");
            Check(await files.StageOpenedDemoAsync(original) == original, "in-place demo preserved");
            var playback = files.Playback;
            await playback.PrepareAsync("harbor night");
            Check(File.ReadAllText(Path.Join(demos, DemoPlayback.Name + ".dm_1")) == "synthetic" &&
                library.List(MediaKind.Demo).Length == 3, "playback copy hidden");
            Check(playback.Clear() && File.Exists(original), "playback cleanup");
            var recording = library.List(MediaKind.Demo, "harbor").Single();
            files.Rename(MediaKind.Demo, recording, "Harbor.dm_1");
            string token = files.Recycle(MediaKind.Demo, "Harbor.dm_1");
            Check(library.List(MediaKind.Demo, "harbor").IsEmpty, "removed recording hidden");
            string collision = Path.Join(demos, "harbor.dm_1");
            File.WriteAllText(collision, "other");
            await Refused(() =>
            {
                files.Restore(MediaKind.Demo, "Harbor.dm_1", token);
                return Task.CompletedTask;
            });
            Check(File.ReadAllText(collision) == "other", "restore collision preserved");
            File.Delete(collision);
            files.Restore(MediaKind.Demo, "Harbor.dm_1", token);
            using (var demo = files.OpenDemo("Harbor.dm_1"))
                Check(demo.Length == 9, "restore original");
            await ReaderCases(root, files.Existing(MediaKind.Demo, "Harbor.dm_1"), link);
        }
        finally { sandbox.Delete(recursive: true); }
        Console.WriteLine("PASS Linux Library media, private demo imports, playback copies, restore and recording reader pipes");
    }

    private static async Task ReaderCases(string root, string demo, string link)
    {
        if (!OperatingSystem.IsLinux())
            throw new PlatformNotSupportedException();
        string path = Path.Join(root, "demofacts");
        File.WriteAllText(path, "inert fixture");
        var child = new Child("""{"format":1,"readable":true,"stopped":"header","map":"mp_toujane"}"""u8.ToArray());
        child.Finish(0);
        int starts = 0;
        var reader = new LinuxRecordingReader(path, spawn: info =>
        {
            starts++;
            Check(!info.UseShellExecute && info.Environment.Count == 0 && info.ArgumentList.Count == 2 &&
                info.ArgumentList[0] == "--header" && File.ReadAllText(info.ArgumentList[1]) == "synthetic" &&
                File.ReadAllText(info.FileName) == "inert fixture", "reader receives pinned files only");
            return child;
        });
        Check(!reader.Available, "nonexecutable tool");
        File.SetUnixFileMode(path, UnixFileMode.UserRead | UnixFileMode.UserExecute);
        Check(reader.Available && await reader.ReadAsync(link, true, default) is null && starts == 0, "linked input refused");
        var header = RecordingHeader.From(await reader.ReadAsync(demo, true, default));
        Check(header?.Map == "mp_toujane" && child.Disposed && starts == 1, "header pipe");
        var large = new Child(new byte[RecordingAnswer.SizeLimit + 1]);
        var bounded = new LinuxRecordingReader(path, spawn: _ => large);
        Check(await bounded.ReadAsync(demo, false, default) is null && large.Killed && large.Disposed, "output limit");
        var late = new Child([]);
        var timed = new LinuxRecordingReader(path, TimeSpan.FromMilliseconds(100), _ => late);
        Check(await timed.ReadAsync(demo, false, default) is null && late.Killed && late.Disposed, "deadline after stdout closes");
    }

    private sealed class Child(byte[] bytes) : ILinuxChild
    {
        private readonly TaskCompletionSource<int> status = new(TaskCreationOptions.RunContinuationsAsynchronously);
        public GameProcessIdentity Identity => new(123, DateTimeOffset.UnixEpoch);
        public Task<int> Exited => status.Task;
        public Stream Input => Stream.Null;
        public Stream Error => Stream.Null;
        public Stream Output { get; } = new MemoryStream(bytes);
        internal bool Disposed { get; private set; }
        internal bool Killed { get; private set; }
        internal void Finish(int code) => status.TrySetResult(code);
        public void Kill() { Killed = true; Finish(137); }
        public void Dispose() { Disposed = true; Output.Dispose(); }
    }

    private static async Task Refused(Func<Task> action)
    {
        try { await action(); }
        catch (IOException) { return; }
        throw new InvalidOperationException("Expected a Library refusal");
    }

    private static void Check(bool success, string scenario)
    {
        if (!success) throw new InvalidOperationException($"Linux Library failed for {scenario}");
    }
}
