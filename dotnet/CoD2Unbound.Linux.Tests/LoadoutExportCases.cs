using CoD2Unbound.Core;

namespace CoD2Unbound.Linux.Tests;

internal static class LoadoutExportCases
{
    internal static async Task RunAsync()
    {
        if (!OperatingSystem.IsLinux()) throw new PlatformNotSupportedException();
        var root = Directory.CreateTempSubdirectory("linux-loadout-export-");
        try
        {
            var catalog = ConfigCatalog.LoadBundled();
            foreach (var edition in new[] { GameEdition.Original, GameEdition.Cod2x })
            {
                string folder = root.CreateSubdirectory(edition.ToString()).FullName;
                var studio = new LinuxConfigStudio(Path.Join(folder, "home"), () => false).Open(edition);
                studio.Create("Practice", "Practice", new("seta m_filter 1\n"u8, studio.Dialect));
                studio.Select("Practice");
                var original = studio.State.Current!;
                var preview = await LinuxLoadoutExport.PrepareAsync(original, catalog);
                Check(preview.CanSave && preview.Text == "seta m_filter 1\n" && preview.Settings == 1 &&
                    preview.Lines == 1 && preview.Binds == 0, "One setting is enough for a local file");

                string target = Path.Join(folder, "Practice.cfg");
                await preview.SaveAsync(studio, target);
                Check(File.ReadAllBytes(target).AsSpan().SequenceEqual("seta m_filter 1\n"u8) &&
                    File.GetUnixFileMode(target) == (UnixFileMode.UserRead | UnixFileMode.UserWrite),
                    "Exact preview and owner-only permissions");
                Check(studio.ReadProfile("Practice").Version.Matches(original.Version), "Source loadout unchanged");

                string existing = Path.Join(folder, "existing.cfg");
                File.WriteAllText(existing, "original");
                string link = Path.Join(folder, "link.cfg");
                File.CreateSymbolicLink(link, existing);
                Directory.CreateSymbolicLink(Path.Join(folder, "redirect"), folder);
                foreach (string path in new[] { existing, link, Path.Join(folder, "redirect", "new.cfg"),
                    Path.Join(folder, "new.cfg.bak"), Path.Join(folder, "home", "..", "new.cfg"), "relative.cfg" })
                    await Refused(() => preview.SaveAsync(studio, path));
                Check(File.ReadAllText(existing) == "original" && new FileInfo(link).LinkTarget == existing,
                    "Existing file and link preserved");
                try
                {
                    await preview.SaveAsync(studio, Path.Join(folder, "new.cfg"), new CancellationToken(canceled: true));
                    throw new InvalidOperationException("Cancelled export was written");
                }
                catch (OperationCanceledException) { }
                Check(!File.Exists(Path.Join(folder, "new.cfg")) && !Directory.EnumerateFiles(folder, "*.partial").Any(),
                    "Cancelled and refused exports leave no copy");

                studio.Create("Mixed", "Mixed", new(
                    "seta name FixtureOnly\nseta m_filter 0\nbind f \"+forward; say FixtureOnly\"\nquit\n"u8, studio.Dialect));
                studio.Focus("Mixed");
                await Refused(() => preview.SaveAsync(studio, Path.Join(folder, "wrong.cfg")));
                var mixed = studio.State.Current!;
                var share = await LinuxLoadoutExport.PrepareAsync(mixed, catalog);
                Check(share.Settings == 1 && share.Binds == 1 && share.Shortened == 1 && share.Omitted >= 2 &&
                    share.Text.Contains("+forward") && !share.Text.Contains("FixtureOnly") &&
                    !share.Text.Contains("quit") && !string.Join(" ", share.Reasons).Contains("FixtureOnly"),
                    "Identity and commands removed, main action retained, no omitted text in summary");
                studio.Mutate("Mixed", store => store.Update("Mixed", mixed.Document.SetSetting("m_filter", "1"),
                    mixed.Version, mixed.Metadata, "Fixture change"));
                await Refused(() => share.SaveAsync(studio, Path.Join(folder, "stale.cfg")));
                Check(!File.Exists(Path.Join(folder, "stale.cfg")) && !File.Exists(Path.Join(folder, "wrong.cfg")),
                    "Refuse a stale preview and a different loadout");

                studio.Create("Empty", "Empty", new("seta name FixtureOnly\nquit\n"u8, studio.Dialect));
                studio.Focus("Empty");
                var empty = await LinuxLoadoutExport.PrepareAsync(studio.State.Current!, catalog);
                Check(!empty.CanSave && empty.Text.Length == 0, "No exportable commands");
                try
                {
                    await empty.SaveAsync(studio, Path.Join(folder, "empty.cfg"));
                    throw new InvalidOperationException("Empty preview was written");
                }
                catch (InvalidDataException) { }
            }
        }
        finally { root.Delete(recursive: true); }
        Console.WriteLine("PASS Linux local Share preview, privacy, exclusive .cfg saving and stale loadout refusal in both editions");
    }

    private static async Task Refused(Func<Task> action)
    {
        try { await action(); }
        catch (IOException) { return; }
        throw new InvalidOperationException("Expected a loadout export refusal");
    }

    private static void Check(bool success, string scenario)
    {
        if (!success) throw new InvalidDataException("Linux loadout export failed for " + scenario);
    }
}
