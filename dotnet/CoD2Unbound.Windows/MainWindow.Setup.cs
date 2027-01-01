using CoD2Unbound.Core;
using CoD2Unbound.Windows.Views;
using Microsoft.UI.Windowing;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;

using static CoD2Unbound.Windows.Views.PagePresentation;

namespace CoD2Unbound.Windows;

public sealed partial class MainWindow
{
    private (UIElement Page, bool PaneOpen)? setupReturnPage;

    internal async Task OpenSetupAgainAsync(LauncherPlace returnTo)
    {
        if (session.ClientIsRunning || session.SetupUpdating || session.ReviewingSetup)
            return;
        var previousPage = ContentFrame.Content as UIElement;
        bool paneOpen = Nav.IsPaneOpen;
        await session.StartSetupAgainAsync();
        if (previousPage is not null)
            setupReturnPage = (previousPage, paneOpen);
        if (AppWindow.Presenter is OverlappedPresenter { State: OverlappedPresenterState.Minimized } presenter)
            presenter.Restore();
        Activate();
        settingsWindow?.AppWindow.Hide();
        await NavigateAsync(LauncherPlace.Setup, cancelSetupTo: returnTo);
    }

    internal async Task ReturnFromSetupAsync(LauncherPlace destination)
    {
        if (setupReturnPage is { } previous)
        {
            setupReturnPage = null;
            Nav.IsPaneVisible = jumpEnabled = true;
            Nav.IsPaneOpen = previous.PaneOpen;
            ContentFrame.Content = previous.Page;
            if (destination == LauncherPlace.GameDataSettings)
                OpenSettingsWindow(SettingsPage.GameDataPane);
            else
                settingsWindow?.AppWindow.Show(activateWindow: false);
        }
        else
            await NavigateAsync(destination);
    }

    internal void FinishSetupReview()
    {
        if (setupReturnPage is null)
            return;
        setupReturnPage = null;
        settingsWindow?.Close();
    }

    internal async Task<GameStartState?> RunGameStartAsync(GameEdition edition, Func<Task<GameStartState>> start)
    {
        if (CampaignRunning)
        {
            ShowShellNotice(CampaignBusy, InfoBarSeverity.Informational);
            return null;
        }
        if (playerCard is not null)
            await playerCard.FlushNameAsync();
        while (true)
        {
            LaunchRecovery problem;
            try
            {
                var result = await start();
                if (result is not (GameStartState.NeedsSetup or GameStartState.MissingData))
                    return result;
                problem = session.RecoverLaunch(edition, "Choose a complete game data folder before launching.");
            }
            catch (Exception error) when (error is IOException or UnauthorizedAccessException or LaunchPlanException
                or System.ComponentModel.Win32Exception)
            {
                problem = session.RecoverLaunch(edition, error.Message);
            }
            if (!await FixLaunchAsync(problem))
                return null;
        }
    }

    private async Task<bool> FixLaunchAsync(LaunchRecovery problem)
    {
        string? folderError = null;
        while (true)
        {
            var content = new StackPanel { Spacing = 10, Children = { Body(problem.Kind == LaunchRecoveryKind.Files ? GameFilesWords.Shown(problem.Message) : problem.Message) } };
            if (problem.Path is { Length: > 0 } path)
                content.Children.Add(Caption(path));
            if (folderError is not null)
                content.Children.Add(new InfoBar { IsOpen = true, IsClosable = false, Severity = InfoBarSeverity.Error, Message = GameFilesWords.Shown(folderError) });
            bool saveReport = false;
            var help = new HyperlinkButton { Content = ProblemReportWords.Action, Padding = new Thickness(0) };
            Microsoft.UI.Xaml.Automation.AutomationProperties.SetAutomationId(help, "GameStartSaveReport");
            var kind = problem.Kind is LaunchRecoveryKind.Folder or LaunchRecoveryKind.Files ? UsageProblem.GameData : UsageProblem.GameStart;
            var question = Caption($"Need help with this? ({UsageEvent.ProblemCode(kind)})");
            question.VerticalAlignment = VerticalAlignment.Center;
            content.Children.Add(Buttons(question, help));
            var dialog = new ContentDialog
            {
                XamlRoot = DialogRoot, RequestedTheme = DialogTheme, Title = "The game couldn’t start",
                Content = content, DefaultButton = ContentDialogButton.Primary,
                PrimaryButtonText = problem.Kind switch
                {
                    LaunchRecoveryKind.Folder => "Choose Folder…",
                    LaunchRecoveryKind.Files => "Check Again",
                    LaunchRecoveryKind.MissingGame => "Open Download Page",
                    _ => "Try Again"
                },
                // Beside Check Again: another copy of the game is the other way out.
                SecondaryButtonText = problem.Kind == LaunchRecoveryKind.Files ? "Choose Folder…" : "Show Log", CloseButtonText = "Close"
            }.WithSymbol("SystemWarning", tone: SheetPresentation.Tone.Negative);
            help.Click += (_, _) =>
            {
                saveReport = true;
                dialog.Hide();
            };
            var answer = await ShowShellSheetAsync(dialog);
            if (saveReport)
            {
                await SaveProblemReportAsync();
                return false;
            }
            switch (answer)
            {
                case ContentDialogResult.Secondary when problem.Kind != LaunchRecoveryKind.Files:
                    await ShowGameStartLogAsync();
                    break;
                case ContentDialogResult.Secondary:
                case ContentDialogResult.Primary when problem.Kind == LaunchRecoveryKind.Folder:
                    if (await PickFolderAsync() is not { } folder)
                        break;
                    var chosen = await session.RepairGameDataAsync(folder);
                    if (chosen.State == SetupDataState.Found)
                        return true;
                    folderError = chosen.State == SetupDataState.InOwnFolder ? SetupSession.OwnFolderChosen(chosen.Path) : chosen.Problem ?? "Choose the Call of Duty 2 folder that contains “main”.";
                    break;
                case ContentDialogResult.Primary when problem.Kind == LaunchRecoveryKind.MissingGame:
                    await OpenAsync("https://cod2unbound.com/download");
                    return false;
                case ContentDialogResult.Primary:
                    return true;
                default:
                    return false;
            }
        }
    }

    private async Task ShowGameStartLogAsync()
    {
        string? log = null;
        try { log = await session.ReadLatestLogAsync(); }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException) { log = error.Message; }
        var text = new TextBox
        {
            Text = log ?? "There’s no game log for this launch yet.",
            IsReadOnly = true, AcceptsReturn = true, TextWrapping = TextWrapping.Wrap, MaxHeight = 320
        };
        Microsoft.UI.Xaml.Automation.AutomationProperties.SetName(text, "Last game log");
        await ShowShellSheetAsync(new ContentDialog
        {
            XamlRoot = DialogRoot, RequestedTheme = DialogTheme,
            Title = "Game log", Content = text, CloseButtonText = "Close", DefaultButton = ContentDialogButton.Close
        }.WithSymbol("FluentDocument"));
    }
}
