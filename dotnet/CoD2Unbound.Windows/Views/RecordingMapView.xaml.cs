using CoD2Unbound.Core;
using Microsoft.UI.Input;
using Microsoft.UI.Text;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Automation;
using Microsoft.UI.Xaml.Automation.Peers;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Documents;
using Microsoft.UI.Xaml.Input;
using Microsoft.UI.Xaml.Media;
using Windows.System;
using Windows.UI.Core;

using static CoD2Unbound.Windows.Views.PagePresentation;

namespace CoD2Unbound.Windows.Views;

/// <summary>The match of one recording seen from above: the map with everyone on it, its time line, and the players beside it.
/// Who is where and every word about it come from <see cref="RecordingMoment"/> and <see cref="RecordingMapWords"/>.</summary>
public sealed partial class RecordingMapView : UserControl
{
    private RecordingFacts? facts;
    private RecordingPage? page;
    private MapClock? clock;
    private RecordingMoment[] moments = [];
    private RecordingMapWords[] words = [];
    // By part. One that isn't here is still being drawn, null has no picture.
    private readonly Dictionary<int, MapPlan?> plans = [];
    private Dictionary<int, string> names = [];
    private System.Collections.Immutable.ImmutableArray<RecordingSegment> segments = [];
    private Func<CancellationToken, Task<RecordingAnswer?>>? readPlaces;
    private Func<string, CancellationToken, Task<MapPlan?>>? readPlan;
    private CancellationTokenSource? reading;
    private readonly HashSet<int> hidden = [];
    private int? followed;
    private HeatChoice? heat;
    private bool contrast, narrow, filling;

    /// <summary>What a heat map adds up.</summary>
    /// <param name="Round">The place of a round on the map that is shown; null is all of them.</param>
    private sealed record HeatChoice(HeatKind Kind = HeatKind.Places, HeatOf Of = default, int? Round = null);

    public RecordingMapView()
    {
        InitializeComponent();
        foreach (var (_, title) in MapClock.Speeds)
            Speed.Items.Add(title);
        FillKeys();
        Surface.Picked += player => SetFollowed(followed == player ? null : player);
        Surface.Dragged += () => SetFollowed(null);
        Line.Sought += time => clock?.Seek(time);
        ActualThemeChanged += (_, _) => Redraw(contrast);
    }

    internal Func<long, Task>? Watch { get; set; }
    /// <summary>To the kills, or to the players.</summary>
    internal Action<bool>? Leave { get; set; }
    internal Button WatchButton => WatchHere;
    private bool Ready => moments.Length > 0;

    // Opening and reading

    /// <summary>Shows the map of a recording. It keeps its moment while the page is there.</summary>
    internal void Open(RecordingFacts recording, RecordingPage shown, bool stopsEarly, bool highContrast,
        Func<CancellationToken, Task<RecordingAnswer?>> places, Func<string, CancellationToken, Task<MapPlan?>> plan)
    {
        filling = true;
        Side.SelectedItem = MapSide;
        filling = false;
        contrast = highContrast;
        if (!ReferenceEquals(facts, recording))
        {
            Close();
            (facts, page, readPlaces, readPlan) = (recording, shown, places, plan);
            segments = RecordingSegment.All(recording, [.. shown.Parts.Select(part => part.Id)], stopsEarly);
            names = recording.Players.DistinctBy(player => player.Id)
                .ToDictionary(player => player.Id, player => RecordingText.Runs(player.Name).IsEmpty ? "Player" : RecordingText.Clean(player.Name));
            var all = recording.Parts;
            clock = new(all[0].Start, all[^1].End, all[0].Rounds is [var first, ..] ? first.Start : null);
            clock.Moved += Surface.Follow;
            clock.Told += Tell;
        }
        Redraw(highContrast);
        if (reading is null && (!Ready || plans.Count < facts!.Parts.Length))
            _ = ReadAsync();
    }

