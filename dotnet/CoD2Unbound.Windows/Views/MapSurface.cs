using System.Collections.Immutable;
using System.Diagnostics;
using System.Runtime.InteropServices.WindowsRuntime;
using CoD2Unbound.Core;
using Microsoft.UI.Input;
using Microsoft.UI.Text;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Automation;
using Microsoft.UI.Xaml.Automation.Peers;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Input;
using Microsoft.UI.Xaml.Media;
using Microsoft.UI.Xaml.Media.Imaging;
using Microsoft.UI.Xaml.Shapes;
using Windows.Foundation;
using Windows.UI.Text;

namespace CoD2Unbound.Windows.Views;

/// <summary>What the map draws. The time comes from the clock.</summary>
/// <param name="Heat">A heat map stands in the place of the players.</param>
internal sealed record MapScene(int Part, RecordingMoment Moment, MapClock Clock, IReadOnlyDictionary<int, string> Names, MapPlan? Plan, bool Dark,
    IReadOnlySet<int> Hidden, int? Followed, MapHeat? Heat);

/// <param name="Dotted">Places of which some are missing are drawn in dots.</param>
internal sealed record MapHeat(RecordingHeat Sum, HeatKind Kind, bool Dotted);

/// <summary>Draws the map of a recording: the ground as a picture that only moves with the view, and over it everything that moves.
/// Marks keep their size when the map grows. While the match plays it asks the screen for its pictures; otherwise nothing runs.</summary>
internal sealed partial class MapSurface : UserControl
{
    private const int LongestName = 18, TrailSteps = 5;
    private readonly Grid room = new();
    private readonly Image ground = new() { Stretch = Stretch.Fill, HorizontalAlignment = HorizontalAlignment.Left, VerticalAlignment = VerticalAlignment.Top };
    private readonly Image heatPicture = new() { Stretch = Stretch.Fill, HorizontalAlignment = HorizontalAlignment.Left, VerticalAlignment = VerticalAlignment.Top };
    private readonly Canvas marks = new() { IsHitTestVisible = false };
    private readonly global::Windows.UI.ViewManagement.UISettings settings = new();
    private readonly Dictionary<(int Tone, int Cover), SolidColorBrush> brushes = [];
    private MapScene? scene;
    private MapBounds edges;
    private MapViewport? view, whole;
    private (int Part, bool Dark, bool Upper, MapPlan? Plan)? pictured;
    private MapHeat? heatShown;
    private bool runs, slow, skipped;
    private int? pointed;
    private Point? pressed;
    private bool dragging;
    private List<(int Player, double X, double Y)> spots = [];
    private Dictionary<int, bool> written = [];

    public MapSurface()
    {
        IsTabStop = true;
        UseSystemFocusVisuals = true;
        // A canvas leaves the pictures whole: another panel would cut them to its own size before they are made to fit.
        room.Children.Add(new Canvas { Children = { ground, heatPicture } });
        room.Children.Add(marks);
        foreach (var picture in new[] { ground, heatPicture })
        {
            picture.RenderTransform = new CompositeTransform();
            AutomationProperties.SetAccessibilityView(picture, AccessibilityView.Raw);
        }
        Content = room;
        SizeChanged += (_, args) =>
        {
            room.Clip = new RectangleGeometry { Rect = new(0, 0, args.NewSize.Width, args.NewSize.Height) };
            view = null;
            Draw();
        };
        Loaded += (_, _) => { XamlRoot.Changed += OnRootChanged; Follow(); };
        Unloaded += (_, _) => { if (XamlRoot is { } root) root.Changed -= OnRootChanged; Run(false); };
        PointerPressed += OnPressed;
        PointerMoved += OnMoved;
        PointerReleased += OnReleased;
        PointerCanceled += (_, _) => (pressed, dragging) = (null, false);
        PointerExited += (_, _) => Point(null);
        PointerWheelChanged += OnWheel;
    }

    /// <summary>A player was clicked.</summary>
    internal event Action<int>? Picked;
    /// <summary>The map was moved by hand, away from the one who is followed.</summary>
    internal event Action? Dragged;
    internal bool Upper { get; set; }
    private bool ShowsUpper => Upper && scene?.Plan?.Upstairs is not null;

    protected override AutomationPeer OnCreateAutomationPeer() => new MapSurfacePeer(this);

