using CoD2Unbound.Core;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Automation;
using Microsoft.UI.Xaml.Automation.Peers;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Documents;
using Microsoft.UI.Xaml.Input;
using Windows.System;

using static CoD2Unbound.Windows.Views.PagePresentation;

namespace CoD2Unbound.Windows.Views;

/// <summary>The page of one recording in Library › Demos (WinRecording board): its rounds, kills and players, each of them
/// a place to watch from. The words and figures come ready from <see cref="RecordingPage"/>; names out of the file are
/// shown as text runs only.</summary>
public sealed partial class RecordingView : UserControl
{
    private readonly global::Windows.UI.ViewManagement.UISettings textSettings = new();
    private RecordingReading reading = new(RecordingState.Loading);
    private RecordingPage? page;
    private RecordingPage.RoundId? round;
    private RecordingHeader? known;
    private Control? watchedFrom;
    private bool contrast, canWatch = true, compact, stacked, reasons, wholeWords;
    private int numbers = 6;
    private const double RoundsRoom = 170;

    public RecordingView()
    {
        InitializeComponent();
        State.Visibility = Visibility.Collapsed;
        Map.Watch = time => WatchFromAsync(time, Map.WatchButton);
        Map.Leave = players =>
        {
            Side.SelectedItem = players ? PlayersSide : KillsSide;
            UpdateLayout();
            FocusContent();
        };
        ActualThemeChanged += (_, _) => Redraw();
        Loaded += (_, _) => textSettings.TextScaleFactorChanged += OnTextScaleChanged;
        Unloaded += (_, _) => textSettings.TextScaleFactorChanged -= OnTextScaleChanged;
    }

    /// <summary>Watches the open recording, from its start or from a time in milliseconds.</summary>
    internal Func<long?, Task>? Watch { get; set; }
    internal Action<FrameworkElement>? ShowMenu { get; set; }
    internal Action? Back { get; set; }
    internal Func<bool>? HighContrast { get; set; }
    /// <summary>What the page's map is made of: where everyone was, and the map's drawing by the name its server gave.</summary>
    internal Func<CancellationToken, Task<RecordingAnswer?>>? ReadPlaces { get; set; }
    internal Func<string, CancellationToken, Task<MapPlan?>>? ReadPlan { get; set; }
    internal void StopReading() => Map.Stop();

    internal MediaFile? File { get; private set; }
    internal RecordingState Shown => reading.State;
    internal bool Playable => reading.State != RecordingState.OtherVersion;
    /// <summary>What was read, for Save Statistics…; null when there is nothing to save.</summary>
    internal (RecordingReading Reading, RecordingPage Page)? Statistics => page is { } shown ? (reading, shown) : null;
    private double TextScale => textSettings.TextScaleFactor;

    internal void Show(MediaFile file, RecordingHeader? header, RecordingReading what, MapPreviews pictures)
    {
        (reading, known) = (what, header);
        page = what.Facts is { } facts ? new(facts, whole: what.State != RecordingState.TooLong) : null;
        round = null;
        player = null;
        Map.Close();
        Rename(file);
        _ = pictures.FillAsync(Art, page?.Map ?? header?.Map ?? MediaFacts.MapHint(file.Name) ?? file.Name, squareAsFourByThree: true);

        string? state = what.State switch
        {
            RecordingState.StopsEarly => RecordingPage.StopsEarly(page!.Length),
            RecordingState.TooLong => RecordingPage.TooLong(page!.Length),
            RecordingState.CannotBeRead => RecordingPage.CannotBeRead,
            RecordingState.OtherVersion => RecordingPage.OtherVersion(what.Version),
            _ => null
        };
        State.Message = state ?? "";
        State.Severity = what.State == RecordingState.CannotBeRead ? InfoBarSeverity.Warning : InfoBarSeverity.Informational;
        State.Visibility = IsVisible(state is not null);
        State.IsOpen = state is not null;
        Reading.Visibility = IsVisible(what.State == RecordingState.Loading);
        ReadingRing.IsActive = what.State == RecordingState.Loading;
        Lists.Visibility = IsVisible(page is not null);

        WatchAll.Visibility = IsVisible(Playable);
        WatchAllText.Text = what.State == RecordingState.CannotBeRead ? "Try to Watch" : "Watch";
        AutomationProperties.SetName(WatchAll, WatchAllText.Text);
        WatchAll.Style = what.State == RecordingState.CannotBeRead ? StyleFor("LauncherButton") : StyleFor("AccentButtonStyle");
        Side.SelectedItem = KillsSide;
        Redraw();
        FitHeight();
        AllowWatching(canWatch);
    }