    private async Task ReadAsync()
    {
        using var stop = new CancellationTokenSource();
        reading = stop;
        var (recording, who) = (facts!, names);
        try
        {
            if (!Ready)
            {
                ShowState(failed: false);
                var answer = await readPlaces!(stop.Token);
                // An hour of a full server takes a moment to add up.
                var read = await Task.Run(() => RecordingPlaces.Read(answer, recording.Parts) is { } places
                    ? places.Select(part => new RecordingMoment(part)).Select(moment => (Moment: moment, Words: new RecordingMapWords(moment, who))).ToArray() : null);
                if (stop.IsCancellationRequested)
                    return;
                if (read is null or [])
                {
                    reading = null;
                    ShowState(failed: true);
                    return;
                }
                moments = Array.ConvertAll(read, entry => entry.Moment);
                words = Array.ConvertAll(read, entry => entry.Words);
                // Nobody is in the first moments of a recording yet.
                if (Moment.Places.Stays is { IsEmpty: false } stays && stays.Min(stay => stay.Start) is var first && clock!.Time < first)
                    clock.Seek(first);
                ShowState(failed: false);
                Redraw(contrast);
                // Who opened the map and waited gets its keys now; who went elsewhere stays there.
                UpdateLayout();
                if (XamlRoot is { } root && ReferenceEquals(FocusManager.GetFocusedElement(root), MapSide))
                    _ = FocusMap();
            }
            for (int part = 0; part < recording.Parts.Length; part++)
            {
                if (plans.ContainsKey(part))
                    continue;
                var plan = await readPlan!(recording.Parts[part].Map, stop.Token);
                if (stop.IsCancellationRequested)
                    return;
                plans[part] = plan;
                if (part == Part)
                    Redraw(contrast);
            }
            reading = null;
        }
        catch (Exception error) when (error is OperationCanceledException or IOException or UnauthorizedAccessException)
        {
            if (stop.IsCancellationRequested)
                return;
            reading = null;
            if (!Ready)
                ShowState(failed: true);
        }
    }

    /// <summary>What isn't read yet is read when the map opens again.</summary>
    internal void Stop()
    {
        reading?.Cancel();
        reading = null;
        Pause();
    }

    internal void Pause() => clock?.Pause();

    internal void Close()
    {
        Stop();
        if (clock is not null)
        {
            clock.Moved -= Surface.Follow;
            clock.Told -= Tell;
        }
        (facts, page, clock, heat, followed, moments, words) = (null, null, null, null, null, [], []);
        plans.Clear();
        hidden.Clear();
        rows.Clear();
        People.Children.Clear();
        Surface.Clear();
    }

    private void OnTryAgain(object sender, RoutedEventArgs args) => _ = ReadAsync();

    private void ShowState(bool failed)
    {
        Stage.Visibility = IsVisible(Ready);
        Controls.Visibility = IsVisible(Ready && heat is null);
        Legend.Visibility = IsVisible(Ready && heat is not null);
        Wait.Visibility = IsVisible(!Ready && !failed);
        WaitRing.IsActive = !Ready && !failed;
        WaitText.Text = RecordingMapWords.Reading;
        Failed.Message = RecordingMapWords.NoPlaces;
        Failed.IsOpen = !Ready && failed;
        Failed.Visibility = IsVisible(!Ready && failed);
    }

    // The moment

    /// <summary>The map of this moment, by its place among the recording's maps.</summary>
    private int Part => page!.Parts.Select(part => part.Id).LastOrDefault(id => id < moments.Length && moments[id].Places.Start <= clock!.Time, page.Parts[0].Id);
    private RecordingMoment Moment => moments[Part];
    private MapPlan? Plan => plans.GetValueOrDefault(Part);
    private int? Round => Moment.RoundAt(clock!.Time) is >= 0 and var index && index < facts!.Parts[Part].Rounds.Length ? facts.Parts[Part].Rounds[index].Number : null;
    private bool HasRounds => segments.Any(piece => piece.Round is not null);

