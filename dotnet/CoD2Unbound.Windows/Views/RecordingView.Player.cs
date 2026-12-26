using CoD2Unbound.Core;
using Microsoft.UI.Text;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Automation;
using Microsoft.UI.Xaml.Automation.Peers;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Shapes;

using static CoD2Unbound.Windows.Views.PagePresentation;

namespace CoD2Unbound.Windows.Views;

/// <summary>One player of a recording: the numbers, every round, the kills by weapon and what is known of the shots.</summary>
public sealed partial class RecordingView
{
    private (int Part, int Id)? player;
    private Button? allPlayers;
    private TextBlock? shownName;
    // The page is built again only when another number of columns fits.
    private (int Figures, int Rounds, bool Compact) built;

    /// <summary>Back from one player to all of them. False when none is open.</summary>
    internal bool ClosePlayer()
    {
        if (player is not { } open)
            return false;
        player = null;
        FillSide();
        UpdateLayout();
        if (Players.Items.OfType<PlayerRow>().FirstOrDefault(row => row.Part.Id == open.Part && row.Player.Id == open.Id) is { } row)
        {
            Players.ScrollIntoView(row);
            UpdateLayout();
            _ = (Players.ContainerFromItem(row) as Control)?.Focus(FocusState.Programmatic);
        }
        return true;
    }

    private void OnPlayerClicked(object sender, ItemClickEventArgs args)
    {
        if (args.ClickedItem is not PlayerRow row)
            return;
        player = (row.Part.Id, row.Player.Id);
        FillSide();
        PlayerRoom.ChangeView(null, 0, null, disableAnimation: true);
        UpdateLayout();
        _ = allPlayers?.Focus(FocusState.Programmatic);
    }

    private (RecordingPage.Part Part, RecordingPage.Player Player)? OpenPlayer()
    {
        if (player is not { } open || page?.Parts.FirstOrDefault(part => part.Id == open.Part) is not { } part)
            return null;
        return part.Teams.SelectMany(team => team.Players).FirstOrDefault(item => item.Id == open.Id) is { } found ? (part, found) : null;
    }

    private void OnPlayerRoomSized(object sender, SizeChangedEventArgs args)
    {
        if (args.PreviousSize.Width == args.NewSize.Width || OpenPlayer() is not { } open || built == Fitting(open.Player))
            return;
        FitPlayer();
    }

    /// <summary>Lays an open player's numbers out for the width of now; false when none is open. The first line stays,
    /// and with it the keyboard: a button made here can't take the focus before it is laid out.</summary>
    private bool FitPlayer()
    {
        if (PlayerRoom.Visibility != Visibility.Visible || OpenPlayer() is not { } open)
            return false;
        while (PlayerBody.Children.Count > 1)
            PlayerBody.Children.RemoveAt(PlayerBody.Children.Count - 1);
        FillNumbers(open.Part, open.Player);
        return true;
    }

    private (int Figures, int Rounds, bool Compact) Fitting(RecordingPage.Player shown)
    {
        // Not yet laid out when it opens: the list it replaces has the same place.
        double room = Math.Max(0, (PlayerRoom.ActualWidth > 0 ? PlayerRoom.ActualWidth : Players.ActualWidth) - 32);
        int Across(double width, int count) => Math.Clamp((int)((room + 4) / (width * TextScale + 4)), 1, Math.Max(1, count));
        // A match can have thirty rounds, which take a second line.
        return (Across(compact ? 78 : 104, RecordingPage.Figures(shown).Length), Across(46, shown.Statistics.Rounds.Length), compact);
    }