    /// <summary>The words that come from the file's name, size and date.</summary>
    internal void Rename(MediaFile file)
    {
        File = file;
        var facts = MediaFacts.From(file, TimeZoneInfo.Local);
        string name = RecordingText.Isolated(RecordingText.Clean(file.Name, 200));
        Trail.ItemsSource = new[] { "Demos", name };
        // A recording nobody can read has only its file name.
        Title.Text = page?.Title ?? (reading.State == RecordingState.CannotBeRead ? name
            : known is not null ? RecordingText.Place(known.Map, known.Mode) : facts.Map is { } hint ? MapCatalog.DisplayName(hint) : name);
        FileFacts.Text = $"{facts.Size} · file date {facts.ReadableStamp}";
    }

    /// <summary>While the game runs nothing can be watched; the buttons say why.</summary>
    internal void AllowWatching(bool allowed)
    {
        canWatch = allowed;
        foreach (var button in new[] { WatchAll, WatchRound, Map.WatchButton })
            Allow(button);
        foreach (var row in Kills.Items.OfType<KillRow>())
            if (row.Button is { } button)
                Allow(button);
    }

    private void Allow(Button button)
    {
        button.IsEnabled = canWatch;
        AutomationProperties.SetHelpText(button, canWatch ? "" : MediaRow.PlayBlocked);
    }

    /// <summary>The first list takes the keyboard, or Watch while there is none.</summary>
    internal void FocusContent()
    {
        if (ShowsMap && Map.FocusMap())
            return;
        Control target = page is null ? (Playable ? WatchAll : More) : page.HasRounds ? Rounds : page.KillCount > 0 ? Kills : WatchAll;
        if (!target.Focus(FocusState.Programmatic))
            _ = Trail.Focus(FocusState.Programmatic);
    }

    private void OnTextScaleChanged(global::Windows.UI.ViewManagement.UISettings sender, object args) => DispatcherQueue.TryEnqueue(Redraw);

    private void OnListsSizeChanged(object sender, SizeChangedEventArgs args)
    {
        if (args.PreviousSize.Width != args.NewSize.Width)
            Arrange(args.NewSize.Width);
    }

    private void OnRoomChanged(object sender, SizeChangedEventArgs args) => FitHeight();

    /// <summary>The lists take the room that is left. When that is too little for them, with large text or in a small
    /// window, the page itself scrolls.</summary>
    private void FitHeight()
    {
        double above = Trail.ActualHeight + Trail.Margin.Bottom + Header.ActualHeight + Header.Margin.Bottom +
            (State.Visibility == Visibility.Visible ? State.ActualHeight + State.Margin.Bottom : 0);
        double needed = page is null ? 0 : ShowsMap ? above + 230 + (150 * TextScale) : above + (stacked ? RoundsRoom * TextScale + 12 : 0) + 230 * TextScale;
        Layout.Height = Math.Max(Room.ActualHeight, needed);
    }

    /// <summary>Fills the header and the lists for the theme, the contrast and the text size of now.</summary>
    private void Redraw()
    {
        contrast = HighContrast?.Invoke() ?? false;
        Facts.Inlines.Clear();
        if (reading.State == RecordingState.OtherVersion)
            Facts.Text = "version " + reading.Version;
        else if (page is not null)
        {
            if (page.Server.Length > 0)
            {
                AddName(Facts, page.Server, strong: false);
                Facts.Inlines.Add(new Run { Text = " · " });
            }
            Facts.Inlines.Add(new Run { Text = page.Facts });
        }
        Facts.Visibility = IsVisible(Facts.Inlines.Count > 0 || Facts.Text.Length > 0);
        if (page is null)
            return;
        Map.Redraw(contrast);
        Arrange(Lists.ActualWidth);
        KillCams.Text = RecordingPage.KillCamNote;
        Nobody.Text = RecordingPage.NobodyKilled;
        FillRounds();
        FillSide();
    }

