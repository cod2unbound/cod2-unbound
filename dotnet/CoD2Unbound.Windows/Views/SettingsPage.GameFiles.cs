using CoD2Unbound.Core;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Automation;
using Microsoft.UI.Xaml.Automation.Peers;
using Microsoft.UI.Xaml.Controls;

using static CoD2Unbound.Windows.Views.PagePresentation;

namespace CoD2Unbound.Windows.Views;

// Settings › Game Data › Game files: the last check's answer, or the check while it runs, and the damaged files by
// name under the group. The check and its words are the core's (GameFilesChecker); this row only shows them.
public sealed partial class SettingsPage
{
    private readonly InfoBar filesBanner = new()
    {
        Severity = InfoBarSeverity.Error, IsClosable = false, IsOpen = true, Visibility = Visibility.Collapsed, Margin = new Thickness(0, 10, 0, 0)
    };
    private TextBlock? filesDetail;
    private ProgressBar? filesProgress;
    private StackPanel? filesActions;
    private bool? filesChecking;

    private void GameFilesRow()
    {
        filesDetail = Caption("");
        filesProgress = new ProgressBar { Height = 3, Margin = new Thickness(0, 8, 0, 0), Maximum = 1 };
        AutomationProperties.SetName(filesProgress, "Game files check");
        filesActions = Buttons();
        filesChecking = null;
        AutomationProperties.SetLiveSetting(filesBanner, AutomationLiveSetting.Polite);
        AutomationProperties.SetAutomationId(filesBanner, "SettingsGameFilesDamaged");
        UpdateProgressTheme();
        Row("Game files", null, filesActions, Fluent("ShieldCheckmark", 14),
            below: new StackPanel { Children = { filesDetail, filesProgress } });
        RefreshGameFiles();
        _ = session.GameFiles.RefreshAsync(session.Setup.DataPath);
    }

    internal void RefreshGameFiles()
    {
        if (detached || filesDetail is null || filesProgress is null || filesActions is null)
            return;
        var files = session.GameFiles;
        filesDetail.Text = GameFilesWords.Shown(files.Detail);
        filesProgress.Visibility = IsVisible(files.IsChecking);
        filesProgress.Value = files.Progress is { Total: > 0 } progress ? (double)progress.Done / progress.Total : 0;
        bool damaged = !files.IsChecking && files.Damaged > 0;
        filesBanner.Visibility = IsVisible(damaged);
        if (damaged && files.Result is { } found)
        {
            filesBanner.Title = GameFilesWords.Shown(GameFilesWords.BannerTitle(found.Damaged));
            filesBanner.Message = GameFilesWords.Shown(GameFilesWords.BannerText(found.Damaged));
        }

        // The buttons stay while the check runs, so the keyboard keeps its place on Cancel.
        if (files.IsChecking && filesChecking == true)
            return;
        bool focused = filesActions.Children.OfType<Button>().Any(button => button.FocusState != FocusState.Unfocused);
        filesActions.Children.Clear();
        Button action;
        if (files.IsChecking)
        {
            action = Action("Cancel", () => { files.Cancel(); return Task.CompletedTask; }, exclusive: false);
            AutomationProperties.SetName(action, "Cancel the check of the game files");
        }
        else
        {
            if (files.Result is not null)
                filesActions.Children.Add(FilesStatus(files.Damaged));
            action = Action("Verify Game Files", () => { files.Verify(); return Task.CompletedTask; }, exclusive: false);
            action.IsEnabled = session.Setup.Data.State == SetupDataState.Found;
        }
        AutomationProperties.SetAutomationId(action, "SettingsGameFiles");
        filesActions.Children.Add(action);
        if (focused)
            action.Focus(FocusState.Programmatic);
        filesChecking = files.IsChecking;
    }

    private static FrameworkElement FilesStatus(int damaged)
    {
        var words = SettingStatus(GameFilesWords.Status(damaged), damaged == 0);
        if (damaged == 0)
            return words;
        var icon = new FontIcon { Glyph = "\uE7BA", FontSize = 14, Foreground = words.Foreground, VerticalAlignment = VerticalAlignment.Center };
        AutomationProperties.SetAccessibilityView(icon, AccessibilityView.Raw);
        return new StackPanel { Orientation = Orientation.Horizontal, Spacing = 6, VerticalAlignment = VerticalAlignment.Center, Children = { icon, words } };
    }
}