    internal static global::Windows.UI.Color Tone(int tone, double cover = 1) =>
        global::Windows.UI.Color.FromArgb((byte)Math.Round(cover * 255), (byte)(tone >> 16), (byte)(tone >> 8), (byte)tone);

    internal void Set(MapScene now)
    {
        // Another map starts with all of it again.
        if (scene is null || scene.Part != now.Part || !ReferenceEquals(scene.Moment, now.Moment) || !ReferenceEquals(scene.Plan, now.Plan))
            view = null;
        scene = now;
        Follow();
    }

    internal void Clear()
    {
        Run(false);
        (scene, view, pictured, heatShown, Upper, pointed) = (null, null, null, null, false, null);
        (ground.Source, heatPicture.Source) = (null, null);
        (spots, written) = ([], []);
        sprites.Clear();
        lines.Clear();
        marks.Children.Clear();
    }

    // The clock

    /// <summary>The clock moved, started or stopped.</summary>
    internal void Follow()
    {
        Run(scene is { Heat: null, Clock.Playing: true } && IsLoaded && XamlRoot is { IsHostVisible: true });
        Draw();
    }

    private void OnRootChanged(XamlRoot sender, XamlRootChangedEventArgs args) => Follow();

    private void Run(bool on)
    {
        if (runs == on)
            return;
        runs = on;
        if (on)
            CompositionTarget.Rendering += OnPicture;
        else
            CompositionTarget.Rendering -= OnPicture;
    }

    private void OnPicture(object? sender, object args)
    {
        // A computer that needs long for one picture draws every second one, so that the rest of the launcher stays quick.
        skipped = slow && !skipped;
        if (skipped || scene is null)
            return;
        long began = Stopwatch.GetTimestamp();
        scene.Clock.Step(((RenderingEventArgs)args).RenderingTime.TotalSeconds);
        slow = Stopwatch.GetElapsedTime(began).TotalMilliseconds > (slow ? 6 : 10);
    }

    // The view

    internal void Zoom(double factor) => Zoom(factor, ActualWidth / 2, ActualHeight / 2);

    private void Zoom(double factor, double x, double y)
    {
        if (view is not { } now || whole is not { } all)
            return;
        view = now.Zoomed(factor, all, ActualWidth, ActualHeight, x, y);
        Draw();
    }

    internal void ShowWhole()
    {
        view = whole;
        Draw();
    }

    private void OnWheel(object sender, PointerRoutedEventArgs args)
    {
        var at = args.GetCurrentPoint(this);
        args.Handled = true;
        Zoom(Math.Exp(at.Properties.MouseWheelDelta * 0.002), at.Position.X, at.Position.Y);
    }

    private void OnPressed(object sender, PointerRoutedEventArgs args)
    {
        if (!args.GetCurrentPoint(this).Properties.IsLeftButtonPressed || !CapturePointer(args.Pointer))
            return;
        (pressed, dragging) = (args.GetCurrentPoint(this).Position, false);
        _ = Focus(FocusState.Pointer);
    }

    private void OnMoved(object sender, PointerRoutedEventArgs args)
    {
        var now = args.GetCurrentPoint(this).Position;
        if (pressed is not { } from || view is not { } shown)
        {
            Point(PlayerAt(now));
            return;
        }
        if (!dragging && Math.Sqrt(Math.Pow(now.X - from.X, 2) + Math.Pow(now.Y - from.Y, 2)) < 4)
            return;
        if (!dragging)
            Dragged?.Invoke();
        (dragging, pressed) = (true, now);
        view = shown.Moved(now.X - from.X, now.Y - from.Y, edges);
        Draw();
    }

    private void OnReleased(object sender, PointerRoutedEventArgs args)
    {
        bool clicked = pressed is not null && !dragging;
        (pressed, dragging) = (null, false);
        ReleasePointerCapture(args.Pointer);
        if (clicked && PlayerAt(args.GetCurrentPoint(this).Position) is { } player)
            Picked?.Invoke(player);
    }

    private int? PlayerAt(Point at)
    {
        var near = spots.Select(spot => (spot.Player, Away: Math.Sqrt(Math.Pow(spot.X - at.X, 2) + Math.Pow(spot.Y - at.Y, 2)))).Where(spot => spot.Away < 18).OrderBy(spot => spot.Away).ToArray();
        return near.Length > 0 ? near[0].Player : null;
    }

