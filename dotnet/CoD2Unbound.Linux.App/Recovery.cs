using CoD2Unbound.Core;
using static Gtk;

namespace CoD2Unbound.Linux;

internal sealed partial class Window
{
    // Do not refresh between a failed write and the user's decision. A read
    // can finish a staged journal, taking away the option to discard it.
    (string Title, string Summary)? failedSetting;

    void SaveSetting(ConfigStudioSession studio, ConfigProfileRead source, ConfigDocument document, string title,
        string? summary = null)
    {
        if (studio.State.Current is not { } current || current.Profile.Id != source.Profile.Id ||
            !source.Version.Matches(current.Version) || studio.State.Draft != null)
        {
            Notice("This loadout changed. Review it again before saving.");
            return;
        }
        studio.SetDraft(document);
        failedSetting = (title, summary ?? $"Changed {title}");
        ResolveSetting(studio);
    }

    void ResolveSetting(ConfigStudioSession studio, bool discard = false)
    {
        while (failedSetting is { } pending)
        {
            var (title, summary) = pending;
            try
            {
                if (discard) studio.DiscardSettingDraft();
                else studio.SaveSettingDraft(summary);
                failedSetting = null;
                Notice(discard ? "Change discarded." : $"Saved {title}.");
                return;
            }
            catch (Exception error) when (error is IOException or UnauthorizedAccessException)
            {
                nint dialog = Dialog();
                try
                {
                    gtk_window_set_title(dialog, "Couldn’t save this change");
                    gtk_window_set_transient_for(dialog, win);
                    gtk_window_set_modal(dialog, true);
                    string problem = error is ConfigProfileException ? error.Message :
                        "Check your loadout folder permissions and available space.";
                    gtk_container_add(gtk_dialog_get_content_area(dialog), Card(Text(title, "heading"),
                        Text(problem, "warning"), Text("Retry the same change or discard it and use the version on disk.")));
                    DialogAction(dialog, "Back to Configs", -6);
                    DialogAction(dialog, "Discard Change", 1);
                    Widget(DialogAction(dialog, "Try Again", -3), "primary");
                    gtk_dialog_set_default_response(dialog, -6);
                    gtk_widget_show_all(dialog);
                    int choice = gtk_dialog_run(dialog);
                    if (choice is not (1 or -3)) return;
                    discard = choice == 1;
                }
                finally { gtk_widget_destroy(dialog); }
            }
        }
    }

    nint SettingRecovery(ConfigStudioSession studio, string title)
    {
        Task Retry(bool discard)
        {
            ResolveSetting(studio, discard);
            return Task.CompletedTask;
        }
        return Card(Text("Unsaved change", "heading"), Text(title),
            Text(studio.IsReadOnly ? ConfigProfileException.ReadOnlyWhilePlaying :
                "Resolve this change before continuing to edit.", "warning"),
            Row(Button("Try Again", () => Retry(false), "primary", !studio.IsReadOnly),
                Button("Discard Change", () => Retry(true), "quiet", !studio.IsReadOnly)));
    }

    nint ReadRecovery(ConfigStudioSession studio, ConfigStudioReadProblem issue)
    {
        async Task ReviewAsync()
        {
            try
            {
                studio.InspectRecovery(issue.ProfileId!);
                if (await AskAsync("Keep the version on disk?",
                    "A change to this loadout was interrupted. Keeping the current files stores the interrupted change in the loadout’s recovery folder.",
                    "Keep Version on Disk"))
                {
                    if (!await LeaveAdvancedBindsAsync()) return;
                    studio.KeepDiskVersion();
                    Notice("Kept the version on disk.");
                }
            }
            catch (Exception error) when (error is IOException or UnauthorizedAccessException)
            {
                Notice("Couldn’t recover this change. Check that the loadout and its recovery files are still available.");
            }
        }
        return Card(Text("Couldn’t read this loadout", "warning"),
            Text("Retry the read or review an interrupted change. You can also choose another loadout."),
            Row(Button("Try Again", () => { studio.Refresh(); return Task.CompletedTask; }),
                Button("Review…", ReviewAsync, "quiet", issue.ProfileId != null && !studio.IsReadOnly)));
    }
}
