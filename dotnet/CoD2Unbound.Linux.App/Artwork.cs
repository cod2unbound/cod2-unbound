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

    // Same outlines, stroke and palette as launcher/BrandShapes.swift.
    static string Wordmark(bool light)
    {
        string letters = light ? "#191c0f" : "#efe4be";
        string two = light ? "#8a6a1c" : "#c9a44c";
        return $"""
            <svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 1295 190" fill-rule="evenodd"
                 fill="{letters}" stroke="{letters}" stroke-width="12" stroke-linejoin="round">
              <path d="M41.1 26.0 L91.8 26.0 L107.0 41.1 L107.0 74.3 L93.2 74.3 L93.2 39.8 L39.8 39.8 L39.8 150.2 L93.2 150.2 L93.2 115.7 L107.0 115.7 L107.0 148.8 L91.8 164.0 L41.1 164.0 L26.0 148.8 L26.0 41.1 Z"/>
              <path d="M153.7 26.0 L204.3 26.0 L219.5 41.1 L219.5 148.8 L204.3 164.0 L153.7 164.0 L138.5 148.8 L138.5 41.1 Z M152.3 39.8 L205.7 39.8 L205.7 150.2 L152.3 150.2 Z"/>
              <path d="M251.0 26.0 L316.9 26.0 L332.0 41.1 L332.0 148.8 L316.9 164.0 L251.0 164.0 Z M264.8 39.8 L318.2 39.8 L318.2 150.2 L264.8 150.2 Z"/>
              <path fill="{two}" stroke="{two}" d="M363.5 41.1 L378.6 26.0 L432.4 26.0 L447.5 41.1 L447.5 75.2 L372.0 150.2 L447.5 150.2 L447.5 164.0 L363.5 164.0 L363.5 139.2 L433.7 69.5 L433.7 39.8 L377.3 39.8 L377.3 72.9 L363.5 72.9 Z"/>
              <path d="M513.5 26.0 L527.3 26.0 L527.3 150.2 L580.7 150.2 L580.7 26.0 L594.5 26.0 L594.5 148.8 L579.4 164.0 L528.6 164.0 L513.5 148.8 Z"/>
              <path d="M626.0 26.0 L639.8 26.0 L693.2 143.3 L693.2 26.0 L707.0 26.0 L707.0 164.0 L693.2 164.0 L639.8 46.7 L639.8 164.0 L626.0 164.0 Z"/>
              <path d="M738.5 26.0 L804.4 26.0 L819.5 41.1 L819.5 86.7 L811.2 95.0 L819.5 103.3 L819.5 148.8 L804.4 164.0 L738.5 164.0 Z M752.3 39.8 L805.7 39.8 L805.7 89.2 L752.3 89.2 Z M752.3 100.8 L805.7 100.8 L805.7 150.2 L752.3 150.2 Z"/>
              <path d="M866.1 26.0 L916.9 26.0 L932.0 41.1 L932.0 148.8 L916.9 164.0 L866.1 164.0 L851.0 148.8 L851.0 41.1 Z M864.8 39.8 L918.2 39.8 L918.2 150.2 L864.8 150.2 Z"/>
              <path d="M963.5 26.0 L977.3 26.0 L977.3 150.2 L1030.7 150.2 L1030.7 26.0 L1044.5 26.0 L1044.5 148.8 L1029.3 164.0 L978.6 164.0 L963.5 148.8 Z"/>
              <path d="M1076.0 26.0 L1089.8 26.0 L1143.2 143.3 L1143.2 26.0 L1157.0 26.0 L1157.0 164.0 L1143.2 164.0 L1089.8 46.7 L1089.8 164.0 L1076.0 164.0 Z"/>
              <path d="M1188.5 26.0 L1254.3 26.0 L1269.5 41.1 L1269.5 148.8 L1254.3 164.0 L1188.5 164.0 Z M1202.3 39.8 L1255.7 39.8 L1255.7 150.2 L1202.3 150.2 Z"/>
            </svg>
            """;
    }

    static readonly DrawCallback DrawWordmark = (widget, cr, handle) =>
    {
        var box = new Rect(0, 0, gtk_widget_get_allocated_width(widget), gtk_widget_get_allocated_height(widget));
        rsvg_handle_render_document(handle, cr, ref box, 0);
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
            if (name.StartsWith("wordmark-", StringComparison.Ordinal))
            {
                var data = Encoding.UTF8.GetBytes(Wordmark(lightAppearance));
                handle = rsvg_handle_new_from_data(data, (nuint)data.Length, 0);
            }
            else if (draw == DrawScene) handle = rsvg_handle_new_from_file(Asset(name), 0);
            else
            {
                string fill = name is "play" or "star-filled" ? "black" : "none";
                byte[] data = Encoding.UTF8.GetBytes($"""
                    <svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" fill="{fill}"
                         stroke="black" stroke-width="2" stroke-linecap="round" stroke-linejoin="round">
                      {Symbols.Paths(name == "star-filled" ? "star" : name)}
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