    /// <summary>To a round, unless the moment lies in it already.</summary>
    internal void GoToRound(int part, int number)
    {
        if (facts?.Parts.ElementAtOrDefault(part)?.Rounds.FirstOrDefault(round => round.Number == number) is { } round && (clock!.Time < round.Start || clock.Time >= round.Until))
            clock.Seek(round.Start);
    }

    internal void Follow(int part, int player)
    {
        if (facts?.Parts.ElementAtOrDefault(part) is not { } there || clock is null)
            return;
        SetHeat(null);
        if (clock.Time < there.Start || clock.Time >= there.End)
            clock.Seek(there.Start);
        SetFollowed(player);
    }

    private void SetFollowed(int? player)
    {
        if (followed == player)
            return;
        followed = player;
        if (player is { } shown)
            hidden.Remove(shown);
        ShowPicture();
        ShowPeople();
    }

    /// <summary>Up and Down go through the players in the order of the list. Past its ends nobody is followed.</summary>
    private void FollowNext(int step)
    {
        var marks = Moment.Players(clock!.Time);
        int[] order = [.. Sides.SelectMany(side => marks.Where(mark => mark.Side == side)).Select(mark => mark.Player)];
        int index = followed is { } now ? Array.IndexOf(order, now) + step : step > 0 ? 0 : order.Length - 1;
        SetFollowed(index >= 0 && index < order.Length ? order[index] : null);
    }

    private void SetHeat(HeatChoice? choice)
    {
        if (heat == choice)
            return;
        clock?.Pause();
        heat = choice;
        Redraw(contrast);
    }

    // Drawing

    /// <summary>Fills the page for the theme, the contrast and the choices of now.</summary>
    internal void Redraw(bool highContrast)
    {
        contrast = highContrast;
        if (facts is null)
            return;
        if (!Ready)
        {
            Foot.Text = "";
            return;
        }
        filling = true;
        What.SelectedItem = heat is null ? MatchItem : HeatItem;
        Floor.SelectedItem = Surface.Upper ? UpstairsItem : GroundItem;
        Kind.SelectedItem = heat?.Kind switch { HeatKind.Kills => KillsKind, HeatKind.Deaths => DeathsKind, _ => PlacesKind };
        filling = false;
        Controls.Visibility = IsVisible(heat is null);
        Legend.Visibility = HeatKinds.Visibility = IsVisible(heat is not null);
        PreviousRound.Visibility = NextRound.Visibility = IsVisible(HasRounds);
        Line.Set(segments, [.. moments.Select(moment => moment.Places)], clock!, HasRounds, ActualTheme, contrast);
        FillHeatRounds();
        ShowPicture();
        Tell();
    }

