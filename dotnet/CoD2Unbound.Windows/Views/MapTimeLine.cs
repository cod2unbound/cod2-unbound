using System.Collections.Immutable;
using CoD2Unbound.Core;
using Microsoft.UI.Text;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Automation;
using Microsoft.UI.Xaml.Automation.Peers;
using Microsoft.UI.Xaml.Automation.Provider;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Input;
using Microsoft.UI.Xaml.Media;
using Microsoft.UI.Xaml.Shapes;

using static CoD2Unbound.Windows.Views.PagePresentation;

namespace CoD2Unbound.Windows.Views;

/// <summary>The whole recording as a line: its rounds, its kills in the colours of the sides, its bombs, and the moment. For
/// Narrator it is a slider that says the moment in words.</summary>
internal sealed partial class MapTimeLine : UserControl
{
    private sealed record Piece(RecordingSegment Segment, TextBlock? Label, Rectangle? Done);

    private readonly Canvas room = new() { Background = new SolidColorBrush(Microsoft.UI.Colors.Transparent) };
    private readonly Ellipse knob = new() { Width = 14, Height = 14, StrokeThickness = 1 };
    private readonly List<Piece> pieces = [];
    private readonly List<(long Time, Rectangle Mark)> kills = [];
    private ImmutableArray<RecordingSegment> segments = [];
    private RecordingPlaces[] places = [];
    private MapClock? clock;
    private bool hasRounds, contrast, dragging;
    private ElementTheme theme;
    private long time;
    private Piece? now;

    public MapTimeLine()
    {
        Height = 40;
        IsTabStop = true;
        UseSystemFocusVisuals = true;
        FocusVisualMargin = new(-8, -5, -8, 0);
        Content = room;
        SizeChanged += (_, _) => Lay();
        PointerPressed += (_, args) =>
        {
            dragging = CapturePointer(args.Pointer);
            Seek(args);
        };
        PointerMoved += (_, args) =>
        {
            if (dragging)
                Seek(args);
        };
        PointerReleased += (_, args) =>
        {
            dragging = false;
            ReleasePointerCapture(args.Pointer);
        };
        PointerCaptureLost += (_, _) => dragging = false;
    }

    internal event Action<long>? Sought;

    private long Length => Math.Max(1, clock!.End - clock.Start);
    private double At(long moment) => (double)(moment - clock!.Start) / Length * room.ActualWidth;

    private void Seek(PointerRoutedEventArgs args)
    {
        if (clock is null || room.ActualWidth <= 0)
            return;
        args.Handled = true;
        Sought?.Invoke(clock.Start + (long)(Length * Math.Clamp(args.GetCurrentPoint(room).Position.X / room.ActualWidth, 0, 1)));
    }

    internal void Set(ImmutableArray<RecordingSegment> all, RecordingPlaces[] parts, MapClock what, bool rounds, ElementTheme look, bool highContrast)
    {
        bool same = segments == all && clock == what && theme == look && contrast == highContrast && places.Length == parts.Length;
        (segments, places, clock, hasRounds, theme, contrast) = (all, parts, what, rounds, look, highContrast);
        if (!same)
            Lay();
    }

    /// <summary>Everything that doesn't change while the match plays.</summary>
    private void Lay()
    {
        room.Children.Clear();
        pieces.Clear();
        kills.Clear();
        now = null;
        if (clock is null || room.ActualWidth <= 0)
            return;
        Brush track = ThemeBrush(contrast ? "text" : "track", theme, contrast), done = ThemeBrush("control", theme, contrast);
        foreach (var segment in segments)
        {
            double left = At(segment.Start) + (hasRounds ? 2 : 0), right = At(segment.End);
            bool between = hasRounds && segment.Round is null;
            TextBlock? label = null;
            Rectangle? bar = null;
            if (segment.Label.Length > 0)
            {
                label = Caption(segment.Label);
                (label.TextWrapping, label.FontSize, label.FontWeight) = (TextWrapping.NoWrap, 11, FontWeights.SemiBold);
                // Part of the drawing, like the names on the map: larger ones would cover the kills and each other.
                label.IsTextScaleFactorEnabled = false;
                AutomationProperties.SetAccessibilityView(label, AccessibilityView.Raw);
                label.Measure(new(double.PositiveInfinity, double.PositiveInfinity));
                Set(label, ((At(segment.Start) + right) / 2) - (label.DesiredSize.Width / 2), -3);
                room.Children.Add(label);
            }
            if (right > left)
            {
                if (between || segment.Cut)
                    room.Children.Add(new Line { X1 = left, X2 = right, Y1 = 26, Y2 = 26, Stroke = track, StrokeThickness = 6, StrokeDashArray = between ? [0.33, 1] : [0.83, 0.5] });
                else
                    room.Children.Add(Set(new Rectangle { Width = right - left, Height = contrast ? 2 : 6, RadiusX = 2, RadiusY = 2, Fill = track }, left, contrast ? 25 : 23));
                if (!between)
                    room.Children.Add(bar = Set(new Rectangle { Width = 0, Height = 6, RadiusX = 2, RadiusY = 2, Fill = done }, left, 23));
            }
            pieces.Add(new(segment, label, bar));
        }
        foreach (var part in places)
        {
            foreach (var kill in part.Kills)
            {
                string tone = kill.Attacker is { } attacker ? part.SideOf(attacker, kill.Time) switch { PlaceSide.Allies => "allies", PlaceSide.Axis => "axis", _ => "tertiary" } : "tertiary";
                var mark = Set(new Rectangle { Width = 2, Height = 7, RadiusX = 1, RadiusY = 1, Fill = ThemeBrush(tone, theme, contrast), Opacity = 0.55 }, At(kill.Time) - 1, 14);
                kills.Add((kill.Time, mark));
                room.Children.Add(mark);
            }
            foreach (long planted in part.Planted)
                room.Children.Add(Set(new Polygon { Points = [new(3.5, 0), new(7, 3.5), new(3.5, 7), new(0, 3.5)], Fill = ThemeBrush("accent", theme, contrast) }, At(planted) - 3.5, 31.5));
        }
        (knob.Fill, knob.Stroke) = (ThemeBrush("knob", theme, contrast), ThemeBrush(contrast ? "text" : "buttonStroke", theme, contrast));
        room.Children.Add(knob);
        ShowTime();
    }

