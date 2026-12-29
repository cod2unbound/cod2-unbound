using System.Collections.Immutable;
using System.Collections.ObjectModel;
using CoD2Unbound.Core;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Automation;
using Microsoft.UI.Xaml.Automation.Peers;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Documents;
using Microsoft.UI.Xaml.Media;

using static CoD2Unbound.Windows.Views.PagePresentation;

namespace CoD2Unbound.Windows.Views;

public sealed partial class HostingPage
{
    private sealed class Dashboard
    {
        private static readonly GridLength Fill = new(1, GridUnitType.Star);
        private readonly HostingPage page;
        private readonly HostedServer server;
        private readonly Button join;
        private readonly Func<Task> edit;
        private readonly StackPanel joinRows = new() { Spacing = 1 };
        private readonly ListView playerRows = PlayerList();
        private readonly ObservableCollection<Border> inlineRows = [];
        private readonly Border emptyPlayers = SettingRow("No one is on the server yet", "Share a code or an address from above.", grouped: true);
        private readonly Border morePlayers;
        private readonly TextBlock morePlayerCount = Body("");
        private readonly Button showAllPlayers = new();
        private readonly TextBlock playersValue = NumberValue();
        private readonly Run playerCount = new();
        private readonly Run playerLimit = new() { FontSize = 18 };
        private readonly TextBlock mapValue = Heading("");
        private readonly TextBlock gameType = Caption("");
        private readonly TextBlock log = MonoCaption("Waiting for the server log…");
        private readonly ScrollViewer tail;
        private readonly TextBlock full = Caption("Server is full.");
        private HostedJoinAddresses? lastAddresses;
        private Guid? lastInvitation;
        private HostedPhase? lastPhase;
        private bool lastWifi;
        private HostedLookup? lastLookup;
        private int inlineLimit = 6;
        /// Look Again is gone while the list is asked: the button that has the keyboard meanwhile, and the one it goes back to.
        private (string Now, string Back)? keyboard;

        internal Grid Stats { get; } = Columns(14, Fill, Fill, Fill, Fill);
        internal Grid Content { get; } = Columns(20, Fill, Fill);

