using System.IO.Compression;
using CoD2Unbound.Core;

namespace CoD2Unbound.Linux.Tests;

internal static class DiscCases
{
    internal static void Run()
    {
        var temp = Directory.CreateTempSubdirectory("disc-test-");
        try
        {
            string root = temp.FullName;
            string media = Path.Join(root, "doc", "grant", "CD");
            string main = Path.Join(media, "SETUP", "Data", "MAIN");
            Directory.CreateDirectory(main);
            for (int i = 0; i < 15; i++) Archive(main, i);
            File.WriteAllText(Path.Join(main, "custom.iwd"), "Skip this file");
            File.WriteAllText(Path.Join(media, "setup.exe"), "Never run me");
            string output = Directory.CreateDirectory(Path.Join(root, "Games")).FullName;
            Check(LinuxDiscs.IsMedia("/run/media/player/Disc 1", root) &&
                LinuxDiscs.IsMedia("/media/player/CD/main", root) &&
                !LinuxDiscs.IsMedia("/media-copy/disc", root), "mount boundaries");

            using var discs = new LinuxDiscs(root);
            var first = discs.Read(media);
            Check(first.Missing is ["iw_15.iwd"] && discs.CanEject, "opaque portal grant can be ejected");
            Directory.Delete(media, recursive: true);
            Directory.CreateDirectory(media);
            Refuse(() => discs.Read(media));
            Archive(media, 15);
            var both = discs.Read(media);
            Check(both.Missing.Length == 0 && !discs.CanEject, "same mount point, second CD must stay");
            string result = LinuxDiscs.Install(both, output);
            Check(Directory.GetFiles(Path.Join(result, "main")).Length == 16 &&
                LinuxSetup.CreateTrial().ChooseData(result, true).State == SetupDataState.Found, "only stock files installed");
            Refuse(() => LinuxDiscs.Install(both, output));
            Check(Directory.GetFileSystemEntries(output).Length == 1, "no replacement or staging debris");

            string copy = Directory.CreateDirectory(Path.Join(root, "copy")).FullName;
            string other = Directory.CreateDirectory(Path.Join(root, "COPY")).FullName;
            for (int i = 0; i < 15; i++) Archive(copy, i);
            Archive(other, 15);
            using var folders = new LinuxDiscs(root);
            Check(folders.Read(copy).Missing.Length == 1 && !folders.CanEject, "ordinary folder stays live");
            var complete = folders.Read(other);
            Check(complete.Missing.Length == 0, "two distinct folders differing only by case");
            string changed = Path.Join(copy, "IW_00.IWD");
            File.WriteAllBytes(changed, new byte[checked((int)new FileInfo(changed).Length)]);
            Refuse(() => LinuxDiscs.Install(complete, root));
            Check(!Directory.Exists(Path.Join(root, DiscInstall.FolderName)) &&
                !Directory.EnumerateDirectories(root, ".cod2-install-*").Any(), "damaged archive rejected");
            File.Delete(changed);
            File.CreateSymbolicLink(changed, Path.Join(other, "IW_15.IWD"));
            Refuse(() => LinuxDiscs.Install(complete, root));
            Check(!Directory.Exists(Path.Join(root, "Call of Duty 2")) &&
                !Directory.EnumerateDirectories(root, ".cod2-install-*").Any(), "changed source never published");
            Console.WriteLine("PASS Linux discs: portal swap, ordinary folders, no overwrite or links");
        }
        finally { temp.Delete(recursive: true); }
    }

    private static void Archive(string folder, int number)
    {
        using var zip = ZipFile.Open(Path.Join(folder, $"IW_{number:00}.IWD"), ZipArchiveMode.Create);
        using var stream = zip.CreateEntry("sample.txt").Open();
        stream.Write("example"u8);
    }

    private static void Refuse(Action action)
    {
        try { action(); }
        catch (IOException) { return; }
        throw new InvalidOperationException("Unexpected disc operation");
    }

    private static void Check(bool success, string description)
    {
        if (!success) throw new InvalidOperationException(description);
    }
}
