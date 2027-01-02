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
        FcConfigAppFontAddFile(0, Asset("BigShouldersStencilDisplay-Bold.ttf"));
        FcConfigAppFontAddFile(0, Asset("CourierPrime-Regular.ttf"));
        FcConfigAppFontAddFile(0, Asset("CourierPrime-Bold.ttf"));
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
            if (gtk_css_provider_load_from_data(provider, (light ? LightStyle : DarkStyle) + "\n" + BaseStyle, -1, 0) == 0)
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
        if (svg == 0 || area == 0) return 0;
        cairo_save(cr);
        try { PaintScene(widget, cr); }
        finally { cairo_restore(cr); }
        return 0;
    }

    [DllImport(Cairo)] static extern void cairo_save(nint cr);
    [DllImport(Cairo)] static extern void cairo_restore(nint cr);
    [DllImport(Cairo)] static extern void cairo_translate(nint cr, double x, double y);

    void PaintScene(nint widget, nint cr)
    {
        int barHeight = gtk_widget_get_allocated_height(titleBar);
        if (widget != titleBar) cairo_translate(cr, 0, -barHeight);
        var (red, green, blue) = lightAppearance ? (239d / 255, 232d / 255, 216d / 255) : (13d / 255, 15d / 255, 12d / 255);
        double width = gtk_widget_get_allocated_width(widget);
        double height = gtk_widget_get_allocated_height(area) + barHeight;
        cairo_set_source_rgb(cr, red, green, blue);
        cairo_paint(cr);
        if (launcher.Desktop.Page == LinuxPage.Setup)
        {
            // The title bar and content paint separate clips of the same centered scene.
            double scale = Math.Max(width / 1440, height / 620);
            var scene = new Gtk.Rect((width - 1440 * scale) / 2, (height - 620 * scale) / 2,
                1440 * scale, 620 * scale);
            rsvg_handle_render_document(svg, cr, ref scene, 0);
            cairo_scale(cr, width, height);
            var vignette = cairo_pattern_create_radial(.5, .46, 0, .5, .46, .7);
            foreach (var (stop, alpha) in new[] { (0d, lightAppearance ? .75 : .55),
                (.6, lightAppearance ? .55 : .45), (1d, lightAppearance ? .30 : .25) })
                cairo_pattern_add_color_stop_rgba(vignette, stop, lightAppearance ? red : 0,
                    lightAppearance ? green : 0, lightAppearance ? blue : 0, alpha);
            cairo_set_source(cr, vignette);
            cairo_paint(cr);
            cairo_pattern_destroy(vignette);
            return;
        }
        cairo_scale(cr, width / 1440, height / 900);
        bool homeScene = launcher.Desktop.Page == LinuxPage.Home && !PlayerOpen && !jumpOpen &&
            !showHelp && launcher.Desktop.Review is null;
        if (!homeScene && !PlayerOpen && !jumpOpen) return;
        var view = new Gtk.Rect(0, 0, 1440, 620);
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
            return;
        }
        var shade = cairo_pattern_create_radial(720, 414, 0, 720, 414, 850);
        foreach (var (stop, alpha) in new[] { (0d, .86), (.65, .68), (1d, .40) })
            cairo_pattern_add_color_stop_rgba(shade, stop, lightAppearance ? red : .043,
                lightAppearance ? green : .051, lightAppearance ? blue : .041, alpha);
        cairo_set_source(cr, shade);
        cairo_paint(cr);
        cairo_pattern_destroy(shade);
        var gradient = cairo_pattern_create_linear(0, 0, 0, 900);
        foreach (var (stop, alpha) in new[] { (0d, 1d), (.195, 1d), (.33, .56), (.53, .20), (.68, 1d), (1d, 1d) })
            cairo_pattern_add_color_stop_rgba(gradient, stop, red, green, blue, alpha);
        cairo_set_source(cr, gradient);
        cairo_paint(cr);
        cairo_pattern_destroy(gradient);
        return;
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

    private const string DarkStyle = """
        @define-color ground #0d0f0c;
        @define-color panel #141711;
        @define-color glass #181a14;
        @define-color edge rgba(255,255,255,.11);
        @define-color soft rgba(255,255,255,.06);
        @define-color hover rgba(255,255,255,.12);
        @define-color ink #ece6d6;
        @define-color heading #f3ecdc;
        @define-color secondary #a9a28f;
        @define-color accent #e2bd72;
        @define-color control #c99a4c;
        @define-color good #9fc58d;
        @define-color bad #ff7a6b;
        @define-color top #e8c478;
        @define-color bottom #c4984c;
        @define-color prominent #1c170c;
        @define-color address #b9a982;
        """;

    private const string LightStyle = """
        @define-color ground #efe8d8;
        @define-color panel #f7f2e6;
        @define-color glass #f6f1e4;
        @define-color edge rgba(80,70,40,.16);
        @define-color soft rgba(80,70,40,.075);
        @define-color hover rgba(80,70,40,.12);
        @define-color ink #26251d;
        @define-color heading #1f1e17;
        @define-color secondary #615e51;
        @define-color accent #6b4a12;
        @define-color control #55622f;
        @define-color good #3a7236;
        @define-color bad #b3261e;
        @define-color top #5c6a33;
        @define-color bottom #46522a;
        @define-color prominent #fff8e8;
        @define-color address #7a5a1c;
        """;

    // Inherit gtk-font-name and the desktop's Pango hinting and antialiasing.
    // GTK suppresses CSS transitions when gtk-enable-animations is false.
    private const string BaseStyle = """
        window,dialog,menu,popover,tooltip {
            background:@ground; color:@ink; font-size:14px; text-shadow:none;
        }
        headerbar,headerbar:backdrop {
            background:@ground; border:0; box-shadow:none; min-height:36px; padding:0 10px;
        }
        headerbar#skybar,headerbar#skybar:backdrop { background:transparent; }
        dialog headerbar { border-bottom:1px solid @edge; }
        dialog .dialog-action-area { padding:8px; }
        dialog textview,dialog textview text { border-radius:8px; }
        progressbar trough,progressbar progress { min-height:5px; border-radius:4px; }
        progressbar.horizontal trough { min-width:90px; }
        headerbar button.titlebutton {
            padding:3px; min-width:20px; min-height:20px; border-radius:50%;
        }
        headerbar button.close:hover { background:@bad; color:@ground; }
        menu,popover,tooltip { background:@glass; border:1px solid @edge; padding:6px; border-radius:12px; }
        tooltip label,tooltip image { color:@ink; text-shadow:none; }
        menuitem { padding:6px 12px; border-radius:8px; color:@ink; }
        menuitem:hover,menuitem:hover label { background:@control; color:@prominent; }
        label,button label,button image,button drawingarea { color:inherit; text-shadow:none; }
        entry,button {
            background:@soft; color:@ink; border:1px solid @edge; border-radius:999px;
            padding:5px 13px; min-height:24px; min-width:0; box-shadow:none;
            font-size:13px; font-weight:600; transition:background-color 120ms ease;
        }
        button { -GtkButton-image-spacing:7; }
        entry,textview text { background:alpha(@ground,.75); color:@ink; caret-color:@accent; font-weight:400; }
        entry { border-radius:8px; padding:4px 10px; }
        entry#search { border-radius:999px; padding:5px 14px; }
        entry image { color:@secondary; }
        entry selection,textview text selection { background:@control; color:@prominent; }
        combobox button { padding:2px 10px; }
        combobox arrow { color:@secondary; }
        #quiet { background:transparent; border-color:transparent; box-shadow:none; }
        button:hover,button#quiet:hover,combobox button:hover { background:@hover; }
        button:active,button#quiet:active { background:alpha(@ink,.22); }
        button:disabled,entry:disabled,switch:disabled,scale:disabled { opacity:.45; }
        button:focus,entry:focus,switch:focus,scale:focus,checkbutton:focus,textview:focus {
            outline:3px solid alpha(@accent,.80); outline-offset:-2px;
        }
        entry:focus { border-color:@accent; box-shadow:0 0 0 3px alpha(@accent,.24); outline:none; }
        #primary {
            background:linear-gradient(to bottom,@top,@bottom); color:@prominent;
            border-color:alpha(@top,.7); box-shadow:0 3px 12px alpha(@bottom,.22);
        }
        #primary:hover { background:linear-gradient(to bottom,shade(@top,1.08),shade(@bottom,1.08)); }
        #primary:active { background:@bottom; }
        #primary:focus { outline-color:@prominent; outline-offset:-5px; }
        #selected { background:alpha(@control,.12); border-color:alpha(@control,.46); color:@accent; }
        #selected:hover { background:alpha(@control,.20); }
        #danger { color:@bad; }
        #warning { color:@accent; }
        #success { color:@good; }
        #title { font-size:30px; font-weight:700; letter-spacing:-.3px; color:@heading; }
        #home-title,#empty-title,#eyebrow,#brand,#screen-mode {
            font-family:"Big Shoulders Stencil Display"; font-weight:800; color:@heading;
        }
        #home-title { font-size:108px; letter-spacing:1px; }
        #empty-title { font-size:28px; letter-spacing:1px; }
        #eyebrow { font-size:15px; letter-spacing:3px; color:@accent; font-weight:700; }
        #screen-mode { color:#e7bf73; font-size:24px; letter-spacing:1px; }
        #brand { font-size:17px; letter-spacing:.5px; }
        #home-actions button { min-height:34px; padding:9px 26px; font-size:17px; }
        #chips button,#edition { background:alpha(@glass,.83); border:1px solid @edge; border-radius:999px; }
        #chips button:hover { background:@panel; }
        #edition { padding:0 6px 0 12px; }
        #chips #edition button { background:transparent; border:none; padding:2px 6px; }
        #placeholder { color:@secondary; }
        #find-server { background:alpha(@glass,.75); border-color:alpha(@ink,.22); }
        #find-server:hover { background:@glass; }
        #heading { font-size:17px; font-weight:700; color:@heading; }
        #name { font-weight:600; color:@heading; }
        #code,#stamp { font-family:"Courier Prime",monospace; color:@address; font-size:13px; }
        #stamp { font-size:12px; }
        #muted { color:@secondary; font-size:12px; }
        #body { color:@ink; font-size:14px; }
        #lead { color:@ink; font-size:16px; }
        #card,#footer,#sidebar,#empty,#notice {
            background:@panel; color:@ink; border:1px solid @edge; border-radius:20px; padding:18px;
        }
        #empty { padding:40px 18px; color:@accent; }
        #notice { padding:12px 16px; border-radius:14px; }
        #footer,#segments { padding:4px; border-radius:999px; background:@glass; border:1px solid @edge; }
        #footer { padding:10px; }
        #segments button { font-size:12px; padding:2px 10px; min-height:24px; border:0; background:transparent; }
        #segments button:hover { background:@soft; }
        #segments #selected { background:@hover; color:@heading; }
        #sidebar { margin:0 0 12px 12px; padding:12px; background:alpha(@glass,.95); border-radius:22px; }
        #sidebar button { border-radius:11px; padding:6px 10px; font-size:14px; font-weight:500; }
        #sidebar #selected { background:@hover; border-color:transparent; color:@heading; }
        #sidebar #selected drawingarea { color:@accent; }
        #page { padding:14px 28px 28px; }
        #card button { min-height:20px; padding:3px 10px; font-size:12px; }
        #card #thumbnail { padding:0; border-radius:9px; background:transparent; border-color:transparent; }
        #card #thumbnail:hover { border-color:@accent; }
        #card #quiet { color:@accent; }
        #card #segments #quiet { color:@secondary; }
        #card #segments #selected { color:@heading; }
        #section-rail { min-width:174px; padding-right:14px; border-right:1px solid @edge; margin-right:6px; }
        #section-rail button,#categories button { padding:5px 8px; border-radius:9px; font-size:13px; }
        #section-rail #muted { margin:3px 4px; }
        #section-rail button #muted { margin:0; font-size:11px; }
        #section-rail button#selected { border-color:alpha(@accent,.45); background:@soft; }
        #section-rail #draft { padding:9px; border:1px solid alpha(@accent,.45); background:@soft; border-radius:9px; }
        #host-panels #card { padding:13px; }
        #host-panels #body { font-size:13px; }
        #host-panels entry { min-width:72px; }
        #stat { padding:14px; background:@panel; border:1px solid @edge; border-radius:14px; }
        #categories { min-width:145px; }
        #categories button { border-radius:9px; font-weight:500; }
        #sidebar #player-plate { background:@soft; border:1px solid @edge; padding:9px 10px; }
        #sidebar #player-plate:hover { background:@hover; }
        #sidebar #player-plate #name { font-size:13px; }
        #sidebar #player-plate #muted { font-size:11px; }
        #sidebar #gold,#gold { color:@accent; }
        #sidebar #dog-tag { color:@secondary; }
        button#compact { padding:2px 9px; min-height:22px; font-size:12px; }
        button#news,button#tile { background:transparent; border-color:transparent; border-radius:9px; padding:3px; }
        button#news:hover,button#tile:hover { background:@soft; }
        button#news:active,button#tile:active { background:@hover; }
        #plate { border:1px solid @edge; border-radius:16px; padding:16px; background:@soft; }
        #plate drawingarea { color:@accent; }
        #server-tools button { padding:5px 9px; font-size:12px; }
        #server-tools #segments button { padding:4px 8px; }
        button#column { background:transparent; color:@secondary; border:0; padding:2px; font-size:12px; }
        button#column:hover { background:@soft; color:@accent; }
        #server-table button#tile { padding:8px; border-radius:14px; }
        #server-table button#gold,#server-table button#quiet { padding:5px 8px; background:transparent; border-color:transparent; }
        #server-table button#gold:hover,#server-table button#quiet:hover { background:@hover; }
        #server-table #badge { font-size:11px; padding:1px 5px; }
        #inspector { padding:14px; background:@panel; border:1px solid @edge; border-radius:20px; }
        #inspector button#quiet { padding:2px 6px; font-size:12px; }
        #inspector #map-name { color:@accent; font-size:12px; letter-spacing:1px; font-weight:700; }
        #inspector button#primary { min-height:32px; }
        #current-server { background:alpha(@control,.12); border-radius:12px; }
        #badge { background:@soft; color:@secondary; padding:2px 7px; border-radius:999px; font-size:12px; }
        separator { background:@soft; min-height:1px; }
        scrolledwindow,viewport,scrollbar { background:transparent; border:none; }
        scrollbar slider { background:alpha(@secondary,.55); border:0; border-radius:8px; min-width:6px; min-height:6px; }
        scrollbar slider:hover { background:@secondary; }
        switch,scale trough,progressbar trough,check {
            background:alpha(@ink,.16); border:1px solid @edge; border-radius:999px; box-shadow:none;
        }
        switch { min-width:40px; min-height:22px; padding:1px; font-size:0; }
        switch image { color:transparent; }
        switch slider,scale slider { background:#fffdf6; border:none; border-radius:50%; min-width:20px; min-height:20px; }
        switch:hover,check:hover { border-color:@accent; }
        scale.horizontal trough highlight,scale.horizontal trough highlight:backdrop {
            background-image:none; background-color:@control; box-shadow:none; border-color:@control;
        }
        progressbar.horizontal trough progress { background-image:none; background-color:@control; border-color:@control; }
        switch:checked,scale highlight,progressbar progress,check:checked { background:@control; color:@prominent; }
        check { min-width:16px; min-height:16px; border-radius:5px; }
        """;
}
