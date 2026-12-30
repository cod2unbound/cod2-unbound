using CoD2Unbound.Core;
using System.Runtime.InteropServices;
using System.Text;
using static Gtk;

namespace CoD2Unbound.Linux;

internal sealed partial class Window
{
    const string Toolkit = "libgtk-3.so.0";
    const string Cairo = "libcairo.so.2";
    [DllImport(Toolkit)] static extern void gtk_button_set_image(nint button, nint image);
    [DllImport(Toolkit)] static extern void gtk_button_set_always_show_image(nint button, bool show);
    [DllImport(Toolkit)] static extern void gtk_style_context_get_color(nint context, int state, out ThemeColor color);
    [DllImport(Toolkit)] static extern int gtk_widget_get_state_flags(nint widget);
    [DllImport("librsvg-2.so.2")] static extern nint rsvg_handle_new_from_data(byte[] bytes, nuint count, nint error);
    [DllImport(Cairo)] static extern void cairo_push_group(nint cr);
    [DllImport(Cairo)] static extern nint cairo_pop_group(nint cr);
    [DllImport(Cairo)] static extern void cairo_mask(nint cr, nint pattern);
    [DllImport(Cairo)] static extern void cairo_arc(nint cr, double x, double y, double radius, double start, double end);
    [DllImport(Cairo)] static extern void cairo_clip(nint cr);

    // Only the fixed set of bundled paths and scenes enters this cache.
    // Draw directly into GTK's scaled Cairo context, including on monitor changes.
    readonly Dictionary<string, nint> drawings = [];
    static readonly DrawCallback DrawSymbol = (widget, cr, handle) =>
    {
        var box = new Rect(0, 0, gtk_widget_get_allocated_width(widget), gtk_widget_get_allocated_height(widget));
        cairo_push_group(cr);
        rsvg_handle_render_document(handle, cr, ref box, 0);
        var mask = cairo_pop_group(cr);
        gtk_style_context_get_color(gtk_widget_get_style_context(widget), gtk_widget_get_state_flags(widget), out var ink);
        cairo_set_source_rgb(cr, ink.Red, ink.Green, ink.Blue);
        cairo_mask(cr, mask);
        cairo_pattern_destroy(mask);
        return 0;
    };

    static readonly DrawCallback DrawScene = (widget, cr, handle) =>
    {
        int w = gtk_widget_get_allocated_width(widget), h = gtk_widget_get_allocated_height(widget);
        const int radius = 8;
        cairo_arc(cr, w - radius, radius, radius, -Math.PI / 2, 0);
        cairo_arc(cr, w - radius, h - radius, radius, 0, Math.PI / 2);
        cairo_arc(cr, radius, h - radius, radius, Math.PI / 2, Math.PI);
        cairo_arc(cr, radius, radius, radius, Math.PI, 1.5 * Math.PI);
        cairo_clip(cr);
        var box = new Rect(0, 0, w, h);
        rsvg_handle_render_document(handle, cr, ref box, 0);
        return 0;
    };

    nint Drawing(string name, int width, int height, DrawCallback draw)
    {
        if (!drawings.TryGetValue(name, out var handle))
        {
            if (draw == DrawScene) handle = rsvg_handle_new_from_file(Asset(name), 0);
            else
            {
                string fill = name == "play" ? "black" : "none";
                byte[] data = Encoding.UTF8.GetBytes($"""
                    <svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" fill="{fill}"
                         stroke="black" stroke-width="2" stroke-linecap="round" stroke-linejoin="round">
                      {Symbols.Paths(name)}
                    </svg>
                    """);
                handle = rsvg_handle_new_from_data(data, (nuint)data.Length, 0);
            }
            if (handle == 0) throw new InvalidDataException("Missing launcher artwork.");
            drawings.Add(name, handle);
        }
        var widget = gtk_drawing_area_new();
        gtk_widget_set_size_request(widget, width, height);
        gtk_widget_set_valign(widget, 3);
        gtk_widget_set_halign(widget, 3);
        g_signal_connect_data(widget, "draw", Marshal.GetFunctionPointerForDelegate(draw), handle, 0, 0);
        return widget;
    }

    [DllImport(Pixbuf)] static extern nint gdk_pixbuf_new_from_file_at_scale(string file, int width, int height, bool aspect, nint error);
    [DllImport(Toolkit)] static extern int gtk_widget_get_scale_factor(nint widget);
    [DllImport("libgdk-3.so.0")] static extern void gdk_cairo_set_source_pixbuf(nint cr, nint pixbuf, double x, double y);

    nint BrandMark(int size)
    {
        var mark = gtk_drawing_area_new();
        gtk_widget_set_size_request(mark, size, size);
        gtk_widget_set_valign(mark, 3);
        On(mark, "draw", (DrawCallback)((widget, cr, _) =>
        {
            int scale = Math.Max(1, gtk_widget_get_scale_factor(widget));
            string name = $"mark-{size * scale}";
            if (!drawings.TryGetValue(name, out var image))
            {
                image = gdk_pixbuf_new_from_file_at_scale(Asset("mark-372.png"), size * scale, size * scale, true, 0);
                if (image == 0) return 0;
                drawings.Add(name, image);
            }
            cairo_scale(cr, 1d / scale, 1d / scale);
            gdk_cairo_set_source_pixbuf(cr, image, 0, 0);
            cairo_paint(cr);
            return 0;
        }));
        return mark;
    }

    nint Scene(string map, int width = 64) =>
        Drawing($"scene-{MapCatalog.Scenery(map).ToString().ToLowerInvariant()}-{(lightAppearance ? "light" : "dark")}.svg",
            width, width * 5 / 8, DrawScene);

    nint Icon(string name, int size = 16) => Drawing(name, size, size, DrawSymbol);

    nint WithSymbol(nint button, string name, int size = 16)
    {
        gtk_button_set_image(button, Icon(name, size));
        gtk_button_set_always_show_image(button, true);
        return button;
    }
}
