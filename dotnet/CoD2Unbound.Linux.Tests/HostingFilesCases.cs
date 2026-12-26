using System.Collections.Immutable;
using System.IO.Compression;
using System.Security.Cryptography;
using System.Text;
using CoD2Unbound.Core;

namespace CoD2Unbound.Linux.Tests;

internal static class HostingFilesCases
{
    internal static async Task RunAsync()
    {
        if (!OperatingSystem.IsLinux())
            throw new PlatformNotSupportedException();
        var sandbox = Directory.CreateTempSubdirectory("launcher-hosting-");
        try
        {
            string root = Path.Join(sandbox.FullName, "hosting");
            string home = Path.Join(root, "servers", "one");
            string main = Path.Join(home, "main");
            var files = new LinuxHostingFiles(root);
            Check(!files.HasPackage(ZpamLine.Four) && files.ReadContent(home).IsEmpty, "empty store");
            await Refused(() => files.PrepareAsync("one", home, ZpamLine.Four, default).AsTask());
            await Refused(() => files.PrepareAsync("two", home, null, default).AsTask());
            Check(!Directory.Exists(home), "refusals leave no home");
            var pending = new ZpamRelease("3.35", "zpam335.zip", new Uri("https://example.invalid/fixture"), 1, "");
            await using (var stage = await files.BeginAsync(pending, default))
            {
                await using (var output = await stage.CreateAsync("server.cfg", default))
                    output.Write("partial"u8);
                try
                {
                    await stage.PublishAsync(new CancellationToken(canceled: true));
                    throw new InvalidOperationException("Canceled staging completed");
                }
                catch (OperationCanceledException) { }
            }
            Check(!Directory.EnumerateFileSystemEntries(Path.Join(root, "zpam")).Any(), "canceled stage cleanup");
            await Install(files, "3.36");
            await Install(files, "4.01");
            await Install(files, "4.12");
            Check(files.HasPackage(ZpamLine.Three) && files.InstalledVersion(ZpamLine.Four) == "4.12",
                "newest complete package per line");
            await Refused(() => Install(files, "4.12"));
            Check(!Directory.EnumerateDirectories(Path.Join(root, "zpam"), ".hosting-*").Any(), "failed stage cleanup");

            string archive = Path.Join(main, "zpam412.iwd");
            Check(await files.PrepareAsync("one", home, ZpamLine.Four, default) == "// café 4.12", "Latin-1 template");
            const UnixFileMode owner = UnixFileMode.UserRead | UnixFileMode.UserWrite;
            Check(File.ReadAllText(archive) == "4.12" && File.GetUnixFileMode(archive) == owner, "private managed copy");
            Check(!File.Exists(Path.Join(main, "extra.cfg")), "unselected package file omitted");

            string custom = Path.Join(main, "custom.iwd");
            using (var map = ZipFile.Open(custom, ZipArchiveMode.Create))
            using (var stream = map.CreateEntry("maps/mp/mp_fixture.d3dbsp").Open())
                stream.Write("map"u8);
            string unowned = Path.Join(main, "zpamuser.iwd");
            File.WriteAllText(unowned, "mine");
            var content = files.ReadContent(home);
            Check(content.MapArchives.Single().Name == "custom.iwd", "map discovery excludes managed archives");
            File.WriteAllText(archive, "updated");
            File.WriteAllText(Path.Join(main, "zpam.json"), """{"zpam":"zpam412.iwd"}""");
            await files.PrepareAsync("one", home, ZpamLine.Four, content, default);
            Check(File.ReadAllText(archive) == "updated", "zPAM 4 update retained");
            await files.PrepareAsync("one", home, ZpamLine.Three, content, default);
            string old = Path.Join(main, "zpam336.iwd");
            Check(!File.Exists(archive) && !File.Exists(Path.Join(main, "zpam.json")) &&
                File.ReadAllText(old) == "3.36", "version switch");
            await files.PrepareAsync("one", home, null, content, default);
            Check(!File.Exists(old) && File.Exists(custom) && File.ReadAllText(unowned) == "mine",
                "public rules remove only owned archives");

            File.CreateSymbolicLink(archive, unowned);
            await Refused(() => files.PrepareAsync("one", home, ZpamLine.Four, content, default).AsTask());
            Check(new FileInfo(archive).LinkTarget == unowned && File.ReadAllText(unowned) == "mine", "linked archive");
            File.WriteAllText(Path.Join(home, "managed-zpam.json"), """["../custom.iwd"]""");
            await Refused(() => files.PrepareAsync("one", home, null, content, default).AsTask());

            string exports = Path.Join(sandbox.FullName, "exports");
            Directory.CreateDirectory(Path.Join(exports, "one"));
            var server = HostedServer.New("one") with { AdminPassword = "dummy", JoinPassword = "example" };
            var export = HostingConfig.Export(server, null, null, passwords: false, matchSettings: false);
            string first = await files.PublishExportAsync(exports, "one", export, default);
            string second = await files.PublishExportAsync(exports, "one", export, default);
            Check(first == Path.Join(exports, "one-2") && second == Path.Join(exports, "one-3") &&
                !Directory.EnumerateFileSystemEntries(Path.Join(exports, "one")).Any(), "no replacement of prior exports");
            foreach (var (name, text) in export)
            {
                string path = Path.Join(first, name);
                Check(File.ReadAllText(path) == text, "export contents");
                Check(File.GetUnixFileMode(path) == (name == "start-linux.sh" ? owner | UnixFileMode.UserExecute : owner),
                    "private export permissions");
            }
            await Refused(() => files.PublishExportAsync(exports, "../escape", export, default).AsTask());
            await Refused(() => files.PublishExportAsync(exports, "invalid",
                ImmutableDictionary<string, string>.Empty.Add("../escape", "invalid"), default).AsTask());
            Check(!Directory.EnumerateDirectories(exports, ".hosting-*").Any(), "failed export cleanup");
        }
        finally { sandbox.Delete(recursive: true); }
        Console.WriteLine("PASS Linux hosting private stages, package changes, custom archives and exclusive exports");
    }

    private static async Task Install(LinuxHostingFiles files, string version)
    {
        using var bytes = new MemoryStream();
        string stem = "zpam" + version.Replace(".", "", StringComparison.Ordinal);
        using (var zip = new ZipArchive(bytes, ZipArchiveMode.Create, leaveOpen: true))
        {
            void Entry(string name, string text)
            {
                using var stream = zip.CreateEntry("main/" + name).Open();
                stream.Write(Encoding.Latin1.GetBytes(text));
            }
            Entry("server.cfg", "// café " + version);
            Entry(stem + ".iwd", version);
            Entry("extra.cfg", "ignored");
        }
        var release = new ZpamRelease(version, stem + ".zip", new Uri("https://example.invalid/fixture"),
            bytes.Length, Convert.ToHexStringLower(SHA256.HashData(bytes.ToArray())));
        await ZpamPackage.InstallVerifiedAsync(release, bytes, files);
    }

    private static async Task Refused(Func<Task> action)
    {
        try { await action(); }
        catch (IOException) { return; }
        throw new InvalidOperationException("Expected a hosting file refusal");
    }

    private static void Check(bool success, string scenario)
    {
        if (!success) throw new InvalidOperationException($"Linux hosting failed for {scenario}");
    }
}
