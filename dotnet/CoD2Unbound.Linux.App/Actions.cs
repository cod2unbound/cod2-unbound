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

    [DllImport(Toolkit)] static extern nint gtk_search_entry_new();
    [DllImport(Toolkit)] static extern nint gtk_switch_new();
    [DllImport(Toolkit)] static extern void gtk_switch_set_active(nint widget, bool value);
    [DllImport(Toolkit)] static extern int gtk_switch_get_active(nint widget);
    [DllImport(Toolkit)] static extern void gtk_button_set_alignment(nint button, float x, float y);

    static nint Segments(params nint[] items)
    {
        var group = Widget(Box(false, 2, items), "segments");
        gtk_widget_set_halign(group, 1);
        gtk_widget_set_valign(group, 3);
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
