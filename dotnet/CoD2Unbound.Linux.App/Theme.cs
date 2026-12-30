using CoD2Unbound.Core;
using System.Runtime.InteropServices;
using static Gtk;

namespace CoD2Unbound.Linux;

internal sealed partial class Window
{
    private nint appearanceProvider;
    private bool lightAppearance;

    // GTK's own named colours remain available when the launcher stylesheet is installed.
    // This also follows GTK_THEME overrides and themes without "dark" in their names.
    private bool SystemUsesDarkTheme()
    {
        if (win != 0 && gtk_style_context_lookup_color(gtk_widget_get_style_context(win),
            "theme_bg_color", out var background) != 0 && background.Alpha > 0)
            return .2126 * background.Red + .7152 * background.Green + .0722 * background.Blue < .5;
        return Environment.GetEnvironmentVariable("GTK_THEME")?.EndsWith("dark", StringComparison.OrdinalIgnoreCase) == true;
    }

    private void ConfigureTheme()
    {
        FcConfigAppFontAddFile(0, Asset("BigShouldersStencilDisplay-ExtraBold.ttf"));
        FcConfigAppFontAddFile(0, Asset("FluentSystemIcons-Regular.ttf"));
        ApplyAppearance(app.Settings.Appearance);
    }

    private void ApplyAppearance(LauncherAppearance choice)
    {
        bool light = choice == LauncherAppearance.Light || choice == LauncherAppearance.System && !SystemUsesDarkTheme();
        if (appearanceProvider != 0 && light == lightAppearance) return;

        nint scene = rsvg_handle_new_from_file(Asset(light ? "hero-light.svg" : "hero-dark.svg"), 0);
        if (scene == 0) throw new InvalidDataException("Missing launcher scene.");
        var provider = gtk_css_provider_new();
        try
        {
            if (gtk_css_provider_load_from_data(provider, light ? BaseStyle + "\n" + LightStyle : BaseStyle, -1, 0) == 0)
                throw new InvalidDataException("Couldn’t load the launcher theme.");
            gtk_style_context_add_provider_for_screen(gdk_screen_get_default(), provider, 600);
            ReleaseTheme();
            appearanceProvider = provider;
            svg = scene;
            lightAppearance = light;
            if (area != 0) gtk_widget_queue_draw(area);
        }
        catch
        {
            g_object_unref(scene);
            g_object_unref(provider);
            throw;
        }
    }

    private void ReleaseTheme()
    {
        if (appearanceProvider != 0)
        {
            gtk_style_context_remove_provider_for_screen(gdk_screen_get_default(), appearanceProvider);
            g_object_unref(appearanceProvider);
            appearanceProvider = 0;
        }
        if (svg != 0)
        {
            g_object_unref(svg);
            svg = 0;
        }
    }

    private int Draw(nint widget, nint cr, nint unused)
    {
        var (red, green, blue) = lightAppearance ? (239d / 255, 232d / 255, 216d / 255) : (.042, .052, .049);
        cairo_scale(cr, gtk_widget_get_allocated_width(widget) / 1440d, gtk_widget_get_allocated_height(widget) / 900d);
        cairo_set_source_rgb(cr, red, green, blue);
        cairo_paint(cr);
        bool homeScene = launcher.Desktop.Page == LinuxPage.Home && !PlayerOpen && !jumpOpen &&
            !showHelp && launcher.Desktop.Review is null;
        var view = new Gtk.Rect(0, homeScene ? 0 : 170, 1440, 620);
        rsvg_handle_render_document(svg, cr, ref view, 0);
        if (homeScene)
        {
            // Leave the skyline visible beside the title, fading into the summary cards.
            var left = cairo_pattern_create_linear(0, 0, 1440, 0);
            cairo_pattern_add_color_stop_rgba(left, .42, red, green, blue, .84);
            cairo_pattern_add_color_stop_rgba(left, .83, red, green, blue, 0);
            cairo_set_source(cr, left);
            cairo_paint(cr);
            cairo_pattern_destroy(left);
            var bottom = cairo_pattern_create_linear(0, 350, 0, 620);
            cairo_pattern_add_color_stop_rgba(bottom, 0, red, green, blue, 0);
            cairo_pattern_add_color_stop_rgba(bottom, 1, red, green, blue, 1);
            cairo_set_source(cr, bottom);
            cairo_paint(cr);
            cairo_pattern_destroy(bottom);
            return 0;
        }
        var shade = cairo_pattern_create_radial(720, 414, 0, 720, 414, 850);
        foreach (var (stop, alpha) in new[] { (0d, .86), (.65, .68), (1d, .40) })
            cairo_pattern_add_color_stop_rgba(shade, stop, lightAppearance ? red : .043,
                lightAppearance ? green : .051, lightAppearance ? blue : .041, alpha);
        cairo_set_source(cr, shade);
        cairo_paint(cr);
        cairo_pattern_destroy(shade);
        var gradient = cairo_pattern_create_linear(0, 0, 0, 900);
        foreach (var (stop, alpha) in new[] { (0d, 1d), (.195, 1d), (.33, .56), (.56, .20), (.72, .1), (.89, 1d), (1d, 1d) })
            cairo_pattern_add_color_stop_rgba(gradient, stop, red, green, blue, alpha);
        cairo_set_source(cr, gradient);
        cairo_paint(cr);
        cairo_pattern_destroy(gradient);
        return 0;
    }

    [StructLayout(LayoutKind.Sequential)]
    private struct ThemeColor
    {
        internal double Red, Green, Blue, Alpha;
    }

