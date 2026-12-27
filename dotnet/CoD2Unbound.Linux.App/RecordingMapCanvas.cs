using System.Globalization;
using System.Runtime.InteropServices;
using CoD2Unbound.Core;
using static Gtk;

namespace CoD2Unbound.Linux;

internal sealed record MapScene(int Part, RecordingMoment Moment, MapClock Clock, IReadOnlyDictionary<int, string> Names,
    MapPlan? Plan, bool Dark, IReadOnlySet<int> Hidden, int? Followed, MapHeat? Heat);

internal sealed record MapHeat(RecordingHeat Sum, HeatKind Kind, bool Dotted);

/// <summary>One GTK drawing area for a recording. The owner advances the clock and queues a draw on Moved.</summary>
internal sealed class RecordingMapCanvas
{
    internal nint Widget { get; private set; } = gtk_drawing_area_new();
    internal event Action<int>? Picked;
    internal event Action? Dragged;
    internal bool Upper { get; set; }
    MapScene? scene;
    MapBounds edges;
    MapViewport view, whole;
    int width, height;
    bool dragging;
    (double X, double Y)? pressed;
    int? pointed;
    readonly List<(int Player, double X, double Y)> spots = [];
    Dictionary<int, bool> written = [];
    nint ground, heat;
    bool upstairs;
    MapTones tones = MapTones.Dark;

    internal RecordingMapCanvas()
    {
        gtk_widget_set_size_request(Widget, -1, 420);
        gtk_widget_set_hexpand(Widget, true);
        gtk_widget_set_vexpand(Widget, true);
        gtk_widget_set_can_focus(Widget, true);
        const int motion = 1 << 2, press = 1 << 8, release = 1 << 9, leave = 1 << 13, scroll = 1 << 21, smooth = 1 << 23;
        gtk_widget_add_events(Widget, motion | press | release | leave | scroll | smooth);
        Connect(Widget, "draw", (DrawCallback)Draw);
        Connect(Widget, "button-press-event", (CloseCallback)Press);
        Connect(Widget, "button-release-event", (CloseCallback)Release);
        Connect(Widget, "motion-notify-event", (CloseCallback)Move);
        Connect(Widget, "scroll-event", (CloseCallback)Wheel);
        Connect(Widget, "leave-notify-event", (CloseCallback)((_, _, _) => { Point(null); return 0; }));
        Connect(Widget, "grab-broken-event", (CloseCallback)((_, _, _) => { pressed = null; dragging = false; return 0; }));
        Connect(Widget, "destroy", (Click)((_, _) =>
        {
            Widget = 0;
            Clear();
            Picked = null;
            Dragged = null;
        }));
    }

    // The map and its legend may outlive a page redraw. Let each GTK signal closure
    // own its managed delegate, and release it when GTK disconnects the signal.
    static readonly Click releaseHandler = (data, _) => GCHandle.FromIntPtr(data).Free();
    static void Connect(nint area, string signal, Delegate handler)
    {
        var handle = GCHandle.Alloc(handler);
        g_signal_connect_data(area, signal, Marshal.GetFunctionPointerForDelegate(handler),
            GCHandle.ToIntPtr(handle), Marshal.GetFunctionPointerForDelegate(releaseHandler), 0);
    }

    internal static nint HeatRamp(bool dark)
    {
        nint ramp = gtk_drawing_area_new();
        gtk_widget_set_size_request(ramp, 90, 10);
        gtk_widget_set_valign(ramp, 3);
        Connect(ramp, "draw", (DrawCallback)((area, cr, _) =>
        {
            var colors = (dark ? MapTones.Dark : MapTones.Light).Heat;
            nint gradient = cairo_pattern_create_linear(0, 0, gtk_widget_get_allocated_width(area), 0);
            for (int i = 0; i < colors.Length; i++)
            {
                int rgb = colors[i];
                cairo_pattern_add_color_stop_rgba(gradient, i / (colors.Length - 1d),
                    (rgb >> 16) / 255d, (rgb >> 8 & 255) / 255d, (rgb & 255) / 255d, 1);
            }
            cairo_set_source(cr, gradient);
            cairo_paint(cr);
            cairo_pattern_destroy(gradient);
            return 1;
        }));
        return ramp;
    }

