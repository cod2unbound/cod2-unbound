using System.Text;
using CoD2Unbound.Core;
using static Gtk;

namespace CoD2Unbound.Linux;

internal sealed partial class Window
{
    async Task SaveStatisticsAsync(string recording, LinuxRecordingDetails details)
    {
        if (details is not { Page: { } page, Reading: { Facts: not null } reading }) return;
        bool json = false, includeChat = false;
        string? problem = null;
        while (ReferenceEquals(launcher.Library.Recording, details) && launcher.Library.Selected?.Name == recording)
        {
            nint dialog = Dialog();
            string suggested = "";
            try
            {
                gtk_window_set_title(dialog, RecordingExport.SheetTitle);
                gtk_window_set_transient_for(dialog, win);
                gtk_window_set_modal(dialog, true);
                gtk_window_set_default_size(dialog, 520, -1);
                var kind = gtk_combo_box_text_new();
                gtk_combo_box_text_append_text(kind, "Table (CSV)");
                gtk_combo_box_text_append_text(kind, "JSON");
                gtk_combo_box_set_active(kind, json ? 1 : 0);
                RecordingAccessible(kind, "Kind of file");
                var chat = gtk_check_button_new_with_label("Include recorded chat");
                gtk_toggle_button_set_active(chat, includeChat);
                var explanation = Text("", "muted");
                var name = Text("", "code");
                void ShowKind()
                {
                    json = gtk_combo_box_get_active(kind) == 1;
                    gtk_widget_set_sensitive(chat, json);
                    suggested = RecordingExport.FileName(recording, json);
                    gtk_label_set_text(name, RecordingText.Isolated(RecordingText.Clean(suggested, 260)));
                    gtk_label_set_text(explanation, json ? RecordingExport.JsonDetail : RecordingExport.TableDetail);
                }
                ShowKind();
                On(kind, "changed", (Click)((_, _) => ShowKind()));
                List<nint> body = [Text(RecordingExport.SheetMessage(page.Title)),
                    Row(Text("Kind of file", "heading"), Space(), kind), explanation, chat,
                    Text("Name", "heading"), name, Text(RecordingExport.Note, "muted")];
                if (problem is not null) body.Add(Text(problem, "warning"));
                gtk_container_add(gtk_dialog_get_content_area(dialog), Card([.. body]));
                DialogAction(dialog, "Cancel", -6);
                Widget(DialogAction(dialog, "Save…", -3), "primary");
                gtk_dialog_set_default_response(dialog, -3);
                gtk_widget_show_all(dialog);
                if (gtk_dialog_run(dialog) != -3) return;
                includeChat = json && gtk_toggle_button_get_active(chat) != 0;
            }
            finally { gtk_widget_destroy(dialog); }

            problem = null;
            try
            {
                if (await dialogs.SaveFileAsync(RecordingExport.SheetTitle, suggested) is not { } target) continue;
                if (!ReferenceEquals(launcher.Library.Recording, details) || launcher.Library.Selected?.Name != recording)
                    break;
                await Task.Run(() =>
                {
                    string text = json ? RecordingExport.Json(reading, page, recording, includeChat) : RecordingExport.Table(page);
                    WriteStatistics(target, text);
                });
                Notice("Statistics saved.");
                return;
            }
            catch (Exception error) when (error is IOException or UnauthorizedAccessException or ArgumentException)
            {
                problem = "The statistics couldn’t be saved there. Choose a new file name or another folder.";
            }
        }
        Notice("This recording changed. Open it again before saving statistics.");
    }

    // The local picker checks the extension. Publish only a complete private file
    // inside that directory, without replacing an earlier export or following a link.
    static void WriteStatistics(string target, string text)
    {
        using var parent = LinuxGameFiles.OpenDirectory(Path.GetDirectoryName(target)!);
        string folder = LinuxGameFiles.Descriptor(parent);
        string temporary = Path.Join(folder, $".recording-{Guid.NewGuid():N}.partial");
        bool owned = false;
        try
        {
            using (var file = LinuxGameFiles.CreatePrivateFile(temporary, FileShare.None))
            {
                owned = true;
                file.Write(Encoding.UTF8.GetBytes(text));
                file.Flush(flushToDisk: true);
            }
            File.Move(temporary, Path.Join(folder, Path.GetFileName(target)), overwrite: false);
            owned = false;
        }
        finally { if (owned) File.Delete(temporary); }
    }
}
