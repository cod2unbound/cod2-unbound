using CoD2Unbound.Core;
using Microsoft.UI.Text;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Automation;
using Microsoft.UI.Xaml.Automation.Peers;
using Microsoft.UI.Xaml.Controls;

using static CoD2Unbound.Windows.Views.PagePresentation;

namespace CoD2Unbound.Windows.Views;

/// <summary>The list beside the map: who is where at this moment, or what a heat map can add up.</summary>
public sealed partial class RecordingMapView
{
    private static readonly PlaceSide[] Sides = [PlaceSide.Allies, PlaceSide.Axis, PlaceSide.None];

    /// <summary>One player of the list. It stays while the same players are there, so that the keyboard keeps its place.</summary>
    private sealed record PersonRow(Grid Room, Button Follow, Button Eye, ContentControl Mark, TextBlock Word);
    private readonly Dictionary<int, PersonRow> rows = [];
    private readonly Dictionary<PlaceSide, TextBlock> alive = [];
    // What the list was built for.
    private string built = "";

    private void ShowPeople() => ShowPeople(Moment.Players(clock!.Time));

    private void ShowPeople(IReadOnlyCollection<PlayerMark> marks)
    {
        if (!Ready)
            return;
        var word = words[Part];
        string now = heat is { } choice ? $"heat {Part} {choice.Of} {ActualTheme} {contrast}"
            : $"{Part} {ActualTheme} {contrast} {string.Join(' ', Sides.SelectMany(side => marks.Where(mark => mark.Side == side).Select(mark => $"{side}{mark.Player}")))}";
        if (built != now || People.Children.Count == 0)
        {
            built = now;
            object? focused = (XamlRoot is { } root ? Microsoft.UI.Xaml.Input.FocusManager.GetFocusedElement(root) as FrameworkElement : null)?.Tag;
            rows.Clear();
            alive.Clear();
            People.Children.Clear();
            if (heat is not null)
                FillHeat(word);
            else
                FillPlayers(marks, word);
            if (focused is not null && People.Children.OfType<Panel>().SelectMany(row => row.Children).Concat(People.Children).OfType<Button>().FirstOrDefault(button => Equals(button.Tag, focused)) is { } same)
            {
                UpdateLayout();
                _ = same.Focus(FocusState.Programmatic);
            }
        }
        Foot.Text = heat is null ? word.Foot(narrow) : "";
        Foot.Visibility = IsVisible(Foot.Text.Length > 0);
        if (heat is not null)
            return;
        foreach (var side in Sides)
            if (alive.TryGetValue(side, out var count))
                count.Text = RecordingMapWords.Alive(marks.Where(mark => mark.Side == side));
        foreach (var mark in marks)
            if (rows.TryGetValue(mark.Player, out var row))
                Fill(row, mark);
    }

    private void FillPlayers(IReadOnlyCollection<PlayerMark> marks, RecordingMapWords word)
    {
        foreach (var side in Sides)
        {
            PlayerMark[] mine = [.. marks.Where(mark => mark.Side == side)];
            if (mine.Length == 0)
                continue;
            var head = Columns(8, new(1, GridUnitType.Star), GridLength.Auto);
            head.Margin = new(10, 6, 10, 2);
            Put(head, 0, SideHead(RecordingMapWords.SideName(side) ?? "Players"));
            Put(head, 1, alive[side] = Caption(""));
            People.Children.Add(head);
            AddShare(word, side);
            foreach (var mark in mine)
                People.Children.Add((rows[mark.Player] = Person(mark)).Room);
        }
    }

    private static TextBlock SideHead(string name)
    {
        var head = Body(name);
        head.FontWeight = FontWeights.SemiBold;
        AutomationProperties.SetHeadingLevel(head, AutomationHeadingLevel.Level3);
        return head;
    }

    private void AddShare(RecordingMapWords word, PlaceSide side)
    {
        if (RecordingMapWords.ShareWord(word.Share(side)) is not { Length: > 0 } share)
            return;
        var text = Caption(share);
        text.Margin = new(10, 0, 10, 4);
        if (!contrast)
            text.Foreground = ThemeBrush("caution", ActualTheme, false);
        People.Children.Add(text);
    }