    private void FillPlayer(RecordingPage.Part part, RecordingPage.Player shown)
    {
        PlayerBody.Children.Clear();

        allPlayers = new Button { Style = StyleFor("LauncherButton"), Content = IconLabel("ChevronLeft", "Players", 14) };
        AutomationProperties.SetName(allPlayers, "Back to all players");
        ToolTipService.SetToolTip(allPlayers, "Back to all players (Esc)");
        allPlayers.Click += (_, _) => ClosePlayer();
        var name = PlayerName(shown.Name);
        name.Style = StyleFor("SectionTitle");
        name.TextWrapping = TextWrapping.NoWrap;
        name.VerticalAlignment = VerticalAlignment.Center;
        AutomationProperties.SetAccessibilityView(name, AccessibilityView.Content);
        var about = Body(string.Join(" · ", new[] { RecordingPage.About(shown), page!.Parts.Length > 1 ? part.MapName : "" }.Where(words => words.Length > 0)));
        about.TextWrapping = TextWrapping.NoWrap;
        about.TextTrimming = TextTrimming.CharacterEllipsis;
        about.VerticalAlignment = VerticalAlignment.Center;
        var top = Columns(12, GridLength.Auto, GridLength.Auto, GridLength.Auto, new(1, GridUnitType.Star), GridLength.Auto);
        Put(top, 0, allPlayers);
        if (TeamMark(shown.Team) is { } mark)
            Put(top, 1, mark);
        shownName = name;
        Put(top, 2, name);
        Put(top, 3, about);
        var showOnMap = new Button { Style = StyleFor("LauncherButton"), Content = "Show on the Map" };
        showOnMap.Click += (_, _) => ShowMap((part.Id, shown.Id));
        Put(top, 4, showOnMap);
        PlayerBody.Children.Add(top);
        FillNumbers(part, shown);
    }

    private void FillNumbers(RecordingPage.Part part, RecordingPage.Player shown)
    {
        built = Fitting(shown);
        var numbers = shown.Statistics;
        // A very long name leaves the button in its place.
        shownName!.MaxWidth = Math.Max(120, (PlayerRoom.ActualWidth > 0 ? PlayerRoom.ActualWidth : Players.ActualWidth) * 0.4);

        PlayerBody.Children.Add(Rows(RecordingPage.Figures(shown), built.Figures, figure =>
        {
            var value = new TextBlock { Text = figure.Value, Style = StyleFor(compact ? "BodyStrongTextBlockStyle" : "SubtitleTextBlockStyle"), TextWrapping = TextWrapping.NoWrap };
            AutomationProperties.SetName(value, $"{figure.Title}, {(figure.Value == "–" ? "not known" : figure.Value)}");
            return new StackPanel { Spacing = 2, Children = { Silent(Caption(figure.Title)), value } };
        }));

        if (!numbers.Rounds.IsEmpty)
            PlayerBody.Children.Add(new StackPanel
            {
                Spacing = 6, Children = { Heading("Round by round"), Rows(numbers.Rounds, built.Rounds, RoundCell), Caption(RecordingPage.RoundsNote) }
            });

        var weapons = new StackPanel { Children = { Heading("Kills by weapon") } };
        foreach (var weapon in numbers.Weapons)
            weapons.Children.Add(WeaponBar(weapon, numbers.Weapons[0].Kills));
        var note = Caption(RecordingPage.WeaponsNote(shown));
        note.Margin = new(0, 6, 0, 0);
        note.Visibility = IsVisible(note.Text.Length > 0);
        weapons.Children.Add(note);
        var words = Caption(RecordingPage.ShotsNote(shown, part));
        (words.MaxWidth, words.HorizontalAlignment) = (460 * TextScale, HorizontalAlignment.Left);
        var shots = new StackPanel { Spacing = 6, Children = { Heading(RecordingPage.ShotsTitle(shown)), words } };
        var below = Columns(28, new(1, GridUnitType.Star), new(compact ? 1.3 : 1.9, GridUnitType.Star));
        Put(below, 0, weapons);
        Put(below, 1, shots);
        PlayerBody.Children.Add(below);
    }

    /// <summary>The items in lines of so many, each as wide as the others.</summary>
    private static StackPanel Rows<T>(IReadOnlyList<T> items, int across, Func<T, FrameworkElement> show)
    {
        var lines = new StackPanel { Spacing = 4 };
        foreach (var some in items.Chunk(across))
        {
            var line = Columns(4, [.. Enumerable.Repeat(new GridLength(1, GridUnitType.Star), across)]);
            for (int column = 0; column < some.Length; column++)
                Put(line, column, show(some[column]));
            lines.Children.Add(line);
        }
        return lines;
    }

    private Border RoundCell(RecordingStatistics.Round round)
    {
        var number = Caption(PlayerRow.Number(round.Number));
        number.HorizontalAlignment = HorizontalAlignment.Center;
        // One place reads the whole round.
        AutomationProperties.SetName(number, round.Spoken);
        var word = Silent(Caption(round.Word));
        word.HorizontalAlignment = HorizontalAlignment.Center;
        if (!contrast && round.Died == false)
            word.Foreground = ThemeBrush("positive", ActualTheme, false);
        return new Border
        {
            Background = ThemeBrush("well", ActualTheme, contrast), CornerRadius = new(4), Padding = new(2, 8, 2, 8),
            Child = new StackPanel { Spacing = 5, Children = { number, KillMarks(round), word } }
        };
    }