    /// <summary>The map itself, when something other than the time changed.</summary>
    private void ShowPicture()
    {
        if (!Ready)
            return;
        var plan = Plan;
        FloorPlate.Visibility = IsVisible(plan?.Upstairs is not null);
        MapHeat? added = null;
        string? note = plans.TryGetValue(Part, out var known) && known is null ? RecordingMapWords.NoPicture : null;
        if (heat is { } choice)
        {
            var (moment, word) = (Moment, words[Part]);
            var rounds = facts!.Parts[Part].Rounds;
            string? player = choice.Of.Player is { } id ? names.GetValueOrDefault(id, "Player") : null;
            PlaceSide? side = choice.Of.Player is { } one ? moment.Places.SideOf(one, moment.Places.End) : choice.Of.Side;
            var sum = RecordingHeat.Of(moment.Places, choice.Kind, choice.Of, choice.Round is { } index && index < moment.Places.Rounds.Length ? moment.Places.Rounds[index] : null);
            added = new(sum, choice.Kind, choice.Kind == HeatKind.Places && word.IsPartial(player, side));
            (HeatShows.Text, HeatLacks.Text) = word.Heat(choice.Kind, player, side,
                RecordingMapWords.Rounds(rounds.Length, choice.Round is { } place && place < rounds.Length ? rounds[place].Number : null), sum.Count, sum.Points.Length);
            note ??= word.HeatNote(choice.Kind, player, side);
            var ramp = new LinearGradientBrush { StartPoint = new(0, 0), EndPoint = new(1, 0) };
            var tones = (ActualTheme == ElementTheme.Light ? MapTones.Light : MapTones.Dark).Heat;
            for (int step = 0; step < tones.Length; step++)
                ramp.GradientStops.Add(new() { Color = MapSurface.Tone(tones[step]), Offset = step / (tones.Length - 1.0) });
            Ramp.Fill = ramp;
        }
        Note.Text = note ?? "";
        NotePlate.Visibility = IsVisible(note is not null);
        AutomationProperties.SetName(Surface, heat is null ? "The map from above with the players of this moment" : "The map from above with a heat map");
        Surface.Set(new(Part, Moment, clock!, names, plan, ActualTheme != ElementTheme.Light, hidden, heat is null ? followed : null, added));
    }

    private int shownPart = -1;

    /// <summary>What follows the time beside the map, a few times a second.</summary>
    private void Tell()
    {
        if (!Ready || clock is null)
            return;
        if (shownPart != Part)
        {
            shownPart = Part;
            FillHeatRounds();
            ShowPicture();
        }
        var marks = Moment.Players(clock.Time);
        Line.Show(clock.Time, RecordingMapWords.SpokenMoment(Moment, clock.Time, Round));
        ShowNow();
        ShowFeed();
        Clock.Inlines.Clear();
        Clock.Inlines.Add(new Run { Text = RecordingText.Time(clock.Time), FontWeight = FontWeights.SemiBold });
        if (!narrow)
            Clock.Inlines.Add(Faint(" / " + RecordingText.Time(clock.End)));
        AutomationProperties.SetName(Clock, $"{RecordingText.SpokenTime(clock.Time)} of {RecordingText.SpokenTime(clock.End)}");
        PlaySymbol.Glyph = (string)Application.Current.Resources[clock.Playing ? "SystemPause" : "SystemPlay"];
        AutomationProperties.SetName(PlayButton, clock.Playing ? "Pause" : "Play");
        ToolTipService.SetToolTip(PlayButton, clock.Playing ? "Pause (Space)" : "Play (Space)");
        NextRound.IsEnabled = RecordingSegment.Next(segments, clock.Time) is not null;
        filling = true;
        Speed.SelectedIndex = Array.FindIndex(MapClock.Speeds, speed => speed.Value == clock.Speed);
        filling = false;
        ShowPeople(marks);
    }

    private Run Faint(string text)
    {
        var run = new Run { Text = text };
        if (!contrast)
            run.Foreground = ThemeBrush("tertiary", ActualTheme, false);
        return run;
    }

    /// <summary>“Round 7  Allies 4 – 2 Axis”</summary>
    private void ShowNow()
    {
        string round = Round is { } number ? FormattableString.Invariant($"Round {number}") : "";
        string score = Round is { } shown ? RecordingMapWords.ScoreBefore(facts!, Part, shown) : "";
        string place = page!.Parts.Length > 1 ? page.Parts.FirstOrDefault(part => part.Id == Part)?.MapName ?? "" : "";
        if (narrow)
            (place, score) = (round.Length > 0 ? "" : place, "");
        string first = place.Length > 0 ? place : round, rest = string.Join(" · ", new[] { place.Length > 0 ? round : "", score }.Where(text => text.Length > 0));
        NowPlate.Visibility = IsVisible(heat is null && first.Length > 0);
        Now.Inlines.Clear();
        Now.Inlines.Add(new Run { Text = first, FontWeight = FontWeights.SemiBold });
        if (rest.Length > 0)
            Now.Inlines.Add(Faint("  " + rest));
    }