    private void Point(int? player)
    {
        if (pointed == player)
            return;
        pointed = player;
        ProtectedCursor = player is null ? null : InputSystemCursor.Create(InputSystemCursorShape.Hand);
        Draw();
    }

    // The pictures

    private static WriteableBitmap Bitmap(byte[] pixels, int width, int height)
    {
        var bitmap = new WriteableBitmap(width, height);
        using (var stream = bitmap.PixelBuffer.AsStream())
            stream.Write(pixels, 0, pixels.Length);
        bitmap.Invalidate();
        return bitmap;
    }

    private void Lay(Image picture, double west, double north, double cell)
    {
        var (x, y) = view!.Value.Place(west, north, ActualWidth, ActualHeight);
        var place = (CompositeTransform)picture.RenderTransform;
        (place.TranslateX, place.TranslateY) = (x, y);
        place.ScaleX = place.ScaleY = cell * view.Value.Scale;
    }

    private void Draw()
    {
        if (scene is not { } now || ActualWidth <= 0 || ActualHeight <= 0)
            return;
        var look = (now.Part, now.Dark, ShowsUpper, now.Plan);
        if (pictured != look)
        {
            pictured = look;
            var tones = now.Dark ? MapTones.Dark : MapTones.Light;
            room.Background = new SolidColorBrush(Tone(tones.Outside));
            ground.Source = now.Plan is { } drawn ? Bitmap(MapPicture.Ground(drawn, now.Dark, ShowsUpper), drawn.Width, drawn.Height) : null;
            (ground.Width, ground.Height) = (now.Plan?.Width ?? 0, now.Plan?.Height ?? 0);
            // The heat map's colours are the theme's too.
            heatShown = null;
        }
        if (view is null)
        {
            edges = MapBounds.Of(now.Moment.Places, now.Plan);
            view = whole = MapViewport.Whole(edges, ActualWidth, ActualHeight);
        }
        long time = (long)now.Clock.Exact;
        if (now.Followed is { } followed && now.Moment.Player(followed, time)?.At is { } at)
            view = view.Value.Following(at, whole!.Value, ActualWidth, ActualHeight, calm: !settings.AnimationsEnabled);
        if (now.Plan is { } plan)
            Lay(ground, plan.Left, plan.Top, plan.Unit);
        DrawHeat(now);
        Begin();
        if (now.Plan is null)
            DrawGrid(now);
        if (now.Heat is { } heat)
        {
            DrawSites(now, now.Moment.Places.End);
            DrawPoints(now, heat);
            (spots, written) = ([], []);
        }
        else
            DrawMoment(now, time);
        End();
    }

    private void DrawHeat(MapScene now)
    {
        if (!ReferenceEquals(heatShown, now.Heat))
        {
            heatShown = now.Heat;
            heatPicture.Source = null;
            if (now.Heat is { Kind: HeatKind.Places or HeatKind.Kills or HeatKind.Deaths, Sum: { Columns: > 0 } sum } heat)
            {
                int side = MapPicture.HeatCell(heat.Dotted);
                (heatPicture.Width, heatPicture.Height) = (sum.Columns, sum.Rows);
                heatPicture.Source = Bitmap(MapPicture.Heat(sum, now.Dark, heat.Dotted), sum.Columns * side, sum.Rows * side);
            }
        }
        if (now.Heat is { Sum.Columns: > 0 } shown)
            Lay(heatPicture, shown.Sum.Left, shown.Sum.Top, RecordingPlaces.Cell);
    }

    // The marks: each kind is made once and only moved afterwards

    /// <summary>The order in which marks cover each other.</summary>
    private enum Layer { Grid, Sites, Dead, Trails, Kills, Flights, Bombs, Players, Names }

    private sealed class Sprite(Canvas element)
    {
        internal Canvas Element { get; } = element;
        internal TranslateTransform Move { get; } = new();
        internal RotateTransform? Turn { get; init; }
        internal double Width { get; init; }
        internal double Cover { get; set; } = 1;
    }

    private sealed class Store<T>
    {
        internal List<T> All { get; } = [];
        internal int Used { get; set; }
        internal int Unused { get; set; }
    }

    private readonly Dictionary<object, Store<Sprite>> sprites = [];
    private readonly Dictionary<object, Store<Polyline>> lines = [];

    private void Begin()
    {
        foreach (var store in sprites.Values)
            store.Used = 0;
        foreach (var store in lines.Values)
            store.Used = 0;
    }

