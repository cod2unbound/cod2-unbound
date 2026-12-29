using System.Runtime.InteropServices;
using static Gtk;

namespace CoD2Unbound.Linux;

internal sealed partial class Window
{
    [DllImport(Pixbuf)] static extern nint gdk_pixbuf_scale_simple(nint source, int width, int height, int interpolation);

    async Task PreviewImageAsync(string name)
    {
        var media = launcher.Library;
        while (media.Selected is { } selected && selected.Name == name)
        {
            int index = media.Rows.IndexOf(selected);
            libraryPage = index / 10;
            int step;
            try
            {
                nint image = await ReadScreenshotPixelsAsync(name);
                try { step = ShowScreenshot(name, image, index, media.Rows.Length); }
                finally { g_object_unref(image); }
            }
            catch (Exception ex) when (ex is IOException or UnauthorizedAccessException)
            {
                Notice("Can’t open this screenshot. Check that it’s a readable JPEG, PNG or TGA image.");
                return;
            }
            if (!media.StepScreenshot(step) || media.Selected is not { } next) return;
            name = next.Name;
        }
    }

    int ShowScreenshot(string name, nint image, int index, int count)
    {
        const int previous = 1, next = 2, zoom = 3, copy = 4;
        nint dialog = gtk_dialog_new();
        try
        {
            gtk_window_set_title(dialog, name);
            gtk_window_set_transient_for(dialog, win);
            gtk_window_set_modal(dialog, true);
            int width = gdk_pixbuf_get_width(image), height = gdk_pixbuf_get_height(image);
            int boxWidth = Math.Clamp(gtk_widget_get_allocated_width(win) - 48, 360, 1120);
            int boxHeight = Math.Clamp(gtk_widget_get_allocated_height(win) - 80, 260, 760);
            gtk_window_set_default_size(dialog, boxWidth, boxHeight);
            var view = gtk_image_new_from_pixbuf(0);
            RecordingAccessible(view, "Screenshot");
            var scroll = Scroll(view);
            gtk_scrolled_window_set_policy(scroll, 1, 1);
            string caption = $"{index + 1} of {count}  ·  {width} × {height}";
            var status = Text(caption, "muted");
            gtk_box_pack_start(gtk_dialog_get_content_area(dialog), Stack(scroll, status), true, true, 0);
            gtk_widget_set_sensitive(gtk_dialog_add_button(dialog, "Previous", previous), index > 0);
            gtk_widget_set_sensitive(gtk_dialog_add_button(dialog, "Next", next), index + 1 < count);
            var toggle = gtk_dialog_add_button(dialog, "Actual Size", zoom);
            gtk_widget_set_tooltip_text(gtk_dialog_add_button(dialog, "Copy Image", copy), "Ctrl+C");
            gtk_dialog_add_button(dialog, "Close", -7);
            On(dialog, "key-press-event", (CloseCallback)((_, ev, _) =>
            {
                if (gdk_event_get_keyval(ev, out uint key) == 0 || gdk_event_get_state(ev, out uint state) == 0 ||
                    (state & (0x40 | 0x80 | 0x1C000000)) != 0) return 0;
                int action = (Marshal.PtrToStringUTF8(gdk_keyval_name(key)), state & 13) switch
                {
                    ("Left", 0) when index > 0 => previous,
                    ("Right", 0) when index + 1 < count => next,
                    ("c" or "C", 4) => copy,
                    ("Escape", 0) => -7,
                    _ => 0
                };
                if (action == 0) return 0;
                gtk_dialog_response(dialog, action);
                return 1;
            }));

            bool actual = false;
            void UpdateZoom()
            {
                var fit = LinuxScreenshot.Fit(width, height, Math.Max(1, boxWidth - 32), Math.Max(1, boxHeight - 124));
                bool fits = fit == (width, height);
                gtk_widget_set_sensitive(toggle, !fits);
                gtk_button_set_label(toggle, actual ? "Fit to Window" : "Actual Size");
                if (actual || fits)
                    gtk_image_set_from_pixbuf(view, image);
                else
                {
                    nint scaled = gdk_pixbuf_scale_simple(image, fit.Width, fit.Height, 2);
                    if (scaled == 0) throw new IOException();
                    gtk_image_set_from_pixbuf(view, scaled);
                    g_object_unref(scaled);
                }
            }

            UpdateZoom();
            gtk_widget_show_all(dialog);
            while (true)
            {
                switch (gtk_dialog_run(dialog))
                {
                    case previous: return -1;
                    case next: return 1;
                    case copy:
                        gtk_label_set_text(status, caption + (CopyScreenshotPixels(image)
                            ? "  ·  Image copied." : "  ·  Clipboard unavailable."));
                        break;
                    case zoom:
                        actual = !actual;
                        boxWidth = gtk_widget_get_allocated_width(dialog);
                        boxHeight = gtk_widget_get_allocated_height(dialog);
                        UpdateZoom();
                        break;
                    default: return 0;
                }
            }
        }
        finally { gtk_widget_destroy(dialog); }
    }
}
