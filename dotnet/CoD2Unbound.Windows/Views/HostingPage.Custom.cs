using CoD2Unbound.Core;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Automation;
using Microsoft.UI.Xaml.Automation.Peers;
using Microsoft.UI.Xaml.Controls;
using Microsoft.Windows.Storage.Pickers;

using static CoD2Unbound.Windows.Views.PagePresentation;

namespace CoD2Unbound.Windows.Views;

// Custom maps and mods in the Hosting form: the Custom files and Mod rows, the mod's game types, Player
// downloads and the "Maps and mods on this server" sheet. Every rule and sentence comes from the core
// (HostedContentPresentation, HostingCustom, HostingConfig); these views only show them.
public sealed partial class HostingPage
{
    private sealed partial class HostForm
    {
        private const string AddTag = "\u0001add";
        private string gameType;
        private string mod;
        private readonly ComboBox modChoice;
        private readonly ToggleSwitch allowDownload;
        private readonly TextBox downloadAddress;
        private readonly Button filesButton;
        private readonly TextBlock filesSummary = Caption("");
        private readonly TextBlock modDetail = Caption("");
        private readonly TextBlock downloadsLine = Caption("");
        private readonly TextBlock addressDetail = Caption("");
        private readonly StackPanel downloadsSection = new() { Spacing = 6 };
        private Grid? addressRow;
        private Button? addressGuide;
        private Button? showFiles;
        private HostedContent content = HostedContent.None;
        private bool contentLoaded;
        private InfoBar? roomWarning;
        private bool renderingCustom;

        private HostedContentPresentation Presentation => new(Current(), content);
        private bool ServerActive => page.hosting.IsActive(server.Id);

        private bool IsCustomMap(string map) =>
            !HostingCatalog.Maps.Contains(HostingCatalog.StockMap(map.ToLowerInvariant()));

        private IEnumerable<string> Playable() =>
            HostingCatalog.Maps.Concat(Presentation.CustomMaps.Select(item => item.Map));

        /// Said before the start: with this many files an Original server can't name them all to its players.
        private InfoBar RoomWarning()
        {
            var switchGame = page.Action("Host With CoD2x", () => { edition.SelectedItem = edition.Items[(int)GameEdition.Cod2x]; return Task.CompletedTask; }, "O");
            AutomationProperties.SetAutomationId(switchGame, "HostingRoomCod2x");
            roomWarning = new InfoBar { IsOpen = false, IsClosable = false, Severity = InfoBarSeverity.Warning,
                Title = HostingCustom.RoomTitle, Message = HostingCustom.RoomMessage, ActionButton = switchGame };
            AutomationProperties.SetAutomationId(roomWarning, "HostingRoomWarning");
            return roomWarning;
        }

        private StackPanel CustomRows()
        {
            filesSummary.VerticalAlignment = VerticalAlignment.Center;
            filesSummary.TextWrapping = TextWrapping.NoWrap;
            var files = FormRow("Custom files", Caption("Maps and mods for this server only."), Buttons(filesSummary, filesButton));
            var modRow = FormRow("Mod", modDetail, modChoice);
            return new StackPanel { Children = { files, new Border { Style = StyleFor("CardDivider"), Height = 1 }, modRow } };
        }

        private StackPanel PlayerDownloads()
        {
            var switchRow = FormRow("Let players download these files", downloadsLine, allowDownload);
            addressGuide = new Button { Content = "How To", AccessKey = "H" };
            AutomationProperties.SetName(addressGuide, "How to set up a web address for downloads");
            ToolTipService.SetToolTip(addressGuide, "Opens the server guide on GitHub");
            addressGuide.Click += async (_, _) => await page.shell.ShowProblemAsync(() => OpenAsync(HostingCatalog.CustomGuide.AbsoluteUri));
            addressRow = FormRow("Web address for faster downloads", null, addressGuide);
            addressRow.RowDefinitions.Add(new RowDefinition { Height = GridLength.Auto });
            addressRow.RowDefinitions.Add(new RowDefinition { Height = GridLength.Auto });
            addressRow.RowDefinitions.Add(new RowDefinition { Height = GridLength.Auto });
            addressRow.RowSpacing = 6;
            foreach (var (element, row) in new (FrameworkElement, int)[] { (downloadAddress, 1), (addressDetail, 2) })
            {
                Grid.SetRow(element, row);
                Grid.SetColumnSpan(element, 2);
                addressRow.Children.Add(element);
            }
            AutomationProperties.SetLiveSetting(addressDetail, AutomationLiveSetting.Polite);
            showFiles = new Button { Content = "Show Files in File Explorer", Style = StyleFor("SubtleLinkAction") };
            AutomationProperties.SetAutomationId(showFiles, "HostingShowFiles");
            showFiles.Click += async (_, _) => await page.shell.ShowProblemAsync(async () =>
            {
                if (page.hosting.HasServerFolder(server.Id))
                    await page.hosting.RevealServerFolderAsync(server.Id);
            });
            var title = GroupTitle("Player downloads");
            title.Margin = new Thickness(0, 8, 0, 0);
            downloadsSection.Children.Add(title);
            downloadsSection.Children.Add(Card(GroupRows(switchRow, addressRow)));
            downloadsSection.Children.Add(showFiles);
            downloadsSection.Visibility = Visibility.Collapsed;
            return downloadsSection;
        }