    private void End()
    {
        Hide(sprites, sprite => sprite.Element);
        Hide(lines, line => line);
    }

    /// <summary>What wasn't needed this time is hidden, and what wasn't for long, as “0:09 ago”, goes.</summary>
    private void Hide<T>(Dictionary<object, Store<T>> stores, Func<T, UIElement> element)
    {
        List<object> gone = [];
        foreach (var (key, store) in stores)
        {
            for (int index = store.Used; index < store.All.Count; index++)
                if (element(store.All[index]) is { Visibility: Visibility.Visible } shown)
                    shown.Visibility = Visibility.Collapsed;
            store.Unused = store.Used == 0 ? store.Unused + 1 : 0;
            if (store.Unused > 600)
                gone.Add(key);
        }
        foreach (object key in gone)
        {
            foreach (var item in stores[key].All)
                marks.Children.Remove(element(item));
            stores.Remove(key);
        }
    }

    private Sprite Put(Layer layer, object key, Func<Sprite> make, double x, double y, double cover = 1)
    {
        var sprite = Next(sprites, (layer, key), () =>
        {
            var made = make();
            made.Element.RenderTransform = made.Move;
            Canvas.SetZIndex(made.Element, (int)layer);
            marks.Children.Add(made.Element);
            return made;
        });
        sprite.Element.Visibility = Visibility.Visible;
        (sprite.Move.X, sprite.Move.Y) = (x, y);
        if (sprite.Cover != cover)
            sprite.Element.Opacity = sprite.Cover = cover;
        return sprite;
    }

    private static T Next<T>(Dictionary<object, Store<T>> stores, object key, Func<T> make)
    {
        if (!stores.TryGetValue(key, out var store))
            stores[key] = store = new();
        if (store.Used == store.All.Count)
            store.All.Add(make());
        return store.All[store.Used++];
    }

    private void Line(Layer layer, IEnumerable<(double X, double Y)> points, int tone, double width, double cover = 1, double[]? dash = null)
    {
        int covered = (int)Math.Round(cover * 100);
        var line = Next(lines, (layer, tone, width, covered, dash is null ? 0 : dash.Length + dash[0]), () =>
        {
            var made = new Polyline
            {
                Stroke = Ink(tone, covered), StrokeThickness = width, StrokeLineJoin = PenLineJoin.Round, StrokeStartLineCap = PenLineCap.Round, StrokeEndLineCap = PenLineCap.Round
            };
            if (dash is not null)
            {
                // Lengths count in widths of the line.
                made.StrokeDashArray = [.. dash.Select(length => length / width)];
                made.StrokeDashCap = PenLineCap.Round;
            }
            Canvas.SetZIndex(made, (int)layer);
            marks.Children.Add(made);
            return made;
        });
        var path = new PointCollection();
        foreach (var (x, y) in points)
            path.Add(new(x, y));
        line.Points = path;
        line.Visibility = Visibility.Visible;
    }

    private SolidColorBrush Ink(int tone, int covered = 100)
    {
        if (!brushes.TryGetValue((tone, covered), out var brush))
            brushes[(tone, covered)] = brush = new(Tone(tone, covered / 100.0));
        return brush;
    }

    private static Canvas Around(params UIElement[] parts)
    {
        var canvas = new Canvas();
        foreach (var part in parts)
            canvas.Children.Add(part);
        return canvas;
    }

    private static T Centered<T>(T shape, double radius) where T : Shape
    {
        shape.Width = shape.Height = radius * 2;
        Canvas.SetLeft(shape, -radius);
        Canvas.SetTop(shape, -radius);
        return shape;
    }

    private Ellipse Disc(double radius, int tone, double cover = 1) => Centered(new Ellipse { Fill = Ink(tone, (int)(cover * 100)) }, radius);

    private static Polygon Diamond(double radius) => new() { Points = [new(0, -radius), new(radius, 0), new(0, radius), new(-radius, 0)] };

    private void Cross(Layer layer, (double X, double Y) at, double arm, int tone, double width, double cover = 1) =>
        Put(layer, ("cross", arm, tone, width), () => new(Around(
            new Line { X1 = -arm, Y1 = -arm, X2 = arm, Y2 = arm, Stroke = Ink(tone), StrokeThickness = width, StrokeStartLineCap = PenLineCap.Round, StrokeEndLineCap = PenLineCap.Round },
            new Line { X1 = -arm, Y1 = arm, X2 = arm, Y2 = -arm, Stroke = Ink(tone), StrokeThickness = width, StrokeStartLineCap = PenLineCap.Round, StrokeEndLineCap = PenLineCap.Round })), at.X, at.Y, cover);

