using System.Runtime.InteropServices;
using CoD2Unbound.Core;
using static Gtk;

namespace CoD2Unbound.Linux;

internal sealed partial class Window
{
    bool LibraryKey(string key, uint state)
    {
        var media = launcher.Library;
        if (libraryMatches || libraryTrash || media.Rows.IsEmpty) return false;
        uint modifiers = state & 13;
        if (modifiers == 4 && key is "C" or "c" && media.Selected is { } copy)
        {
            Queue(() => media.Kind == MediaKind.Screenshot
                ? CopyScreenshotAsync(copy.Name) : CopyMediaFileAsync(copy.Name));
            return true;
        }
        if (modifiers != 0) return false;
        if (key == "Escape" && media.Selected is not null)
        {
            media.Select(null);
            return true;
        }
        if (gtk_window_get_focus(win) != 0) return false;
        if (key is "Return" or "KP_Enter" && media.Selected is { } open)
        {
            Queue(() => LibraryOpenAsync(open.Name));
            return true;
        }
        if (key is not ("Up" or "Down" or "Left" or "Right")) return false;
        int offset = key is "Up" or "Left" ? -1 : 1;
        int index = media.Selected is { } current ? media.Rows.IndexOf(current) + offset : libraryPage * 10;
        if ((uint)index < (uint)media.Rows.Length)
        {
            var item = media.Rows[index];
            if (media.Kind == MediaKind.Demo) Queue(() => LibraryOpenAsync(item.Name));
            else
            {
                libraryPage = index / 10;
                media.Select(item.Name);
            }
        }
        return true;
    }

    [StructLayout(LayoutKind.Sequential)]
    private struct ClipboardTarget { internal nint Name; internal uint Flags, Info; }

    private delegate void GiveFile(nint clipboard, nint selection, uint format, nint data);
    private delegate void ClearFile(nint clipboard, nint data);
    [DllImport("libgtk-3.so.0")] private static extern int gtk_clipboard_set_with_data(nint clipboard,
        [In] ClipboardTarget[] targets, uint length, GiveFile get, ClearFile clear, nint data);
    [DllImport("libgtk-3.so.0")] private static extern void gtk_selection_data_set(nint selection, nint type,
        int format, byte[] bytes, int length);
    [DllImport("libgtk-3.so.0")] private static extern void gtk_clipboard_set_image(nint clipboard, nint image);
    private static readonly string[] fileFormats = ["text/uri-list", "x-special/gnome-copied-files"];
    private static readonly ClearFile releaseFile = (_, data) => GCHandle.FromIntPtr(data).Free();
    private static readonly GiveFile supplyFile = (_, selection, format, data) =>
    {
        var uri = (string)GCHandle.FromIntPtr(data).Target!;
        byte[] bytes = System.Text.Encoding.UTF8.GetBytes(format == 0 ? uri + "\r\n" : "copy\n" + uri);
        gtk_selection_data_set(selection, gdk_atom_intern(fileFormats[format], 0), 8, bytes, bytes.Length);
    };

    private Task CopyMediaFileAsync(string name)
    {
        string path = app.Media.Existing(launcher.Library.Kind, name);
        nint clipboard = gtk_clipboard_get(gdk_atom_intern("CLIPBOARD", 0));
        if (clipboard == 0) throw new IOException("Clipboard unavailable.");
        var targets = fileFormats.Select((type, i) => new ClipboardTarget
            { Name = Marshal.StringToCoTaskMemUTF8(type), Info = (uint)i }).ToArray();
        try
        {
            var data = GCHandle.Alloc(new Uri(path).AbsoluteUri);
            if (gtk_clipboard_set_with_data(clipboard, targets, (uint)targets.Length, supplyFile, releaseFile,
                    GCHandle.ToIntPtr(data)) == 0)
            {
                data.Free();
                throw new IOException("Can’t copy this file.");
            }
        }
        finally { foreach (var target in targets) Marshal.FreeCoTaskMem(target.Name); }
        Notice("File copied.");
        return Task.CompletedTask;
    }

    private async Task CopyScreenshotAsync(string name)
    {
        nint image = await ReadScreenshotPixelsAsync(name);
        try { Notice(CopyScreenshotPixels(image) ? "Image copied." : "Clipboard unavailable."); }
        finally { g_object_unref(image); }
    }

    private static bool CopyScreenshotPixels(nint image)
    {
        nint clipboard = gtk_clipboard_get(gdk_atom_intern("CLIPBOARD", 0));
        if (clipboard == 0) return false;
        gtk_clipboard_set_image(clipboard, image);
        return true;
    }
}
