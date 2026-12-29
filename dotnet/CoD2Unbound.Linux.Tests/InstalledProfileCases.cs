using CoD2Unbound.Core;

namespace CoD2Unbound.Linux.Tests;

internal static class InstalledProfileCases
{
    internal static async Task RunAsync()
    {
        var temp = Directory.CreateTempSubdirectory("linux-installed-");
        try
        {
            string root = temp.FullName, players = Path.Join(root, "Main/Players");
            string Create(string name)
            {
                string dir = Path.Join(players, name);
                Directory.CreateDirectory(dir);
                string file = Path.Join(dir, "Config_MP.cfg");
                File.WriteAllText(file, "seta sensitivity 2.5\n");
                return file;
            }
            string a = Create("A"), b = Create("B");
            string marker = Path.Join(players, "active.txt");
            File.WriteAllText(marker, "b\r\n");
            Directory.CreateDirectory(Path.Join(players, "B/backup"));
            File.Copy(b, Path.Join(players, "B/backup/config_mp.cfg"));
            var suggested = await LinuxInstalledProfiles.SuggestAsync(root);
            Check(suggested is { Name: "B", IsActive: true, IsBackup: false } && suggested.ConfigPath == b,
                "Active profile under original directory spelling");
            var review = await LinuxConfigImportFiles.ReviewAsync(new ConfigImportInput.File(new Uri(b)),
                ConfigDialect.Stock, "Main");
            Check(review.Rows.Any(row => row.CanSelect), "Review selected settings");
            File.WriteAllText(marker, new string('B', 257));
            Check((await LinuxInstalledProfiles.SuggestAsync(root))?.ConfigPath == a, "Ignore oversized marker");
            var all = await LinuxInstalledProfiles.BrowseAsync(players);
            Check(all.Profiles.Length == 3 && all.Profiles.Count(p => p.IsBackup) == 1, "Manual backup selection");
            File.Delete(a);
            File.CreateSymbolicLink(a, b);
            File.Delete(b);
            File.WriteAllText(Path.Join(root, "outside.cfg"), "seta sensitivity 5\n");
            File.CreateSymbolicLink(b, Path.Join(root, "outside.cfg"));
            Check(await LinuxInstalledProfiles.SuggestAsync(root) is null, "Reject links and automatic backup selection");
            string other = Path.Join(root, "elsewhere");
            Directory.CreateDirectory(other);
            Directory.CreateSymbolicLink(Path.Join(other, "main"), Path.Join(root, "Main"));
            Check(await LinuxInstalledProfiles.SuggestAsync(other) is null, "Reject linked main");
            Check((await LinuxInstalledProfiles.BrowseAsync(other + "/../Main/Players")).Profiles.IsEmpty,
                "Reject relative components");
            using var cancel = new CancellationTokenSource();
            cancel.Cancel();
            try
            {
                await LinuxInstalledProfiles.SuggestAsync(root, cancel.Token);
                throw new InvalidOperationException("Ignored discovery cancellation");
            }
            catch (OperationCanceledException) when (cancel.IsCancellationRequested) { }
        }
        finally { temp.Delete(recursive: true); }
        Console.WriteLine("PASS: installed Linux profile discovery, active selection, backups, links and review");
    }

    private static void Check(bool ok, string context)
    {
        if (!ok) throw new InvalidOperationException(context);
    }
}
