#if UPDATE_FIXTURES
using CoD2Unbound.Core;
using CoD2Unbound.Windows.Platform;

namespace CoD2Unbound.Windows.Views;

/// Fixture builds only: the picture pass puts the Hosting form into one board state without a person at the
/// keyboard. COD2_UNBOUND_TEST_HOSTING_SEED names a folder whose maps and mods are added to the first saved
/// server through the real add path; COD2_UNBOUND_TEST_HOSTING_VIEW then picks the state: files, add (with
/// COD2_UNBOUND_TEST_HOSTING_SOURCE), problem:Kind:Name[:Needed:Free], mod-menu, game-types, add-map,
/// address:text, downloads-off or start. Public builds compile none of this.
public sealed partial class HostingPage
{
    private static bool fixtureDone;

    private async Task FixtureFormReadyAsync(HostForm form)
    {
        if (fixtureDone || !WindowsLauncherSession.HasFixtureHome || !hosting.LoopbackOnly || form.FixtureIsNew)
            return;
        fixtureDone = true;
        // The form can be ready before the page is in the window; a sheet needs the window's root.
        for (int wait = 0; XamlRoot is null && wait < 100; wait++)
            await Task.Delay(100);
        await shell.ShowProblemAsync(async () =>
        {
            if (Environment.GetEnvironmentVariable("COD2_UNBOUND_TEST_HOSTING_SEED") is { Length: > 0 } seed &&
                form.FixtureContent.IsEmpty && Directory.Exists(seed))
            {
                // Archives first, then mod folders, each in name order: the order the board lists them in.
                var sources = Directory.EnumerateFiles(seed).Order(StringComparer.Ordinal)
                    .Concat(Directory.EnumerateDirectories(seed).Order(StringComparer.Ordinal)).ToArray();
                var seeded = await hosting.AddFilesAsync(form.FixtureServer, sources);
                form.FixtureApply(seeded);
                StartupTrace.Mark($"hosting fixture seeded files={seeded.Content.Files.Length} problem={seeded.Problem?.Kind}");
            }
            string view = Environment.GetEnvironmentVariable("COD2_UNBOUND_TEST_HOSTING_VIEW") ?? "";
            StartupTrace.Mark($"hosting fixture view={view}");
            string[] parts = view.Split(':', 2);
            switch (parts[0])
            {
                case "files":
                    await form.ShowFilesAsync();
                    break;
                case "add" when Environment.GetEnvironmentVariable("COD2_UNBOUND_TEST_HOSTING_SOURCE") is { Length: > 0 } source:
                    var edit = await hosting.AddFilesAsync(form.FixtureServer, [source]);
                    form.FixtureApply(edit);
                    await form.ShowFilesAsync(edit.Problem, edit.Notice, edit.Replacement);
                    break;
                case "problem" when parts.Length == 2:
                    string[] fields = parts[1].Split(':');
                    var kind = Enum.Parse<HostingFileProblemKind>(fields[0]);
                    long needed = fields.Length > 2 ? long.Parse(fields[2], System.Globalization.CultureInfo.InvariantCulture) : 0;
                    long free = fields.Length > 3 ? long.Parse(fields[3], System.Globalization.CultureInfo.InvariantCulture) : 0;
                    await form.ShowFilesAsync(new HostingFileProblem(kind, fields.Length > 1 ? fields[1] : "", needed, free));
                    break;
                case "mod-menu":
                    // A menu closes when the window loses focus: open it once the window has settled.
                    await Task.Delay(2500);
                    form.FixtureOpenModMenu();
                    StartupTrace.Mark("hosting fixture popup open");
                    break;
                case "game-types":
                    await Task.Delay(2500);
                    form.FixtureOpenGameTypes();
                    StartupTrace.Mark("hosting fixture popup open");
                    break;
                case "add-map":
                    await Task.Delay(2500);
                    form.FixtureOpenAddMap(parts.Length == 2 ? parts[1] : null);
                    StartupTrace.Mark("hosting fixture popup open");
                    break;
                case "address" when parts.Length == 2:
                    form.FixtureSetAddress(parts[1]);
                    break;
                case "downloads-off":
                    form.FixtureSetDownloads(false);
                    break;
                case "start":
                    await form.FixtureStartAsync();
                    break;
            }
        });
    }
}
#endif