    /// <summary>A square for each kill, a ring for one with a grenade; a number when there are too many to draw.</summary>
    private FrameworkElement KillMarks(RecordingStatistics.Round round)
    {
        const double height = 20;
        if (round.Kills > 6)
            return Silent(new TextBlock
            {
                Text = PlayerRow.Number(round.Kills), FontWeight = FontWeights.SemiBold, HorizontalAlignment = HorizontalAlignment.Center, MinHeight = height
            });
        int across = round.Kills > 4 ? 3 : 2;
        var ink = ThemeBrush("control", ActualTheme, contrast);
        var lines = new StackPanel { Spacing = 3, VerticalAlignment = VerticalAlignment.Bottom, HorizontalAlignment = HorizontalAlignment.Center };
        foreach (var some in Enumerable.Range(0, round.Kills).Chunk(across))
        {
            var line = new StackPanel { Orientation = Orientation.Horizontal, Spacing = 3 };
            foreach (int kill in some)
                line.Children.Add(kill < round.Kills - round.GrenadeKills
                    ? new Rectangle { Width = 8, Height = 8, RadiusX = 2, RadiusY = 2, Fill = ink }
                    : new Ellipse { Width = 8, Height = 8, Stroke = ink, StrokeThickness = 2 });
            lines.Children.Add(line);
        }
        return new Grid { Height = height, Children = { lines } };
    }

    private Grid WeaponBar(RecordingStatistics.Weapon weapon, int most)
    {
        var row = Columns(12, new((compact ? 104 : 130) * TextScale), new(1, GridUnitType.Star), new(28 * TextScale));
        row.MinHeight = 30;
        var name = Cell(RecordingText.Isolated(weapon.Name));
        AutomationProperties.SetAccessibilityView(name, AccessibilityView.Content);
        AutomationProperties.SetName(name, $"{weapon.Name}, {PlayerRow.Number(weapon.Kills)} kill{(weapon.Kills == 1 ? "" : "s")}");
        Put(row, 0, name);
        var room = Columns(0, new(weapon.Kills, GridUnitType.Star), new(most - weapon.Kills, GridUnitType.Star));
        Put(room, 0, new Border { Height = 6, CornerRadius = new(3), Background = ThemeBrush("control", ActualTheme, contrast), VerticalAlignment = VerticalAlignment.Center });
        Put(row, 1, room);
        var count = Cell(PlayerRow.Number(weapon.Kills), alignment: HorizontalAlignment.Right);
        count.FontWeight = FontWeights.SemiBold;
        Put(row, 2, count);
        return row;
    }

    /// <summary>A player's team by shape as well as colour; nothing in a mode without teams.</summary>
    private Shape? TeamMark(string? team) => TeamMark(team, ActualTheme, contrast);

    /// <param name="hollow">For somebody who can't be seen just now.</param>
    internal static Shape? TeamMark(string? team, ElementTheme theme, bool contrast, bool hollow = false)
    {
        if (team is null)
            return null;
        bool allies = team == "Allies";
        var ink = ThemeBrush(allies ? "allies" : "axis", theme, contrast);
        Shape mark = allies ? new Ellipse { Width = 10, Height = 10 } : new Rectangle
        {
            Width = 8.6, Height = 8.6, RadiusX = 2, RadiusY = 2, RenderTransformOrigin = new(0.5, 0.5),
            RenderTransform = new Microsoft.UI.Xaml.Media.RotateTransform { Angle = 45 }
        };
        if (hollow)
            (mark.Stroke, mark.StrokeThickness) = (ink, 2);
        else
            mark.Fill = ink;
        mark.VerticalAlignment = VerticalAlignment.Center;
        return mark;
    }

    private static TextBlock Heading(string words)
    {
        var heading = new TextBlock { Text = words, Style = StyleFor("CardTitle"), Margin = new(0, 0, 0, 2) };
        AutomationProperties.SetHeadingLevel(heading, AutomationHeadingLevel.Level3);
        return heading;
    }

    private static TextBlock Silent(TextBlock text)
    {
        AutomationProperties.SetAccessibilityView(text, AccessibilityView.Raw);
        return text;
    }
}