    private PersonRow Person(PlayerMark mark)
    {
        int player = mark.Player;
        string name = names.GetValueOrDefault(player, "Player");
        var inside = Columns(8, new(12), new(1, GridUnitType.Star), GridLength.Auto);
        var sign = new ContentControl { IsTabStop = false, VerticalAlignment = VerticalAlignment.Center };
        Put(inside, 0, sign);
        Put(inside, 1, NameText(name, strong: true, 13));
        var word = Caption("");
        word.TextWrapping = TextWrapping.NoWrap;
        word.VerticalAlignment = VerticalAlignment.Center;
        AutomationProperties.SetAccessibilityView(word, AccessibilityView.Raw);
        Put(inside, 2, word);
        var follow = new Button
        {
            Style = StyleFor("QuietButton"), Content = inside, HorizontalAlignment = HorizontalAlignment.Stretch, HorizontalContentAlignment = HorizontalAlignment.Stretch,
            MinHeight = 32, Padding = new(10, 0, 6, 0), Tag = player
        };
        follow.Click += (_, _) => SetFollowed(followed == player ? null : player);
        var eye = new Button { Style = StyleFor("QuietButton"), Padding = new(7, 5, 7, 5), VerticalAlignment = VerticalAlignment.Center, Tag = "eye " + player };
        eye.Click += (_, _) =>
        {
            if (!hidden.Remove(player))
                hidden.Add(player);
            if (followed == player && hidden.Contains(player))
                followed = null;
            ShowPicture();
            ShowPeople();
        };
        var room = Columns(2, new(1, GridUnitType.Star), GridLength.Auto);
        room.CornerRadius = new(4);
        Put(room, 0, follow);
        Put(room, 1, eye);
        return new(room, follow, eye, sign, word);
    }

    private void Fill(PersonRow row, PlayerMark mark)
    {
        string name = RecordingText.Plain(names.GetValueOrDefault(mark.Player, "Player")), word = RecordingMapWords.PresenceWord(mark);
        bool isHidden = hidden.Contains(mark.Player), isFollowed = followed == mark.Player, hollow = mark.Presence is Presence.Lost or Presence.Unseen;
        // The same mark isn't made again four times a second.
        if (!Equals(row.Mark.Tag, (mark.Side, hollow)))
            (row.Mark.Tag, row.Mark.Content) = ((mark.Side, hollow), Mark(mark.Side, hollow));
        row.Mark.Opacity = mark.Presence == Presence.Dead ? 0.45 : 1;
        row.Follow.Opacity = mark.Presence == Presence.Dead || isHidden ? 0.7 : 1;
        string beside = isFollowed && word.Length == 0 ? "Following" : word;
        if (row.Word.Text != beside)
            row.Word.Text = beside;
        row.Room.Background = isFollowed ? ThemeBrush("selection", ActualTheme, contrast) : null;
        AutomationProperties.SetName(row.Follow, RecordingMapWords.SpokenPresence(name, mark, mark.At is { } at && Plan?.IsUpstairs(at) == true) + (isFollowed ? ", following" : ""));
        ToolTipService.SetToolTip(row.Follow, isFollowed ? "Stop Following" : "Follow");
        if (row.Eye.Content is null || !Equals(row.Room.Tag, isHidden))
            (row.Room.Tag, row.Eye.Content) = (isHidden, SystemIcon(isHidden ? "SystemHidden" : "SystemShown", 13));
        AutomationProperties.SetName(row.Eye, (isHidden ? "Show " : "Hide ") + name);
        ToolTipService.SetToolTip(row.Eye, isHidden ? "Show" : "Hide");
    }

    // A heat map

    private void FillHeat(RecordingMapWords word)
    {
        var moment = Moment;
        AddChoice(default, new TextBlock { Text = "Everyone" }, "Everyone");
        foreach (var side in Sides)
        {
            int[] mine = [.. moment.Everyone.Where(player => moment.Places.SideOf(player, moment.Places.End) == side)];
            if (mine.Length == 0)
                continue;
            if (RecordingMapWords.SideName(side) is { } team)
                AddChoice(new(Side: side), SideHead(team), team);
            AddShare(word, side);
            foreach (int player in mine)
            {
                string name = names.GetValueOrDefault(player, "Player");
                var inside = Columns(8, new(12), new(1, GridUnitType.Star));
                if (Mark(side) is { } sign)
                    Put(inside, 0, sign);
                Put(inside, 1, NameText(name, strong: true, 13));
                AddChoice(new(Player: player), inside, RecordingText.Plain(name));
            }
        }
    }

    private void AddChoice(HeatOf of, FrameworkElement content, string name)
    {
        bool chosen = heat!.Of == of;
        var button = new Button
        {
            Style = StyleFor("QuietButton"), Content = content, HorizontalAlignment = HorizontalAlignment.Stretch, HorizontalContentAlignment = HorizontalAlignment.Stretch,
            MinHeight = 32, Padding = new(10, 0, 10, 0), Tag = of
        };
        if (chosen)
            button.Background = ThemeBrush("selection", ActualTheme, contrast);
        AutomationProperties.SetName(button, chosen ? name + ", chosen" : name);
        button.Click += (_, _) => SetHeat(heat! with { Of = of });
        People.Children.Add(button);
    }
}