        internal Dashboard(HostingPage page, HostedServer server, Button join, Func<Task> edit)
        {
            this.page = page;
            this.server = server;
            this.join = join;
            this.edit = edit;
            Stats.RowSpacing = 8;
            Stats.RowDefinitions.Add(new RowDefinition { Height = GridLength.Auto });
            Stats.RowDefinitions.Add(new RowDefinition { Height = GridLength.Auto });
            playersValue.Inlines.Add(playerCount);
            playersValue.Inlines.Add(playerLimit);
            Put(Stats, 0, Tile(playersValue, Caption("players")));
            Put(Stats, 1, Tile(mapValue, gameType));
            Put(Stats, 2, Tile(Heading(Edition(server)), Caption(server.Rules == HostedRules.Zpam ? "Competitive · zPAM" : "Public rules")));
            Put(Stats, 3, Tile(NumberValue(FormattableString.Invariant($"{server.Port}")), Caption("UDP port")));
            // Large text needs the room sooner.
            double scale = new global::Windows.UI.ViewManagement.UISettings().TextScaleFactor;
            Stats.SizeChanged += (_, args) =>
            {
                bool narrow = args.NewSize.Width < 480 * scale;
                for (int index = 0; index < 4; index++)
                {
                    Stats.ColumnDefinitions[index].Width = narrow && index >= 2 ? new GridLength(0) : Fill;
                    var tile = (FrameworkElement)Stats.Children[index];
                    Grid.SetRow(tile, narrow ? index / 2 : 0);
                    Grid.SetColumn(tile, narrow ? index % 2 : index);
                }
            };

            playerRows.ItemsSource = inlineRows;
            showAllPlayers.Click += async (_, _) => await page.ShowAllPlayersAsync(server);
            var more = Columns(12, Fill, GridLength.Auto);
            morePlayerCount.VerticalAlignment = VerticalAlignment.Center;
            Put(more, 0, morePlayerCount);
            Put(more, 1, showAllPlayers);
            morePlayers = new Border { Padding = new Thickness(16, 12, 16, 12), Child = more };
            var playersTitle = GroupTitle("Players");
            playersTitle.Margin = new Thickness(0, 8, 0, 0);
            var joinPanel = new StackPanel { Spacing = 6, Children =
            {
                GroupTitle("How to join"), Card(joinRows),
                Caption("A join code is the address in a short form. It is made on this PC and holds nothing else. Whoever has a code can read the address from it."),
                playersTitle, full,
                Card(new StackPanel { Children = { emptyPlayers, playerRows, morePlayers } })
            } };
            full.Visibility = Visibility.Collapsed;
            AutomationProperties.SetLiveSetting(full, AutomationLiveSetting.Polite);
            log.TextWrapping = TextWrapping.Wrap;
            log.LineHeight = 18 * scale;
            log.LineStackingStrategy = LineStackingStrategy.BlockLineHeight;
            log.IsTextSelectionEnabled = true;
            AutomationProperties.SetName(log, "Server log");
            tail = new ScrollViewer
            {
                Height = 295, Content = log, VerticalScrollBarVisibility = ScrollBarVisibility.Auto,
                Padding = new Thickness(10), ZoomMode = ZoomMode.Disabled
            };
            var reveal = page.Action("Show in File Explorer", () => OpenAsync(page.hosting.LogFolder(server.Id)));
            reveal.Style = StyleFor("SubtleLinkAction");
            var logTitle = Columns(8, Fill, GridLength.Auto);
            var logHeading = GroupTitle("Server log");
            logHeading.VerticalAlignment = VerticalAlignment.Center;
            Put(logTitle, 0, logHeading);
            Put(logTitle, 1, reveal);
            var well = Card(tail);

            var logPanel = new StackPanel { Spacing = 6, Children = { logTitle, well } };
            void ApplyWellTheme()
            {
                well.Background = ThemeBrush("well", well.ActualTheme, page.shell.IsHighContrast);
                well.BorderBrush = ThemeBrush("wellStroke", well.ActualTheme, page.shell.IsHighContrast);
            }
            well.Loaded += (_, _) => ApplyWellTheme();
            well.ActualThemeChanged += (_, _) => ApplyWellTheme();
            Content.RowSpacing = 12;
            Content.RowDefinitions.Add(new RowDefinition { Height = GridLength.Auto });
            Content.RowDefinitions.Add(new RowDefinition { Height = GridLength.Auto });
            Put(Content, 0, joinPanel);
            Put(Content, 1, logPanel);
            Content.SizeChanged += (_, args) =>
            {
                bool narrow = args.NewSize.Width < 620 * scale;
                Content.ColumnDefinitions[1].Width = narrow ? new GridLength(0) : Fill;
                Grid.SetRow(logPanel, narrow ? 1 : 0);
                Grid.SetColumn(logPanel, narrow ? 0 : 1);
                ResizeLog(narrow);
            };
            Content.Loaded += (_, _) => page.DetailScroll.SizeChanged += ResizePlayerList;
            Content.Unloaded += (_, _) => page.DetailScroll.SizeChanged -= ResizePlayerList;

            void ResizePlayerList(object sender, SizeChangedEventArgs args)
            {
                ResizeLog(Content.ActualWidth < 620 * scale);
                inlineLimit = args.NewSize.Height < 575 ? 3 : 6;
                UpdatePlayers(HostedDashboard.From(server, page.hosting.DashboardState(page.State(server))));
            }

            void ResizeLog(bool stacked) => tail.Height = stacked ? 295 : Math.Max(295, page.DetailScroll.ActualHeight - 166);
        }