        private async Task LoadContentAsync()
        {
            try { content = await page.hosting.RefreshContentAsync(server.Id); }
            catch (Exception error) when (error is IOException or UnauthorizedAccessException) { content = HostedContent.None; }
            if (lifetime.IsCancellationRequested)
                return;
            contentLoaded = true;
            RenderCustom();
            RenderMaps();
            GiveKeyboardToStart();
#if UPDATE_FIXTURES
            await page.FixtureFormReadyAsync(this);
#endif
        }

        /// Everything that follows the custom files: the two Match rows, the game types, the downloads and Start.
        private void RenderCustom()
        {
            var presentation = Presentation;
            filesSummary.Text = presentation.Summary;
            filesButton.Content = content.IsEmpty ? "Add…" : "Edit…";
            AutomationProperties.SetHelpText(filesButton, presentation.Summary);
            RenderModChoice(presentation);
            modDetail.Text = presentation.ModDetail;
            modDetail.Style = StyleFor(presentation.MissingMod is null || Competitive ? "SecondaryCaption" : "NegativeText");
            RenderGameTypes(presentation);
            RenderDownloads();
            if (roomWarning is not null)
                roomWarning.IsOpen = presentation.OutOfRoom;
            Validate();
        }

        private void RenderModChoice(HostedContentPresentation presentation)
        {
            renderingCustom = true;
            modChoice.Items.Clear();
            if (Competitive)
            {
                modChoice.Items.Add(new ComboBoxItem { Content = ZpamTitle() });
                modChoice.SelectedIndex = 0;
                modChoice.IsEnabled = false;
                renderingCustom = false;
                return;
            }
            modChoice.IsEnabled = true;
            modChoice.Items.Add(new ComboBoxItem { Content = "None", Tag = "" });
            foreach (var file in presentation.Mods)
                modChoice.Items.Add(new ComboBoxItem { Content = file.DisplayName, Tag = file.Name });
            // A chosen mod that is gone still shows its name, so the warning below reads against it.
            if (presentation.MissingMod is not null)
                modChoice.Items.Add(new ComboBoxItem { Content = HostingCustom.Tidy(mod), Tag = mod });
            var divider = new ComboBoxItem { IsEnabled = false, IsTabStop = false, MinHeight = 9, Padding = new Thickness(0),
                Content = new Border { Style = StyleFor("CardDivider"), Height = 1, Width = 160 } };
            AutomationProperties.SetAccessibilityView(divider, AccessibilityView.Raw);
            modChoice.Items.Add(divider);
            modChoice.Items.Add(new ComboBoxItem { Content = "Add Maps or Mods…", Tag = AddTag });
            modChoice.SelectedItem = modChoice.Items.OfType<ComboBoxItem>()
                .FirstOrDefault(item => item.Tag is string tag && tag.Equals(mod, StringComparison.OrdinalIgnoreCase)) ?? modChoice.Items[0];
            renderingCustom = false;
        }

        private string ZpamTitle() => page.hosting.Zpam.State(SelectedLine) is { Phase: ZpamDownloadPhase.Ready } state
            ? $"zPAM {state.Version}" : "zPAM";