    internal void Set(MapScene now)
    {
        if (Widget == 0) return;
        bool upper = Upper && now.Plan?.Upstairs is not null;
        if (scene is null || scene.Part != now.Part || !ReferenceEquals(scene.Moment, now.Moment) ||
            !ReferenceEquals(scene.Plan, now.Plan))
        {
            edges = MapBounds.Of(now.Moment.Places, now.Plan);
            width = 0;
            written.Clear();
            spots.Clear();
            Point(null);
        }
        if (scene?.Dark != now.Dark || upper != upstairs || !ReferenceEquals(scene?.Plan, now.Plan))
            Drop(ref ground);
        if (scene?.Dark != now.Dark || !ReferenceEquals(scene?.Heat, now.Heat))
            Drop(ref heat);
        if (scene is null || (scene.Heat is null) != (now.Heat is null))
        {
            spots.Clear();
            Point(null);
            if (gtk_widget_get_accessible(Widget) is var accessible && accessible != 0)
                atk_object_set_name(accessible, now.Heat is null
                    ? "The map from above with the players of this moment" : "The map from above with a heat map");
        }
        (scene, upstairs, tones) = (now, upper, now.Dark ? MapTones.Dark : MapTones.Light);
        Follow();
    }

    internal void Clear()
    {
        Drop(ref ground);
        Drop(ref heat);
        scene = null;
        Upper = dragging = false;
        pressed = null;
        Point(null);
        spots.Clear();
        written.Clear();
        width = 0;
        Follow();
    }

    internal void Follow()
    {
        if (Widget != 0) gtk_widget_queue_draw(Widget);
    }

    internal void ShowWhole()
    {
        view = whole;
        Follow();
    }

    internal void Zoom(double factor) => Zoom(factor, width / 2d, height / 2d);
    void Zoom(double factor, double x, double y)
    {
        if (width <= 0) return;
        view = view.Zoomed(factor, whole, width, height, x, y);
        Follow();
    }

    int Wheel(nint widget, nint ev, nint data)
    {
        if (gdk_event_get_coords(ev, out double x, out double y) == 0) return 0;
        if (gdk_event_get_scroll_deltas(ev, out _, out double dy) == 0)
        {
            if (gdk_event_get_scroll_direction(ev, out int direction) == 0 || direction is not (0 or 1)) return 0;
            dy = direction == 0 ? -1 : 1;
        }
        Zoom(Math.Exp(-dy * 0.24), x, y);
        return 1;
    }

    int Press(nint widget, nint ev, nint data)
    {
        if (gdk_event_get_button(ev, out uint button) == 0 || button != 1 ||
            gdk_event_get_coords(ev, out double x, out double y) == 0) return 0;
        pressed = (x, y);
        dragging = false;
        gtk_widget_grab_focus(widget);
        return 1;
    }

    int Move(nint widget, nint ev, nint data)
    {
        if (gdk_event_get_coords(ev, out double x, out double y) == 0) return 0;
        if (pressed is not { } from || width <= 0)
        {
            Point(PlayerAt(x, y));
            return 0;
        }
        double dx = x - from.X, dy = y - from.Y;
        if (!dragging && dx * dx + dy * dy < 16) return 1;
        bool starting = !dragging;
        dragging = true;
        pressed = (x, y);
        view = view.Moved(dx, dy, edges);
        if (starting) Dragged?.Invoke();
        Follow();
        return 1;
    }

    int Release(nint widget, nint ev, nint data)
    {
        if (gdk_event_get_button(ev, out uint button) == 0 || button != 1) return 0;
        bool clicked = pressed is not null && !dragging;
        pressed = null;
        dragging = false;
        if (clicked && gdk_event_get_coords(ev, out double x, out double y) != 0 && PlayerAt(x, y) is { } player)
            Picked?.Invoke(player);
        return 1;
    }

    int? PlayerAt(double x, double y)
    {
        int? player = null;
        double closest = 18 * 18;
        foreach (var spot in spots)
        {
            double dx = spot.X - x, dy = spot.Y - y, distance = dx * dx + dy * dy;
            if (distance < closest) (closest, player) = (distance, spot.Player);
        }
        return player;
    }