        internal async Task UpdateAsync(HostedRunState state)
        {
            var dashboardState = page.hosting.DashboardState(state);
            var view = HostedDashboard.From(server, dashboardState);
            playerCount.Text = dashboardState.Status?.Players.Length.ToString() ?? "—";
            playerLimit.Text = dashboardState.Status is { } status ? $" / {status.MaxPlayers}" : "";
            mapValue.Text = view.Map;
            gameType.Text = view.GameType;
            if (state.Content is { IsEmpty: false } content && dashboardState.Status is { } running)
            {
                // A custom map and a mod's game type show by the names their files give them.
                if (running.Map.Length > 0)
                    mapValue.Text = content.MapTitle(running.Map);
                if (HostingConfig.ActiveMod(server, content) is { } mod)
                    gameType.Text = string.Join(" · ", new[] { mod.GameTypeTitle(running.GameType), running.MatchInfo }.OfType<string>());
            }
            full.Visibility = IsVisible(view.IsFull);
            join.IsEnabled = view.CanJoin;
            UpdatePlayers(view);
            ShowAddresses();
            // It asks at most every three minutes, and only while this page is open. The page goes on meanwhile.
            _ = page.shell.ShowProblemAsync(() => page.hosting.PublicList.FollowAsync(server, state,
                page.hosts.Where(other => other.Id != server.Id).Select(other => other.Port), IsOpen, ShowAddresses));
            string? next = await page.hosting.ReadLogAsync(server.Id);
            if (next is { Length: > 0 } && next != log.Text)
            {
                bool follow = tail.ScrollableHeight - tail.VerticalOffset < 8;
                log.Text = next;
                if (follow)
                {
                    tail.UpdateLayout();
                    tail.ChangeView(null, tail.ScrollableHeight, null, true);
                }
            }
        }

        /// This server's page is what the window shows: not another page, another server or the settings form.
        private bool IsOpen()
        {
            if (!ReferenceEquals(page.dashboard, this) || !page.IsLoaded || page.State(server).Phase != HostedPhase.Running)
                return false;
            for (DependencyObject? part = page; part is not null; part = VisualTreeHelper.GetParent(part))
                if (part is UIElement { Visibility: Visibility.Collapsed })
                    return false;
            return true;
        }

        private void ShowAddresses()
        {
            var (addresses, wifi) = page.hosting.JoinAddresses(server);
            var lookup = page.hosting.Listing(server).Lookup;
            var state = page.State(server);
            if (lastAddresses is not null && addresses.Network.SequenceEqual(lastAddresses.Network) && wifi == lastWifi &&
                lookup == lastLookup && lastInvitation == state.Invitation && lastPhase == state.Phase)
                return;
            if (lastLookup is { } before && before.State != lookup.State)
                Announce(joinRows, lookup.Title(Time(lookup)), "HostingPublicList");
            lastInvitation = state.Invitation;
            lastPhase = state.Phase;
            lastAddresses = addresses;
            lastWifi = wifi;
            lastLookup = lookup;
            UpdateAddresses(addresses, wifi);
        }

        private void UpdateAddresses(HostedJoinAddresses addresses, bool wifi)
        {
            string? used = page.KeyboardIn(joinRows);
            BuildAddresses(addresses, wifi);
            string? wanted = keyboard is { } lent && lent.Now == used ? lent.Back : used;
            keyboard = KeepKeyboard(joinRows, wanted) || wanted is null ? null : (page.KeyboardIn(joinRows) ?? "", wanted);
        }