    private void Dot(Layer layer, (double X, double Y) at, double radius, int tone, int edge, double cover = 1) =>
        Put(layer, ("dot", radius, tone, edge), () => new(edge < 0 ? Around(Disc(radius, tone)) : Around(Disc(radius + 1.5, edge), Disc(radius, tone))), at.X, at.Y, cover);

    private (double X, double Y) Place(MapPoint point) => view!.Value.Place(point.X, point.Y, ActualWidth, ActualHeight);

    // What is drawn

    private void DrawMoment(MapScene now, long time)
    {
        var (moment, tones, plan, upper) = (now.Moment, now.Dark ? MapTones.Dark : MapTones.Light, now.Plan, ShowsUpper);
        DrawSites(now, time);
        PlayerMark[] shown = [.. moment.Players(time).Where(mark => !now.Hidden.Contains(mark.Player))];
        PlaceSide SideOf(int player) => Array.Find(shown, mark => mark.Player == player)?.Side ?? PlaceSide.None;
        List<(MapNameWish Wish, Sprite Name)> wishes = [];

        foreach (var mark in shown)
        {
            if (mark.At is not { } at)
                continue;
            if (mark.Presence == Presence.Dead)
            {
                Cross(Layer.Dead, Place(at), 5, tones.Side(mark.Side), 2.4, 0.55);
                continue;
            }
            DrawTrail(moment.Trail(mark.Player, time), tones.Side(mark.Side), upper && plan?.IsUpstairs(at) != true ? 0.5 : 1);
        }
        foreach (var kill in moment.Recent(time, RecordingPlaces.KillLine))
        {
            if (now.Hidden.Contains(kill.Victim) || kill.VictimAt is not { } victimAt)
                continue;
            var fallen = Place(victimAt);
            if (kill is { AttackerAt: { } from, Attacker: { } attacker } && attacker != kill.Victim && !now.Hidden.Contains(attacker))
            {
                Line(Layer.Kills, [Place(from), fallen], tones.Halo, 4, 0.6);
                Line(Layer.Kills, [Place(from), fallen], tones.Side(SideOf(attacker)), 1.8);
            }
            Dot(Layer.Kills, fallen, 11, tones.Halo, -1, 0.75);
            Cross(Layer.Kills, fallen, 5, tones.Side(SideOf(kill.Victim)), 2.4);
            var name = NameOf(now, kill.Victim, "", null, FontWeights.Normal, tones.Dim, tones);
            wishes.Add((new(kill.Victim, fallen.X, fallen.Y, name.Width / 2, 1, 4), name));
        }
        foreach (var flight in moment.Flights(time))
        {
            foreach (var piece in flight.Way)
                Line(Layer.Flights, piece.Select(step => Place(step.At)), tones.Text, 1.5, 0.8, [0.1, 5]);
            Dot(Layer.Flights, Place(flight.At), 4, tones.Text, tones.Halo);
        }
        foreach (var mark in moment.Marks(time))
            if (mark.What == PlaceMarkKind.Bomb)
            {
                var (x, y) = Place(mark.At);
                Put(Layer.Bombs, tones.Bomb, () =>
                {
                    var bomb = Diamond(8);
                    (bomb.Fill, bomb.Stroke, bomb.StrokeThickness) = (Ink(tones.Bomb), Ink(tones.Halo), 1.5);
                    return new(Around(bomb));
                }, x, y);
            }

        spots = [];
        foreach (var mark in shown)
        {
            if (mark.Presence == Presence.Dead || mark.At is not { } at)
                continue;
            bool above = plan?.IsUpstairs(at) == true, seen = mark.Presence == Presence.Seen, followed = mark.Player == now.Followed, recorder = mark.Player == moment.Places.Recorder;
            double cover = upper && !above ? 0.5 : 1;
            var (x, y) = Place(at);
            spots.Add((mark.Player, x, y));
            var sprite = Put(Layer.Players, ("player", mark.Side, seen, followed, recorder, now.Dark), () => Player(mark.Side, seen, followed, recorder, tones), x, y, cover);
            if (sprite.Turn is { } turn)
                turn.Angle = -mark.Look * 360.0 / 4096;
            var name = NameOf(now, mark.Player, upper == above ? "" : above ? " ↑" : " ↓", seen ? null : RecordingMapWords.PresenceWord(mark),
                followed || recorder ? FontWeights.Bold : FontWeights.SemiBold, seen ? tones.Text : tones.Dim, tones);
            wishes.Add((new(mark.Player, x, y, name.Width / 2, seen ? 1 : 2, followed || mark.Player == pointed ? 0 : recorder ? 1 : seen ? 2 : 3), name));
        }

        written = MapNameWish.Place([.. wishes.Select(entry => entry.Wish)], written);
        foreach (var (wish, name) in wishes)
        {
            bool shows = written.TryGetValue(wish.Player, out bool above);
            name.Element.Visibility = shows ? Visibility.Visible : Visibility.Collapsed;
            (name.Move.X, name.Move.Y) = (wish.X, above ? wish.Y - 17 - (14 * (wish.Lines - 1)) : wish.Y + 25);
        }
    }

