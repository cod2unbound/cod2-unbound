using CoD2Unbound.Core;
using System.Collections.Immutable;
using System.Globalization;
using System.Runtime.InteropServices;
using static Gtk;

namespace CoD2Unbound.Linux;

internal sealed partial class Window
{
    ImmutableArray<LinuxDisplay> displayInventory = [];
    LinuxDisplaySettings? displayChoice;
    ConfigProfile? displayProfile;
    bool displayReadFailed;

    static int MonitorNumber(ConfigProfile? profile) =>
        int.TryParse(profile?.RequestedMonitor, NumberStyles.Integer, CultureInfo.InvariantCulture, out int monitor) &&
            monitor is >= 1 and <= 8 ? monitor : 0;

    static string DisplaySize(DisplayResolution size) => LauncherText.Resolution(size.ToString());
    static string DisplayLabel(LinuxDisplay screen) => $"Display {screen.Monitor}  ·  {DisplaySize(screen.Native)}";

    // Read through Core's display selection so a server's temporary loadout
    // never becomes the destination of a Settings change.
    async Task<ConfigProfile?> DisplayProfileAsync() =>
        await ConfigProfileStore.ReadActiveForDisplayAsync(app.Folders.Data, default,
            app.Settings.Engine == GameEdition.Original ? ConfigDialect.Stock : ConfigDialect.Cod2x);

