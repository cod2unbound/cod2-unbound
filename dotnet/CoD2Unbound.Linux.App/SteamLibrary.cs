using System.Runtime.InteropServices;
using static Gtk;

namespace CoD2Unbound.Linux;

internal sealed partial class Window
{
    bool steamGuideOpen, focusSteamGuide;
    string? steamArtworkMessage;

    nint SteamLibraryGuide()
    {
        var toggle = Button(steamGuideOpen ? "Close Guide" : "Add to Steam…", () =>
        {
            steamGuideOpen = !steamGuideOpen;
            focusSteamGuide = true;
            steamArtworkMessage = null;
            return Task.CompletedTask;
        }, "quiet");
        if (focusSteamGuide)
        {
            focusSteamGuide = false;
            On(toggle, "map", (Click)((widget, _) => gtk_widget_grab_focus(widget)));
        }
        var heading = Row(Text("Steam Library", "heading"), Space(), toggle);
        if (!steamGuideOpen) return Card(heading);

        List<nint> body = [
            heading,
            Text(steamSession.GamingMode
                ? "Exit the launcher first. Choose STEAM → Power → Switch to Desktop to edit shortcuts."
                : "On Steam Deck, choose STEAM → Power → Switch to Desktop.", "muted"),
            Text("1. In Steam, choose Add a Game → Add a Non-Steam Game."),
            Text("2. " + SteamLibrary.Target(AppContext.BaseDirectory)),
            Text("3. Choose Add Selected Programs. On Steam Deck, return to Gaming Mode and open Library → Non-Steam."),
            Separator(),
            Row(Text("Optional artwork", "heading"), Space(), Button("Save Artwork…", SaveSteamArtworkAsync)),
            Text($"Choose a folder for a new “{SteamLibrary.Folder}” subfolder. Steam settings stay unchanged.", "muted"),
            Text("Right-click the Library tile → Manage → Set custom artwork. Choose Cover.png. For the wide Recent Games tile, use Recent.png."),
            Text("Right-click above Play → Set Custom Background for Background.png. In Properties, click the icon beside the name for Icon.png.")
        ];
        if (steamArtworkMessage is not null) body.Add(Text(steamArtworkMessage));
        return Card([.. body]);
    }

    async Task SaveSteamArtworkAsync()
    {
        steamArtworkMessage = null;
        focusSteamGuide = true;
        try
        {
            if (await dialogs.PickFolderAsync("Choose a folder for Steam artwork") is not { } target) return;
            await Task.Run(() => SteamLibrary.SaveArtwork(target, RenderSteamArtwork));
            steamArtworkMessage = $"Saved four images in “{SteamLibrary.Folder}”.";
        }
        catch (SteamLibrary.ArtworkExistsException)
        {
            steamArtworkMessage = $"“{SteamLibrary.Folder}” already exists. Choose another folder to keep both copies.";
        }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException)
        {
            steamArtworkMessage = "Couldn’t save the artwork. Choose a writable folder outside Steam and try again.";
        }
    }

    // Use the packaged launcher scene and icon. The artwork lives independently
    // of the AppImage mount and remains available to Steam outside Flatpak.
    void RenderSteamArtwork(SteamLibrary.Image image, FileStream output)
    {
        var (name, width, height) = image;
        const int argb32 = 0;
        nint surface = cairo_image_surface_create(argb32, width, height);
        nint cr = cairo_create(surface);
        try
        {
            if (name != "Icon.png")
            {
                nint scene = rsvg_handle_new_from_file(Asset("hero-dark.svg"), 0);
                if (scene == 0) throw new IOException("Missing launcher artwork.");
                try
                {
                    // Keep the tower and sunset within the narrow Library cover.
                    double scale = Math.Max(width / 1440d, height / 620d);
                    double x = name == "Cover.png" ? width / 2d - 1140 * scale : (width - 1440 * scale) / 2;
                    var view = new Gtk.Rect(x, (height - 620 * scale) / 2, 1440 * scale, 620 * scale);
                    if (rsvg_handle_render_document(scene, cr, ref view, 0) == 0)
                        throw new IOException("Couldn’t render the launcher scene.");
                }
                finally { g_object_unref(scene); }
            }
            if (name != "Background.png")
            {
                nint mark = cairo_image_surface_create_from_png(Asset("mark-372.png"));
                try
                {
                    var (left, top, size) = name switch
                    {
                        "Cover.png" => (190, 90, 220),
                        "Recent.png" => (94, 107, 216),
                        _ => (0, 0, 256)
                    };
                    cairo_scale(cr, size / 372d, size / 372d);
                    cairo_set_source_surface(cr, mark, left * 372d / size, top * 372d / size);
                    cairo_paint(cr);
                }
                finally { cairo_surface_destroy(mark); }
            }

            // Write directly to the new, already opened private file.
            if (cairo_status(cr) != 0 ||
                cairo_surface_write_to_png(surface, LinuxGameFiles.Descriptor(output.SafeFileHandle)) != 0)
                throw new IOException("Couldn’t save the launcher artwork.");
            GC.KeepAlive(output);
        }
        finally
        {
            cairo_destroy(cr);
            cairo_surface_destroy(surface);
        }
    }

    const string SteamCairo = "libcairo.so.2";
    [DllImport(SteamCairo)] static extern nint cairo_image_surface_create(int format, int width, int height);
    [DllImport(SteamCairo)] static extern nint cairo_image_surface_create_from_png(string path);
    [DllImport(SteamCairo)] static extern nint cairo_create(nint surface);
    [DllImport(SteamCairo)] static extern void cairo_set_source_surface(nint cr, nint surface, double x, double y);
    [DllImport(SteamCairo)] static extern int cairo_status(nint cr);
    [DllImport(SteamCairo)] static extern int cairo_surface_write_to_png(nint surface, string path);
    [DllImport(SteamCairo)] static extern void cairo_surface_destroy(nint surface);
    [DllImport(SteamCairo)] static extern void cairo_destroy(nint cr);
}
