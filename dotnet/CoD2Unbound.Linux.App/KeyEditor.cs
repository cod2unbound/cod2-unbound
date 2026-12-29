using CoD2Unbound.Core;
using System.Runtime.InteropServices;
using static Gtk;

namespace CoD2Unbound.Linux;

internal sealed partial class Window
{
    const string KeyPrivacy = "Stored on this computer. For online key checks, the game can send your CD key, its hash and your anonymous-play setting to Activision. A server you join gets the hash.";
    const string KeyHint = "Spaces and dashes are fine. Look on the manual, the disc sleeve or in Steam under Manage › CD Keys.";

    [DllImport("libgtk-3.so.0")] static extern void gtk_entry_set_input_purpose(nint entry, int purpose);
    [DllImport("libgtk-3.so.0")] static extern void gtk_entry_set_activates_default(nint entry, bool activates);

    // Empty on every edit. Never put a previously stored value in a widget.
    static string EnteredKey(nint field) => Marshal.PtrToStringUTF8(gtk_entry_get_text(field)) ?? "";

    nint KeyForm(nint accept, out nint field)
    {
        nint feedback = Text(KeyHint, "muted");
        field = gtk_entry_new();
        gtk_entry_set_visibility(field, false);
        const int password = 8;
        gtk_entry_set_input_purpose(field, password);
        gtk_entry_set_activates_default(field, true);
        gtk_entry_set_placeholder_text(field, "20-character CD key");
        gtk_widget_set_hexpand(field, true);
        gtk_widget_set_sensitive(accept, false);
        On(field, "changed", (Click)((widget, _) =>
        {
            var (state, left) = CdKey.Check(EnteredKey(widget));
            gtk_widget_set_sensitive(accept, state == CdKeyState.Verified);
            gtk_label_set_text(feedback, state switch
            {
                CdKeyState.Typing => left == 1 ? "1 character to go." : $"{left} characters to go.",
                CdKeyState.Mismatch => "The characters don’t match. Check for a mistyped letter or number, especially 0 and O or 1 and I.",
                CdKeyState.Verified => $"{CdKey.LooksRight}. {CdKey.OnlineLater}",
                _ => KeyHint
            });
        }));
        return Stack(Text("CD key", "heading"), field, feedback, Separator(), Text(KeyPrivacy, "muted"));
    }

    nint KeyActions()
    {
        bool stored = app.Setup.HasStoredKey;
        bool canEdit = app.Ready && !launcher.Game.Running;
        List<nint> actions = [Text("CD key"), Text(stored ? "Saved on this computer" : "No key saved", "muted"), Space(),
            Button(stored ? "Replace Key…" : "Add Key…", async () =>
            {
                if (await EditKeyAsync()) Notice("CD key saved.");
            }, "quiet", canEdit)];
        if (stored) actions.Add(Button("Remove Key…", RemoveKeyAsync, "quiet", canEdit));
        var row = Row([.. actions]);
        return canEdit ? row : Stack(row, Text("Close the game before changing your CD key.", "muted"));
    }

    async Task RemoveKeyAsync()
    {
        if (!app.Ready || launcher.Game.Running || !app.Setup.HasStoredKey) return;
        if (!await AskAsync("Remove your saved CD key?",
            "This removes the key from this launcher. Keep your original key so you can enter it again for online play.",
            "Remove Key")) return;
        try
        {
            if (!await app.RemoveKeyAsync(confirmed: true)) { Notice("Close the game and try again."); return; }
            home = null;
            Notice("CD key removed.");
        }
        catch (Exception) { Notice("Couldn’t remove the saved key. Check your private storage and try again."); }
    }

    async Task<bool> EditKeyAsync(bool joining = false)
    {
        if (!app.Ready || launcher.Game.Running) { Notice("Close the game before changing your CD key."); return false; }
        bool replacing = app.Setup.HasStoredKey;
        string title = joining ? "Add your CD key to join" : replacing ? "Replace your CD key" : "Add your CD key";
        string action = joining ? "Save and Continue" : replacing ? "Replace Key" : "Save Key";
        nint dialog = gtk_dialog_new();
        nint field = 0;
        string input;
        try
        {
            gtk_window_set_transient_for(dialog, win);
            gtk_window_set_modal(dialog, true);
            gtk_window_set_title(dialog, title);
            gtk_dialog_add_button(dialog, "Cancel", -6);
            nint save = Widget(gtk_dialog_add_button(dialog, action, -3), "primary");
            gtk_dialog_set_default_response(dialog, -3);
            var contents = Card(Text(title, "heading"), Text(replacing
                ? "Your saved key stays in place until you choose Replace Key."
                : "Joining a server can require the 20 characters that came with your game."),
                KeyForm(save, out field));
            gtk_container_add(gtk_dialog_get_content_area(dialog), contents);
            gtk_widget_show_all(dialog);
            gtk_widget_grab_focus(field);
            if (gtk_dialog_run(dialog) != -3) return false;
            input = EnteredKey(field);
        }
        finally
        {
            if (field != 0) gtk_entry_set_text(field, "");
            gtk_widget_destroy(dialog);
        }
        try
        {
            if (!await app.ReplaceKeyAsync(input)) { Notice("Check the key and close the game before saving."); return false; }
            home = null;
            return true;
        }
        catch (Exception)
        {
            Notice("Couldn’t save your CD key. Check your private storage and try again.");
            return false;
        }
        finally { input = ""; }
    }
}
