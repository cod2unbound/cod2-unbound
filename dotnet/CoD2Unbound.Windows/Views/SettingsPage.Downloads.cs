using CoD2Unbound.Core;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Automation;
using Microsoft.UI.Xaml.Automation.Peers;
using Microsoft.UI.Xaml.Controls;

using static CoD2Unbound.Windows.Views.PagePresentation;

namespace CoD2Unbound.Windows.Views;

// Settings › Game Data › Server downloads: the maps and mods the game downloaded from servers the player
// joined, with Remove and Remove All. The list, its words and what may be removed come from the core
// (ServerDownloadsReview); these views only show them.
public sealed partial class SettingsPage
{
    private Func<Task>? fillServerDownloads;

    /// The game downloads while this pane stands open behind it, so the row is read again when the game ends
    /// and when the launcher comes to the front. Nothing happens on another pane.
    internal void RefreshServerDownloads()
    {
        if (!detached && fillServerDownloads is { } fill)
            _ = fill();
    }

    private void ServerDownloadsRow()
    {
        var review = Action("Review…", () => ReviewServerDownloadsAsync());
        review.IsEnabled = false;
        AutomationProperties.SetName(review, "Review server downloads");
        AutomationProperties.SetAutomationId(review, "SettingsServerDownloads");
        Row("Server downloads", "Checking…", review, Fluent("ArrowDownload", 14));
        // The row's detail line is the second text of the row just added.
        var detail = Fields.Children[^1] is Border { Child: StackPanel rows } &&
            rows.Children[^1] is Border { Child: Grid layout } ? FindDetail(layout) : null;
        fillServerDownloads = FillAsync;
        _ = FillAsync();

        async Task FillAsync()
        {
            ServerDownloadsReview found;
            try { found = await session.ReviewServerDownloadsAsync(); }
            catch (Exception error) when (error is IOException or UnauthorizedAccessException)
            {
                if (detail is not null)
                    detail.Text = $"Couldn’t read the downloads. {error.Message}";
                return;
            }
            if (detail is not null)
                detail.Text = found.Summary;
            review.IsEnabled = found.CanReview;
            AutomationProperties.SetHelpText(review, found.Summary);
#if UPDATE_FIXTURES
            await SettingsFixture.DownloadsReadyAsync(this);
#endif
        }

        static TextBlock? FindDetail(Panel panel)
        {
            foreach (var child in panel.Children)
            {
                if (child is StackPanel { Children.Count: > 1 } lines && lines.Children[1] is TextBlock text)
                    return text;
                if (child is Panel inner && FindDetail(inner) is { } nested)
                    return nested;
            }
            return null;
        }
    }

    /// The review list. WinUI shows one dialog at a time, so Remove All's question takes the list's place
    /// and the list comes back after it.
    internal async Task ReviewServerDownloadsAsync(bool confirmFirst = false)
    {
        var review = await session.ReviewServerDownloadsAsync();
#if UPDATE_FIXTURES
        // The picture pass shows the running-game lock without starting the game.
        if (Platform.WindowsLauncherSession.HasFixtureHome &&
            Environment.GetEnvironmentVariable("COD2_UNBOUND_TEST_SETTINGS_VIEW") == "downloads-running")
            review = review with { GameRunning = true };
#endif
        string? notice = null;
        bool confirm = confirmFirst;
        while (true)
        {
            if (confirm)
            {
                confirm = false;
                var question = Dialog(review.RemoveAllTitle, Caption(review.RemoveAllMessage), ServerDownloadsReview.RemoveAllAction)
                    .AsAlert(destructive: true);
                question.DefaultButton = ContentDialogButton.Close;
                if (await question.ShowSheetAsync() == ContentDialogResult.Primary)
                {
                    var removal = await session.RemoveAllServerDownloadsAsync(review, Owner);
                    (review, notice) = (removal.Review, removal.Notice);
                }
            }
            var sheet = new ServerDownloadsSheet(this, review, notice);
            await sheet.ShowAsync();
            review = sheet.Review;
            notice = null;
            if (!sheet.RemoveAllRequested)
                break;
            confirm = true;
        }
        Render();
    }

    // The Settings window owns any Recycle Bin prompt Windows shows.
    private nint Owner => (nint)Microsoft.UI.Win32Interop.GetWindowFromWindowId(windowId);

    private sealed class ServerDownloadsSheet
    {
        private readonly SettingsPage page;
        private readonly ContentDialog dialog;
        private readonly InfoBar banner = new() { IsClosable = false };
        private readonly StackPanel rows = new();
        private readonly TextBlock footer = Caption("");
        private readonly Button removeAll = new() { Content = "Remove All…", AccessKey = "A" };
        private string? notice;

        internal ServerDownloadsReview Review { get; private set; }
        internal bool RemoveAllRequested { get; private set; }