    /// <summary>The older a step, the fainter.</summary>
    private void DrawTrail(IEnumerable<ImmutableArray<Trailed>> pieces, int tone, double cover)
    {
        foreach (var piece in pieces)
            for (int index = 0; index + 1 < piece.Length;)
            {
                static int Step(Trailed place) => (int)Math.Min(TrailSteps - 1, place.Ago * TrailSteps / RecordingPlaces.TrailLength);
                int first = index, step = Step(piece[index + 1]);
                do
                    index++;
                while (index + 1 < piece.Length && Step(piece[index + 1]) == step);
                Line(Layer.Trails, piece.Skip(first).Take(index - first + 1).Select(place => Place(place.At)), tone, 3, cover * (0.12 + (0.6 * (1 - ((step + 0.5) / TrailSteps)))));
            }
    }

    /// <summary>A side by its shape as well as by its colour.</summary>
    private Sprite Player(PlaceSide side, bool seen, bool followed, bool recorder, MapTones tones)
    {
        int tone = tones.Side(side);
        Shape Body(double grown) => side == PlaceSide.Axis ? Diamond(9.6 + grown) : Centered(new Ellipse(), 8 + grown);
        List<UIElement> parts = [];
        RotateTransform? turn = null;
        if (followed)
            parts.Add(Centered(new Ellipse { Stroke = Ink(tones.Bomb), StrokeThickness = 2 }, 17));
        var body = Body(0);
        if (!seen)
        {
            (body.Fill, body.Stroke, body.StrokeThickness, body.StrokeDashArray) = (Ink(tones.Halo, 55), Ink(tone), 2, [1.75, 1.25]);
            parts.Add(body);
            return new(Around([.. parts]));
        }
        turn = new();
        parts.Add(new Polygon
        {
            Points = [new(18, 0), new(7, -7), new(7, 7)], Fill = Ink(tone), Stroke = Ink(tones.Halo), StrokeThickness = 2, StrokeLineJoin = PenLineJoin.Round, RenderTransform = turn
        });
        var edge = Body(1);
        edge.Fill = Ink(tones.Halo);
        body.Fill = Ink(tone);
        parts.Add(edge);
        parts.Add(body);
        if (recorder)
            parts.Add(Disc(2.6, tones.Halo));
        return new(Around([.. parts])) { Turn = turn };
    }

    /// <summary>A name with its edge, and under it when the player was seen last. Its first line stands on the sprite's place.</summary>
    private Sprite NameOf(MapScene now, int player, string floor, string? word, FontWeight weight, int tone, MapTones tones)
    {
        string name = RecordingText.Plain(now.Names.GetValueOrDefault(player, "Player"));
        var letters = new System.Globalization.StringInfo(name);
        if (letters.LengthInTextElements > LongestName)
            name = letters.SubstringByTextElements(0, LongestName - 1).TrimEnd() + "…";
        name += floor;
        var sprite = Put(Layer.Names, (name, word, weight.Weight, tone), () =>
        {
            var canvas = new Canvas();
            double width = Write(canvas, name, 12, weight, tone, tones.Halo, 0);
            if (word is not null)
                width = Math.Max(width, Write(canvas, word, 11, FontWeights.Normal, tones.Dim, tones.Halo, 14));
            return new(canvas) { Width = width };
        }, 0, 0);
        return sprite;
    }