    void Point(int? player)
    {
        if (pointed == player) return;
        pointed = player;
        if (Widget != 0 && gtk_widget_get_window(Widget) is var window && window != 0)
        {
            nint cursor = player is null ? 0 : gdk_cursor_new_from_name(gdk_display_get_default(), "pointer");
            gdk_window_set_cursor(window, cursor);
            if (cursor != 0) g_object_unref(cursor);
        }
        Follow();
    }

    static void Drop(ref nint surface)
    {
        if (surface != 0) cairo_surface_destroy(surface);
        surface = 0;
    }

    static nint Picture(byte[] pixels, int columns, int rows)
    {
        // Core's premultiplied BGRA is Cairo ARGB32 on Linux x86-64.
        nint surface = cairo_image_surface_create(0, columns, rows);
        if (cairo_surface_status(surface) != 0 || cairo_image_surface_get_stride(surface) != columns * 4)
        {
            Drop(ref surface);
            return 0;
        }
        cairo_surface_flush(surface);
        Marshal.Copy(pixels, 0, cairo_image_surface_get_data(surface), pixels.Length);
        cairo_surface_mark_dirty(surface);
        return surface;
    }

    void Lay(nint cr, nint surface, double left, double top, double unit)
    {
        if (surface == 0) return;
        var (x, y) = view.Place(left, top, width, height);
        cairo_save(cr);
        cairo_translate(cr, x, y);
        cairo_scale(cr, unit * view.Scale, unit * view.Scale);
        cairo_set_source_surface(cr, surface, 0, 0);
        cairo_paint(cr);
        cairo_restore(cr);
    }

    (double X, double Y) Place(MapPoint at) => view.Place(at.X, at.Y, width, height);

    int Draw(nint widget, nint cr, nint data)
    {
        if (scene is not { } now) return 0;
        var size = (gtk_widget_get_allocated_width(widget), gtk_widget_get_allocated_height(widget));
        if ((width, height) != size)
        {
            (width, height) = size;
            view = whole = MapViewport.Whole(edges, width, height);
        }
        long time = (long)now.Clock.Exact;
        if (now.Followed is { } id && now.Moment.Player(id, time)?.At is { } at)
        {
            g_object_get(gtk_widget_get_settings(widget), "gtk-enable-animations", out int animate, 0);
            view = view.Following(at, whole, width, height, animate == 0);
        }
        Ink(cr, tones.Outside);
        cairo_paint(cr);
        cairo_set_line_cap(cr, 1);
        cairo_set_line_join(cr, 1);
        if (now.Plan is { } plan)
        {
            if (ground == 0) ground = Picture(MapPicture.Ground(plan, now.Dark, upstairs), plan.Width, plan.Height);
            Lay(cr, ground, plan.Left, plan.Top, plan.Unit);
        }
        if (now.Heat is { } layer) Heat(cr, layer, now.Dark);
        if (now.Plan is null || ground == 0) Grid(cr, now.Dark);

        spots.Clear();
        nint layout = gtk_widget_create_pango_layout(widget, "");
        try
        {
            var marks = now.Moment.Marks(now.Heat is null ? time : now.Moment.Places.End);
            foreach (var site in marks)
            {
                if (site.What == PlaceMarkKind.Bomb) continue;
                var (x, y) = Place(site.At);
                Circle(cr, x, y, 15.75);
                Stroke(cr, tones.Site, 1.5, 0.5, [4, 3]);
                if (site.What == PlaceMarkKind.Mark) continue;
                SetText(layout, site.What == PlaceMarkKind.SiteA ? "A" : "B", 13, 700);
                Letter(cr, layout, x, y + 5, tones.Site, 0.65);
            }
            if (now.Heat is { } shown)
            {
                written.Clear();
                Points(cr, shown);
            }
            else
                Moment(cr, layout, now, time, marks);
        }
        finally { g_object_unref(layout); }
        if (gtk_widget_has_visible_focus(widget) != 0 && width > 4 && height > 4)
            gtk_render_focus(gtk_widget_get_style_context(widget), cr, 2, 2, width - 4, height - 4);
        return 1;
    }

