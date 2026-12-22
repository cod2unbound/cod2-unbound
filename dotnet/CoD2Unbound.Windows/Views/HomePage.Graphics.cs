using CoD2Unbound.Core;
using CoD2Unbound.Windows.Platform;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Automation;
using Microsoft.UI.Xaml.Controls;
using static CoD2Unbound.Windows.Views.PagePresentation;

namespace CoD2Unbound.Windows.Views;

/// When the game stopped while starting its graphics, Home's InfoBar says why in place of "The game closed
/// unexpectedly": the shared core's title, message and buttons, with a quiet Details… that shows the game's record.
public sealed partial class HomePage
{
    private GraphicsStartNotice? shownGraphics;

    /// Shows the session's graphics message for the game that just ended. Returns false when there is none.
    private bool RenderGraphicsNotice(GameSessionState game)
    {
        if (game.Running || session.GraphicsNotice is not { } notice)
            return false;
        if (ReferenceEquals(notice, shownGraphics))
            return true;
        shownGraphics = notice;
        // This exit is explained here: the crash notice for the same exit stays away.
        shownExit = game.LastExit;
        var message = notice.Message;
        Toast.Title = message.Title;
        Toast.Message = message.Text;
        Toast.Severity = message.Information ? InfoBarSeverity.Informational : InfoBarSeverity.Warning;
        // The stock informational InfoBar is see-through, and Home's cards showed through "Now using …".
        if (message.Information)
            Toast.Background = Ink("PanelBrush");
        Toast.ActionButton = null;
        Toast.Content = GraphicsActions(notice);
        AutomationProperties.SetAutomationId(Toast, "GraphicsNotice");
        Toast.IsOpen = true;
        StartupTrace.Mark($"graphics notice kind={message.Kind} buttons={message.Buttons.Length}");
        // "Now using …" is said once: a later Home does not repeat it.
        if (message.Kind == GraphicsMessageKind.OtherModeKept)
            session.DismissGraphicsNotice(notice);
        return true;
    }

    private Grid GraphicsActions(GraphicsStartNotice notice)
    {
        var row = Columns(8, new GridLength(1, GridUnitType.Star), GridLength.Auto);
        row.Margin = new Thickness(0, 0, 0, 12);
        var details = new Button { Content = WindowsGraphicsMessages.DetailsButton, Style = StyleFor("QuietButton") };
        AutomationProperties.SetName(details, "Details");
        AutomationProperties.SetAutomationId(details, "GraphicsNoticeDetails");
        details.Click += async (_, _) => await shell.RunAsync(() => ShowGraphicsDetailsAsync(notice));
        row.Children.Add(details);

        var actions = new StackPanel { Orientation = Orientation.Horizontal, Spacing = 8, HorizontalAlignment = HorizontalAlignment.Right };
        foreach (var item in notice.Message.Buttons)
        {
            var button = new Button { Content = item.Title };
            AutomationProperties.SetName(button, item.Title.TrimEnd('…'));
            AutomationProperties.SetAutomationId(button, item.Action switch
            {
                GraphicsMessageAction.TryOtherMode => "GraphicsTryOtherMode",
                GraphicsMessageAction.OpenDisplaySettings => "GraphicsOpenDisplaySettings",
                GraphicsMessageAction.SaveProblemReport => "GraphicsSaveProblemReport",
                _ => "GraphicsOpenPage"
            });
            if (item.Address is { } address)
                AutomationProperties.SetHelpText(button, address);
            button.Click += async (_, _) => await RunGraphicsActionAsync(notice, item);
            actions.Children.Add(button);
        }
        Put(row, 1, actions);
        return row;
    }

    private async Task ShowGraphicsDetailsAsync(GraphicsStartNotice notice)
    {
        var dialog = new GraphicsDetailsDialog(notice.Details) { XamlRoot = shell.DialogRoot, RequestedTheme = shell.DialogTheme };
        if (await shell.ShowShellSheetAsync(dialog) == ContentDialogResult.Primary)
            await shell.SaveProblemReportAsync();
    }

    private Task RunGraphicsActionAsync(GraphicsStartNotice notice, GraphicsMessageButton item) => item.Action switch
    {
        GraphicsMessageAction.TryOtherMode => shell.RunAsync(async () =>
        {
            HideGraphicsNotice();
            await shell.RetryGraphicsAsync();
        }),
        GraphicsMessageAction.OpenDisplaySettings => shell.RunAsync(() =>
        {
            session.DismissGraphicsNotice(notice);
            HideGraphicsNotice();
            return shell.OpenSettingsPaneAsync("Display");
        }),
        GraphicsMessageAction.SaveProblemReport => shell.RunAsync(() => shell.SaveProblemReportAsync()),
        _ => shell.RunAsync(() => OpenAsync(item.Address!))
    };

    private void HideGraphicsNotice()
    {
        Toast.IsOpen = false;
        ResetToast();
    }

    /// Back to the plain toast: no title, no graphics buttons, the crash report button in its place.
    private void ResetToast()
    {
        Toast.Title = "";
        Toast.Content = null;
        Toast.ClearValue(InfoBar.BackgroundProperty);
        Toast.ActionButton = ToastReport;
        AutomationProperties.SetAutomationId(Toast, "");
    }
}