    /// <summary>Rounds stand beside the kills, or above them when large text leaves no room for both.</summary>
    private void Arrange(double width)
    {
        if (page is null || width <= 0)
            return;
        bool wasCompact = compact;
        double rounds = width < 900 ? 250 : 320;
        double number = 48 * TextScale + 12, names = 110 * TextScale + 60;
        stacked = page.HasRounds && (width < 640 * TextScale || width - rounds * TextScale < names + 6 * number);
        double side = width - (page.HasRounds && !stacked ? rounds * TextScale : 0);
        compact = side < 640 * TextScale;
        // With very large text the last numbers give way before the names do; the player's own page has them all.
        int hadNumbers = numbers;
        numbers = compact ? Math.Clamp((int)((side - names) / number), 1, 6) : 6;
        // Without a weapon the column says so in full, as long as the names beside it keep some room.
        bool hadWholeWords = wholeWords;
        wholeWords = page.Parts.Any(part => part.Kills.Any(kill => kill.WeaponMissing)) &&
            side - 92 - KillColumns().Where(column => column.IsAbsolute).Sum(column => column.Value) >= MissingWeapon * TextScale + 168 * TextScale;
        // A narrow list has no room for why a round ended; the words beside the open round say it.
        bool hadReasons = reasons;
        reasons = stacked || width >= 900;
        RoundsPanel.Visibility = IsVisible(page.HasRounds && !ShowsMap);
        RoundsPanel.Width = stacked ? double.NaN : rounds * TextScale;
        RoundsPanel.MaxHeight = stacked ? RoundsRoom * TextScale : double.PositiveInfinity;
        Grid.SetColumnSpan(RoundsPanel, stacked ? 2 : 1);
        Grid.SetRowSpan(RoundsPanel, stacked ? 1 : 2);
        Grid.SetColumn(SidePanel, page.HasRounds && !stacked ? 1 : 0);
        Grid.SetColumnSpan(SidePanel, page.HasRounds && !stacked ? 1 : 2);
        Grid.SetRow(SidePanel, stacked ? 1 : 0);
        Grid.SetRowSpan(SidePanel, stacked ? 1 : 2);
        Headings(RoundsHeading, RoundColumns(), "Round", "Allies – Axis", "Length");
        RightAlign(RoundsHeading, 2);
        ((TextBlock)RoundsHeading.Children[1]).HorizontalAlignment = HorizontalAlignment.Center;
        Headings(KillsHeading, KillColumns(), "Time", "Player", "Weapon", "Killed");
        FitWeapon(KillsHeading);
        FitHeight();
        // Rows that are drawn already have the old widths.
        if ((wasCompact != compact || hadNumbers != numbers || hadWholeWords != wholeWords) && Kills.ItemsSource is not null && !FitPlayer())
            FillSide();
        if (hadReasons != reasons && Rounds.ItemsSource is not null)
            FillRounds();
    }

    private GridLength[] RoundColumns() => [new(1, GridUnitType.Star), new(90 * TextScale), new(56 * TextScale)];
    private GridLength[] KillColumns() => [new((page!.Length.Length > 5 ? 60 : 44) * TextScale), new(1, GridUnitType.Star),
        new(compact ? 1.7 : 1.4, GridUnitType.Star), new(1, GridUnitType.Star), compact ? new(40) : new(112 * TextScale + 36)];

    /// <summary>The width of “Head shot · Weapon not recorded”.</summary>
    private const double MissingWeapon = 216;
    private void FitWeapon(Grid grid) => grid.ColumnDefinitions[2].MinWidth = wholeWords ? MissingWeapon * TextScale : 0;