    void Grid(nint cr, bool dark)
    {
        double step = 256 * view.Scale;
        while (step < 2) step *= 2;
        var (x0, y0) = view.Place(0, 0, width, height);
        for (double x = (x0 % step + step) % step; x < width; x += step)
        {
            cairo_move_to(cr, x, 0);
            cairo_line_to(cr, x, height);
        }
        for (double y = (y0 % step + step) % step; y < height; y += step)
        {
            cairo_move_to(cr, 0, y);
            cairo_line_to(cr, width, y);
        }
        Stroke(cr, dark ? 0xffffff : 0x504628, 1, dark ? 0.05 : 0.1);
    }

    void Heat(nint cr, MapHeat layer, bool dark)
    {
        var sum = layer.Sum;
        if (sum.Columns == 0 || sum.Rows == 0) return;
        int side = MapPicture.HeatCell(layer.Dotted);
        if ((long)sum.Columns * sum.Rows * side * side <= 4096L * 4096)
        {
            if (heat == 0) heat = Picture(MapPicture.Heat(sum, dark, layer.Dotted), sum.Columns * side, sum.Rows * side);
            Lay(cr, heat, sum.Left, sum.Top, RecordingPlaces.Cell / (double)side);
            return;
        }
        // Dotted heat takes 12×12 pixels per cell. Sparse tracks spanning the
        // full coordinate range can exceed 2 GB. Paint only visible dots then.
        double step = RecordingPlaces.Cell * view.Scale;
        var (x, y) = view.Place(sum.Left, sum.Top, width, height);
        for (int row = 0; row < sum.Rows; row++)
        {
            double cy = y + (row + 0.5) * step;
            if (cy < -step || cy > height + step) continue;
            for (int column = row % 2; column < sum.Columns; column += 2)
            {
                byte strength = sum.Strengths[row * sum.Columns + column];
                double cx = x + (column + 0.5) * step;
                if (strength == 0 || cx < -step || cx > width + step) continue;
                var (tone, cover) = tones.HeatTone(strength);
                Circle(cr, cx, cy, step * (0.25 + 0.4 * strength / 255d));
                Fill(cr, tone, cover / 255d);
            }
        }
    }

    void Points(nint cr, MapHeat layer)
    {
        foreach (var point in layer.Sum.Points)
        {
            var (x, y) = Place(point);
            if (layer.Kind == HeatKind.Kills)
            {
                Disc(cr, x, y, 5, tones.Halo);
                Disc(cr, x, y, 3.5, tones.Text);
            }
            else
            {
                Cross(cr, x, y, 4, tones.Halo, 5);
                Cross(cr, x, y, 4, tones.Text, 2);
            }
        }
    }

    readonly record struct Label(MapNameWish Wish, string Name, int Weight, int Tone, string? Status);

