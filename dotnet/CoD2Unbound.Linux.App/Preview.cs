using System.Runtime.InteropServices;
using CoD2Unbound.Core;
using static Gtk;

namespace CoD2Unbound.Linux;

internal sealed partial class Window
{
    const string Pixbuf = "libgdk_pixbuf-2.0.so.0";
    delegate void ScreenshotSize(nint loader, int width, int height, nint data);
    [DllImport(Pixbuf)] static extern nint gdk_pixbuf_new(int space, int alpha, int bits, int width, int height);
    [DllImport(Pixbuf)] static extern nint gdk_pixbuf_get_pixels(nint image);
    [DllImport(Pixbuf)] static extern int gdk_pixbuf_get_width(nint image);
    [DllImport(Pixbuf)] static extern int gdk_pixbuf_get_height(nint image);
    [DllImport(Pixbuf)] static extern int gdk_pixbuf_get_has_alpha(nint image);
    [DllImport(Pixbuf)] static extern void gdk_pixbuf_copy_area(nint src, int x, int y, int width, int height,
        nint dest, int dx, int dy);
    [DllImport(Pixbuf)] static extern nint gdk_pixbuf_loader_new_with_type(string type, nint error);
    [DllImport(Pixbuf)] static extern void gdk_pixbuf_loader_set_size(nint loader, int width, int height);
    [DllImport(Pixbuf)] static extern int gdk_pixbuf_loader_write(nint loader, byte[] bytes, nuint count, nint error);
    [DllImport(Pixbuf)] static extern int gdk_pixbuf_loader_close(nint loader, nint error);
    [DllImport(Pixbuf)] static extern nint gdk_pixbuf_loader_get_pixbuf(nint loader);
    [DllImport("libgtk-3.so.0")] static extern nint gtk_image_new_from_pixbuf(nint pixbuf);
    [DllImport("libgtk-3.so.0")] static extern void gtk_image_set_from_pixbuf(nint widget, nint pixbuf);
    [DllImport("libgtk-3.so.0")] static extern void gtk_image_set_from_icon_name(nint widget, string name, int size);

    static nint FromTga(TgaThumbnail image)
    {
        for (int i = 0; i < image.Bgra.Length; i += 4)
            (image.Bgra[i], image.Bgra[i + 2]) = (image.Bgra[i + 2], image.Bgra[i]);
        nint pix = gdk_pixbuf_new(0, 1, 8, image.Width, image.Height);
        if (pix == 0) throw new IOException();
        Marshal.Copy(image.Bgra, 0, gdk_pixbuf_get_pixels(pix), image.Bgra.Length);
        return pix;
    }

    static nint DecodeImage(Stream stream, int side)
    {
        if (stream.Length is <= 0 or > LinuxScreenshot.MaxEncodedBytes) throw new IOException();
        byte[] bytes = new byte[(int)stream.Length];
        stream.ReadExactly(bytes);
        nint loader = gdk_pixbuf_loader_new_with_type(LinuxScreenshot.Codec(bytes), 0);
        if (loader == 0) throw new IOException();
        (int Width, int Height) size = default;
        ScreenshotSize prepare = (source, width, height, _) =>
        {
            size = LinuxScreenshot.Fit(width, height, side, side);
            // Reject invalid sizes after close. Ask GTK for the smallest output
            // in the meantime, since size-prepared cannot cancel decoding.
            gdk_pixbuf_loader_set_size(source, Math.Max(1, size.Width), Math.Max(1, size.Height));
        };
        try
        {
            g_signal_connect_data(loader, "size-prepared", Marshal.GetFunctionPointerForDelegate(prepare), 0, 0, 0);
            int written = gdk_pixbuf_loader_write(loader, bytes, (nuint)bytes.Length, 0);
            if (gdk_pixbuf_loader_close(loader, 0) == 0 || written == 0 || size.Width == 0) throw new IOException();
            nint source = gdk_pixbuf_loader_get_pixbuf(loader);
            if (source == 0 || gdk_pixbuf_get_width(source) != size.Width || gdk_pixbuf_get_height(source) != size.Height)
                throw new IOException();
            // The loader owns its result. Retain only the pixels, without any
            // embedded comments, EXIF or other options, for display and copy.
            nint image = gdk_pixbuf_new(0, gdk_pixbuf_get_has_alpha(source), 8, size.Width, size.Height);
            if (image == 0) throw new IOException();
            gdk_pixbuf_copy_area(source, 0, 0, size.Width, size.Height, image, 0, 0);
            return image;
        }
        finally
        {
            g_object_unref(loader);
            GC.KeepAlive(prepare);
        }
    }

    Task<nint> ReadScreenshotPixelsAsync(string name, int side = LinuxScreenshot.Original) =>
        launcher.Library.ReadScreenshotAsync<nint>(name, FromTga, DecodeImage, side);

    [DllImport(Toolkit)] static extern nint gtk_flow_box_new();
    [DllImport(Toolkit)] static extern void gtk_flow_box_set_selection_mode(nint box, int mode);
    [DllImport(Toolkit)] static extern void gtk_flow_box_set_homogeneous(nint box, bool homogeneous);
    [DllImport(Toolkit)] static extern void gtk_flow_box_set_max_children_per_line(nint box, uint count);
    [DllImport(Toolkit)] static extern void gtk_flow_box_set_row_spacing(nint box, uint spacing);
    [DllImport(Toolkit)] static extern void gtk_flow_box_set_column_spacing(nint box, uint spacing);

    nint ScreenshotGrid(IEnumerable<LinuxMediaRow> items)
    {
        var grid = gtk_flow_box_new();
        gtk_flow_box_set_selection_mode(grid, 0);
        gtk_flow_box_set_homogeneous(grid, true);
        gtk_flow_box_set_max_children_per_line(grid, 5);
        gtk_flow_box_set_row_spacing(grid, 8);
        gtk_flow_box_set_column_spacing(grid, 8);
        foreach (var item in items)
        {
            var title = SingleLine(item.ScreenshotTitle, "name");
            gtk_widget_set_hexpand(title, true);
            var view = Button("View", () => LibraryOpenAsync(item.Name),
                launcher.Library.Selected == item ? "selected" : "quiet");
            RecordingAccessible(view, "View " + item.Name);
            gtk_container_add(grid, Card(ScreenshotThumbnail(item.Name), Row(title, view),
                SingleLine(item.Name, "code"), SingleLine($"{item.Facts.ReadableStamp}  ·  {item.Facts.Size}", "stamp")));
        }
        return grid;
    }

    readonly SemaphoreSlim screenshotWorkers = new(2);
    nint ScreenshotThumbnail(string name)
    {
        nint widget = gtk_image_new_from_pixbuf(0);
        gtk_widget_set_size_request(widget, 180, 118);
        RecordingAccessible(widget, "Screenshot preview");
        bool destroyed = false;
        On(widget, "destroy", (Click)((_, _) => destroyed = true));
        _ = FillAsync();
        return widget;

        async Task FillAsync()
        {
            await screenshotWorkers.WaitAsync();
            try
            {
                if (destroyed || closed) return;
                nint image = await ReadScreenshotPixelsAsync(name, 180);
                try { if (!destroyed && !closed) gtk_image_set_from_pixbuf(widget, image); }
                finally { g_object_unref(image); }
            }
            catch (Exception)
            {
                if (destroyed || closed) return;
                gtk_image_set_from_icon_name(widget, "image-missing", 6);
                gtk_widget_set_tooltip_text(widget, "Preview unavailable");
            }
            finally { screenshotWorkers.Release(); }
        }
    }
}
