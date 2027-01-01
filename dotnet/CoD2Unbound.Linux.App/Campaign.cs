using CoD2Unbound.Core;
using static Gtk;

namespace CoD2Unbound.Linux;

internal sealed partial class Window
{
    private bool campaignRunning;
    private const string CampaignBusy = "Close single-player before starting another game.";

    private async Task PlayCampaignAsync(CampaignProcess process, string[] arguments)
    {
        campaignRunning = true;
        try
        {
            if (await process.PlayAsync(arguments) is { } problem)
                Notice(problem);
        }
        finally
        {
            campaignRunning = false;
            Invalidate();
        }
    }

    private async Task CampaignAsync()
    {
        if (!CampaignProcess.Enabled || launcher.Game.Running || campaignRunning) return;
        string root = Path.Join(AppContext.BaseDirectory, "Campaign");
        string runtime = Path.Join(root, "runtime", "bin", "python3");
        var process = new CampaignProcess(root, File.Exists(runtime) ? runtime : "/usr/bin/python3",
            "campaign_client", app.Setup.DataPath, app.Folders.Data.Root);
        var access = await process.ReadAsync();
        if (closed || quitting || launcher.Game.Running) return;
        if (access.State == "missing")
        {
            if (await AskAsync("Choose your game folder",
                "We couldn’t find the campaign files. Choose the folder that contains your original game’s main folder. Your saved progress stays on this computer.",
                "Choose folder"))
            {
                await StartRepairAsync();
                if (repairOpen) await RepairPickAsync();
            }
            return;
        }
        if (access.Progress is not { } progress)
        {
            string? reason = access.SaveProblem;
            var dialog = CampaignDialog(reason is null ? "Single-player isn’t ready on this system" : "Checkpoint unavailable");
            string message = reason is null ? "You can still play multiplayer. Choose Launch on Home to open the game menu."
                : reason + " Load a saved game or start a new one. We’ll keep a copy of the old checkpoint.";
            var label = Text(message);
            gtk_label_set_max_width_chars(label, 55);
            gtk_container_add(gtk_dialog_get_content_area(dialog), Card(label));
            DialogAction(dialog, "Close", -6);
            if (reason is not null) DialogAction(dialog, "Open game menu", 1);
            gtk_widget_show_all(dialog);
            int answer = gtk_dialog_run(dialog);
            gtk_widget_destroy(dialog);
            if (answer == 1 && reason is not null && !closed && !quitting && !launcher.Game.Running)
                _ = PlayCampaignAsync(process, ["--menu"]);
            return;
        }
        var menu = new CampaignMenu(progress);
        while (!closed && !quitting && !launcher.Game.Running)
        {
            int answer = CampaignStep(menu, progress);
            if (answer is -6 or -4)
            {
                if (menu.Page == CampaignPage.Home || answer == -4) return;
                menu.Back();
                continue;
            }
            if (answer == 2) { menu.NewGame(); continue; }
            if (answer == 3) { menu.Select(); continue; }
            if (answer != 1) return;
            if (menu.Page == CampaignPage.Missions) { menu.ChooseDifficulty(); continue; }
            if (menu.Page == CampaignPage.Home && !menu.Returning) { menu.NewGame(); continue; }
            bool resume = menu.Page == CampaignPage.Home;
            if (!resume && !menu.Start()) continue;
            // Keep the command queue available for navigation and Close.
            if (!launcher.Game.Running && !campaignRunning &&
                progress.Arguments(resume ? CampaignChoice.Resume : menu.Choice) is { } arguments)
                _ = PlayCampaignAsync(process, arguments);
            return;
        }
    }

    private nint CampaignDialog(string title)
    {
        var dialog = Dialog();
        gtk_window_set_transient_for(dialog, win);
        gtk_window_set_modal(dialog, true);
        gtk_window_set_title(dialog, title);
        gtk_window_set_default_size(dialog, 520, -1);
        return dialog;
    }

    private int CampaignStep(CampaignMenu menu, CampaignProgress progress)
    {
        var dialog = CampaignDialog(menu.Title);
        var summary = Text(menu.Message);
        gtk_label_set_max_width_chars(summary, 55);
        var content = new List<nint> { Text("Single-player", "eyebrow"), Text(menu.Title, "heading"), summary };
        var options = new List<nint>();
        string primary;
        if (menu.Page is CampaignPage.Home or CampaignPage.Warning)
        {
            content.Add(Card(Text(menu.Summary)));
            primary = menu.Page == CampaignPage.Warning ? "Start over" : menu.Returning ? "Continue" : "Choose difficulty";
        }
        else
        {
            bool missions = menu.Page == CampaignPage.Missions;
            primary = missions ? "Choose difficulty" : "Start";
            int count = missions ? progress.Missions.Length : CampaignProgress.Difficulties.Length;
            for (int i = 0; i < count; ++i)
            {
                var item = missions ? progress.Missions[i] : null;
                string label = item is null
                    ? CampaignProgress.Difficulties[i] + "\n" + CampaignProgress.Descriptions[i]
                    : item.Title + "\n" + item.Chapter + (!item.Unlocked ? " · Locked"
                        : item.Rank == 0 ? "" : " · " + CampaignProgress.Difficulties[item.Rank - 1]);
                var option = gtk_radio_button_new_with_label_from_widget(options.FirstOrDefault(), label);
                gtk_widget_set_sensitive(option, item?.Unlocked ?? true);
                gtk_toggle_button_set_active(option, i == (missions ? menu.Mission : menu.Difficulty));
                options.Add(option);
            }
            var list = Scroll(Stack([.. options]));
            gtk_widget_set_size_request(list, -1, missions ? 320 : 230);
            content.Add(list);
        }
        gtk_container_add(gtk_dialog_get_content_area(dialog), Card([.. content]));
        DialogAction(dialog, menu.Page is CampaignPage.Home or CampaignPage.Warning ? "Cancel" : "Back", -6);
        if (menu.Page == CampaignPage.Home)
        {
            if (menu.Returning) DialogAction(dialog, "New game", 2);
            if (menu.CanSelect) DialogAction(dialog, "Mission select", 3);
        }
        Widget(DialogAction(dialog, primary, 1), menu.Page == CampaignPage.Warning ? "danger" : "primary");
        gtk_dialog_set_default_response(dialog, menu.Page == CampaignPage.Warning ? -6 : 1);
        gtk_widget_show_all(dialog);
        int answer = gtk_dialog_run(dialog);
        if (answer == 1 && options.Count > 0) menu.Pick(options.FindIndex(option => gtk_toggle_button_get_active(option) != 0));
        gtk_widget_destroy(dialog);
        return answer;
    }
}