    void Moment(nint cr, nint layout, MapScene now, long time, IReadOnlyList<PlaceMark> marks)
    {
        var moment = now.Moment;
        var players = moment.Players(time).Where(p => !now.Hidden.Contains(p.Player)).ToArray();
        int Team(int id) => tones.Side(Array.Find(players, p => p.Player == id)?.Side ?? PlaceSide.None);
        List<Label> names = [];
        void Want(int id, double x, double y, int rank, int weight, int tone, string floor = "", string? status = null)
        {
            string name = RecordingText.Plain(now.Names.GetValueOrDefault(id, "Player"));
            var letters = new StringInfo(name);
            if (letters.LengthInTextElements > 18) name = letters.SubstringByTextElements(0, 17).TrimEnd() + "…";
            name += floor;
            int span = SetText(layout, name, 12, weight);
            if (status is not null) span = Math.Max(span, SetText(layout, status, 11, 400));
            names.Add(new(new(id, x, y, span / 2d, status is null ? 1 : 2, rank), name, weight, tone, status));
        }

        foreach (var mark in players)
        {
            if (mark.At is not { } at) continue;
            int tone = tones.Side(mark.Side);
            if (mark.Presence == Presence.Dead)
            {
                var (x, y) = Place(at);
                Cross(cr, x, y, 5, tone, 2.4, 0.55);
                continue;
            }
            double alpha = upstairs && now.Plan?.IsUpstairs(at) != true ? 0.5 : 1;
            foreach (var piece in moment.Trail(mark.Player, time))
                for (int i = 1; i < piece.Length; i++)
                {
                    var (x, y) = Place(piece[i - 1].At);
                    var (endX, endY) = Place(piece[i].At);
                    cairo_move_to(cr, x, y);
                    cairo_line_to(cr, endX, endY);
                    double age = piece[i].Ago / (double)RecordingPlaces.TrailLength;
                    Stroke(cr, tone, 3, alpha * (0.72 - 0.6 * age));
                }
        }
        foreach (var kill in moment.Recent(time, RecordingPlaces.KillLine))
        {
            if (now.Hidden.Contains(kill.Victim) || kill.VictimAt is not { } at) continue;
            var (x, y) = Place(at);
            if (kill is { AttackerAt: { } from, Attacker: { } id } && id != kill.Victim && !now.Hidden.Contains(id))
            {
                var (ax, ay) = Place(from);
                cairo_move_to(cr, ax, ay);
                cairo_line_to(cr, x, y);
                Ink(cr, tones.Halo, 0.6);
                cairo_set_line_width(cr, 4);
                cairo_stroke_preserve(cr);
                Stroke(cr, Team(id), 1.8);
            }
            Disc(cr, x, y, 11, tones.Halo, 0.75);
            Cross(cr, x, y, 5, Team(kill.Victim), 2.4);
            Want(kill.Victim, x, y, 4, 400, tones.Dim);
        }
        foreach (var grenade in moment.Flights(time))
        {
            foreach (var piece in grenade.Way)
            {
                for (int i = 0; i < piece.Length; i++)
                {
                    var (px, py) = Place(piece[i].At);
                    if (i == 0) cairo_move_to(cr, px, py);
                    else cairo_line_to(cr, px, py);
                }
                Stroke(cr, tones.Text, 1.5, 0.8, [0.1, 5]);
            }
            var (x, y) = Place(grenade.At);
            Disc(cr, x, y, 5.5, tones.Halo);
            Disc(cr, x, y, 4, tones.Text);
        }
        foreach (var bomb in marks)
            if (bomb.What == PlaceMarkKind.Bomb)
            {
                var (x, y) = Place(bomb.At);
                Diamond(cr, x, y, 8);
                Fill(cr, tones.Bomb, 1, keep: true);
                Stroke(cr, tones.Halo, 1.5);
            }

        foreach (var mark in players)
        {
            if (mark.Presence == Presence.Dead || mark.At is not { } at) continue;
            var (x, y) = Place(at);
            spots.Add((mark.Player, x, y));
            bool above = now.Plan?.IsUpstairs(at) == true, seen = mark.Presence == Presence.Seen;
            bool recorder = mark.Player == moment.Places.Recorder, followed = now.Followed == mark.Player;
            Player(cr, x, y, mark, seen, recorder, followed, upstairs && !above ? 0.5 : 1);
            int rank = followed || pointed == mark.Player ? 0 : recorder ? 1 : seen ? 2 : 3;
            Want(mark.Player, x, y, rank, recorder || followed ? 700 : 600, seen ? tones.Text : tones.Dim,
                upstairs == above ? "" : above ? " ↑" : " ↓", seen ? null : RecordingMapWords.PresenceWord(mark));
        }
        written = MapNameWish.Place([.. names.Select(n => n.Wish)], written);
        foreach (var label in names)
        {
            var wish = label.Wish;
            if (!written.TryGetValue(wish.Player, out bool above)) continue;
            double y = above ? wish.Y - 17 - 14 * (wish.Lines - 1) : wish.Y + 25;
            SetText(layout, label.Name, 12, label.Weight);
            Letter(cr, layout, wish.X, y, label.Tone, 1);
            if (label.Status is { } status)
            {
                SetText(layout, status, 11, 400);
                Letter(cr, layout, wish.X, y + 14, tones.Dim, 1);
            }
        }
    }