        /// The stock game types, then a heading over the chosen mod's own.
        private void RenderGameTypes(HostedContentPresentation presentation)
        {
            renderingCustom = true;
            type.Items.Clear();
            var types = presentation.GameTypes.ToList();
            // Until the server's files are read, a mod's game type stays as saved.
            if (!contentLoaded && types.All(item => item.Id != gameType))
                types.Add((gameType, HostingCatalog.GameTypeTitle(gameType)));
            ComboBoxItem? selected = null;
            bool headed = false;
            foreach (var (id, title) in types)
            {
                if (!headed && HostingCatalog.GameTypes.All(stock => stock.Id != id) && presentation.ActiveMod is { } active)
                {
                    var heading = new ComboBoxItem { IsEnabled = false, IsTabStop = false,
                        Content = new TextBlock { Text = $"From {active.DisplayName}", Style = StyleFor("SetupFactLabel") } };
                    AutomationProperties.SetName(heading, $"From {active.DisplayName}");
                    type.Items.Add(heading);
                    headed = true;
                }
                var item = new ComboBoxItem { Content = title, Tag = id };
                type.Items.Add(item);
                if (id == gameType)
                    selected = item;
            }
            selected ??= type.Items.OfType<ComboBoxItem>().First(item => item.Tag is string);
            gameType = (string)selected.Tag;
            type.SelectedItem = selected;
            renderingCustom = false;
        }

        private void RenderDownloads()
        {
            if (addressRow is null || addressGuide is null || showFiles is null)
                return;
            var presentation = Presentation;
            downloadsSection.Visibility = IsVisible(presentation.ShowsPlayerDownloads);
            downloadsLine.Text = presentation.DownloadsLine;
            addressRow.Visibility = IsVisible(presentation.ShowsDownloadAddress);
            bool on = allowDownload.IsOn;
            downloadAddress.IsEnabled = on;
            addressGuide.IsEnabled = on;
            addressRow.Opacity = on ? 1 : 0.55;
            var check = presentation.DownloadAddress;
            addressDetail.Text = check.Problem ?? presentation.DownloadAddressDetail;
            addressDetail.Style = StyleFor(check.Problem is null ? "SecondaryCaption" : "NegativeText");
            AutomationProperties.SetHelpText(downloadAddress, addressDetail.Text);
            showFiles.IsEnabled = page.hosting.HasServerFolder(server.Id);
        }

        private async Task ModChangedAsync()
        {
            if (renderingCustom || modChoice.SelectedItem is not ComboBoxItem { Tag: string tag })
                return;
            if (tag == AddTag)
            {
                RenderModChoice(Presentation);
                await page.shell.RunAsync(() => ShowFilesAsync());
                return;
            }
            var changed = Presentation.SelectMod(tag);
            mod = changed.Mod;
            gameType = changed.GameType;
            RenderCustom();
            RenderMaps();
        }

        /// The files a server edit left. The edit ran against the saved server, so the form keeps its own
        /// unsaved mod choice and rotation, less a mod or map that is no longer on the server.
        private void Apply(HostedFilesEdit edit)
        {
            mod = contentLoaded ? HostedContentEditor.FormMod(mod, content, edit.Content) : edit.Server.Mod;
            content = edit.Content;
            contentLoaded = true;
            var current = Current();
            gameType = HostingConfig.GameType(current, content);
            var playable = HostingConfig.Maps(current, content);
            maps.Clear();
            maps.AddRange(playable);
            RenderCustom();
            RenderMaps();
        }

        /// The "Maps and mods on this server" sheet. WinUI shows one dialog at a time, so the Replace alert
        /// takes the sheet's place and the sheet comes back after it.
        internal async Task ShowFilesAsync(HostingFileProblem? problem = null, string? notice = null, HostedReplacement? replacement = null)
        {
            while (true)
            {
                if (replacement is { } asked)
                {
                    replacement = null;
                    var alert = new ContentDialog
                    {
                        XamlRoot = page.XamlRoot, RequestedTheme = page.shell.DialogTheme, Title = asked.Title,
                        Content = Body(asked.Message), PrimaryButtonText = "Replace", CloseButtonText = "Keep Current",
                        DefaultButton = ContentDialogButton.Primary
                    }.AsAlert();
                    if (await alert.ShowSheetAsync() == ContentDialogResult.Primary)
                    {
                        var edit = await page.hosting.ReplaceFileAsync(Current(), asked, IsNew);
                        Apply(edit);
                        (problem, notice, replacement) = (edit.Problem, edit.Notice, edit.Replacement);
                        if (replacement is not null)
                            continue;
                    }
                }
                replacement = await ShowFilesSheetAsync(problem, notice);
                if (replacement is null)
                    return;
                (problem, notice) = (null, null);
            }
        }

