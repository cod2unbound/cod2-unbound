using CoD2Unbound.Core;
using static Gtk;

namespace CoD2Unbound.Linux;

internal sealed partial class Window
{
    private bool repairOpen;
    private string[]? repairCopies;
    private string? repairProblem;

    private async Task StartRepairAsync()
    {
        if (!app.Ready || launcher.Game.Running)
        {
            Notice("Finish setup and close the game before changing its folder.");
            return;
        }
        if (app.Settings.LastSettingsPane != 2) await SettingsPaneAsync(2);
        RepairClose();
        repairOpen = true;
        Navigate(LinuxPage.Settings);
    }

    private void RepairClose()
    {
        app.Repair.Cancel();
        repairOpen = false;
        repairCopies = null;
        repairProblem = null;
    }

    private Task RepairDismissAsync()
    {
        RepairClose();
        return Task.CompletedTask;
    }

    private nint RepairPanel()
    {
        var repair = app.Repair;
        if (repair.CanRetry)
            return Stack(Text("Game data", "heading"),
                Card(Text("Game files verified", "success"), Text(app.Setup.DataPath, "code"),
                    Text("This folder is ready. You can start the game from Home or review your server again in Servers."),
                    Row(Button("Done", RepairDismissAsync, "primary"))));

        List<nint> current = [Text("Current game folder", "eyebrow"), Text(app.Setup.DataPath, "code")];
        if (app.Setup.Data.State != SetupDataState.Found)
            current.Add(Text(app.Setup.Data.Problem ?? "Check this drive or choose another folder.", "warning"));
        else if (app.Check.Result is { Damaged.IsEmpty: false } result)
        {
            current.Add(Text(GameFilesWords.BannerTitle(result.Damaged), "warning"));
            current.Add(Text(GameFilesWords.BannerText(result.Damaged), "muted"));
        }
        current.Add(Text("Check the files after a repair, or choose another copy containing the main folder. No files are moved or downloaded.", "muted"));
        current.Add(Row(Button("Choose Folder…", RepairPickAsync), Button("Find Local Copies", RepairFindAsync),
            Button("Check Again", async () =>
            {
                repairProblem = null;
                await repair.CheckAgainAsync();
            })));
        List<nint> body = [Text("Change game folder", "heading"), Card([.. current])];
        if (repairProblem is { } problem) body.Add(Text(problem, "warning"));
        if (repairCopies is { } copies)
        {
            if (copies.Length == 0) body.Add(Text("No complete local copies found. Choose the folder yourself.", "muted"));
            else
            {
                int selected = Array.IndexOf(copies, repair.Proposed?.Path ?? app.Setup.DataPath);
                string[] labels = [.. copies.Select((path, i) => $"{i + 1}   " + (path.Length <= 60 ? path : "…" + path[^59..]))];
                body.Add(Card(Text("Local copies", "heading"),
                    Select(labels, selected, index => RepairProposeAsync(copies[index])),
                    Row(Button("Review Folder", () => RepairProposeAsync(copies[selected]), enabled: selected >= 0))));
            }
        }
        if (repair.Proposed is { } proposal)
        {
            List<nint> review = [Text("Folder to check", "eyebrow"), Text(proposal.Path, "code")];
            if (proposal.State == SetupDataState.Found)
            {
                review.Add(Text(SetupSession.FoundSummary, "success"));
                review.Add(Text("Use This Folder checks every archive before saving. This may take a minute. If a file is damaged, your previous selection stays in place.", "muted"));
            }
            else review.Add(Text(proposal.Problem ?? "Check this folder or choose another copy.", "warning"));
            body.Add(Card([.. review]));
        }
        if (launcher.Game.Running) body.Add(Text("Close the game before changing folders.", "warning"));
        body.Add(Row(Button("Cancel", RepairDismissAsync, "quiet"), Space(),
            Button("Use This Folder", RepairApplyAsync, "primary", repair.CanApply)));
        return Stack([.. body]);
    }

    private async Task RepairProposeAsync(string path)
    {
        repairProblem = null;
        await app.Repair.ProposeAsync(path);
    }

    private async Task RepairPickAsync()
    {
        if (await dialogs.PickFolderAsync("Choose the Call of Duty 2 folder") is not { } path) return;
        repairCopies = null;
        await RepairProposeAsync(path);
    }

    private async Task RepairFindAsync()
    {
        repairProblem = null;
        repairCopies = [.. (await app.Repair.DiscoverAsync()).Select(copy => copy.DataPath)];
    }

    private delegate void RepairResponse(nint dialog, int response, nint data);

    // Full reports each block on the verifier thread. Keep GTK updates infrequent,
    // but always show the first block of a new archive.
    private sealed class RepairProgress(GtkContext context, Action<GameFilesProgress> show) : IProgress<GameFilesProgress>
    {
        private string? file;
        private long next;

        public void Report(GameFilesProgress step)
        {
            long now = Environment.TickCount64;
            if (file == step.File && now < next) return;
            file = step.File;
            next = now + 150;
            context.Post(_ => show(step), null);
        }
    }

    private async Task RepairApplyAsync()
    {
        if (!app.Repair.CanApply) return;
        repairProblem = null;
        using var stop = new CancellationTokenSource();
        nint dialog = gtk_dialog_new();
        bool open = true;
        nint status = Text("Reading game archives…", "muted");
        gtk_window_set_transient_for(dialog, win);
        gtk_window_set_modal(dialog, true);
        gtk_window_set_title(dialog, "Verify Game Files");
        gtk_container_add(gtk_dialog_get_content_area(dialog), Card(Text("Checking game files", "heading"),
            status, Text("The folder is saved only after the files pass verification.", "muted")));
        nint button = gtk_dialog_add_button(dialog, "Stop", -6);

        // The desktop queue owns ApplyAsync until it settles. Stop must signal
        // the active check directly rather than enqueue another desktop command.
        void Stop()
        {
            if (!open || stop.IsCancellationRequested) return;
            gtk_widget_set_sensitive(button, false);
            gtk_label_set_text(status, "Stopping verification…");
            stop.Cancel();
        }

        On(dialog, "response", (RepairResponse)((_, _, _) => Stop()));
        On(dialog, "delete-event", (CloseCallback)((_, _, _) => { Stop(); return 1; }));
        On(dialog, "destroy", (Click)((_, _) =>
        {
            if (!open) return;
            open = false;
            stop.Cancel();
        }));
        var progress = new RepairProgress(ui, step =>
        {
            // A final notification may still be queued after the dialog closed.
            if (!open || stop.IsCancellationRequested) return;
            int percent = step.Total > 0 ? (int)Math.Clamp(100d * step.Done / step.Total, 0, 99) : 0;
            gtk_label_set_text(status, $"{percent}%  ·  {GameFilesWords.Checking(step)}");
        });
        try
        {
            gtk_widget_show_all(dialog);
            var choice = await app.Repair.ApplyAsync(stop.Token, progress);
            if (choice.State != SetupDataState.Found && app.Repair.Proposed is null)
                repairProblem = choice.Problem ?? "Check this folder again.";
        }
        catch (OperationCanceledException) when (stop.IsCancellationRequested)
        {
            repairProblem = "Verification stopped. Your previous folder is still selected.";
        }
        catch (InvalidOperationException)
        {
            repairProblem = "The active selection or running game changed. Close the game and check the folder again.";
        }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException)
        {
            repairProblem = "Couldn’t save the game folder. Check access to the folder and launcher settings, then try again.";
        }
        finally
        {
            if (open)
            {
                open = false;
                gtk_widget_destroy(dialog);
            }
        }
    }
}
