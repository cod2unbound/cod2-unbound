using System.Runtime.InteropServices;
using static Gtk;

namespace CoD2Unbound.Linux;

internal sealed partial class Window
{
    // Common action titles have one symbol throughout the launcher. Callers
    // with variable text, such as a loadout name, supply their symbol directly.
    static string? ActionSymbol(string title) => title switch
    {
        "Launch" or "Join" or "Join…" or "Join again" or "Play" or "Watch" or "Watch From Here" or
            "Watch Here" or "Start Server" or "Start and Play" => "play",
        "Stop" or "Stop Checking" or "Stop Server" or "Stop refreshing" => "square",
        "Choose Key…" or "Change Key" => "keyboard",
        "Back to Binds" or "Back to Editor" => "chevron-left",
        "Clear Key" or "Remove" => "x",
        "Use This Key" or "Add Key" or "Replace Key" => "key-round",
        "Preview Report" => "eye",
        "Copy Text" => "copy",
        "Show on the Map" => "map",
        "Show Controls" => "sliders-horizontal",
        "Apply Edits" => "check",
        "Revert" => "rotate-ccw",
        "Discard" or "Discard Edits" or "Clear Draft" => "trash-2",
        "Move Up" => "chevron-up",
        "Move Down" => "chevron-down",
        "Logs" or "Show Log" or "Hide Log" or "Review Problem Report…" => "file-text",
        "Save Statistics…" or "Save Mouse Speed" => "save",
        "Show Kills" or "Kills" => "crosshair",
        "Network Addresses" or "Hide Network Addresses" => "network",
        "Check Saved Directory" or "Load Player Setups" => "user-round-search",
        "Locked" or "Lock" or "Lock Key" => "lock",
        "Check server" or "Check Now" => "refresh-cw",
        "Add Colours…" or "Hide Colours" => "tags",
        "Write a server.cfg…" or "Save…" => "save",
        "Add to Steam…" => "gamepad-2",
        "Back to About" or "Back to Server" => "chevron-left",
        "Preview" or "View" or "Review Report" => "eye",
        "Next Map" => "arrow-right",
        "Generate" or "Change Key…" or "Add Key…" => "key-round",
        "Save Setup" or "Export" or "Export Server…" => "upload",
        "Get Started" or "Continue" or "Open CoD2 Unbound" => "arrow-right",
        "Pause" => "pause",
        "Home" => "house",
        "Servers" or "Find a Server" or "Open Servers" => "radio",
        "Library" or "Open Library" or "Add to Library" => "library",
        "Configs" or "Open Configs" or "Loadouts" or "Choose in Configs" => "layers",
        "Settings" or "Edit Settings" or "General" => "settings",
        "Jump to…" or "Search" or "Find Local Copies" => "search",
        "Player" => "user-round",
        "Players" or "Player Setups" => "users",
        "Display" or "Open Display Settings" => "monitor",
        "Game Data" or "Game Data…" or "Open Game Data" => "hard-drive",
        "Privacy" or "Privacy settings…" => "shield-check",
        "Refresh" or "Refresh Displays" or "Refresh Matches" or "Refresh This Server" or "Refresh Preview" or
            "Refresh status" or "Updates" or "Open Updates" or "Try Again" or "Try again" or "Retry" or
            "Check Again" or "Reload Binds" or "Reload Servers" => "refresh-cw",
        "Advanced" or "Expert" => "square-terminal",
        "About" or "Details" or "Acknowledgements" => "info",
        "Report a Problem…" or "Describe Problem…" => "bug",
        "Help" => "circle-help",
        "Keyboard Shortcuts" or "Binds" or "Keys" or "Verify Keyboard…" => "keyboard",
        "Mouse" => "mouse",
        "What's New" => "newspaper",
        "Recent" or "History" => "history",
        "All" or "List" => "list",
        "Visual" => "layout-grid",
        "Favorites" or "Add to Favorites" => "star",
        "Hosting" or "Server" => "server",
        "Filters" => "list-filter",
        "Connect to Address…" => "link",
        "New" or "New Bind" or "New Server" or "Add Map" or "Add Row" or "Add Map File…" or "Add Mod Folder…" => "plus",
        "Copy Address" or "Copy Code" or "Copy File" or "Copy Image" or "Copy Join Link" or "Copy Local Address" or
            "Copy Setup Link" or "Copy Version Info" or "Duplicate" => "copy",
        "Share" => "share-2",
        "Import Profile…" or "Import Config…" or "Choose Config…" or "Choose Profile…" or "Choose a File…" => "file-input",
        "Paste Config" => "clipboard-paste",
        "Guided" => "sliders-horizontal",
        "Check-up" or "Check a Config" or "Check Loadout" or "Check loadout" or "Verify Game Files" => "circle-check",
        "Fix" or "Fix All" => "wrench",
        "Edit Bind" or "Edit as Text" or "Rename" => "pencil",
        "Trash" or "Move to Trash" or "Move All to Trash" or "Delete Permanently…" or "Delete Server" => "trash-2",
        "Matches" or "Match" => "trophy",
        "Demos" or "Open Recording…" => "film",
        "Screenshots" => "image",
        "Map" or "Show on Map" or "Whole Map" => "map",
        "Heat Map" => "chart-no-axes-column",
        "Show Demos Folder" or "Show Logs" or "Show in Files" or "Open Folder" or "Server Folder" or
            "Show in Folder" or "Choose Folder…" or "Change Folder…" or "Choose Another Folder…" => "folder-open",
        "Open Release Page" or "Open in Browser" or "Install in Steam…" => "external-link",
        "Downloads" or "Server Downloads…" or "Get zPAM…" => "download",
        "Save" or "Save Bind" or "Save Server" or "Save Options" or "Save Note" or "Save Snapshot" or "Save Config…" => "save",
        "Restore" or "Restore Defaults" or "Undo" or "Undo Edits" or "Undo Fixes" or "Undo Import" => "rotate-ccw",
        "Back" or "Previous" or "Previous Page" or "Previous Round" => "chevron-left",
        "Next" or "Next Page" or "Next Round" => "chevron-right",
        "Done" or "Apply" or "Use for Next Game" or "Use This Folder" => "check",
        "Close" or "Dismiss" or "Clear" or "Close details" => "x",
        _ => null
    };

