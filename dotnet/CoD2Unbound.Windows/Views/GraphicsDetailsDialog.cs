using CoD2Unbound.Core;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Automation;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Media;

namespace CoD2Unbound.Windows.Views;

/// Details… on a graphics start message: the launcher's two summary lines and the game's record exactly as written,
/// as read-only text to select or copy. Done is the default and the cancel button.
internal sealed class GraphicsDetailsDialog : ContentDialog
{
    internal GraphicsDetailsDialog(string details)
    {
        DefaultStyleKey = typeof(ContentDialog);
        Title = WindowsGraphicsMessages.DetailsTitle;
        this.WithSymbol("FluentDocument", WindowsGraphicsMessages.DetailsText);
        PrimaryButtonText = WindowsGraphicsMessages.CopyDetails;
        CloseButtonText = WindowsGraphicsMessages.Done;
        DefaultButton = ContentDialogButton.Close;
        Resources["ContentDialogMaxWidth"] = 560d;
        Resources["ContentDialogMinWidth"] = 560d;

        // The record's lines end in LF; the clipboard needs Windows line ends to keep them as lines.
        details = details.ReplaceLineEndings("\r\n");
        // AcceptsReturn first: a single-line text box keeps only the first line of the text it is given.
        var text = new TextBox
        {
            AcceptsReturn = true, IsReadOnly = true, TextWrapping = TextWrapping.NoWrap,
            FontFamily = new FontFamily("Consolas"), FontSize = 12, MaxHeight = 360
        };
        text.Text = details;
        ScrollViewer.SetVerticalScrollBarVisibility(text, ScrollBarVisibility.Auto);
        ScrollViewer.SetHorizontalScrollBarVisibility(text, ScrollBarVisibility.Auto);
        AutomationProperties.SetName(text, WindowsGraphicsMessages.DetailsTitle);
        AutomationProperties.SetAutomationId(text, "GraphicsDetailsText");
        Content = text;

        var copyStyle = new Style(typeof(Button));
        copyStyle.Setters.Add(new Setter(AutomationProperties.NameProperty, "Copy details"));
        copyStyle.Setters.Add(new Setter(AutomationProperties.AutomationIdProperty, "GraphicsDetailsCopy"));
        PrimaryButtonStyle = copyStyle;

        int copyGeneration = 0;
        PrimaryButtonClick += async (_, args) =>
        {
            args.Cancel = true;
            int attempt = ++copyGeneration;
            PrimaryButtonStyle = null;
            try
            {
                ProblemReportDialog.CopyText(details);
                PrimaryButtonText = "Copied";
            }
            catch (Exception error) when (error is IOException or UnauthorizedAccessException or System.Runtime.InteropServices.COMException)
            {
                PrimaryButtonText = "Couldn’t Copy";
            }
            await Task.Delay(1800);
            if (attempt == copyGeneration)
            {
                PrimaryButtonText = WindowsGraphicsMessages.CopyDetails;
                PrimaryButtonStyle = copyStyle;
            }
        };
    }
}