    /// <summary>The last three kills of the moment.</summary>
    private void ShowFeed()
    {
        Feed.Visibility = IsVisible(heat is null);
        var kills = page!.Parts.FirstOrDefault(part => part.Id == Part)?.Kills ?? [];
        var places = Moment.Places;
        var recent = Moment.Recent(clock!.Time, RecordingPlaces.Feed).TakeLast(3).Select(kill => (Kill: kill, Index: places.Kills.IndexOf(kill)))
            .Where(entry => entry.Index >= 0 && entry.Index < kills.Length).ToArray();
        // The same kills a moment later only grow fainter.
        bool same = Feed.Children.Count == recent.Length && recent.Zip(Feed.Children).All(pair => ((FrameworkElement)pair.Second).Tag is int index && index == pair.First.Index);
        if (!same)
        {
            Feed.Children.Clear();
            foreach (var (kill, index) in recent)
            {
                var said = kills[index];
                var line = new StackPanel { Orientation = Orientation.Horizontal, Spacing = 7, Tag = index };
                AutomationProperties.SetName(line, said.Spoken);
                if (kill.Attacker is { } attacker && Mark(places.SideOf(attacker, kill.Time)) is { } killer)
                    line.Children.Add(killer);
                if (said.Player is { } name)
                    line.Children.Add(NameText(name, strong: true, 12));
                line.Children.Add(Caption(said.Weapon));
                if (Mark(places.SideOf(kill.Victim, kill.Time)) is { } victim)
                    line.Children.Add(victim);
                if (said.Killed is { } killed)
                    line.Children.Add(NameText(killed, strong: false, 12));
                Feed.Children.Add(line);
            }
        }
        foreach (var ((kill, _), line) in recent.Zip(Feed.Children))
            line.Opacity = clock.Time - kill.Time > RecordingPlaces.KillLine ? 0.55 : 1;
    }

    private Microsoft.UI.Xaml.Shapes.Shape? Mark(PlaceSide side, bool hollow = false) => RecordingView.TeamMark(RecordingMapWords.SideName(side), ActualTheme, contrast, hollow);

    /// <summary>A name in the game's colours, one line.</summary>
    private TextBlock NameText(string name, bool strong, double size)
    {
        var text = new TextBlock
        {
            FontSize = size, FontWeight = strong ? FontWeights.SemiBold : FontWeights.Normal, TextWrapping = TextWrapping.NoWrap,
            TextTrimming = TextTrimming.CharacterEllipsis, VerticalAlignment = VerticalAlignment.Center
        };
        text.Inlines.Add(new Run { Text = "\u2068" });
        RecordingView.AddRecordingName(text, name, ActualTheme, contrast, strong: true);
        text.Inlines.Add(new Run { Text = "\u2069" });
        AutomationProperties.SetAccessibilityView(text, AccessibilityView.Raw);
        return text;
    }

    // What the player does

    /// <summary>The map takes the keyboard, once it is there.</summary>
    internal bool FocusMap() => (Ready ? Surface : (Control)MapSide).Focus(FocusState.Programmatic);

    private void OnSized(object sender, SizeChangedEventArgs args)
    {
        double scale = new global::Windows.UI.ViewManagement.UISettings().TextScaleFactor;
        narrow = args.NewSize.Width < 900 * scale;
        SidePanel.Width = (narrow ? 236 : 300) * Math.Min(scale, 1.4);
        KeysButton.Visibility = IsVisible(!narrow);
        // Large text needs a second row, over the map and below it.
        double room = args.NewSize.Width - SidePanel.Width - 12;
        bool under = room < 410 * scale + 36;
        Grid.SetRow(FloorPlate, under ? 1 : 0);
        Grid.SetColumn(FloorPlate, under ? 0 : 3);
        Grid.SetColumnSpan(FloorPlate, under ? 4 : 1);
        bool below = room - 32 < 500 * scale;
        Grid.SetRow(Actions, below ? 1 : 0);
        Grid.SetColumn(Actions, below ? 0 : 2);
        Grid.SetColumnSpan(Actions, below ? 3 : 1);
        if (Ready)
            Tell();
    }

