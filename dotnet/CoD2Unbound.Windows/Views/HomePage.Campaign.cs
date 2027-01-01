using CoD2Unbound.Core;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;

namespace CoD2Unbound.Windows.Views;

public sealed partial class HomePage
{
    private async void OnCampaign(object sender, RoutedEventArgs args) =>
        await shell.RunAsync(CampaignAsync, waitForBusyCommand: false);

    private async Task CampaignAsync()
    {
        if (!CampaignProcess.Enabled || session.ClientIsRunning || shell.CampaignRunning) return;
        string root = Path.Join(AppContext.BaseDirectory, "Campaign");
        string python = Path.Join(root, "runtime", "python.exe");
        if (!File.Exists(python))
        {
            string programs = Environment.GetFolderPath(Environment.SpecialFolder.ProgramFiles);
            if (Path.IsPathFullyQualified(programs))
                python = new[] { "Python314", "Python313", "Python312", "Python311", "Python310", "Python39" }
                    .Select(name => Path.Join(programs, name, "python.exe")).FirstOrDefault(File.Exists) ?? python;
        }
        while (IsLoaded && !session.ClientIsRunning)
        {
            var process = new CampaignProcess(root, python, "campaign_client.exe",
                session.Setup.DataPath, session.HomePath);
            var access = await process.ReadAsync();
            if (!IsLoaded || session.ClientIsRunning) return;
            if (access.State == "missing")
            {
                var files = new ContentDialog
                {
                    XamlRoot = XamlRoot, RequestedTheme = shell.DialogTheme,
                    Title = "Choose your game folder", PrimaryButtonText = "Choose folder",
                    CloseButtonText = "Cancel", DefaultButton = ContentDialogButton.Primary
                }.WithSymbol("FluentPerson", "We couldn’t find the campaign files. Choose the folder that contains your original game’s main folder. Your saved progress stays on this computer.");
                if (await files.ShowSheetAsync() != ContentDialogResult.Primary ||
                    await shell.PickFolderAsync() is not { } folder) return;
                var chosen = await session.RepairGameDataAsync(folder);
                if (chosen.State != SetupDataState.Found)
                    throw new IOException(chosen.Problem ?? "Choose the game folder that contains “main”.");
                continue;
            }
            if (access.Progress is not { } progress)
            {
                string? reason = access.SaveProblem;
                var problem = new ContentDialog
                {
                    XamlRoot = XamlRoot, RequestedTheme = shell.DialogTheme,
                    Title = reason is null ? "Single-player isn’t ready on this system" : "Checkpoint unavailable",
                    CloseButtonText = "Close", PrimaryButtonText = reason is null ? "" : "Open game menu"
                }.WithSymbol("FluentPerson", reason is null
                    ? "You can still play multiplayer. Choose Launch on Home to open the game menu."
                    : reason + " Load a saved game or start a new one. We’ll keep a copy of the old checkpoint.");
                if (await problem.ShowSheetAsync() == ContentDialogResult.Primary && reason is not null && IsLoaded)
                    shell.StartCampaign(process, ["--menu"]);
                return;
            }
            var choice = await CampaignChoiceAsync(progress);
            if (choice is null || !IsLoaded || session.ClientIsRunning) return;
            if (progress.Arguments(choice.Value) is { } arguments) shell.StartCampaign(process, arguments);
            return;
        }
    }

    private async Task<CampaignChoice?> CampaignChoiceAsync(CampaignProgress progress)
    {
        var menu = new CampaignMenu(progress);
        while (IsLoaded)
        {
            var dialog = new ContentDialog
            {
                XamlRoot = XamlRoot, RequestedTheme = shell.DialogTheme, Title = menu.Title,
                CloseButtonText = menu.Page is CampaignPage.Home or CampaignPage.Warning ? "Cancel" : "Back",
                DefaultButton = menu.Page == CampaignPage.Warning ? ContentDialogButton.Close : ContentDialogButton.Primary
            }.WithSymbol("FluentPerson", menu.Message);
            var body = new StackPanel { Spacing = 12 };
            bool chooseMission = false;
            if (menu.Page is CampaignPage.Home or CampaignPage.Warning)
            {
                body.Children.Add(new TextBlock { Text = menu.Summary, TextWrapping = TextWrapping.Wrap });
                if (menu.Page == CampaignPage.Warning) dialog.PrimaryButtonText = "Start over";
                else
                {
                    dialog.PrimaryButtonText = menu.Returning ? "Continue" : "Choose difficulty";
                    if (menu.Returning) dialog.SecondaryButtonText = "New game";
                    if (menu.CanSelect)
                    {
                        var select = new Button { Content = "Mission select" };
                        select.Click += (_, _) => { chooseMission = true; dialog.Hide(); };
                        body.Children.Add(select);
                    }
                }
            }
            else
            {
                bool missions = menu.Page == CampaignPage.Missions;
                dialog.PrimaryButtonText = missions ? "Choose difficulty" : "Start";
                var options = new StackPanel { Spacing = 6 };
                int count = missions ? progress.Missions.Length : CampaignProgress.Difficulties.Length;
                for (int i = 0; i < count; ++i)
                {
                    int index = i;
                    var item = missions ? progress.Missions[i] : null;
                    string label = item is null
                        ? CampaignProgress.Difficulties[i] + "\n" + CampaignProgress.Descriptions[i]
                        : item.Title + "\n" + item.Chapter + (!item.Unlocked ? " · Locked"
                            : item.Rank == 0 ? "" : " · " + CampaignProgress.Difficulties[item.Rank - 1]);
                    var option = new RadioButton
                    {
                        GroupName = "CampaignChoices", Content = new TextBlock { Text = label, TextWrapping = TextWrapping.Wrap },
                        IsEnabled = item?.Unlocked ?? true, IsChecked = index == (missions ? menu.Mission : menu.Difficulty),
                        HorizontalAlignment = HorizontalAlignment.Stretch
                    };
                    option.Checked += (_, _) => menu.Pick(index);
                    options.Children.Add(option);
                }
                body.Children.Add(new ScrollViewer { Content = options, MaxHeight = Math.Clamp(XamlRoot.Size.Height - 300, 150, 400) });
            }
            dialog.FitSheetBody(body);
            var answer = await dialog.ShowSheetAsync();
            if (chooseMission) { menu.Select(); continue; }
            if (answer == ContentDialogResult.None)
            {
                if (menu.Page == CampaignPage.Home) return null;
                menu.Back();
                continue;
            }
            if (menu.Page == CampaignPage.Home)
            {
                if (menu.Returning && answer == ContentDialogResult.Primary) return CampaignChoice.Resume;
                menu.NewGame();
            }
            else if (menu.Page == CampaignPage.Missions) menu.ChooseDifficulty();
            else if (menu.Start()) return menu.Choice;
        }
        return null;
    }
}