        private void BuildAddresses(HostedJoinAddresses addresses, bool wifi)
        {
            joinRows.Children.Clear();
            if (addresses.Network.IsEmpty)
                joinRows.Children.Add(AddressRow("On this PC", HostedPlace.ThisComputer, addresses.ThisPc));
            foreach (string address in addresses.Network)
                joinRows.Children.Add(AddressRow("On your network", HostedPlace.Network, address));
            if (!addresses.Network.IsEmpty && !addresses.InLocalList)
                joinRows.Children.Add(SettingRow("Find the server by address",
                    $"The game’s local list checks ports {HostedServer.DefaultPort}–{server.LastListedPort}.", grouped: true));
            joinRows.Children.Add(InternetRow(addresses.Network.IsEmpty ? null : addresses.Network[0]));
            if (addresses.Invite is { } link)
            {
                joinRows.Children.Add(FormRow("Invite link", Caption(
                    "Opens CoD2 Unbound on a friend’s PC on your network. The password is not in the link."),
                    CopyButton("Copy Link", link)));
            }
            var shown = lastInvitation;
            string? local = addresses.Network.FirstOrDefault();
            if (lastPhase == HostedPhase.Running && (shown is not null || local is not null && JoinCode.For(local) is not null))
            {
                var change = page.Action(shown is null ? "Create invitation" : "Stop sharing", async () =>
                {
                    if (!await page.hosting.ChangeInvitationAsync(server.Id, shown))
                        page.Notify("The server didn’t confirm the invitation change. Try again.");
                    if (IsOpen())
                        ShowAddresses();
                });
                var invite = shown is { } group && local is not null
                    ? PrivateInvitation.Create(local, server.Engine, group.ToString("N")) : null;
                joinRows.Children.Add(FormRow("Private invitation",
                    Caption("For friends on your network. Stop sharing to disconnect these guests. Direct links and join codes still work."),
                    invite is null ? change : Buttons(CopyButton("Copy invitation", invite.Url), change)));
            }
            if (wifi)
                joinRows.Children.Add(FormRow("This PC is on Wi-Fi", Caption("A network cable is steadier for your players."),
                    page.Action("Why", OpenServerGuide)));
        }

        private static Task OpenServerGuide() => OpenAsync(
            "https://github.com/cod2unbound/cod2-unbound/blob/main/docs/server.md#letting-players-in-from-the-internet");

        private static string Time(HostedLookup lookup) => lookup.At is { } at
            ? at.LocalDateTime.ToString("t", System.Globalization.CultureInfo.CurrentCulture) : "";

        /// What the public list says of a public server, with its code once the internet address is known.
        private Border InternetRow(string? local)
        {
            var (isPublic, lookup) = page.hosting.Listing(server);
            if (!isPublic)
            {
                var change = page.Action("Edit…", edit);
                change.Style = StyleFor("SmallAction");
                AutomationProperties.SetName(change, "Edit who can join");
                return new Border { Child = FormRow(HostedLookup.NetworkTitle, Caption(HostedLookup.NetworkDetail), change) };
            }

            var status = Columns(8, GridLength.Auto, Fill, GridLength.Auto);
            status.MinHeight = 32;
            FrameworkElement icon = lookup.State switch
            {
                HostedLookupState.Looking => new ProgressRing { Width = 14, Height = 14, IsActive = true },
                HostedLookupState.Seen => Fluent("CheckCircle", 16),
                HostedLookupState.NotSeen => Fluent("Warning", 16),
                _ => Fluent("Info", 16)
            };
            AutomationProperties.SetAccessibilityView(icon, AccessibilityView.Raw);
            icon.VerticalAlignment = VerticalAlignment.Center;
            var title = new TextBlock
            {
                Text = lookup.Title(Time(lookup)), Style = StyleFor("CaptionTextBlockStyle"), TextWrapping = TextWrapping.Wrap,
                FontWeight = Microsoft.UI.Text.FontWeights.SemiBold, VerticalAlignment = VerticalAlignment.Center
            };
            void ApplyStatusTheme()
            {
                var brush = ThemeBrush(lookup.State switch
                {
                    HostedLookupState.Seen => "PositiveBrush", HostedLookupState.NotSeen => "caution", _ => "secondary"
                }, status.ActualTheme, page.shell.IsHighContrast);
                title.Foreground = brush;
                if (icon is FontIcon glyph)
                    glyph.Foreground = brush;
            }
            status.Loaded += (_, _) => ApplyStatusTheme();
            status.ActualThemeChanged += (_, _) => ApplyStatusTheme();
            Put(status, 0, icon);
            Put(status, 1, title);
            if (lookup.State != HostedLookupState.Looking)
            {
                var again = page.Action("Look Again", () =>
                {
                    page.hosting.PublicList.Again(server.Id);
                    return UpdateAsync(page.State(server));
                });
                again.Style = StyleFor("SmallAction");
                ToolTipService.SetToolTip(again, "Asks the public list now. While this page is open it is asked every three minutes.");
                Put(status, 2, again);
            }

            var detail = new StackPanel { Spacing = 4 };
            FrameworkElement copies = new Grid();
            if (lookup.Address is { } address)
            {
                (var text, copies) = AddressParts(HostedPlace.Internet, address);
                detail.Children.Add(text);
            }
            detail.Children.Add(status);
            detail.Children.Add(Caption(lookup.Detail(server.Port)));
            if (lookup.State == HostedLookupState.NotSeen)
            {
                string? host = local?.Split(':')[0];
                foreach (var (step, index) in HostedLookup.Steps(server.Port, host).Select((step, index) => (step, index)))
                {
                    var line = Columns(6, GridLength.Auto, Fill);
                    line.Margin = new Thickness(4, 0, 0, 0);
                    Put(line, 0, Caption(FormattableString.Invariant($"{index + 1}.")));
                    var words = Caption(step);
                    if (index == 0)
                    {
                        var guide = new Hyperlink { Inlines = { new Run { Text = "How To" } } };
                        AutomationProperties.SetName(guide, "How to let players in from the internet");
                        guide.Click += async (_, _) => await page.shell.RunAsync(OpenServerGuide);
                        words.Inlines.Add(new Run { Text = " " });
                        words.Inlines.Add(guide);
                    }
                    Put(line, 1, words);
                    detail.Children.Add(line);
                }
            }
            return new Border { Child = FormRow("Over the internet", detail, copies) };
        }

