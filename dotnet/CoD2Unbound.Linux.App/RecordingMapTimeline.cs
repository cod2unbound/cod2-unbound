using System.Runtime.InteropServices;
using CoD2Unbound.Core;
using static Gtk;

namespace CoD2Unbound.Linux;

internal sealed partial class Window
{
    sealed partial class RecordingMapView
    {
        nint marks;

        // All the events share one drawing area. The scale below supplies
        // native keyboard and ATK access.
        nint TimelineMarks()
        {
            marks = gtk_drawing_area_new();
            gtk_widget_set_size_request(marks, -1, 34);
            gtk_widget_set_hexpand(marks, true);
            const string description = "Rounds, kills in team colours and bomb plants in gold";
            gtk_widget_set_tooltip_text(marks, description);
            RecordingAccessible(marks, description);
            double Span() => Math.Max(1, gtk_widget_get_allocated_width(marks) - 24);
            long duration = Math.Max(1, Clock.End - Clock.Start);
            gtk_widget_add_events(marks, 1 << 8);
            owner.On(marks, "button-press-event", (CloseCallback)((_, ev, _) =>
            {
                if (!Active || gdk_event_get_button(ev, out uint button) == 0 || button != 1 ||
                    gdk_event_get_coords(ev, out double x, out _) == 0) return 0;
                Clock.Seek(Clock.Start + (long)(Math.Clamp((x - 12) / Span(), 0, 1) * duration));
                gtk_widget_grab_focus(timeline);
                return 1;
            }));
            owner.On(marks, "draw", (DrawCallback)((_, cr, _) =>
            {
                double width = Span();
                var tones = owner.lightAppearance ? MapTones.Light : MapTones.Dark;
                double At(long at) => 12 + width * (at - Clock.Start) / duration;
                void Color(int rgb, double alpha) => cairo_set_source_rgba(cr, (rgb >> 16) / 255d,
                    ((rgb >> 8) & 255) / 255d, (rgb & 255) / 255d, alpha);
                void Bar(double x, double y, double w, double h)
                {
                    if (w <= 0) return;
                    cairo_rectangle(cr, x, y, w, h);
                    cairo_fill(cr);
                }
                double cursor = At(Clock.Time);
                cairo_set_font_size(cr, 11);
                foreach (var segment in review.Segments)
                {
                    double left = At(segment.Start), right = At(segment.End) - 2;
                    Color(tones.Dim, 0.55);
                    Bar(left, 22, right - left, segment.Round is null ? 2 : 5);
                    Color(tones.Bomb, 1);
                    Bar(left, 22, Math.Min(cursor, right) - left, segment.Cut ? 2 : 5);
                    if (segment.Round is not { } number || right - left < 30) continue;
                    Color(tones.Text, 1);
                    cairo_move_to(cr, left, 11);
                    cairo_show_text(cr, number.ToString(System.Globalization.CultureInfo.InvariantCulture));
                }
                foreach (var part in review.Parts)
                {
                    foreach (var (time, side) in part.Kills)
                    {
                        Color(tones.Side(side), time <= Clock.Time ? 1 : 0.55);
                        Bar(At(time) - 1, 13, 2, 7);
                    }
                    Color(tones.Bomb, 1);
                    foreach (long planted in part.Moment.Places.Planted) Bar(At(planted) - 2, 29, 4, 4);
                }
                Color(tones.Text, 1);
                Bar(cursor - 1, 1, 2, 32);
                return 1;
            }));
            return marks;
        }

        [DllImport("libcairo.so.2")] static extern void cairo_set_font_size(nint context, double size);
        [DllImport("libcairo.so.2")] static extern void cairo_show_text(nint context, string label);
        [DllImport("libcairo.so.2")] static extern void cairo_set_source_rgba(nint context, double red, double green, double blue, double alpha);
        [DllImport("libgdk-3.so.0")] static extern int gdk_event_get_coords(nint ev, out double x, out double y);
    }
}