    private double Write(Canvas canvas, string text, double size, FontWeight weight, int tone, int halo, double down)
    {
        double width = 0;
        ReadOnlySpan<(double X, double Y)> around = [(-1.2, 0), (1.2, 0), (0, -1.2), (0, 1.2), (-0.9, -0.9), (0.9, 0.9), (-0.9, 0.9), (0.9, -0.9), (0, 0)];
        foreach (var (x, y) in around)
        {
            // The room between marks is counted in fixed lengths; the list beside the map follows the text size of Windows.
            var line = new TextBlock { Text = text, FontSize = size, FontWeight = weight, IsTextScaleFactorEnabled = false, Foreground = Ink((x, y) == (0, 0) ? tone : halo) };
            line.Measure(new(double.PositiveInfinity, double.PositiveInfinity));
            width = line.DesiredSize.Width;
            Canvas.SetLeft(line, x - (width / 2));
            Canvas.SetTop(line, y + down - line.BaselineOffset);
            canvas.Children.Add(line);
        }
        return width;
    }

    private void DrawSites(MapScene now, long time)
    {
        var tones = now.Dark ? MapTones.Dark : MapTones.Light;
        foreach (var mark in now.Moment.Marks(time))
        {
            if (mark.What == PlaceMarkKind.Bomb)
                continue;
            var (x, y) = Place(mark.At);
            Put(Layer.Sites, (mark.What, now.Dark), () =>
            {
                var canvas = Around(Centered(new Ellipse { Stroke = Ink(tones.Site, 50), StrokeThickness = 1.5, StrokeDashArray = [2.67, 2] }, 15.75));
                if (mark.What != PlaceMarkKind.Mark)
                {
                    var letter = new TextBlock
                    {
                        Text = mark.What == PlaceMarkKind.SiteA ? "A" : "B", FontSize = 13, FontWeight = FontWeights.Bold, IsTextScaleFactorEnabled = false, Foreground = Ink(tones.Site, 60)
                    };
                    letter.Measure(new(double.PositiveInfinity, double.PositiveInfinity));
                    Canvas.SetLeft(letter, -letter.DesiredSize.Width / 2);
                    Canvas.SetTop(letter, -letter.DesiredSize.Height / 2);
                    canvas.Children.Add(letter);
                }
                return new(canvas);
            }, x, y);
        }
    }

    /// <summary>Where the kills or deaths of a heat map were.</summary>
    private void DrawPoints(MapScene now, MapHeat heat)
    {
        var tones = now.Dark ? MapTones.Dark : MapTones.Light;
        if (heat.Kind == HeatKind.Places)
            return;
        foreach (var point in heat.Sum.Points)
        {
            if (heat.Kind == HeatKind.Kills)
                Dot(Layer.Players, Place(point), 3.5, tones.Text, tones.Halo);
            else
            {
                Cross(Layer.Kills, Place(point), 4, tones.Halo, 5);
                Cross(Layer.Players, Place(point), 4, tones.Text, 2);
            }
        }
    }

    /// <summary>Without a picture a plain grid says how far things are apart.</summary>
    private void DrawGrid(MapScene now)
    {
        const double step = 256;
        var (shown, width, height) = (view!.Value, ActualWidth, ActualHeight);
        var (tone, cover) = now.Dark ? (0xFFFFFF, 0.05) : (0x504628, 0.1);
        for (double east = Math.Ceiling((shown.X - (width / 2 / shown.Scale)) / step) * step; shown.Place(east, 0, width, height).X is var x && x < width; east += step)
            Line(Layer.Grid, [(x, 0), (x, height)], tone, 1, cover);
        for (double north = Math.Floor((shown.Y + (height / 2 / shown.Scale)) / step) * step; shown.Place(0, north, width, height).Y is var y && y < height; north -= step)
            Line(Layer.Grid, [(0, y), (width, y)], tone, 1, cover);
    }

    /// <summary>Narrator reads the map as a picture with a name; who is on it stands in the list.</summary>
    private sealed partial class MapSurfacePeer(MapSurface owner) : FrameworkElementAutomationPeer(owner)
    {
        protected override AutomationControlType GetAutomationControlTypeCore() => AutomationControlType.Image;
        protected override IList<AutomationPeer> GetChildrenCore() => [];
    }
}