    private void Headings(Grid grid, GridLength[] widths, params string[] labels)
    {
        SetColumns(grid, widths);
        grid.Children.Clear();
        for (int column = 0; column < labels.Length; column++)
            Put(grid, column, new TextBlock { Text = labels[column], Style = (Style)Resources["RecordingLabel"] });
    }

    private static void RightAlign(Grid grid, int column) => ((TextBlock)grid.Children[column]).HorizontalAlignment = HorizontalAlignment.Right;

    private static void SetColumns(Grid grid, GridLength[] widths)
    {
        grid.ColumnDefinitions.Clear();
        foreach (var width in widths)
            grid.ColumnDefinitions.Add(new ColumnDefinition { Width = width });
    }

    // The lists

    private void FillRounds()
    {
        var rows = new List<RecordingRow> { new RoundRow(null) };
        foreach (var part in page!.Parts)
        {
            if (page.Parts.Length > 1)
                rows.Add(new HeadingRow(part.MapName));
            rows.AddRange(part.Rounds.Select(item => new RoundRow(item)));
        }
        var chosen = rows.OfType<RoundRow>().FirstOrDefault(row => row.Round?.Id == round) ?? rows[0];
        Rounds.ItemsSource = rows;
        Rounds.SelectedItem = chosen;
        ShowWatchRound();
    }

    private void FillSide()
    {
        if (page is null)
            return;
        bool players = ReferenceEquals(Side.SelectedItem, PlayersSide), nobody = page.KillCount == 0;
        var time = (Kills.SelectedItem as KillRow)?.Kill;
        var kills = new List<RecordingRow>();
        foreach (var (part, list) in page.KillsIn(round))
        {
            if (page.Parts.Length > 1 && round is null)
                kills.Add(new HeadingRow(part.MapName));
            kills.AddRange(list.Select(kill => new KillRow(kill)));
        }
        Kills.ItemsSource = kills;
        Kills.SelectedItem = kills.OfType<KillRow>().FirstOrDefault(row => ReferenceEquals(row.Kill, time));
        AutomationProperties.SetName(Kills, page.KillsTitle(round));

        var people = new List<RecordingRow>();
        foreach (var part in page.PlayersIn(round))
        {
            if (page.Parts.Length > 1)
                people.Add(new HeadingRow(part.MapName));
            people.Add(new ColumnsRow(part));
            foreach (var team in part.Teams)
            {
                if (team.Name is { } name)
                    people.Add(new TeamRow(name));
                people.AddRange(team.Players.Select(item => new PlayerRow(item, part)));
            }
            people.Add(new NoteRow(RecordingPage.PlayersNote(part)));
        }
        Players.ItemsSource = people;
        var open = players ? OpenPlayer() : null;
        if (open is { } one)
            FillPlayer(one.Part, one.Player);
        PlayerRoom.Visibility = IsVisible(open is not null);
        Players.Visibility = IsVisible(players && open is null);
        Ended.Text = players ? "" : page.Parts.SelectMany(part => part.Rounds).FirstOrDefault(item => item.Id == round)?.Ended ?? "";
        Kills.Visibility = KillsHeading.Visibility = IsVisible(!players && !nobody);
        Nobody.Visibility = IsVisible(!players && nobody);
        KillCams.Visibility = IsVisible(!players && page.HasKillCams);
    }

