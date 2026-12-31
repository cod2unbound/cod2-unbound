using CoD2Unbound.Core;
using CoD2Unbound.Windows.Platform;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Automation;
using Microsoft.UI.Xaml.Automation.Peers;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Media.Imaging;
using static CoD2Unbound.Windows.Views.PagePresentation;

namespace CoD2Unbound.Windows.Views;

public sealed partial class SettingsPage
{
    private void About()
    {
        var panel = new StackPanel { Spacing = 12, MaxWidth = 900 };
        Fields.Children.Add(panel);
        var mark = new Image { Width = 72, Height = 72, VerticalAlignment = VerticalAlignment.Top,
            Source = new BitmapImage(new Uri("ms-appx:///Assets/mark-48.png")) };
        var title = new TextBlock { Text = "COD2 UNBOUND", Style = StyleFor("StencilText"), FontSize = 40,
            TextWrapping = TextWrapping.Wrap };
        AutomationProperties.SetHeadingLevel(title, AutomationHeadingLevel.Level1);
        var copy = new Button { Content = IconLabel("Copy", "Copy Version Info", 16) };
        AutomationProperties.SetAutomationId(copy, "SettingsCopyVersionInfo");
        ToolTipService.SetToolTip(copy, "Copy the app and game versions, Windows version, graphics and display, as Report a Problem shows them.");
        ProblemReportDialog.AddCopyFeedback(copy, "Copy Version Info", async () => (await session.ReadProblemReportAsync()).Details);
        var version = Body("Version " + session.Version + (session.Build.Length == 0 ? "" : $" ({session.Build})"));
        version.VerticalAlignment = VerticalAlignment.Center;
        var saveReport = SaveReportAction();
        var versionGroup = new StackPanel { Spacing = 5, Children = { title, Buttons(version, copy, saveReport),
            Caption("Call of Duty 2 multiplayer, on every platform. Free and open source. You bring your own copy of the game.") } };
        var header = Columns(18, GridLength.Auto, new GridLength(1, GridUnitType.Star));
        Put(header, 0, mark);
        Put(header, 1, versionGroup);
        panel.Children.Add(header);

        var star = new GridLength(1, GridUnitType.Star);
        var cards = Columns(4, star, star, star);
        Put(cards, 0, AboutFact("Game versions", WindowsLauncherSession.IncludedVersions, "Both included"));
        Put(cards, 1, AboutFact("Requires", "Windows 10 build 19041 or later, or Windows 11", "x64"));
        bool direct3D = model.Renderer == CoD2Unbound.Core.WindowsRenderMode.Direct3D9;
        Put(cards, 2, AboutFact("Graphics", direct3D ? "Direct3D 9" : "DirectX 7",
            direct3D ? "DirectX 7 stays as a choice in Settings" : "Direct3D 9 is a choice in Settings"));
        panel.Children.Add(cards);

        var release = Action("Release Notes", () => OpenAsync("https://github.com/cod2unbound/cod2-unbound/releases"));
        var website = Action("Website", () => OpenAsync("https://github.com/cod2unbound/cod2-unbound"));
        var report = Action("Report a Problem…", () => shell.ShowProblemReportAsync(XamlRoot));
        var acknowledgements = Action("Acknowledgements", ShowAcknowledgementsAsync);
        foreach (var (button, icon) in new[] { (release, Fluent("Document", 16)), (website, SystemIcon("SystemGlobe", 16)),
            (report, SystemIcon("SystemBug", 16)), (acknowledgements, Fluent("People", 16)) })
        {
            string label = (string)button.Content;
            button.Content = IconLabel(icon, label);
            AutomationProperties.SetName(button, label);
        }
        AutomationProperties.SetAutomationId(report, "SettingsReportProblem");
        AutomationProperties.SetAutomationId(acknowledgements, "SettingsAcknowledgements");
        var shortcuts = Action("Show", () => KeyboardShortcutsDialog.ShowAsync(shell));
        var update = Action("Check for Updates…", () =>
        {
            Panes.SelectedItem = Panes.Items[4];
            return shell.RunUpdateAsync(install: false);
        }, exclusive: false);
        AutomationProperties.SetAutomationId(update, "SettingsAboutCheckUpdates");
        var actions = new StackPanel { Spacing = 8, Children =
        {
            Buttons(release, website, report),
            Buttons(acknowledgements, update),
            SettingRow("Help", null, Action("Open Help", () => OpenAsync(MainWindow.HelpUrl))),
            SettingRow("Keyboard shortcuts", null, shortcuts)
        } };
        if (TipPage.Link is { } tip)
            actions.Children.Add(SettingRow(TipPage.Title, $"{TipPage.Body} {TipPage.Opens}",
                Action(TipPage.Action, () => OpenAsync(tip.AbsoluteUri))));
        panel.Children.Add(actions);

        var built = new TextBlock { Text = "Built on", Style = StyleFor("BodyStrongTextBlockStyle") };
        AutomationProperties.SetHeadingLevel(built, AutomationHeadingLevel.Level2);
        panel.Children.Add(built);
        var components = new StackPanel();
        components.Children.Add(SettingRow("opencod2", WindowsAcknowledgements.Notices[0].Role, LicenceTag("No licence"), grouped: true));
        components.Children.Add(SettingRow("CoD2x", "The multiplayer community patch. Its behavior is the reference for the CoD2x edition.", grouped: true));
        components.Children.Add(SettingRow("SDL", "Windows, input and sound for the game.", LicenceTag("Zlib"), grouped: true));
        components.Children.Add(SettingRow("curl", "Downloads for the game over Windows TLS.", LicenceTag("curl"), grouped: true));
        components.Children.Add(SettingRow("Windows App SDK", "The launcher’s window and controls.", LicenceTag("MIT"), grouped: true));
        components.Children.Add(SettingRow("Typefaces", "Big Shoulders Stencil and Courier Prime.", LicenceTag("OFL-1.1"), grouped: true));
        panel.Children.Add(new Border { Style = StyleFor("FieldCard"), Padding = new Thickness(0), Child = components });
        panel.Children.Add(Caption("Call of Duty is a registered trademark of Activision Publishing, Inc. CoD2 Unbound is a community project and is not affiliated with or endorsed by Activision. No game content is included."));
    }