    async Task RefreshDisplayPaneAsync()
    {
        displayProfile = null;
        displayChoice = null;
        displayReadFailed = false;
        display = LinuxDisplays.Selected(displayInventory);
        try
        {
            var profile = await DisplayProfileAsync();
            int monitor = app.Settings.Fullscreen == "windowed" ? 0 : MonitorNumber(profile);
            display = LinuxDisplays.Selected(displayInventory, monitor);
            if (display is { } screen)
            {
                var choice = await app.Preferences.DisplayAsync(screen.Native, screen.Modes);
                if (choice.UsesLoadout != (profile != null) || choice.RequestedResolution !=
                    (profile?.RequestedResolution ?? app.Settings.Resolution) || profile != await DisplayProfileAsync())
                    throw new ConfigProfileException(ConfigProfileFailure.Conflict);
                displayChoice = choice;
            }
            displayProfile = profile;
        }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException or InvalidDataException)
        {
            displayReadFailed = true;
        }
    }

    async Task SaveMonitorAsync(ConfigProfile profile, int number)
    {
        if (number == MonitorNumber(profile) || launcher.Game.Running || failedSetting != null) return;
        if (!await AskAsync("Change the full-screen display?",
            $"This saves the display choice in {profile.DisplayName}. You can restore the previous version from History.",
            "Save to Loadout")) return;
        try
        {
            await using var launch = await LinuxGameSession.OpenLeaseAsync(app.Home, ".launcher-start.lock", default);
            await using var lease = await LinuxGameSession.OpenLeaseAsync(app.Home, "main/players/.studio.lock", default);
            if (launcher.Game.Running || !app.Processes.FindRunning(EngineRole.Client, default).IsEmpty)
                throw new ConfigProfileException(ConfigProfileFailure.GameRunning);
            var store = app.Configs.Store(app.Settings.Engine, lease);
            if (store.ActiveSelection().ProfileId != profile.Id || profile != await DisplayProfileAsync())
                throw new ConfigProfileException(ConfigProfileFailure.Conflict);
            var current = store.Read(profile.Id);
            if (current.Document.EffectiveSetting("r_monitor") != profile.RequestedMonitor)
                throw new ConfigProfileException(ConfigProfileFailure.Conflict);
            if (current.Metadata.Locks.Contains("r_monitor", StringComparer.OrdinalIgnoreCase))
            {
                Notice("The monitor is locked in this loadout. Unlock it in Configs first.");
                return;
            }
            var changed = current.Document.SetSetting("r_monitor", number.ToString(CultureInfo.InvariantCulture));
            store.Update(profile.Id, changed, current.Version, null, "Changed full-screen display");
            Notice("Saved the monitor choice for the next game.");
        }
        catch (ConfigProfileException error) { Notice(error.Message); }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException or ConfigEditException)
        {
            Notice("Couldn’t save the monitor choice. Check the active loadout and try again.");
        }
    }

    async Task DisplaySettingAsync(ConfigProfile active, string setting)
    {
        if (failedSetting != null || !await LeaveAdvancedBindsAsync()) return;
        if (active != await DisplayProfileAsync()) { Notice("The active loadout changed. Choose again."); return; }
        OpenStudio().Focus(active.Id);
        configTab = 1;
        configOffset = 0;
        expertFilter = ConfigExpertFilter.Group;
        expertDifferences = false;
        configQuery = configSearch = setting;
        Navigate(LinuxPage.Configs);
    }

    nint DisplaySizePanel(LinuxDisplay screen, LinuxDisplaySettings choice, List<nint> controls)
    {
        bool windowed = choice.Mode == "windowed";
        var profile = displayProfile;
        int monitor = MonitorNumber(profile);
        bool parsed = DisplayResolution.TryParse(choice.RequestedResolution, out var saved);
        string requested = parsed ? DisplaySize(saved) : "Unavailable";
        var details = new List<nint>();
        var graphics = new List<nint>();
        if (profile != null)
        {
            var panels = displayInventory.ToArray();
            int selected = monitor == 0 ? 0 : Array.FindIndex(panels, panel => panel.Monitor == monitor) + 1;
            var picker = Select(["Automatic", ..panels.Select(DisplayLabel)], monitor != 0 && selected == 0 ? -1 : selected,
                index => SaveMonitorAsync(profile, index == 0 ? 0 : panels[index - 1].Monitor));
            gtk_widget_set_sensitive(picker, !windowed && !launcher.Game.Running && failedSetting == null);
            details.Add(Row(Text("Full-screen display"), Space(), picker));
            if (windowed) details.Add(Text("A window follows the desktop. Your full-screen display choice is kept.", "muted"));
            else if (monitor != 0 && selected == 0)
                details.Add(Text($"Display {monitor} isn’t available. The game falls back to the main display.", "warning"));
            graphics.Add(Row(Icon("layers"), Grow(Box(true, 4,
                Text("Picture settings belong to each loadout.", "name"),
                Text($"Change resolution, vertical sync and texture filtering in Configs for {profile.DisplayName}.", "muted"))),
                Button("Choose in Configs", () => DisplaySettingAsync(profile, "r_mode"))));
            graphics.Add(Row(Text("Resolution"), Text(requested, "code"), Space(),
                Button("Vertical Sync", () => DisplaySettingAsync(profile, "r_swapInterval"), "quiet"),
                Button("Texture Filtering", () => DisplaySettingAsync(profile, "r_anisotropy"), "quiet")));
        }
        else
        {
            async Task SaveLegacyAsync(GameSettings value)
            {
                if (await DisplayProfileAsync() != null) { Notice("A loadout now controls picture settings."); return; }
                await SettingsSaveAsync(value);
            }
            int index = parsed ? choice.Choices.IndexOf(saved) : -1;
            details.Add(Row(Text("Resolution"), Space(),
                Select([..choice.Choices.Select(size => DisplaySize(size) + (size == screen.Native ? " · Native" : ""))], index,
                    i => SaveLegacyAsync(app.Settings with { Resolution = choice.Choices[i].ToString() }))));
            long[] filters = [2, 4, 8, 16];
            details.Add(Row(Toggle("Vertical sync", app.Settings.Vsync, on => SaveLegacyAsync(app.Settings with { Vsync = on })),
                Space(), Text("Texture filtering"), Select(["2×", "4×", "8×", "16×"], Array.IndexOf(filters, app.Settings.Anisotropy),
                    i => SaveLegacyAsync(app.Settings with { Anisotropy = filters[i] }))));
            graphics.Add(Row(Icon("layers"), Text("Choose a loadout in Configs to save a full-screen display with it.", "muted")));
        }
        if (choice.RequestedResolution != choice.Fitting.ToString())
            graphics.Add(Text($"Requested size · {requested}. The closest fitting size is {DisplaySize(choice.Fitting)}.", "warning"));
        var preview = Card(DisplayPreview(screen.Native, choice.Fitting, choice.Mode), CenteredLabel(DisplayLabel(screen)));
        var mode = Grow(Card([.. details, Separator(), .. controls]));
        return Stack(Adaptive(preview, mode, 845, 16), Widget(Box(true, 8, [.. graphics]), "plate"));
    }

    [DllImport("libcairo.so.2")] static extern void cairo_rectangle(nint cr, double x, double y, double width, double height);
    [DllImport("libcairo.so.2")] static extern void cairo_fill(nint cr);

    static nint CenteredLabel(string label, string style = "muted")
    {
        var text = Text(label, style);
        gtk_label_set_xalign(text, .5f);
        return text;
    }

    nint DisplayPreview(DisplayResolution native, DisplayResolution size, string mode)
    {
        bool windowed = mode == "windowed";
        nint preview = gtk_drawing_area_new();
        gtk_widget_set_size_request(preview, 252, 170);
        On(preview, "draw", (DrawCallback)((widget, cr, _) =>
        {
            double scale = Math.Min(232d / native.Width, 128d / native.Height);
            double x = gtk_widget_get_allocated_width(widget) / 2d;
            double y = gtk_widget_get_allocated_height(widget) / 2d - 9;
            double width = native.Width * scale, height = native.Height * scale;
            void Panel(double w, double h, double radius)
            {
                double rx = w / 2 - radius, ry = h / 2 - radius;
                cairo_arc(cr, x + rx, y - ry, radius, -Math.PI / 2, 0);
                cairo_arc(cr, x + rx, y + ry, radius, 0, Math.PI / 2);
                cairo_arc(cr, x - rx, y + ry, radius, Math.PI / 2, Math.PI);
                cairo_arc(cr, x - rx, y - ry, radius, Math.PI, 1.5 * Math.PI);
                cairo_fill(cr);
            }
            cairo_set_source_rgb(cr, .33, .34, .29);
            cairo_rectangle(cr, x - 11, y + height / 2, 22, 21);
            cairo_rectangle(cr, x - 32, y + height / 2 + 20, 64, 3);
            cairo_fill(cr);
            cairo_set_source_rgb(cr, .71, .65, .49);
            Panel(width + 10, height + 10, 11);
            cairo_set_source_rgb(cr, .1, .11, .09);
            Panel(width + 6, height + 6, 9);
            cairo_set_source_rgb(cr, .21, .19, .13);
            Panel(windowed ? Math.Min(width * .86, size.Width * scale) : width,
                windowed ? Math.Min(height * .86, size.Height * scale) : height, 7);
            return 1;
        }));
        var overlay = gtk_overlay_new();
        gtk_container_add(overlay, preview);
        var label = CenteredLabel(mode switch
        {
            "windowed" => "WINDOWED",
            "exclusive" => "FULL SCREEN",
            _ => "BORDERLESS"
        }, "screen-mode");
        gtk_widget_set_valign(label, 3);
        gtk_widget_set_margin_bottom(label, 18);
        gtk_overlay_add_overlay(overlay, label);
        return overlay;
    }
}
