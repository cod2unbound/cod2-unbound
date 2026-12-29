using CoD2Unbound.Core;

namespace CoD2Unbound.Linux;

internal sealed partial class Window
{
    LinuxLoadoutExport? exportPreview;
    string? exportProblem;

    async Task PrepareExportAsync(ConfigStudioSession studio)
    {
        exportPreview = null;
        exportProblem = null;
        configOffset = 0;
        if (studio.State.Current is not { } profile) return;
        try { exportPreview = await LinuxLoadoutExport.PrepareAsync(profile, configCatalog.Value); }
        catch (ConfigImportException error) when (error.Failure == ConfigImportFailure.TooLarge)
        {
            exportProblem = "The loadout exceeds the size or line limit for sharing.";
        }
        catch (Exception error) when (error is ConfigCleanException or IOException or UnauthorizedAccessException)
        {
            exportProblem = "Couldn’t prepare this loadout for sharing. Check its config and try again.";
        }
    }

    nint ExportPage(ConfigStudioSession studio, ConfigProfileRead current)
    {
        var refresh = Button("Refresh Preview", () => PrepareExportAsync(OpenStudio()), "quiet");
        if (exportPreview is not { } preview || !preview.Matches(current))
            return Card(Text("Share a local copy", "heading"),
                Text(exportProblem ?? "The loadout has changed. Refresh the preview before saving.", "warning"), refresh);

        List<nint> body = [Row(Text("Share a local copy", "heading"), Space(), refresh),
            Text("Save the lines shown here to a new .cfg file. Nothing is uploaded."),
            Text($"{preview.Settings} settings  ·  {preview.Binds} binds  ·  {preview.Omitted} omitted  ·  {preview.Shortened} shortened", "muted")];
        if (preview.Shortened > 0) body.Add(Text("Shortened binds keep only their main action.", "muted"));
        if (!preview.Reasons.IsEmpty) body.Add(Text("Left out  ·  " + string.Join("  ·  ", preview.Reasons), "muted"));
        if (preview.CanSave)
        {
            if (preview.Lines > 8) body.Add(ConfigPages(preview.Lines));
            else configOffset = 0;
            body.Add(Text(string.Join("\n", preview.Text.Split('\n').Skip(configOffset).Take(8)), "code"));
        }
        else body.Add(Text("There are no settings or bindings to save after cleaning.", "warning"));
        body.Add(Row(Space(), Button("Save Config…", async () =>
        {
            try
            {
                if (await dialogs.SaveFileAsync("Save a cleaned config", "Loadout.cfg") is { } path)
                    await SaveExportAsync(studio, path);
            }
            catch (Exception error) when (error is IOException or UnauthorizedAccessException)
            {
                Notice("Choose a new local .cfg file using your desktop file picker.");
            }
        }, "primary", preview.CanSave)));
        return Card([.. body]);
    }

    async Task SaveExportAsync(ConfigStudioSession studio, string path)
    {
        if (exportPreview is not { CanSave: true } preview) return;
        try
        {
            await preview.SaveAsync(studio, path);
            Notice("Saved the cleaned config locally.");
        }
        catch (ConfigProfileException) { Notice("The loadout changed. Refresh the preview before saving."); }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException)
        {
            Notice("Couldn’t save the config. Choose a new .cfg file name in a writable folder.");
        }
    }
}
