using System.Runtime.InteropServices;
using static Gtk;

namespace CoD2Unbound.Linux;

internal sealed partial class Window
{
    // Match the desktop file basename, including case. The archive and
    // AppImage can also run without an installed icon theme entry.
    const string DesktopId = "com.cod2unbound.App";

    [DllImport("libglib-2.0.so.0")] static extern void g_set_prgname(string name);
    [DllImport("libglib-2.0.so.0")] static extern void g_set_application_name(string name);
    [DllImport("libgdk-3.so.0")] static extern void gdk_set_program_class(string name);
    [DllImport("libgdk-3.so.0")] static extern void gdk_wayland_window_set_application_id(nint window, string name);
    [DllImport("libgtk-3.so.0")] static extern nint gtk_widget_get_window(nint widget);
    [DllImport("libgtk-3.so.0")] static extern int gtk_window_set_default_icon_from_file(string file, nint error);
    [DllImport("libgtk-3.so.0")] static extern nint gtk_header_bar_new();
    [DllImport("libgtk-3.so.0")] static extern void gtk_header_bar_set_show_close_button(nint bar, bool show);
    [DllImport("libgtk-3.so.0")] static extern void gtk_header_bar_set_has_subtitle(nint bar, bool hasSubtitle);
    [DllImport("libgtk-3.so.0")] static extern void gtk_header_bar_set_custom_title(nint bar, nint title);
    [DllImport("libgtk-3.so.0")] static extern void gtk_window_set_titlebar(nint window, nint bar);

    static void SetIdentity()
    {
        // GDK uses the process name as the Wayland app_id for windows
        // without a GtkApplication and as the instance half of WM_CLASS.
        g_set_prgname(DesktopId);
        g_set_application_name("CoD2 Unbound");
    }

    void FollowDesktopEntry()
    {
        if (displayType != "GdkWaylandDisplay") return;
        // Set the id on the surface before mapping, including when returning
        // from the game. Keep X11-only builds free of Wayland symbol lookups.
        On(win, "realize", (Click)((widget, _) =>
        {
            var surface = gtk_widget_get_window(widget);
            if (surface != 0) gdk_wayland_window_set_application_id(surface, DesktopId);
        }), true);
    }

    static nint Dialog()
    {
        var dialog = gtk_dialog_new();
        Header(dialog, showTitle: true);
        return dialog;
    }

    static nint Header(nint window, bool showTitle = false)
    {
        // Leave decoration-layout unset. GTK follows changes to the desktop
        // setting and owns drag, double-click, edge tiling and window state.
        var bar = gtk_header_bar_new();
        gtk_header_bar_set_has_subtitle(bar, false);
        if (!showTitle) gtk_header_bar_set_custom_title(bar, gtk_box_new(0, 0));
        gtk_header_bar_set_show_close_button(bar, true);
        gtk_window_set_titlebar(window, bar);
        return bar;
    }
}