    private static T Set<T>(T element, double left, double top) where T : UIElement
    {
        Canvas.SetLeft(element, left);
        Canvas.SetTop(element, top);
        return element;
    }

    internal void Show(long moment, string spoken)
    {
        long before = time;
        (time, Spoken) = (moment, spoken);
        ShowTime();
        // While the match plays Narrator would never stop reading.
        if (before != moment && clock is { Playing: false } && AutomationPeer.ListenerExists(AutomationEvents.PropertyChanged) &&
            FrameworkElementAutomationPeer.FromElement(this) is MapTimeLinePeer peer)
            peer.RaisePropertyChangedEvent(RangeValuePatternIdentifiers.ValueProperty, (double)before, (double)moment);
    }

    internal string Spoken { get; private set; } = "";

    private void ShowTime()
    {
        if (clock is null || room.ActualWidth <= 0)
            return;
        var current = pieces.Find(piece => piece.Segment.Start <= time && time < piece.Segment.End);
        foreach (var piece in pieces)
            if (piece.Done is { } bar)
            {
                double left = At(piece.Segment.Start) + (hasRounds ? 2 : 0), right = Math.Min(At(piece.Segment.End), At(time)), width = Math.Max(0, right - left);
                if (bar.Width != width)
                    bar.Width = width;
            }
        foreach (var (moment, mark) in kills)
            if ((moment <= time) != (mark.Opacity == 1))
                mark.Opacity = moment <= time ? 1 : 0.55;
        Set(knob, At(time) - 7, 19);
        if (current == now && now is not null)
            return;
        now = current;
        double Middle(Piece piece) => (At(piece.Segment.Start) + At(piece.Segment.End)) / 2;
        foreach (var piece in pieces)
        {
            if (piece.Label is not { } label)
                continue;
            // A number needs a fiftieth of the line. The one of this moment is always there, and its neighbours make room.
            bool isNow = piece == now, fits = isNow || ((At(piece.Segment.End) - At(piece.Segment.Start)) / room.ActualWidth > 0.02 &&
                (now is null || now.Segment.Label.Length == 0 || Math.Abs(Middle(now) - Middle(piece)) / room.ActualWidth > 0.025));
            label.Visibility = IsVisible(fits);
            label.Foreground = ThemeBrush(isNow ? "accent" : "tertiary", theme, contrast);
        }
    }

    protected override AutomationPeer OnCreateAutomationPeer() => new MapTimeLinePeer(this);

    private sealed partial class MapTimeLinePeer(MapTimeLine line) : FrameworkElementAutomationPeer(line), IRangeValueProvider, IValueProvider
    {
        protected override object? GetPatternCore(PatternInterface pattern) => pattern is PatternInterface.RangeValue or PatternInterface.Value ? this : base.GetPatternCore(pattern);
        protected override AutomationControlType GetAutomationControlTypeCore() => AutomationControlType.Slider;
        protected override string GetNameCore() => "Time";
        public bool IsReadOnly => false;
        public double Value => line.time;
        public double Minimum => line.clock?.Start ?? 0;
        public double Maximum => line.clock?.End ?? 0;
        public double SmallChange => 5000;
        public double LargeChange => 30_000;
        public void SetValue(double value) => line.Sought?.Invoke((long)value);
        string IValueProvider.Value => line.Spoken;
        // The words can only be read; the slider moves by its number.
        bool IValueProvider.IsReadOnly => true;
        void IValueProvider.SetValue(string value) { }
    }
}