        private async Task<HostedReplacement?> ShowFilesSheetAsync(HostingFileProblem? problem, string? notice)
        {
            HostedReplacement? replacing = null;
            string name = HostingConfig.Safe(this.name.Text, 64);
            var dialog = new ContentDialog
            {
                XamlRoot = page.XamlRoot, RequestedTheme = page.shell.DialogTheme, Title = "Maps and mods on this server",
                CloseButtonText = "Done"
            }.WithWidth("HostingFilesSheetWidth").WithSymbol("FluentStack",
                $"Players need these files to join “{name}”. Add .iwd map files, or a mod folder with .iwd files in it.");
            AutomationProperties.SetAutomationId(dialog, "HostingFilesSheet");
            var banner = new InfoBar { IsClosable = false, Severity = InfoBarSeverity.Error };
            AutomationProperties.SetLiveSetting(banner, AutomationLiveSetting.Assertive);
            var list = new StackPanel();
            var footer = Caption("");
            var running = Caption("Stop the server to add or remove its files.");
            var busy = new ProgressRing { Width = 18, Height = 18, IsActive = false, VerticalAlignment = VerticalAlignment.Center };
            AutomationProperties.SetName(busy, "Copying");
            // A Windows file dialog picks files or a folder, never both, so Add… offers the two.
            var add = new Button { AccessKey = "A" };
            AutomationProperties.SetName(add, "Add…");
            AutomationProperties.SetAutomationId(add, "HostingFilesAdd");
            add.Content = IconLabel("Add", "Add…", 14);
            var menu = new MenuFlyout { Placement = Microsoft.UI.Xaml.Controls.Primitives.FlyoutPlacementMode.TopEdgeAlignedLeft };
            var addFiles = new MenuFlyoutItem { Text = "Map Files (.iwd)…", AccessKey = "M" };
            var addFolder = new MenuFlyoutItem { Text = "Mod Folder…", AccessKey = "F" };
            addFiles.Click += async (_, _) => await page.shell.ShowProblemAsync(async () =>
            {
                var picker = new FileOpenPicker(page.shell.AppWindow.Id) { Title = "Choose .iwd map files" };
                // Any file, as on the Mac: one that isn't a game archive is refused with the reason.
                picker.FileTypeFilter.Add("*");
                var chosen = (await picker.PickMultipleFilesAsync()).Select(file => file.Path).ToArray();
                if (chosen.Length > 0)
                    await EditAsync(() => page.hosting.AddFilesAsync(Current(), chosen, IsNew));
            });
            addFolder.Click += async (_, _) => await page.shell.ShowProblemAsync(async () =>
            {
                var picker = new FolderPicker(page.shell.AppWindow.Id) { Title = "Choose a mod folder with .iwd files in it" };
                if ((await picker.PickSingleFolderAsync())?.Path is { } chosen)
                    await EditAsync(() => page.hosting.AddFilesAsync(Current(), [chosen], IsNew));
            });
            menu.Items.Add(addFiles);
            menu.Items.Add(addFolder);
            add.Flyout = menu;
            var actions = Buttons(add, busy);
            dialog.Content = new StackPanel { Spacing = 12, Children = { banner, list, footer, running, actions } };
            Render();
            await dialog.ShowSheetAsync();
            return replacing;

            void Render()
            {
                bool active = ServerActive;
                banner.IsOpen = problem is not null || notice is not null;
                banner.Title = problem?.Title ?? "";
                banner.Message = problem?.Message ?? notice ?? "";
                list.Children.Clear();
                if (content.IsEmpty)
                {
                    var icon = Fluent("Stack", 20);
                    icon.HorizontalAlignment = HorizontalAlignment.Center;
                    icon.Style = StyleFor("EmptyIcon");
                    icon.HorizontalAlignment = HorizontalAlignment.Center;
                    var heading = new TextBlock { Text = "No maps or mods yet", Style = StyleFor("BodyStrongTextBlockStyle"),
                        HorizontalAlignment = HorizontalAlignment.Center };
                    var detail = Caption("This server plays the stock maps. Add a map pack or a mod and its maps appear in Add Map.");
                    detail.TextAlignment = TextAlignment.Center;
                    detail.MaxWidth = 400;
                    list.Children.Add(Card(new StackPanel { Spacing = 8, Padding = new Thickness(16, 28, 16, 28),
                        Children = { icon, heading, detail } }));
                }
                else
                {
                    var rows = new StackPanel();
                    foreach (var file in content.Files)
                    {
                        if (rows.Children.Count != 0)
                            rows.Children.Add(new Border { Style = StyleFor("CardDivider"), Height = 1 });
                        rows.Children.Add(FileRow(file, active));
                    }
                    list.Children.Add(Card(new ScrollViewer { Content = rows, MaxHeight = 320,
                        VerticalScrollBarVisibility = ScrollBarVisibility.Auto }));
                }
                footer.Text = HostingCustom.Footer(content);
                running.Visibility = IsVisible(active);
                add.IsEnabled = !active && !busy.IsActive;
                // One accent action: Add when there is nothing yet, Done once there is.
                if (content.IsEmpty)
                    add.Style = StyleFor("AccentButtonStyle");
                else
                    add.ClearValue(FrameworkElement.StyleProperty);
                dialog.DefaultButton = content.IsEmpty ? ContentDialogButton.None : ContentDialogButton.Close;
            }

            Grid FileRow(HostedFile file, bool active)
            {
                var row = Columns(12, GridLength.Auto, new GridLength(1, GridUnitType.Star), GridLength.Auto, GridLength.Auto);
                row.Padding = new Thickness(14, 10, 14, 10);
                Put(row, 0, RowIconTile(Fluent(file.Kind == HostedFileKind.Mod ? "Folder" : "Stack", 14)));
                var badge = new Border { Style = StyleFor("EditionTag"), VerticalAlignment = VerticalAlignment.Center,
                    Child = new TextBlock { Text = file.Badge, Style = StyleFor("CaptionTextBlockStyle"), VerticalAlignment = VerticalAlignment.Center } };
                var title = new TextBlock { Text = file.DisplayName, TextTrimming = TextTrimming.CharacterEllipsis, VerticalAlignment = VerticalAlignment.Center };
                var words = new StackPanel { Spacing = 3, VerticalAlignment = VerticalAlignment.Center, Children =
                {
                    new StackPanel { Orientation = Orientation.Horizontal, Spacing = 6, Children = { title, badge } },
                    new TextBlock { Text = file.Detail, Style = StyleFor("SheetFactDetail"), MaxLines = 2 }
                } };
                Put(row, 1, words);
                var size = Caption(HostingCustom.Size(file.Bytes));
                size.VerticalAlignment = VerticalAlignment.Center;
                size.TextWrapping = TextWrapping.NoWrap;
                Put(row, 2, size);
                var remove = new Button { Content = "Remove", Style = StyleFor("SmallAction"), IsEnabled = !active && !busy.IsActive };
                AutomationProperties.SetName(remove, $"Remove {file.DisplayName} from this server");
                ToolTipService.SetToolTip(remove, active ? "Stop the server to remove its files"
                    : "Removes this server’s copy. Your own file stays where it is.");
                remove.Click += async (_, _) => await page.shell.ShowProblemAsync(() =>
                    EditAsync(() => page.hosting.RemoveFileAsync(Current(), file, IsNew)));
                Put(row, 3, remove);
                AutomationProperties.SetName(row, $"{file.DisplayName}, {file.Badge}, {HostingCustom.Size(file.Bytes)}");
                return row;
            }

            async Task EditAsync(Func<Task<HostedFilesEdit>> run)
            {
                busy.IsActive = true;
                Render();
                HostedFilesEdit edit;
                try { edit = await run(); }
                finally { busy.IsActive = false; }
                Apply(edit);
                (problem, notice) = (edit.Problem, edit.Notice);
                if (edit.Replacement is { } asked)
                {
                    replacing = asked;
                    dialog.Hide();
                    return;
                }
                Render();
                Announce(list, problem?.Title ?? notice ?? HostingCustom.Footer(content), "HostingFilesChanged");
            }
        }

#if UPDATE_FIXTURES
        internal HostedServer FixtureServer => Current();
        internal HostedContent FixtureContent => content;
        internal bool FixtureIsNew => IsNew;
        internal void FixtureApply(HostedFilesEdit edit) => Apply(edit);
        internal void FixtureOpenModMenu() => modChoice.IsDropDownOpen = true;
        internal void FixtureOpenGameTypes() => type.IsDropDownOpen = true;
        internal void FixtureOpenAddMap(string? leave)
        {
            if (leave is not null && maps.Remove(leave))
                RenderMaps();
            if (mapRows.Children.Count > 0 && mapRows.Children[^1] is Button { Flyout: Flyout picker } add)
            {
                // Scroll to the custom group, which follows the stock maps.
                picker.Opened += (_, _) =>
                {
                    if (picker.Content is StackPanel { Children: [_, ScrollViewer scroller, ..] })
                        scroller.DispatcherQueue.TryEnqueue(Microsoft.UI.Dispatching.DispatcherQueuePriority.Low,
                            () => scroller.ChangeView(null, scroller.ScrollableHeight, null, true));
                };
                picker.ShowAt(add);
            }
        }
        internal void FixtureSetAddress(string text) => downloadAddress.Text = text;
        internal void FixtureSetDownloads(bool on) => allowDownload.IsOn = on;
        internal Task FixtureStartAsync() => PersistAsync(startServer: true);
#endif
    }
}