        /// The join code first, then the address it stands for. An address that only this PC can use has no code.
        private Border AddressRow(string title, HostedPlace place, string address)
        {
            var (text, copies) = AddressParts(place, address);
            return new Border { Child = FormRow(title, text, copies) };
        }

        private static (FrameworkElement Text, FrameworkElement Copies) AddressParts(HostedPlace place, string address)
        {
            var copy = CopyButton("Copy Address", address, place.CopyAddress(address));
            copy.Style = StyleFor("SmallAction");
            if (JoinCode.For(address) is not { } code)
                return (MonoCaption(address), copy);
            var copyCode = CopyButton("Copy Code", code, place.CopyCode(code));
            copyCode.Style = StyleFor("SmallAction");
            var text = Buttons(
                new TextBlock { Text = code, Style = StyleFor("BodyStrongTextBlockStyle"), IsTextSelectionEnabled = true },
                new TextBlock { Text = address, Style = StyleFor("AddressText"), IsTextSelectionEnabled = true });
            return (text, Buttons(copyCode, copy));
        }

        private void UpdatePlayers(HostedDashboard view)
        {
            emptyPlayers.Visibility = IsVisible(view.Players.IsEmpty);
            morePlayers.Visibility = IsVisible(view.Players.Length > inlineLimit);
            showAllPlayers.Content = $"All {view.Players.Length} Players…";
            showAllPlayers.Style = StyleFor("SmallAction");
            morePlayerCount.Text = $"{view.Players.Length - inlineLimit} more";
            UpdateRoster(inlineRows, view.Players, inlineLimit);
            updateModal?.Invoke(view.Players);
        }

        private Action<ImmutableArray<HostedStatusPlayer>>? updateModal;

