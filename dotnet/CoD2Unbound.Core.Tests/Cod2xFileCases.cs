using System.IO.Compression;
using CoD2Unbound.Core;

internal static class Cod2xFileCases
{
    private static void Check(bool value)
    {
        if (!value) throw new InvalidOperationException("Unexpected CoD2x menu file state.");
    }

    private static byte[] ProgramFile(string marker)
    {
        using var buffer = new MemoryStream();
        using (var zip = new ZipArchive(buffer, ZipArchiveMode.Create, true))
        {
            foreach (string name in new[] { "ui_mp/main.menu", "materials/radar_player_arrow" })
            {
                using var writer = new StreamWriter(zip.CreateEntry(name).Open());
                writer.Write(marker);
            }
        }
        byte[] header = new byte[128];
        header[0] = 77;
        header[1] = 90;
        header[60] = 64;
        header[64] = 80;
        header[65] = 69;
        return [.. header, .. buffer.ToArray()];
    }

    private sealed class Reply : HttpMessageHandler
    {
        public int Requests;
        public readonly TaskCompletionSource Started = new(TaskCreationOptions.RunContinuationsAsynchronously);

        protected override async Task<HttpResponseMessage> SendAsync(HttpRequestMessage request, CancellationToken token)
        {
            Check(request.RequestUri == Cod2xFiles.ReleaseUrl && request.Method == HttpMethod.Get);
            switch (++Requests)
            {
                case 1:
                    Started.SetResult();
                    await Task.Delay(Timeout.Infinite, token);
                    throw new InvalidOperationException();
                case 2:
                    return new(System.Net.HttpStatusCode.Found) { Headers = { Location = new Uri("https://example.invalid/other") } };
                case 3:
                    return new(System.Net.HttpStatusCode.OK) { Content = new ByteArrayContent([0, 1]) };
                case 4:
                    return new(System.Net.HttpStatusCode.OK) { Content = new ByteArrayContent(new byte[Cod2xFiles.ReleaseSize]) };
                default: throw new InvalidOperationException("Unexpected request");
            }
        }
    }

    private static async Task Choices(Cod2xStorage files, string data)
    {
        var reply = new Reply();
        using var client = new HttpClient(reply);
        var source = new ReleaseDownload(client);
        var local = new Cod2xMenuSession(files, data, true, source);
        await local.RunAsync(Cod2xMenuAction.Download);
        Check(reply.Requests == 0 && !local.Installed);
        var session = new Cod2xMenuSession(files, data, false, source);
        await session.RunAsync(Cod2xMenuAction.Check);
        Check(!session.Installed && !session.Busy);
        var pending = session.RunAsync(Cod2xMenuAction.Download);
        await reply.Started.Task.WaitAsync(TimeSpan.FromSeconds(10));
        Check(session.CanCancel && session.Message == "Downloading…");
        await session.RunAsync(Cod2xMenuAction.Copy, data);
        session.Cancel();
        await pending;
        Check(!session.Busy && !session.Installed && session.Message == Cod2xMenuSession.Cancelled);
        await session.RunAsync(Cod2xMenuAction.Download);
        Check(!session.Installed && reply.Requests == 2);
        await session.RunAsync(Cod2xMenuAction.Copy, Path.Join(data, "empty"));
        Check(!session.Installed && session.Message != null);
        await session.RunAsync(Cod2xMenuAction.Copy, data);
#if COD2_CODX_147
        Check(!session.Installed && session.Message is not null);
        for (int attempt = 0; attempt < 2; attempt++)
        {
            await session.RunAsync(Cod2xMenuAction.Download);
            Check(!session.Installed && session.Message!.Contains(Cod2xFiles.Version, StringComparison.Ordinal));
        }
        Check(reply.Requests == 4);
#else
        Check(session.Installed);
        await session.RunAsync(Cod2xMenuAction.Download);
        Check(session.Installed && session.Message!.Contains(Cod2xFiles.Version, StringComparison.Ordinal));
        await session.RunAsync(Cod2xMenuAction.Download);
        Check(session.Installed && session.Message!.Contains(Cod2xFiles.Version, StringComparison.Ordinal));
        Check(Cod2xFiles.Status(files, data).Installed && reply.Requests == 4);
#endif
        await session.RunAsync(Cod2xMenuAction.Remove);
        Check(!session.Installed);
    }