    private void OnRowShown(ListViewBase sender, ContainerContentChangingEventArgs args)
    {
        if (args.ItemContainer.ContentTemplateRoot is not Grid grid)
            return;
        grid.Children.Clear();
        if (args.InRecycleQueue)
        {
            if (args.Item is KillRow gone)
                gone.Button = null;
            return;
        }
        args.Handled = true;
        // A heading is read in its place but can't be chosen.
        args.ItemContainer.IsEnabled = args.Item is RoundRow or KillRow or PlayerRow or NoteRow or TeamRow;
        AutomationProperties.SetName(args.ItemContainer, args.Item.ToString());
        AutomationProperties.SetHeadingLevel(args.ItemContainer, args.Item is HeadingRow or TeamRow ? AutomationHeadingLevel.Level3 : AutomationHeadingLevel.None);
        switch (args.Item)
        {
            case HeadingRow heading:
                SetColumns(grid, [new(1, GridUnitType.Star)]);
                var map = Cell(heading.Name, vertical: VerticalAlignment.Bottom);
                if (ReferenceEquals(sender, Players))
                {
                    // Over the teams the map's name leads.
                    map.FontWeight = Microsoft.UI.Text.FontWeights.SemiBold;
                    map.Margin = new(0, 12, 0, 10);
                }
                else
                    map.Style = (Style)Resources["RecordingLabel"];
                Put(grid, 0, map);
                break;
            case RoundRow row: ShowRound(grid, row); break;
            case KillRow row: ShowKill(grid, row, ReferenceEquals(row, sender.SelectedItem)); break;
            case ColumnsRow row:
                var heads = RecordingPage.Columns(row.Part).Take(numbers).ToArray();
                SetColumns(grid, PlayerColumns(heads.Length));
                Put(grid, 0, Cell("Player", "RecordingLabel", VerticalAlignment.Bottom));
                for (int column = 0; column < heads.Length; column++)
                    Put(grid, column + 1, Cell(compact ? heads[column].Short : heads[column].Title, "RecordingLabel", VerticalAlignment.Bottom, HorizontalAlignment.Right));
                break;
            case TeamRow row:
                SetColumns(grid, [new(1, GridUnitType.Star)]);
                var side = Quiet(Cell(row.Name, vertical: VerticalAlignment.Bottom));
                side.FontWeight = Microsoft.UI.Text.FontWeights.SemiBold;
                Put(grid, 0, side);
                break;
            case PlayerRow row: ShowPlayer(grid, row); break;
            case NoteRow note:
                SetColumns(grid, [new(1, GridUnitType.Star)]);
                var words = Caption(note.Text);
                words.TextWrapping = TextWrapping.Wrap;
                words.Margin = new(0, 8, 0, 14);
                Put(grid, 0, words);
                break;
        }
    }

    private GridLength[] PlayerColumns(int numbers) =>
        [new(1, GridUnitType.Star), .. Enumerable.Repeat(new GridLength((compact ? 48 : 72) * TextScale), numbers), new(16)];

    private void ShowRound(Grid grid, RoundRow row)
    {
        SetColumns(grid, RoundColumns());
        var label = Cell(row.Round is { } item ? RoundLabel(item) : "All rounds");
        label.FontWeight = Microsoft.UI.Text.FontWeights.SemiBold;
        if (reasons && row.Round is { Why.Length: > 0 } ended)
        {
            var why = new Run { Text = "   " + ended.Why, FontWeight = Microsoft.UI.Text.FontWeights.Normal, FontSize = 12 };
            if (!contrast)
                why.Foreground = ThemeBrush("tertiary", ActualTheme, false);
            label.Text = "";
            label.Inlines.Add(new Run { Text = RoundLabel(ended) });
            label.Inlines.Add(why);
        }
        if (row.Round is not { } shown)
        {
            Grid.SetColumnSpan(label, 3);
            Put(grid, 0, label);
            return;
        }
        Put(grid, 0, label);
        Put(grid, 1, Cell(shown.Score, alignment: HorizontalAlignment.Center));
        Put(grid, 2, Quiet(Cell(shown.Length, alignment: HorizontalAlignment.Right)));
    }