        internal ServerDownloadsSheet(SettingsPage page, ServerDownloadsReview review, string? notice)
        {
            this.page = page;
            Review = review;
            this.notice = notice;
            removeAll.Style = StyleFor("NegativeButton");
            AutomationProperties.SetName(removeAll, "Remove all server downloads…");
            AutomationProperties.SetAutomationId(removeAll, "ServerDownloadsRemoveAll");
            AutomationProperties.SetLiveSetting(banner, AutomationLiveSetting.Polite);
            var intro = Caption("Maps and mods the game downloaded from servers you joined. If a server needs one again, the game downloads it again.");
            var heading = Columns(12, new GridLength(110), new GridLength(1, GridUnitType.Star), new GridLength(76), new GridLength(80), new GridLength(88));
            heading.Padding = new Thickness(14, 0, 14, 0);
            string[] titles = ["Folder", "Name", "Size", "Downloaded"];
            for (int column = 0; column < titles.Length; column++)
            {
                var title = new TextBlock { Text = titles[column], Style = StyleFor("SetupFactLabel") };
                AutomationProperties.SetAccessibilityView(title, AccessibilityView.Raw);
                Put(heading, column, title);
            }
            var list = Card(new ScrollViewer { Content = rows, MaxHeight = 210, VerticalScrollBarVisibility = ScrollBarVisibility.Auto });
            dialog = new ContentDialog
            {
                XamlRoot = page.XamlRoot, RequestedTheme = page.shell.DialogTheme, Title = "Server downloads",
                CloseButtonText = "Done", DefaultButton = ContentDialogButton.Close,
                Content = new StackPanel { Spacing = 10, Children = { banner, heading, list, footer, removeAll } }
            }.WithWidth("ServerDownloadsSheetWidth").WithSymbol("FluentArrowDownload", intro.Text);
            AutomationProperties.SetAutomationId(dialog, "ServerDownloadsSheet");
            removeAll.Click += (_, _) =>
            {
                RemoveAllRequested = true;
                dialog.Hide();
            };
            Render();
        }

        internal async Task ShowAsync() => await dialog.ShowSheetAsync();

        private void Render()
        {
            banner.IsOpen = Review.RunningMessage is not null || notice is not null;
            banner.Severity = notice is not null ? InfoBarSeverity.Error : InfoBarSeverity.Informational;
            banner.Message = notice ?? Review.RunningMessage ?? "";
            rows.Children.Clear();
            foreach (var item in Review.Items)
            {
                if (rows.Children.Count != 0)
                    rows.Children.Add(new Border { Style = StyleFor("CardDivider"), Height = 1 });
                rows.Children.Add(Row(item));
            }
            footer.Text = Review.Footer;
            removeAll.IsEnabled = Review.CanRemove;
        }

        private Grid Row(ServerDownloadItem item)
        {
            var row = Columns(12, new GridLength(110), new GridLength(1, GridUnitType.Star), new GridLength(76), new GridLength(80), new GridLength(88));
            row.Padding = new Thickness(14, 8, 14, 8);
            row.MinHeight = 44;
            var folder = new TextBlock { Text = item.Folder, Style = StyleFor("AddressText"), TextTrimming = TextTrimming.CharacterEllipsis, VerticalAlignment = VerticalAlignment.Center };
            var name = new TextBlock { Text = item.Name, TextTrimming = TextTrimming.CharacterEllipsis, VerticalAlignment = VerticalAlignment.Center };
            ToolTipService.SetToolTip(name, item.Name);
            var size = Caption(item.Size);
            size.VerticalAlignment = VerticalAlignment.Center;
            var date = Caption(item.Downloaded);
            date.VerticalAlignment = VerticalAlignment.Center;
            var remove = new Button { Content = "Remove", Style = StyleFor("SmallAction"), IsEnabled = Review.CanRemove,
                HorizontalAlignment = HorizontalAlignment.Right };
            AutomationProperties.SetName(remove, item.RemoveLabel);
            remove.Click += async (_, _) => await page.shell.ShowProblemAsync(async () =>
            {
                var removal = await page.session.RemoveServerDownloadAsync(Review, item, page.Owner);
                Review = removal.Review;
                notice = removal.Notice;
                Render();
                Announce(rows, notice ?? Review.Footer, "ServerDownloadsChanged");
            });
            Put(row, 0, folder);
            Put(row, 1, name);
            Put(row, 2, size);
            Put(row, 3, date);
            Put(row, 4, remove);
            AutomationProperties.SetName(row, $"{item.Folder}, {item.Name}, {item.Size}, downloaded {item.Downloaded}");
            return row;
        }

        private static Border Card(UIElement content) => new() { Style = StyleFor("GroupCard"), Child = content };
    }
}
