using CoD2Unbound.Core;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Automation;
using Microsoft.UI.Xaml.Automation.Peers;
using Microsoft.UI.Xaml.Controls;
using Windows.ApplicationModel.DataTransfer;
using static CoD2Unbound.Windows.Views.PagePresentation;

namespace CoD2Unbound.Windows.Views;

/// The way over GitHub's own form, for when the project's form takes no reports. The launcher itself sends nothing.
internal sealed class ProblemReportDialog : ContentDialog
{
    internal ProblemReportDialog(ProblemReport report)
    {
        DefaultStyleKey = typeof(ContentDialog);
        Title = "Report a problem";
        this.WithSymbol("SystemBug", "The form that needs no account can’t be used at the moment. This opens a new issue on GitHub in your browser instead, filled in with the details below. You need a GitHub account to post it.");
        PrimaryButtonText = "Open GitHub";
        SecondaryButtonText = "Copy Details";
        CloseButtonText = "Cancel";
        DefaultButton = ContentDialogButton.Primary;
        Resources["ContentDialogMaxWidth"] = 520d;
        Resources["ContentDialogMinWidth"] = 520d;

        var detail = new TextBlock
        {
            Text = report.Details, Style = StyleFor("CaptionTextBlockStyle"),
            TextWrapping = TextWrapping.Wrap, IsTextSelectionEnabled = true
        };
        AutomationProperties.SetName(detail, "Details that go in the report");
        var well = new Border
        {
            Style = StyleFor("FieldCard"), Child = detail, Padding = new Thickness(16, 14, 16, 14),
        };

        // Windows shows one ContentDialog at a time: this one closes and the report's takes its place.
        var save = new Button { Content = ProblemReportWords.Action };
        AutomationProperties.SetAutomationId(save, "ProblemReportSave");
        save.Click += (_, _) =>
        {
            SaveReport = true;
            Hide();
        };
        var file = new Border
        {
            Style = StyleFor("GroupCard"), Child = SettingRow(ProblemReportWords.RowTitle, ProblemReportWords.RowDetail, save, grouped: true)
        };
        var note = Caption("Never includes your CD key or your name.");
        note.Margin = new Thickness(6, 0, 0, 0);
        Content = new StackPanel
        {
            Spacing = 12,
            Children = { well, file, note }
        };

        var copyStyle = new Style(typeof(Button)) { BasedOn = StyleFor("DefaultButtonStyle") };
        copyStyle.Setters.Add(new Setter(AutomationProperties.NameProperty, "Copy details"));
        copyStyle.Setters.Add(new Setter(AutomationProperties.AutomationIdProperty, "ProblemReportCopyDetails"));
        SecondaryButtonStyle = copyStyle;

        int copyGeneration = 0;
        SecondaryButtonClick += async (_, args) =>
        {
            args.Cancel = true;
            int attempt = ++copyGeneration;
            SecondaryButtonStyle = null;
            try
            {
                CopyText(report.Details);
                SecondaryButtonText = "Copied";
            }
            catch (Exception error) when (error is IOException or UnauthorizedAccessException or System.Runtime.InteropServices.COMException)
            {
                SecondaryButtonText = "Couldn’t Copy";
            }
            await Task.Delay(1800);
            if (attempt == copyGeneration)
            {
                SecondaryButtonText = "Copy Details";
                SecondaryButtonStyle = copyStyle;
            }
        };
    }

    /// Save Problem Report… was chosen: the caller shows that dialog next.
    internal bool SaveReport { get; private set; }

    internal static void CopyText(string text)
    {
        var package = new DataPackage();
        package.SetText(text);
        Clipboard.SetContent(package);
        Clipboard.Flush();
    }

    internal static void AddCopyFeedback(Button button, string label, Func<Task<string>> read)
    {
        AutomationProperties.SetName(button, label);
        int generation = 0;
        button.Click += async (_, _) =>
        {
            int attempt = ++generation;
            try
            {
                CopyText(await read());
                button.Content = IconLabel("Check", "Copied", 16);
                AutomationProperties.SetName(button, "Copied");
                if (FrameworkElementAutomationPeer.CreatePeerForElement(button) is { } peer)
                    peer.RaiseNotificationEvent(AutomationNotificationKind.ActionCompleted,
                        AutomationNotificationProcessing.MostRecent, "Copied", label);
            }
            catch (Exception error) when (error is IOException or UnauthorizedAccessException or System.Runtime.InteropServices.COMException)
            {
                button.Content = "Couldn't copy";
                AutomationProperties.SetName(button, "Couldn't copy");
            }
            await Task.Delay(1800);
            if (attempt != generation)
                return;
            button.Content = IconLabel("Copy", label, 16);
            AutomationProperties.SetName(button, label);
        };
    }
}