    private void ShowKill(Grid grid, KillRow row, bool chosen)
    {
        SetColumns(grid, KillColumns());
        FitWeapon(grid);
        var kill = row.Kill;
        var killer = PlayerName(kill.Player);
        killer.FontWeight = Microsoft.UI.Text.FontWeights.SemiBold;
        Put(grid, 0, Quiet(Cell(kill.Time)));
        Put(grid, 1, killer);
        var weapon = Cell("");
        if (kill.Weapon != RecordingPage.NotRecorded)
            weapon.Inlines.Add(new Run { Text = kill.WeaponMissing ? kill.Weapon : RecordingText.Isolated(kill.Weapon) });
        if (kill.WeaponMissing)
        {
            var missing = new Run { Text = (weapon.Inlines.Count > 0 ? " · " : "") + RecordingPage.NotRecorded };
            if (!contrast)
                missing.Foreground = ThemeBrush("tertiary", ActualTheme, false);
            weapon.Inlines.Add(missing);
            // Too narrow for one line: the words go on in the next.
            weapon.TextWrapping = TextWrapping.WrapWholeWords;
        }
        Put(grid, 2, weapon);
        Put(grid, 3, PlayerName(kill.Killed));
        var watch = new Button { HorizontalAlignment = HorizontalAlignment.Right, VerticalAlignment = VerticalAlignment.Center, Visibility = IsVisible(chosen) };
        if (compact)
        {
            watch.Content = Fluent("PlayOutline", 14);
            watch.Padding = new(8, 5, 8, 5);
            ToolTipService.SetToolTip(watch, "Watch From Here");
        }
        else
            watch.Content = "Watch From Here";
        AutomationProperties.SetName(watch, "Watch from " + kill.Time);
        watch.Click += async (_, _) => await WatchFromAsync(kill.Start, Kills.ContainerFromItem(row) as Control);
        Allow(watch);
        row.Button = watch;
        Put(grid, 4, watch);
    }

    private void ShowPlayer(Grid grid, PlayerRow row)
    {
        var columns = RecordingPage.Columns(row.Part).Take(numbers).ToArray();
        SetColumns(grid, PlayerColumns(columns.Length));
        var name = PlayerName(row.Player.Name);
        name.FontWeight = Microsoft.UI.Text.FontWeights.SemiBold;
        var who = Columns(12, GridLength.Auto, new(1, GridUnitType.Star));
        if (TeamMark(row.Player.Team) is { } mark)
            Put(who, 0, mark);
        Put(who, 1, row.Player.MadeRecording ? WithMaker(name) : name);
        Put(grid, 0, who);
        for (int column = 0; column < columns.Length; column++)
        {
            int? value = columns[column].Value(row.Player);
            var number = Cell(PlayerRow.Number(value), alignment: HorizontalAlignment.Right);
            if (value is null or 0 && !contrast)
                number.Foreground = ThemeBrush("tertiary", ActualTheme, false);
            Put(grid, column + 1, number);
        }
        var opens = Fluent("ChevronRight", 12);
        opens.HorizontalAlignment = HorizontalAlignment.Right;
        if (!contrast)
            opens.Foreground = ThemeBrush("tertiary", ActualTheme, false);
        Put(grid, columns.Length + 1, opens);
    }

    /// <summary>The words go beside the name when there is room, else a shorter word goes below it, never a cut one.</summary>
    private Grid WithMaker(TextBlock name)
    {
        var words = Cell("made this recording");
        if (!contrast)
            words.Foreground = ThemeBrush("tertiary", ActualTheme, false);
        var both = Columns(8, GridLength.Auto, new(1, GridUnitType.Star));
        both.RowDefinitions.Add(new() { Height = GridLength.Auto });
        both.RowDefinitions.Add(new() { Height = GridLength.Auto });
        both.VerticalAlignment = VerticalAlignment.Center;
        var endless = new global::Windows.Foundation.Size(double.PositiveInfinity, double.PositiveInfinity);
        name.Measure(endless);
        words.Measure(endless);
        double whole = Math.Ceiling(name.DesiredSize.Width + words.DesiredSize.Width) + 8;
        Put(both, 0, name);
        Put(both, 1, words);
        both.SizeChanged += (_, args) =>
        {
            bool beside = args.NewSize.Width >= whole;
            words.Text = beside ? "made this recording" : "recorded";
            words.FontSize = beside ? name.FontSize : 12;
            Grid.SetColumnSpan(name, beside ? 1 : 2);
            Grid.SetRow(words, beside ? 0 : 1);
            Grid.SetColumn(words, beside ? 1 : 0);
            Grid.SetColumnSpan(words, beside ? 1 : 2);
        };
        return both;
    }