    private Button SaveReportAction()
    {
        var save = Action(ProblemReportWords.Action, () => shell.SaveProblemReportAsync(XamlRoot));
        save.Content = IconLabel(SystemIcon("SystemBug", 16), ProblemReportWords.Action);
        AutomationProperties.SetName(save, ProblemReportWords.Action);
        AutomationProperties.SetAutomationId(save, "SettingsSaveProblemReport");
        return save;
    }

    private static Border LicenceTag(string licence) => new()
    {
        Style = StyleFor("EditionTag"),
        Child = new TextBlock { Text = licence, Style = StyleFor("CaptionTextBlockStyle"), VerticalAlignment = VerticalAlignment.Center }
    };

    private static Border AboutFact(string label, string value, string footnote) =>
        new()
        {
            Style = StyleFor("FieldCard"),
            Child = new StackPanel { Spacing = 3, Children = { Caption(label),
                new TextBlock { Text = value, TextWrapping = TextWrapping.Wrap, Style = StyleFor("BodyStrongTextBlockStyle") },
                Caption(footnote) } }
        };

    private async Task ShowAcknowledgementsAsync()
    {
        var dialog = new ContentDialog
        {
            XamlRoot = XamlRoot, RequestedTheme = shell.DialogTheme, Title = "Acknowledgements",
            SecondaryButtonText = "Copy all", CloseButtonText = "Done", DefaultButton = ContentDialogButton.Close
        }.WithSymbol("SystemPeople", "CoD2 Unbound stands on other people’s work. Select one to read its licence.");
        dialog.Resources["ContentDialogMaxWidth"] = 600d;
        dialog.Resources["ContentDialogMinWidth"] = 600d;
        const double outlineSpace = 4;
        var list = new StackPanel { Spacing = 2, Padding = new Thickness(outlineSpace) };
        var body = new ScrollViewer
        {
            Content = list,
            HorizontalContentAlignment = HorizontalAlignment.Stretch,
            HorizontalScrollBarVisibility = ScrollBarVisibility.Disabled,
            VerticalScrollBarVisibility = ScrollBarVisibility.Auto,
            MaxHeight = XamlRoot is { } root ? Math.Clamp(root.Size.Height - 270, 160, 460) : 460,
            // Let the dialog cycle through the contents and the command buttons.
            IsTabStop = false
        };
        foreach (var notice in WindowsAcknowledgements.Notices)
        {
            var entry = new Button
            {
                HorizontalAlignment = HorizontalAlignment.Stretch, HorizontalContentAlignment = HorizontalAlignment.Stretch,
                Content = SettingRow(notice.Name, $"{notice.Author} · {notice.Licence}\n{notice.Role}",
                    Fluent("ChevronRight", 16), grouped: true)
            };
            AutomationProperties.SetName(entry, $"{notice.Name}, {notice.Author}, {notice.Licence}. {notice.Role}");
            entry.GotFocus += (_, _) => Reveal(entry);
            entry.Click += (_, _) => ShowLicence(notice, entry);
            list.Children.Add(entry);
        }
        dialog.SecondaryButtonClick += async (_, args) =>
        {
            args.Cancel = true;
            await shell.ShowProblemAsync(() =>
            {
                ProblemReportDialog.CopyText(WindowsAcknowledgements.ReadAll());
                dialog.SecondaryButtonText = "Copied";
                return Task.CompletedTask;
            });
            await Task.Delay(1800);
            dialog.SecondaryButtonText = "Copy all";
        };
        dialog.Content = body;
        dialog.Opened += (_, _) =>
        {
            if (list.Children.FirstOrDefault() is Button first)
                first.Focus(FocusState.Keyboard);
        };
        await dialog.ShowSheetAsync();

        void ShowLicence(WindowsNotice notice, Button entry)
        {
            var back = new Button { Content = IconLabel("ChevronLeft", "All acknowledgements", 16) };
            AutomationProperties.SetName(back, "All acknowledgements");
            back.GotFocus += (_, _) => Reveal(back);
            back.Click += (_, _) =>
            {
                FocusOnLoad(entry);
                body.Content = list;
            };
            var text = new TextBlock
            {
                Text = WindowsAcknowledgements.Read(notice), TextWrapping = TextWrapping.Wrap, IsTextSelectionEnabled = true, Style = StyleFor("Mono")
            };
            var label = new TextBlock { Text = notice.Name, Style = StyleFor("SectionTitle") };
            AutomationProperties.SetHeadingLevel(label, AutomationHeadingLevel.Level2);
            FocusOnLoad(back);
            body.Content = new StackPanel { Spacing = 8, Children =
            {
                back, label, Caption($"{notice.Author} · {notice.Licence}"), text
            } };
        }

        void Reveal(Control control)
        {
            var options = new BringIntoViewOptions { AnimationDesired = false };
            if (ReferenceEquals(body.Content, list))
            {
                // Include the system focus outline in the part of the list that must stay visible.
                options.TargetRect = control.TransformToVisual(list).TransformBounds(new global::Windows.Foundation.Rect(
                    -outlineSpace, -outlineSpace, control.ActualWidth + 2 * outlineSpace, control.ActualHeight + 2 * outlineSpace));
                list.StartBringIntoView(options);
            }
            else
                control.StartBringIntoView(options);
        }

        static void FocusOnLoad(Control control)
        {
            control.Loaded += OnLoaded;

            void OnLoaded(object sender, RoutedEventArgs args)
            {
                control.Loaded -= OnLoaded;
                control.Focus(FocusState.Programmatic);
            }
        }
    }
}