    [DllImport("libgtk-3.so.0")]
    private static extern nint gtk_widget_get_style_context(nint widget);
    [DllImport("libgtk-3.so.0")]
    private static extern int gtk_style_context_lookup_color(nint context, string name, out ThemeColor color);
    [DllImport("libgtk-3.so.0")]
    private static extern void gtk_style_context_remove_provider_for_screen(nint screen, nint provider);

    private const string BaseStyle = """
            * { font-family: "DejaVu Sans"; font-size: 13px; color: #f3eddf; text-shadow:none; }
            window,dialog,menu,popover { background-color:#10120f; }
            headerbar, headerbar:backdrop { background:#0b0d0c; border:0; box-shadow:none; min-height:36px; padding:0 10px; }
            headerbar button.titlebutton { padding:3px; min-width:20px; min-height:20px; border-radius:50%; }
            tooltip { background:#171a14; }
            combobox button { padding:2px 6px; }
            entry,button { background: #2a2c25; border: 1px solid #51534a; border-radius: 20px; padding: 6px 14px; min-height: 20px; min-width: 0; box-shadow: inset 0 1px rgba(255,255,255,0.07); }
            entry {background:#0d0f0b; border-radius:9px; caret-color:#e4c782; }
            button:hover,button#quiet:hover,menuitem:hover { background:#424339; }
            button:focus,entry:focus { outline: 1px solid #bca879; outline-offset: -3px; }
            button:disabled { opacity: 0.48; }
            #primary { background: linear-gradient(to bottom,#efd18c,#c69643); border-color:#ffe6a5; box-shadow:0 6px 21px rgba(239,185,84,.20); }
            #primary label { color:#231a0c; font-weight:bold; }
            #quiet { background:transparent; border-color:transparent; box-shadow:none; }
            #selected { background:#393425; border-color:#6a5938; }
            #selected label { color:#efcd8b; }
            #danger label, #warning { color:#ffc397; }
            #success { color:#a3cb8b; }
            #title {font-size:30px;font-weight:bold;letter-spacing:-1px;}
            #home-title {font-family:"Big Shoulders Stencil Display";font-size:100px;font-weight:800;}
            #empty-title {font-family:"Big Shoulders Stencil Display";font-size:30px;font-weight:800;letter-spacing:1px;}
            #home-actions button#primary, #home-actions button#find-server {
                min-height:32px; padding:8px 26px; border-radius:26px;
            }
            #home-actions button#primary label, #home-actions button#find-server label { font-size:16px; }
            #heading { font-size:17px;font-weight:bold;}
            #eyebrow,#brand {font-family:"Big Shoulders Stencil Display"; font-size:14px; font-weight:800; letter-spacing:2px; color:#e7bf70;}
            #brand {font-size:32px;letter-spacing:1px;color:#f9f2d9;}
            #code {font-family:"DejaVu Sans Mono";font-size:13px;font-weight:bold;}
            #muted {color:#b4ab96;font-size:12px;}
            #body {color:#d7d0bc;font-size:14px;}
            #card,#footer {background:rgba(23,26,20,.96);border:1px solid #34362d;border-radius:20px;box-shadow:inset 0 1px #404339,0 12px 24px rgba(0,0,0,.2);padding:18px;}
            #footer {padding:10px;border-radius:30px; background:#13140f;}
            #sidebar {padding:28px 16px 18px;background:rgba(15,17,14,.91);border-right:1px solid #34362d;}
            #sidebar #brand {font-size:25px;}
            #sidebar button {border-radius:10px; padding:7px 10px;}
            #page {padding:24px 44px 60px;}
            separator {background:#393a31;min-height:1px;}
            scrolledwindow, viewport {background:transparent;}
            check { background:#20251c;border:1px solid #665b43;min-width:16px;min-height:16px; }
            check:checked {background:#917437;}
            """;

    private const string LightStyle = """
            * { color:#26251d; }
            window,dialog,menu,popover { background-color:#efe8d8; }
            headerbar, headerbar:backdrop, tooltip { background:#efe8d8; }
            entry,button { background:rgba(255,255,255,.55); border-color:rgba(80,70,40,.20); box-shadow:inset 0 1px rgba(255,255,255,.6); }
            entry {background:rgba(255,255,255,.70); caret-color:#6b4a12;}
            button:hover,button#quiet:hover,menuitem:hover { background:#fffdf7; }
            button:focus,entry:focus { outline-color:#6b4a12; }
            #primary { background:linear-gradient(to bottom,#5c6a33,#46522a); border-color:rgba(255,255,255,.3); box-shadow:0 6px 21px rgba(70,82,42,.28); }
            #primary label { color:#fff8e8; }
            #selected { background:rgba(92,106,51,.10); border-color:rgba(92,106,51,.45); }
            #selected label { color:#46522a; }
            #danger label { color:#b3261e; }
            #warning,#eyebrow { color:#6b4a12; }
            #success { color:#3a7236; }
            #brand,#title,#heading { color:#1f1e17; }
            #code { color:#2c2b22; }
            #muted { color:#615e51; }
            #body { color:#5d5a4d; }
            #card,#footer { background:rgba(247,242,230,.96); border-color:rgba(80,70,40,.12); box-shadow:inset 0 1px rgba(255,255,255,.60),0 12px 24px rgba(60,50,20,.10); }
            #footer { background:#f3ede0; }
            #sidebar { background:rgba(252,248,238,.84); border-color:rgba(80,70,40,.12); }
            separator { background:rgba(80,70,40,.10); }
            check { background:#fffdf7; border-color:rgba(80,70,40,.40); }
            check:checked { background:#55622f; color:#fff8e8; }
            """;
}