    void Player(nint cr, double x, double y, PlayerMark player, bool seen, bool recorder, bool followed, double alpha)
    {
        int tone = tones.Side(player.Side);
        if (followed)
        {
            Circle(cr, x, y, 17);
            Stroke(cr, tones.Bomb, 2, alpha);
        }
        if (seen)
        {
            cairo_save(cr);
            cairo_translate(cr, x, y);
            cairo_rotate(cr, -player.Look * Math.Tau / 4096);
            cairo_move_to(cr, 18, 0);
            cairo_line_to(cr, 7, -7);
            cairo_line_to(cr, 7, 7);
            cairo_close_path(cr);
            Fill(cr, tone, alpha, keep: true);
            Stroke(cr, tones.Halo, 2, alpha);
            cairo_restore(cr);
        }
        if (player.Side == PlaceSide.Axis) Diamond(cr, x, y, 9.6);
        else Circle(cr, x, y, 8);
        Fill(cr, seen ? tone : tones.Halo, seen ? alpha : 0.55 * alpha, keep: true);
        if (seen) Stroke(cr, tones.Halo, 1.5, alpha);
        else Stroke(cr, tone, 2, alpha, [3.5, 2.5]);
        if (seen && recorder) Disc(cr, x, y, 2.6, tones.Halo, alpha);
    }

    // Use the same Pango shaping and font fallback for measuring and painting.
    // The label slots that Core places are 14 logical pixels high at any zoom.
    static int SetText(nint layout, string text, int size, int weight)
    {
        nint font = pango_font_description_new();
        pango_font_description_set_absolute_size(font, size * 1024);
        pango_font_description_set_weight(font, weight);
        pango_layout_set_font_description(layout, font);
        pango_font_description_free(font);
        pango_layout_set_text(layout, text, -1);
        pango_layout_get_pixel_size(layout, out int width, out _);
        return width;
    }

    void Letter(nint cr, nint layout, double x, double y, int tone, double alpha)
    {
        pango_layout_get_pixel_size(layout, out int span, out _);
        cairo_move_to(cr, x - span / 2d, y - pango_layout_get_baseline(layout) / 1024d);
        pango_cairo_layout_path(cr, layout);
        Ink(cr, tones.Halo, alpha);
        cairo_set_line_width(cr, 2.4);
        cairo_stroke_preserve(cr);
        Fill(cr, tone, alpha);
    }

    static void Circle(nint cr, double x, double y, double radius) => cairo_arc(cr, x, y, radius, 0, Math.Tau);

    static void Disc(nint cr, double x, double y, double radius, int tone, double alpha = 1)
    {
        Circle(cr, x, y, radius);
        Fill(cr, tone, alpha);
    }

    static void Diamond(nint cr, double x, double y, double radius)
    {
        cairo_move_to(cr, x, y - radius);
        cairo_line_to(cr, x + radius, y);
        cairo_line_to(cr, x, y + radius);
        cairo_line_to(cr, x - radius, y);
        cairo_close_path(cr);
    }

    static void Cross(nint cr, double x, double y, double arm, int tone, double width, double alpha = 1)
    {
        cairo_move_to(cr, x - arm, y - arm);
        cairo_line_to(cr, x + arm, y + arm);
        cairo_move_to(cr, x - arm, y + arm);
        cairo_line_to(cr, x + arm, y - arm);
        Stroke(cr, tone, width, alpha);
    }

    static void Ink(nint cr, int tone, double alpha = 1) =>
        cairo_set_source_rgba(cr, (tone >> 16) / 255d, (tone >> 8 & 255) / 255d, (tone & 255) / 255d, alpha);

    static void Fill(nint cr, int tone, double alpha, bool keep = false)
    {
        Ink(cr, tone, alpha);
        if (keep) cairo_fill_preserve(cr);
        else cairo_fill(cr);
    }

    static void Stroke(nint cr, int tone, double width, double alpha = 1, double[]? dash = null)
    {
        Ink(cr, tone, alpha);
        cairo_set_line_width(cr, width);
        if (dash is not null) cairo_set_dash(cr, dash, dash.Length, 0);
        cairo_stroke(cr);
        if (dash is not null) cairo_set_dash(cr, null, 0, 0);
    }