    private void OnSideChanged(SelectorBar sender, SelectorBarSelectionChangedEventArgs args)
    {
        if (!filling && Side.SelectedItem is { } chosen && !ReferenceEquals(chosen, MapSide))
            Leave?.Invoke(ReferenceEquals(chosen, PlayersSide));
    }

    private void OnWhatChanged(SelectorBar sender, SelectorBarSelectionChangedEventArgs args)
    {
        if (!filling && Ready)
            SetHeat(ReferenceEquals(What.SelectedItem, HeatItem) ? heat ?? new() : null);
    }

    private void OnFloorChanged(SelectorBar sender, SelectorBarSelectionChangedEventArgs args)
    {
        if (filling || !Ready)
            return;
        Surface.Upper = ReferenceEquals(Floor.SelectedItem, UpstairsItem);
        ShowPicture();
    }

    private void OnKindChanged(SelectorBar sender, SelectorBarSelectionChangedEventArgs args)
    {
        if (!filling && heat is { } now)
            SetHeat(now with { Kind = ReferenceEquals(Kind.SelectedItem, KillsKind) ? HeatKind.Kills : ReferenceEquals(Kind.SelectedItem, DeathsKind) ? HeatKind.Deaths : HeatKind.Places });
    }

    private void FillHeatRounds()
    {
        bool several = page!.Parts.Length > 1;
        List<(int Part, int? Round, string Title)> options = [];
        foreach (var part in page.Parts)
        {
            options.Add((part.Id, null, several ? part.MapName : "All rounds"));
            options.AddRange(facts!.Parts[part.Id].Rounds.Select((round, index) =>
                (part.Id, (int?)index, FormattableString.Invariant($"{(several ? part.MapName + " · " : "")}Round {round.Number}"))));
        }
        HeatRounds.Visibility = IsVisible(heat is not null && options.Count > 1);
        filling = true;
        if (HeatRounds.Items.Count != options.Count)
        {
            HeatRounds.Items.Clear();
            foreach (var (part, round, title) in options)
                HeatRounds.Items.Add(new ComboBoxItem { Content = title, Tag = (part, round) });
        }
        HeatRounds.SelectedIndex = options.FindIndex(option => option.Part == Part && option.Round == heat?.Round);
        filling = false;
    }

    private void OnHeatRoundsChanged(object sender, SelectionChangedEventArgs args)
    {
        if (filling || heat is not { } now || HeatRounds.SelectedItem is not ComboBoxItem { Tag: ValueTuple<int, int?> choice })
            return;
        var (part, round) = choice;
        if (part != Part)
        {
            // Another map has other players.
            now = now with { Of = default };
            heat = now;
            clock!.Seek(facts!.Parts[part].Start);
        }
        SetHeat(now with { Round = round });
    }

    private void OnSpeedChanged(object sender, SelectionChangedEventArgs args)
    {
        if (!filling && Speed.SelectedIndex >= 0)
            clock?.SetSpeed(MapClock.Speeds[Speed.SelectedIndex].Value);
    }