    private TextBlock Cell(string text, string? style = null, VerticalAlignment vertical = VerticalAlignment.Center,
        HorizontalAlignment alignment = HorizontalAlignment.Left)
    {
        var cell = new TextBlock
        {
            Text = text, VerticalAlignment = vertical, HorizontalAlignment = alignment, TextWrapping = TextWrapping.NoWrap,
            TextTrimming = TextTrimming.CharacterEllipsis
        };
        cell.Style = style is null ? StyleFor("BodyTextBlockStyle") : (Style)Resources[style];
        cell.TextWrapping = TextWrapping.NoWrap;
        if (vertical == VerticalAlignment.Bottom)
            cell.Margin = new(0, 0, 0, 4);
        AutomationProperties.SetAccessibilityView(cell, AccessibilityView.Raw);
        return cell;
    }

    private TextBlock Quiet(TextBlock cell)
    {
        // A new cell doesn't know the page's theme yet.
        if (!contrast)
            cell.Foreground = ThemeBrush("secondary", ActualTheme, false);
        return cell;
    }

    private TextBlock PlayerName(string? name)
    {
        var cell = Cell(name is null ? "–" : "");
        if (name is not null)
            AddName(cell, name, strong: true);
        return cell;
    }

    /// <summary>A name in the game's colours, never able to turn the words beside it round.</summary>
    private void AddName(TextBlock text, string name, bool strong)
    {
        text.Inlines.Add(new Run { Text = "\u2068" });
        AddRecordingName(text, name, ActualTheme, contrast, strong);
        text.Inlines.Add(new Run { Text = "\u2069" });
    }

    internal static void AddRecordingName(TextBlock text, string name, ElementTheme theme, bool contrast, bool strong)
    {
        foreach (var color in RecordingText.Runs(name))
        {
            var run = new Run { Text = color.Text };
            string? key = GameColorKey(color.Code) ?? (strong ? null : "text");
            if (key is not null && !contrast)
                run.Foreground = ThemeBrush(key, theme, false);
            text.Inlines.Add(run);
        }
    }

    private static string RoundLabel(RecordingPage.Round round) => round.Id.Number.ToString(System.Globalization.CultureInfo.InvariantCulture);

    // Choosing and watching

    private void OnRoundChosen(object sender, SelectionChangedEventArgs args)
    {
        if (page is null || Rounds.SelectedItem is not RoundRow row || row.Round?.Id == round)
            return;
        round = row.Round?.Id;
        player = null;
        ShowWatchRound();
        if (!ReferenceEquals(Side.SelectedItem, KillsSide))
            Side.SelectedItem = KillsSide;
        else
            FillSide();
    }

    private void ShowWatchRound()
    {
        var chosen = (Rounds.SelectedItem as RoundRow)?.Round;
        WatchRound.Visibility = IsVisible(chosen is not null);
        WatchRoundText.Text = chosen is null ? "" : "Watch From Round " + RoundLabel(chosen);
        AutomationProperties.SetName(WatchRound, WatchRoundText.Text);
    }

    private void OnSideChanged(SelectorBar sender, SelectorBarSelectionChangedEventArgs args)
    {
        if (ShowsMap)
        {
            ShowMap(null);
            return;
        }
        player = null;
        Map.Visibility = Visibility.Collapsed;
        Map.Pause();
        SidePanel.Visibility = Visibility.Visible;
        Arrange(Lists.ActualWidth);
        FillSide();
    }

    private (int Part, int Id)? asked;
    private bool ShowsMap => page is not null && ReferenceEquals(Side.SelectedItem, MapSide);

    /// <summary>The match from above: at the round chosen in the list, or with one player.</summary>
    private void ShowMap((int Part, int Id)? following)
    {
        if (page is null || reading.Facts is not { } facts || ReadPlaces is not { } places || ReadPlan is not { } plan)
            return;
        asked = following ?? asked;
        if (!ShowsMap)
        {
            // Comes back here through the bar's own event.
            Side.SelectedItem = MapSide;
            return;
        }
        player = null;
        RoundsPanel.Visibility = SidePanel.Visibility = Visibility.Collapsed;
        Map.Visibility = Visibility.Visible;
        Map.Open(facts, page, stopsEarly: reading.State == RecordingState.StopsEarly, contrast, places, plan);
        if (asked is { } one)
            Map.Follow(one.Part, one.Id);
        else if (round is { } chosen)
            Map.GoToRound(chosen.Part, chosen.Number);
        asked = null;
        FitHeight();
        UpdateLayout();
        Map.FocusMap();
    }

