using System.ComponentModel;
using System.Diagnostics;
using System.Runtime.InteropServices;

namespace CoD2Unbound.Linux;

internal sealed partial class Window
{
    readonly SteamSession steamSession = SteamSession.Current;
    delegate void EntryIconPress(nint entry, int position, nint ev, nint data);

    void AttachSteamKeyboard(nint entry, bool secret)
    {
        if (!steamSession.GamingMode || launcher.Hosting.LoopbackOnly || secret) return;
        const string hint = "Press Steam + X for the on-screen keyboard.";
        gtk_widget_set_tooltip_text(entry, hint);
        if (!steamSession.OfferKeyboard(launcher.Hosting.LoopbackOnly, secret)) return;

        const int secondary = 1;
        gtk_entry_set_icon_from_icon_name(entry, secondary, "input-keyboard-symbolic");
        gtk_entry_set_icon_tooltip_text(entry, secondary, "Open Steam keyboard (Steam + X)");
        On(entry, "icon-press", (EntryIconPress)((field, position, ev, _) =>
        {
            // Some initially plain fields mask themselves after a paste.
            if (closed || working || position != secondary || gtk_entry_get_visibility(field) == 0 ||
                ev == 0 || gdk_event_get_button(ev, out uint button) == 0 || button != 1) return;
            gtk_widget_grab_focus(field);
            if (!steamSession.RequestKeyboard(launcher.Hosting.LoopbackOnly, gtk_entry_get_visibility(field) == 0,
                activated: true, focused: gtk_window_get_focus(win) == field, AskRunningSteam))
                gtk_entry_set_icon_tooltip_text(field, secondary, hint);
        }));
    }

    // Match Steam's GTK input method. A generic URI handler could start Steam
    // when it is closed. No text from the field is passed to the client.
    static bool AskRunningSteam()
    {
        var start = new ProcessStartInfo("/usr/bin/steam")
        {
            UseShellExecute = false, WorkingDirectory = "/",
            ArgumentList = { "-if-running", "steam://open/keyboard" }
        };
        start.Environment.Remove("LD_LIBRARY_PATH");
        try
        {
            using var child = Process.Start(start);
            return child is not null;
        }
        catch (Exception error) when (error is Win32Exception or InvalidOperationException or IOException)
        {
            return false;
        }
    }

    [DllImport("libgtk-3.so.0")] static extern int gtk_entry_get_visibility(nint entry);
    [DllImport("libgtk-3.so.0")] static extern void gtk_entry_set_icon_from_icon_name(nint entry, int position, string name);
    [DllImport("libgtk-3.so.0")] static extern void gtk_entry_set_icon_tooltip_text(nint entry, int position, string text);
}