    public static void Run(Func<string, string, Cod2xStorage> create)
    {
        var temp = Directory.CreateTempSubdirectory("cod2x-files-");
        try
        {
            string home = Path.Join(temp.FullName, "private"), data = Path.Join(temp.FullName, "data");
            Directory.CreateDirectory(Path.Join(data, "main"));
            var files = create(home, data);
            var first = ProgramFile("first");
            var second = ProgramFile("second");
            string dll = Path.Join(data, "MSS32.DLL");
            File.WriteAllBytes(dll, first);
            Choices(files, data).GetAwaiter().GetResult();
#if COD2_CODX_147
            string[] names = [Cod2xFiles.ArchiveName, "iw_CoD2x_02.iwd", "localized_CoD2x_01.iwd"];
            byte[][] archives = [first[128..], second[128..], ProgramFile("third")[128..]];
            var set = new Cod2xMenuSet([.. names.Select((name, i) => new Cod2xMenuSet.Pin(
                name, archives[i].Length, Convert.ToHexStringLower(System.Security.Cryptography.SHA256.HashData(archives[i]))))]);
            byte[] bundle = [.. first, .. archives[2], .. archives[1]];
            void Refuse(Action operation)
            {
                try { operation(); }
                catch (InvalidDataException) { return; }
                throw new InvalidOperationException("The menu set should have been rejected.");
            }
            Refuse(() => Cod2xFiles.InstallFromDll(files, bundle));
            Refuse(() => set.Install(files, first, default));
            Refuse(() => set.Install(files, [.. bundle, .. archives[0]], default));
            var changed = bundle.ToArray();
            changed[180] ^= 1;
            Refuse(() => set.Install(files, changed, default));
            Check(!set.Installed(files));
            set.Install(files, bundle, default);
            Check(set.Installed(files));
            Check(set.Prepare(files, GameEdition.Cod2x) == Cod2xPlacement.Placed);
            Check(set.Prepare(files, GameEdition.Cod2x) == Cod2xPlacement.InPlace);
            for (int i = 0; i < names.Length; i++)
                Check(File.ReadAllBytes(Path.Join(home, "main", names[i])).SequenceEqual(archives[i]));
            Check(set.Prepare(files, GameEdition.Original) == Cod2xPlacement.Removed);
            Check(!Directory.EnumerateFiles(Path.Join(home, "main")).Any());
            string unrelated = Path.Join(home, "main", names[1]);
            File.WriteAllText(unrelated, "unrelated");
            try
            {
                set.Prepare(files, GameEdition.Cod2x);
                throw new InvalidOperationException("An unrelated file should block the whole set.");
            }
            catch (IOException) { }
            Check(!File.Exists(Path.Join(home, Cod2xFiles.PlacedPath)));
            set.Remove(files);
            Check(File.ReadAllText(unrelated) == "unrelated");
            Check(!set.Installed(files) && File.ReadAllBytes(dll).AsSpan().SequenceEqual(first));
#else
            Check(!Cod2xFiles.Status(files, data).Installed);
            Cod2xFiles.InstallFromDll(files, files.ReadDll(data));
            Check(Cod2xFiles.Status(files, data).Message == "Installed · from your CoD2x folder");
            string placed = Path.Join(home, Cod2xFiles.PlacedPath);
            Check(Cod2xFiles.Prepare(files, GameEdition.Cod2x, data) == Cod2xPlacement.Placed);
            Check(Cod2xFiles.Prepare(files, GameEdition.Cod2x, data) == Cod2xPlacement.InPlace);
            Check(File.ReadAllBytes(placed).AsSpan().SequenceEqual(first.AsSpan(128)));
            try
            {
                Cod2xFiles.InstallRelease(files, new MemoryStream(new byte[Cod2xFiles.ReleaseSize]));
                throw new InvalidOperationException("An unverified release was installed.");
            }
            catch (InvalidDataException) { }
            Check(Cod2xFiles.Prepare(files, GameEdition.Cod2x, data) == Cod2xPlacement.InPlace);
            Cod2xFiles.InstallFromDll(files, second);
            Check(Cod2xFiles.Prepare(files, GameEdition.Cod2x, data) == Cod2xPlacement.Placed);
            Check(File.ReadAllBytes(placed).AsSpan().SequenceEqual(second.AsSpan(128)));
            Check(Cod2xFiles.Prepare(files, GameEdition.Original, data) == Cod2xPlacement.Removed);
            Check(!File.Exists(placed));
            using (var large = File.Create(placed)) large.SetLength(64L * 1024 * 1024 + 1);
            Check(Cod2xFiles.Prepare(files, GameEdition.Cod2x, data) == Cod2xPlacement.Failed);
            Check(new FileInfo(placed).Length == 64L * 1024 * 1024 + 1);
            File.WriteAllText(placed, "unrelated");
            Check(Cod2xFiles.Prepare(files, GameEdition.Cod2x, data) == Cod2xPlacement.Failed);
            Cod2xFiles.Remove(files);
            Check(File.ReadAllText(placed) == "unrelated" && !Cod2xFiles.Status(files, data).Installed);
            File.Delete(placed);
            Cod2xFiles.InstallFromDll(files, first);
            Check(Cod2xFiles.Prepare(files, GameEdition.Cod2x, data) == Cod2xPlacement.Placed);
            string original = Path.Join(data, Cod2xFiles.PlacedPath);
            File.WriteAllText(original, "installed");
            Check(Cod2xFiles.Prepare(files, GameEdition.Cod2x, data) == Cod2xPlacement.GameFolder);
            Check(!File.Exists(placed) && File.ReadAllText(original) == "installed");
            Check(File.ReadAllBytes(dll).AsSpan().SequenceEqual(first));
            Check(Cod2xFiles.Prepare(create(data, data), GameEdition.Original, data) == Cod2xPlacement.Failed);
            Check(Directory.GetFiles(data).Length == 1);
            if (OperatingSystem.IsLinux())
            {
                File.Delete(original);
                Directory.Delete(Path.Join(home, "main"));
                Directory.CreateSymbolicLink(Path.Join(home, "main"), Path.Join(data, "main"));
                Check(Cod2xFiles.Prepare(files, GameEdition.Cod2x, data) == Cod2xPlacement.Failed);
                Check(!File.Exists(original));
            }
#endif
        }
        finally { temp.Delete(true); }
        Console.WriteLine("PASS CoD2x menus, replacement, refusal, both editions and untouched game folder");
    }
}