        private void UpdateRoster(ObservableCollection<Border> rows, ImmutableArray<HostedStatusPlayer> roster, int limit)
        {
            var existing = rows.ToDictionary(row => ((PlayerControls)row.Tag).Identity);
            var next = new List<Border>();
            foreach (var player in roster.Take(limit))
            {
                var row = existing.GetValueOrDefault((player.Id, player.Name)) ?? PlayerRow(player);
                var controls = (PlayerControls)row.Tag;
                controls.Player = player;
                controls.Ping.Text = FormattableString.Invariant($"{player.Ping} ms");
                controls.Kick.IsEnabled = HostingConfig.Password(server.AdminPassword).Length > 0;
                next.Add(row);
            }
            rows.Reconcile(next, row => ((PlayerControls)row.Tag).Identity);
        }

        private Border PlayerRow(HostedStatusPlayer player)
        {
            string name = QuakeColors.Plain(player.Name);
            var ping = Caption("");
            ping.VerticalAlignment = VerticalAlignment.Center;
            var kick = new Button { Content = "Kick", Style = StyleFor("SmallAction") };
            var controls = new PlayerControls(player, ping, kick);
            AutomationProperties.SetName(kick, $"Kick {name}");
            kick.Click += async (_, _) => await page.shell.RunAsync(async () =>
            {
                if (HostedKick.Notice(await page.hosting.KickAsync(server.Id, controls.Player)) is { } notice)
                    page.Notify(notice);
                await page.hosting.PollAsync();
                await page.UpdateRunStateAsync();
            });
            var content = FormRow(name, null, Buttons(ping, kick));
            content.MinHeight = 40;
            content.Padding = new Thickness(16, 4, 16, 4);
            var row = new Border { Child = content, Tag = controls };
            return row;
        }

        internal async Task ShowPlayersAsync(HostedStatus status)
        {
            var rows = new ObservableCollection<Border>();
            var empty = SettingRow("No players connected", null, grouped: true);
            var players = PlayerList();
            players.ItemsSource = rows;
            players.MaxHeight = 360;
            var list = Card(new StackPanel { Children = { empty, players } });
            var count = Caption("");
            updateModal = roster =>
            {
                count.Text = $"{roster.Length} of {status.MaxPlayers}. A player you kick {HostedKick.JoinAgain(server)}.";
                empty.Visibility = IsVisible(roster.IsEmpty);
                UpdateRoster(rows, roster, int.MaxValue);
            };
            updateModal(status.Players);
            try
            {
                await page.Dialog($"Players on {server.Name}", new StackPanel { Spacing = 8, Children = { count, list } },
                    close: "Done").WithSymbol("FluentPerson").ShowSheetAsync();
            }
            finally { updateModal = null; }
        }

        private sealed class PlayerControls(HostedStatusPlayer player, TextBlock ping, Button kick)
        {
            internal (int Id, string Name) Identity { get; } = (player.Id, player.Name);
            internal HostedStatusPlayer Player { get; set; } = player;
            internal TextBlock Ping { get; } = ping;
            internal Button Kick { get; } = kick;
        }
        private static ListView PlayerList() => new()
        {
            SelectionMode = ListViewSelectionMode.None,
            IsItemClickEnabled = false,
            ItemContainerStyle = StyleFor("HostedPlayerItem")
        };

        private static TextBlock NumberValue(string value = "") => new()
        {
            Text = value, Style = StyleFor("TitleTextBlockStyle"),
            TextTrimming = TextTrimming.CharacterEllipsis
        };

        private static Border Tile(TextBlock value, TextBlock label) =>
            new() { Style = StyleFor("GroupCard"), Padding = new Thickness(16),
                Child = new StackPanel { Spacing = 5, Children = { value, label } } };
    }

    private Task ShowAllPlayersAsync(HostedServer server) => shell.ShowProblemAsync(async () =>
    {
        if (dashboard is { } live && hosting.DashboardState(State(server)).Status is { } status)
            await live.ShowPlayersAsync(status);
    });

    private static TextBlock GroupTitle(string text) => new() { Text = text, Style = StyleFor("GroupLabelText") };
    private static Border Card(UIElement content) => new() { Style = StyleFor("GroupCard"), Child = content };
}
