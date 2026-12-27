namespace CoD2Unbound.Linux.Tests;

internal static class SteamLibraryCases
{
    internal static void Run()
    {
        if (!OperatingSystem.IsLinux()) throw new PlatformNotSupportedException();
        var sandbox = Directory.CreateTempSubdirectory("launcher-artwork-");
        try
        {
            string root = sandbox.FullName;
            string install = sandbox.CreateSubdirectory(".mount_CoD2/lib/cod2-unbound").FullName;
            foreach (var (marker, target) in new[] { ("archive", "bin/cod2-unbound"), ("appimage", ".AppImage"), ("flatpak", "installed Flatpak") })
            {
                string file = Path.Join(install, marker);
                File.WriteAllText(file, "");
                string guide = SteamLibrary.Target(install);
                Check(guide.Contains(target, StringComparison.Ordinal) && !guide.Contains(".mount_", StringComparison.Ordinal),
                    "permanent launch target");
                File.Delete(file);
            }

            string output = sandbox.CreateSubdirectory("My Pictures").FullName;
            string album = Path.Join(output, SteamLibrary.Folder);
            Refused(() => SteamLibrary.SaveArtwork(output, (image, file) =>
            {
                file.WriteByte(1);
                if (image.Name == "Background.png") throw new IOException("Synthetic failure");
            }));
            Check(!Directory.EnumerateFileSystemEntries(output).Any(), "clean rollback after failed render");

            string alias = Path.Join(root, "alias");
            Directory.CreateSymbolicLink(alias, output);
            string steam = sandbox.CreateSubdirectory("Steam").FullName;
            foreach (string invalid in new[] { alias, steam, Path.Join(output, ".."), "relative" })
                Refused(() => SteamLibrary.SaveArtwork(invalid, (_, file) => file.WriteByte(1)));
            Check(!Directory.EnumerateFileSystemEntries(steam).Any(), "Steam left untouched");

            Directory.CreateSymbolicLink(album, steam);
            Refused(() => SteamLibrary.SaveArtwork(output, (_, file) => file.WriteByte(1)));
            Check(new DirectoryInfo(album).LinkTarget == steam && !Directory.EnumerateFileSystemEntries(steam).Any(),
                "existing linked folder preserved");
            Directory.Delete(album);
            var expected = new Dictionary<string, (int, int)>
            {
                ["Cover.png"] = (600, 900), ["Recent.png"] = (920, 430),
                ["Background.png"] = (3840, 1240), ["Icon.png"] = (256, 256)
            };
            SteamLibrary.SaveArtwork(output, (image, file) =>
            {
                Check(!Directory.Exists(album), "no partial set visible");
                Check(expected[image.Name] == (image.Width, image.Height), "artwork size");
                file.WriteByte(42);
            });
            Refused(() => SteamLibrary.SaveArtwork(output, (_, file) => file.WriteByte(0)));
            Check(Directory.EnumerateFileSystemEntries(output).Single() == album &&
                Directory.GetFiles(album).Length == expected.Count, "one complete set");
            foreach (string name in expected.Keys)
            {
                string path = Path.Join(album, name);
                Check(File.ReadAllBytes(path) is [42] && File.GetUnixFileMode(path) == (UnixFileMode.UserRead | UnixFileMode.UserWrite),
                    "private artwork preserved");
            }
        }
        finally { sandbox.Delete(true); }
        Console.WriteLine("PASS: Steam shortcut guidance and private artwork export, rollback and no overwrite");
    }

    private static void Refused(Action action)
    {
        try { action(); }
        catch (IOException) { return; }
        throw new InvalidOperationException("Unexpected Steam artwork write.");
    }

    private static void Check(bool success, string scenario)
    {
        if (!success) throw new InvalidOperationException(scenario);
    }
}