    private void OnLarger(object sender, RoutedEventArgs args) => Surface.Zoom(1.5);
    private void OnSmaller(object sender, RoutedEventArgs args) => Surface.Zoom(1 / 1.5);
    private void OnWhole(object sender, RoutedEventArgs args) => ShowWhole();
    private void OnPlay(object sender, RoutedEventArgs args) => clock?.Toggle();
    private void OnBack(object sender, RoutedEventArgs args) => Jump(-5000);
    private void OnForward(object sender, RoutedEventArgs args) => Jump(5000);
    private void OnPreviousRound(object sender, RoutedEventArgs args) => clock?.Seek(RecordingSegment.Previous(segments, clock.Time));
    private void OnNextRound(object sender, RoutedEventArgs args) => GoToNextRound();
    private async void OnWatchHere(object sender, RoutedEventArgs args) => await WatchFromHereAsync();
    private Task WatchFromHereAsync() => clock is { } now && Watch is { } watch ? watch(now.Time) : Task.CompletedTask;
    private void Jump(long milliseconds) => clock?.Seek((long)clock.Exact + milliseconds);

    private void GoToNextRound()
    {
        if (clock is not null && RecordingSegment.Next(segments, clock.Time) is { } next)
            clock.Seek(next);
    }

    private void ShowWhole()
    {
        SetFollowed(null);
        Surface.ShowWhole();
    }

    // Keys

    private void OnKeyDown(object sender, KeyRoutedEventArgs args) => args.Handled = args.Handled || Press(args.Key, args.KeyStatus.WasKeyDown);

    /// <summary>The list would scroll with the arrows; they follow players, as everywhere on the page.</summary>
    private void OnListKeyDown(object sender, KeyRoutedEventArgs args)
    {
        if (args.Key is VirtualKey.Up or VirtualKey.Down && heat is null)
            args.Handled = Press(args.Key, args.KeyStatus.WasKeyDown);
    }

    private static bool IsDown(VirtualKey key) => InputKeyboardSource.GetKeyStateForCurrentThread(key).HasFlag(CoreVirtualKeyStates.Down);

    private bool Press(VirtualKey key, bool repeated)
    {
        if (!Ready || clock is null || IsDown(VirtualKey.Control) || IsDown(VirtualKey.Menu))
            return false;
        if (key is VirtualKey.Number0 or VirtualKey.NumberPad0)
        {
            ShowWhole();
            return true;
        }
        // A heat map has no time.
        if (heat is not null)
            return false;
        bool shift = IsDown(VirtualKey.Shift);
        // The plus and minus beside the zero: they have no names of their own.
        const VirtualKey plus = (VirtualKey)0xBB, minus = (VirtualKey)0xBD;
        switch (key)
        {
            case VirtualKey.Left when shift: clock.Seek(RecordingSegment.Previous(segments, clock.Time)); break;
            case VirtualKey.Right when shift: GoToNextRound(); break;
            case VirtualKey.Left: Jump(-5000); break;
            case VirtualKey.Right: Jump(5000); break;
            case VirtualKey.Up: FollowNext(-1); break;
            case VirtualKey.Down: FollowNext(1); break;
            case VirtualKey.Add or plus: clock.ChangeSpeed(1); break;
            case VirtualKey.Subtract or minus: clock.ChangeSpeed(-1); break;
            case VirtualKey.Space when !repeated: clock.Toggle(); break;
            case VirtualKey.Enter when !repeated: _ = WatchFromHereAsync(); break;
            default: return false;
        }
        return true;
    }

    private void FillKeys()
    {
        KeyList.Children.Add(new TextBlock { Text = "Keys", Style = StyleFor("CardTitle") });
        foreach (var (key, what) in new[]
        {
            ("Space", "Play and pause"), ("Left, Right Arrow", "5 seconds back, forward"), ("Shift + the same", "Previous, next round"), ("Minus, Plus", "Slower, faster"),
            ("Up, Down Arrow", "Follow the previous, next player"), ("0", "Whole map"), ("Enter", "Watch From Here")
        })
        {
            var line = new TextBlock { FontSize = 12 };
            line.Inlines.Add(new Run { Text = key, FontWeight = FontWeights.SemiBold });
            line.Inlines.Add(new Run { Text = "   " + what });
            KeyList.Children.Add(line);
        }
    }
}