    private void OnKillChosen(object sender, SelectionChangedEventArgs args)
    {
        foreach (var row in args.RemovedItems.Concat(args.AddedItems).OfType<KillRow>())
            if (row.Button is { } button)
                button.Visibility = IsVisible(ReferenceEquals(row, Kills.SelectedItem));
    }

    private async void OnListKeyDown(object sender, KeyRoutedEventArgs args)
    {
        // Enter on a button inside a row is the button's own.
        if (args.Key != VirtualKey.Enter || args.OriginalSource is Button)
            return;
        long? start = ReferenceEquals(sender, Rounds) ? (Rounds.SelectedItem as RoundRow)?.Round?.Start : (Kills.SelectedItem as KillRow)?.Kill.Start;
        if (start is not { } time)
            return;
        args.Handled = true;
        await WatchFromAsync(time, ((ListView)sender).ContainerFromItem(((ListView)sender).SelectedItem) as Control);
    }

    private async void OnWatchRound(object sender, RoutedEventArgs args)
    {
        if ((Rounds.SelectedItem as RoundRow)?.Round is { } chosen)
            await WatchFromAsync(chosen.Start, WatchRound);
    }

    private async void OnWatchAll(object sender, RoutedEventArgs args) => await WatchFromAsync(null, WatchAll);

    private Task WatchFromAsync(long? time, Control? used)
    {
        if (!canWatch || Watch is not { } watch)
            return Task.CompletedTask;
        watchedFrom = used;
        return watch(time);
    }

    /// <summary>The keyboard goes back to what was used to watch; its button was off while the game ran.</summary>
    internal void ReturnFromWatching()
    {
        _ = watchedFrom?.Focus(FocusState.Programmatic);
        watchedFrom = null;
    }

    private void OnMore(object sender, RoutedEventArgs args) => ShowMenu?.Invoke(More);

    private void OnTrailClicked(BreadcrumbBar sender, BreadcrumbBarItemClickedEventArgs args)
    {
        if (args.Index == 0)
            Back?.Invoke();
    }
}

/// <summary>A row of the page's lists. What it is called is what Narrator reads.</summary>
internal abstract class RecordingRow;

internal sealed class HeadingRow(string name) : RecordingRow
{
    internal string Name { get; } = name;
    public override string ToString() => Name;
}

internal sealed class NoteRow(string text) : RecordingRow
{
    internal string Text { get; } = text;
    public override string ToString() => Text;
}

internal sealed class RoundRow(RecordingPage.Round? round) : RecordingRow
{
    /// <summary>Null is All rounds.</summary>
    internal RecordingPage.Round? Round { get; } = round;
    public override string ToString() => Round?.Spoken ?? "All rounds";
}

internal sealed class KillRow(RecordingPage.Kill kill) : RecordingRow
{
    internal RecordingPage.Kill Kill { get; } = kill;
    /// <summary>Watch From Here, while the row is drawn.</summary>
    internal Button? Button { get; set; }
    public override string ToString() => Kill.Spoken;
}

/// <summary>The heads of a map's numbers. Each row says its own, so Narrator passes this one.</summary>
internal sealed class ColumnsRow(RecordingPage.Part part) : RecordingRow
{
    internal RecordingPage.Part Part { get; } = part;
    public override string ToString() => string.Join(", ", RecordingPage.Columns(Part).Select(column => column.Title).Prepend("Player"));
}

internal sealed class TeamRow(string name) : RecordingRow
{
    internal string Name { get; } = name;
    public override string ToString() => Name;
}

internal sealed class PlayerRow(RecordingPage.Player player, RecordingPage.Part part) : RecordingRow
{
    internal RecordingPage.Player Player { get; } = player;
    internal RecordingPage.Part Part { get; } = part;
    internal static string Number(int? value) => value?.ToString(System.Globalization.CultureInfo.InvariantCulture) ?? "–";
    public override string ToString() => RecordingPage.Spoken(Player);
}