    nint DialogAction(nint dialog, string label, int response)
    {
        var button = gtk_dialog_add_button(dialog, label, response);
        return ActionSymbol(label) is { } icon ? WithSymbol(button, icon) : button;
    }

    [DllImport(Toolkit)] static extern nint gtk_search_entry_new();
    [DllImport(Toolkit)] static extern nint gtk_switch_new();
    [DllImport(Toolkit)] static extern void gtk_switch_set_active(nint widget, bool value);
    [DllImport(Toolkit)] static extern int gtk_switch_get_active(nint widget);
    [DllImport(Toolkit)] static extern void gtk_button_set_alignment(nint button, float x, float y);

    [DllImport(Toolkit)] static extern int gtk_widget_is_sensitive(nint widget);

    nint Choices(string[] labels, int index, Func<int, Task> change) =>
        Segments([.. labels.Select((label, i) => Button(label,
            () => i == index ? Task.CompletedTask : change(i), i == index ? "selected" : "quiet", icon: ""))]);

    nint Segments(params nint[] items)
    {
        var group = Widget(Box(false, 2, items), "segments");
        gtk_widget_set_halign(group, 1);
        gtk_widget_set_valign(group, 3);
        CloseCallback move = (button, ev, _) =>
        {
            if (gdk_event_get_keyval(ev, out uint key) == 0 || gdk_event_get_state(ev, out uint state) == 0 ||
                (state & 0x1C0000CD) != 0) return 0;
            int delta = Marshal.PtrToStringUTF8(gdk_keyval_name(key)) switch { "Left" => -1, "Right" => 1, _ => 0 };
            if (delta == 0) return 0;
            int start = Array.IndexOf(items, button);
            for (int step = 1; step < items.Length; step++)
            {
                var item = items[(start + step * delta + items.Length) % items.Length];
                if (gtk_widget_is_sensitive(item) == 0) continue;
                gtk_widget_grab_focus(item);
                break;
            }
            return 1;
        };
        foreach (var item in items) On(item, "key-press-event", move);
        return group;
    }

    nint Empty(string icon, string title, string detail)
    {
        var heading = Text(title, "empty-title");
        var hint = Text(detail, "muted");
        gtk_label_set_xalign(heading, .5f);
        gtk_label_set_xalign(hint, .5f);
        gtk_label_set_justify(hint, 2);
        return Widget(Box(true, 8, Icon(icon, 28), heading, hint), "empty");
    }
}