    const string Toolkit = "libgtk-3.so.0", Gdk = "libgdk-3.so.0", Cairo = "libcairo.so.2", Pango = "libpango-1.0.so.0";
    [DllImport(Toolkit)] static extern void gtk_widget_set_can_focus(nint widget, bool value);
    [DllImport(Toolkit)] static extern void gtk_widget_grab_focus(nint widget);
    [DllImport(Toolkit)] static extern int gtk_widget_has_visible_focus(nint widget);
    [DllImport(Toolkit)] static extern nint gtk_widget_get_style_context(nint widget);
    [DllImport(Toolkit)] static extern void gtk_render_focus(nint context, nint cr, double x, double y, double width, double height);
    [DllImport(Toolkit)] static extern void gtk_widget_add_events(nint widget, int mask);
    [DllImport(Toolkit)] static extern nint gtk_widget_get_settings(nint widget);
    [DllImport(Toolkit)] static extern nint gtk_widget_get_window(nint widget);
    [DllImport(Toolkit)] static extern nint gtk_widget_get_accessible(nint widget);
    [DllImport(Toolkit)] static extern nint gtk_widget_create_pango_layout(nint widget, string text);
    [DllImport("libatk-1.0.so.0")] static extern void atk_object_set_name(nint accessible, string name);
    [DllImport("libgobject-2.0.so.0")] static extern void g_object_get(nint instance, string name, out int value, nint end);
    [DllImport(Gdk)] static extern int gdk_event_get_coords(nint ev, out double x, out double y);
    [DllImport(Gdk)] static extern int gdk_event_get_button(nint ev, out uint button);
    [DllImport(Gdk)] static extern int gdk_event_get_scroll_direction(nint ev, out int direction);
    [DllImport(Gdk)] static extern int gdk_event_get_scroll_deltas(nint ev, out double dx, out double dy);
    [DllImport(Gdk)] static extern nint gdk_cursor_new_from_name(nint display, string name);
    [DllImport(Gdk)] static extern void gdk_window_set_cursor(nint window, nint cursor);
    [DllImport(Cairo)] static extern nint cairo_image_surface_create(int format, int width, int height);
    [DllImport(Cairo)] static extern nint cairo_image_surface_get_data(nint surface);
    [DllImport(Cairo)] static extern int cairo_image_surface_get_stride(nint surface);
    [DllImport(Cairo)] static extern int cairo_surface_status(nint surface);
    [DllImport(Cairo)] static extern void cairo_surface_flush(nint surface);
    [DllImport(Cairo)] static extern void cairo_surface_mark_dirty(nint surface);
    [DllImport(Cairo)] static extern void cairo_surface_destroy(nint surface);
    [DllImport(Cairo)] static extern void cairo_set_source_surface(nint cr, nint surface, double x, double y);
    [DllImport(Cairo)] static extern void cairo_set_source_rgba(nint cr, double r, double g, double b, double alpha);
    [DllImport(Cairo)] static extern void cairo_save(nint cr);
    [DllImport(Cairo)] static extern void cairo_restore(nint cr);
    [DllImport(Cairo)] static extern void cairo_translate(nint cr, double x, double y);
    [DllImport(Cairo)] static extern void cairo_rotate(nint cr, double radians);
    [DllImport(Cairo)] static extern void cairo_set_line_join(nint cr, int join);
    [DllImport(Cairo)] static extern void cairo_set_dash(nint cr, double[]? dash, int count, double offset);
    [DllImport(Cairo)] static extern void cairo_fill(nint cr);
    [DllImport(Cairo)] static extern void cairo_fill_preserve(nint cr);
    [DllImport(Cairo)] static extern void cairo_stroke_preserve(nint cr);
    [DllImport(Cairo)] static extern void cairo_close_path(nint cr);
    [DllImport(Cairo)] static extern void cairo_arc(nint cr, double x, double y, double radius, double start, double end);
    [DllImport(Pango)] static extern nint pango_font_description_new();
    [DllImport(Pango)] static extern void pango_font_description_set_absolute_size(nint font, double size);
    [DllImport(Pango)] static extern void pango_font_description_set_weight(nint font, int weight);
    [DllImport(Pango)] static extern void pango_font_description_free(nint font);
    [DllImport(Pango)] static extern void pango_layout_set_font_description(nint layout, nint font);
    [DllImport(Pango)] static extern void pango_layout_set_text(nint layout, string text, int length);
    [DllImport(Pango)] static extern void pango_layout_get_pixel_size(nint layout, out int width, out int height);
    [DllImport(Pango)] static extern int pango_layout_get_baseline(nint layout);
    [DllImport("libpangocairo-1.0.so.0")] static extern void pango_cairo_layout_path(nint cr, nint layout);
}
