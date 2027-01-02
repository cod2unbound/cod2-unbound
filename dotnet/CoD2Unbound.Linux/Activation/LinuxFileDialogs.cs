using System.Collections.Immutable;
using System.Runtime.InteropServices;
using CoD2Unbound.Core;

namespace CoD2Unbound.Linux;

internal enum LinuxDialogKind { Folder, Open, Save, ShowFolder, ShowInFolder }

internal sealed record LinuxDialogRequest(LinuxDialogKind Kind, string Parent, string Title,
    ImmutableArray<string> Extensions, string? Name = null, string? Path = null, bool Writable = false)
{
    public override string ToString() => Kind.ToString();
}

/// <summary>One local selection at a time. A dismissed picker returns null. A cancelled operation throws.</summary>
internal sealed class LinuxFileDialogs(string parentWindow = "",
    Func<LinuxDialogRequest, CancellationToken, Task<string?>>? request = null)
{
    internal Task<string?> PickFolderAsync(string title, CancellationToken token = default) =>
        ChooseAsync(new(LinuxDialogKind.Folder, parentWindow, title, []), token);

    internal Task<string?> PickWritableFolderAsync(string title, CancellationToken token = default) =>
        ChooseAsync(new(LinuxDialogKind.Folder, parentWindow, title, [], Writable: true), token);

    internal Task<string?> OpenFileAsync(string title, ImmutableArray<string> extensions, CancellationToken token = default) =>
        ChooseAsync(new(LinuxDialogKind.Open, parentWindow, title, extensions), token);

    internal Task<string?> SaveFileAsync(string title, string suggestedName, CancellationToken token = default)
    {
        if (suggestedName.Contains('/') || suggestedName.Contains('\\') || suggestedName.Any(char.IsControl) ||
            ConfigImportLoader.IsCredentialFile(suggestedName))
            throw new ArgumentException("Choose a single file name.", nameof(suggestedName));
        return ChooseAsync(new(LinuxDialogKind.Save, parentWindow, title, [Path.GetExtension(suggestedName)], suggestedName), token);
    }

    private async Task<string?> ChooseAsync(LinuxDialogRequest dialog, CancellationToken token)
    {
        if (dialog.Kind != LinuxDialogKind.Folder && (dialog.Extensions.IsDefaultOrEmpty ||
            dialog.Extensions.Any(ext => !ext.StartsWith('.') || ext.Length is < 2 or > 16 ||
                !ext[1..].All(c => char.IsAsciiLetterOrDigit(c) || c == '_'))))
            throw new ArgumentException("Specify file extensions such as .cfg or .dm_1.");
        string? uri = await RequestAsync(dialog, token).ConfigureAwait(false);
        if (uri is null)
            return null;
        if (!uri.StartsWith("file:", StringComparison.OrdinalIgnoreCase) || LinuxActivation.FilePath(uri[5..]) is not { } path)
            throw InvalidSelection();
        bool folder = dialog.Kind == LinuxDialogKind.Folder;
        if (folder && path.Length > 1 && path.EndsWith('/'))
            path = path[..^1];
        CheckLocal(path);
        if (folder)
        {
            using var directory = LinuxGameFiles.OpenDirectory(path);
        }
        else
        {
            if (!dialog.Extensions.Contains(Path.GetExtension(path), StringComparer.OrdinalIgnoreCase))
                throw InvalidSelection();
            using var parent = LinuxGameFiles.OpenDirectory(Path.GetDirectoryName(path)!);
            try { using var file = LinuxGameFiles.Open(parent, Path.GetFileName(path)); }
            catch (FileNotFoundException) when (dialog.Kind == LinuxDialogKind.Save) { }
        }
        return path;
    }

    internal Task ShowInFolderAsync(string file, CancellationToken token = default) => ShowAsync(file, false, token);
    internal Task ShowFolderAsync(string folder, CancellationToken token = default) => ShowAsync(folder, true, token);

    private async Task ShowAsync(string path, bool folder, CancellationToken token)
    {
        CheckLocal(path);
        var kind = folder ? LinuxDialogKind.ShowFolder : LinuxDialogKind.ShowInFolder;
        await RequestAsync(new(kind, parentWindow, "", [], Path: path), token).ConfigureAwait(false);
    }

    private static void CheckLocal(string path)
    {
        if (!path.StartsWith('/') || path.Contains('\\') || path.Any(char.IsControl) ||
            path.Split('/').Skip(1).Any(part => part is "" or "." or "..") || ConfigImportLoader.IsCredentialFile(path))
            throw InvalidSelection();
    }

    private static IOException InvalidSelection() => new("Choose a local file or folder of the requested type.");

    private async Task<string?> RequestAsync(LinuxDialogRequest dialog, CancellationToken token)
    {
        token.ThrowIfCancellationRequested();
        string? result = request is not null ? await request(dialog, token).ConfigureAwait(false)
            : await Task.Run(() => Portal.Run(dialog, token), token).ConfigureAwait(false);
        token.ThrowIfCancellationRequested();
        return result;
    }

    // GLib's GDBus client uses a private thread-default context here. No GTK startup, shell,
    // command-line path or process-wide default main loop is needed.
    private static class Portal
    {
        private const string Service = "org.freedesktop.portal.Desktop";
        private const string Desktop = "/org/freedesktop/portal/desktop";
        private const string Request = "org.freedesktop.portal.Request";
        private const string Chooser = "org.freedesktop.portal.FileChooser";
        private const string OpenUri = "org.freedesktop.portal.OpenURI";

        internal static string? Run(LinuxDialogRequest dialog, CancellationToken token)
        {
            try
            {
                nint context = g_main_context_new();
                g_main_context_push_thread_default(context);
                nint cancellable = g_cancellable_new();
                try
                {
                    using var stop = token.Register(() =>
                    {
                        g_cancellable_cancel(cancellable);
                        g_main_context_wakeup(context);
                    });
                    const int session = 2;
                    nint bus = g_bus_get_sync(session, cancellable, 0);
                    if (bus == 0)
                    {
                        token.ThrowIfCancellationRequested();
                        throw Unavailable();
                    }
                    try { return Exchange(dialog, context, bus, cancellable, token); }
                    finally { g_object_unref(bus); }
                }
                finally
                {
                    g_object_unref(cancellable);
                    g_main_context_pop_thread_default(context);
                    g_main_context_unref(context);
                }
            }
            catch (Exception error) when (error is DllNotFoundException or EntryPointNotFoundException)
            {
                throw Unavailable();
            }
        }

        private static IOException Unavailable() => new("The desktop file service is unavailable. Check your desktop portal and try again.");

        private static string? Exchange(LinuxDialogRequest dialog, nint context, nint bus, nint cancellable, CancellationToken token)
        {
            string handle = "cod2_" + Guid.NewGuid().ToString("N");
            string sender = Marshal.PtrToStringUTF8(g_dbus_connection_get_unique_name(bus))!.TrimStart(':').Replace('.', '_');
            string path = $"{Desktop}/request/{sender}/{handle}";
            nint response = 0;
            Signal callback = (_, _, _, _, _, parameters, _) =>
            {
                if (response == 0)
                    response = g_variant_ref(parameters);
            };
            // Subscribe before calling. A desktop may answer before the method reply is delivered.
            uint Subscribe() => g_dbus_connection_signal_subscribe(bus, Service, Request, "Response", path, 0, 0, callback, 0, 0);
            uint subscription = Subscribe();
            bool show = dialog.Kind is LinuxDialogKind.ShowFolder or LinuxDialogKind.ShowInFolder;
            nint descriptors = show ? g_unix_fd_list_new() : 0;
            try
            {
                int index = show ? AddDescriptor(descriptors, dialog) : -1;
                string method = dialog.Kind switch
                {
                    LinuxDialogKind.Save => "SaveFile",
                    LinuxDialogKind.ShowInFolder => "OpenDirectory",
                    _ => "OpenFile"
                };
                nint args = Tuple(Text(dialog.Parent), show ? g_variant_new_handle(index) : Text(dialog.Title), Options(dialog, handle));
                nint reply = Call(bus, Desktop, show ? OpenUri : Chooser, method, args, descriptors, cancellable);
                if (reply == 0)
                {
                    token.ThrowIfCancellationRequested();
                    throw Unavailable();
                }
                try
                {
                    if (Type(reply) != "(o)")
                        throw Unavailable();
                    string actual = Child(reply, 0, StringValue);
                    if (actual != path)
                    {
                        g_dbus_connection_signal_unsubscribe(bus, subscription);
                        path = actual;
                        subscription = Subscribe();
                    }
                }
                finally { g_variant_unref(reply); }

                while (response == 0)
                {
                    token.ThrowIfCancellationRequested();
                    if (g_dbus_connection_is_closed(bus) != 0)
                        throw Unavailable();
                    g_main_context_iteration(context, 1);
                }
                token.ThrowIfCancellationRequested();
                if (Type(response) != "(ua{sv})")
                    throw Unavailable();
                uint status = Child(response, 0, g_variant_get_uint32);
                if (status == 1) return null;
                if (status != 0) throw Unavailable();
                return show ? null : Child(response, 1, Selection);
            }
            finally
            {
                g_dbus_connection_signal_unsubscribe(bus, subscription);
                if (response != 0) g_variant_unref(response);
                if (descriptors != 0) g_object_unref(descriptors);
                if (token.IsCancellationRequested)
                {
                    nint closed = Call(bus, path, Request, "Close", 0, 0, 0);
                    if (closed != 0) g_variant_unref(closed);
                }
                GC.KeepAlive(callback);
            }
        }

        private static int AddDescriptor(nint descriptors, LinuxDialogRequest dialog)
        {
            string path = dialog.Path!;
            using var folder = dialog.Kind == LinuxDialogKind.ShowFolder ? LinuxGameFiles.OpenDirectory(path) : null;
            using var file = folder is null ? LinuxGameFiles.Open(Path.GetDirectoryName(path)!, Path.GetFileName(path)) : null;
            int index = g_unix_fd_list_append(descriptors, (int)(folder ?? file!.SafeFileHandle).DangerousGetHandle(), 0);
            return index < 0 ? throw Unavailable() : index;
        }

        private static nint Call(nint bus, string path, string api, string method, nint args, nint fds, nint cancellable) =>
            g_dbus_connection_call_with_unix_fd_list_sync(bus, Service, path, api, method, args, 0, 0,
                method == "Close" ? 1000 : 10000, fds, 0, cancellable, 0);

        private static string Selection(nint dictionary)
        {
            nint uris = g_variant_lookup_value(dictionary, "uris", 0);
            if (uris == 0)
                throw InvalidSelection();
            try
            {
                if (Type(uris) != "as" || g_variant_n_children(uris) != 1)
                    throw InvalidSelection();
                return Child(uris, 0, StringValue);
            }
            finally { g_variant_unref(uris); }
        }

        private static T Child<T>(nint variant, nuint index, Func<nint, T> read)
        {
            nint child = g_variant_get_child_value(variant, index);
            try { return read(child); }
            finally { g_variant_unref(child); }
        }

        private static string StringValue(nint value) => Marshal.PtrToStringUTF8(g_variant_get_string(value, 0))!;
        private static string Type(nint value) => Marshal.PtrToStringUTF8(g_variant_get_type_string(value))!;
        private static nint Text(string value) => g_variant_new_string(value);
        private static nint Tuple(params nint[] items) => g_variant_new_tuple(items, (nuint)items.Length);
        private static nint VariantArray(params nint[] items) => g_variant_new_array(0, items, (nuint)items.Length);
        private static nint Option(string key, nint value) => g_variant_new_dict_entry(Text(key), g_variant_new_variant(value));

        // Construct variants with the typed, non-variadic ABI. Containers consume floating references.
        private static nint Options(LinuxDialogRequest dialog, string handle)
        {
            var options = new List<nint> { Option("handle_token", Text(handle)) };
            if (dialog.Kind == LinuxDialogKind.Folder)
                options.Add(Option("directory", g_variant_new_boolean(1)));
            if (dialog.Writable)
                options.Add(Option("writable", g_variant_new_boolean(1)));
            if (dialog.Name is not null)
                options.Add(Option("current_name", Text(dialog.Name)));
            if (!dialog.Extensions.IsDefaultOrEmpty)
            {
                string Glob(string ext) => "*" + string.Concat(ext.Select(c => char.IsAsciiLetter(c)
                    ? $"[{char.ToLowerInvariant(c)}{char.ToUpperInvariant(c)}]" : c.ToString()));
                var patterns = dialog.Extensions.Select(ext => Tuple(g_variant_new_uint32(0), Text(Glob(ext)))).ToArray();
                options.Add(Option("filters", VariantArray(Tuple(Text("Supported files"), VariantArray(patterns)))));
            }
            return VariantArray([.. options]);
        }

        private const string Gio = "libgio-2.0.so.0", Glib = "libglib-2.0.so.0";
        [UnmanagedFunctionPointer(CallingConvention.Cdecl)]
        private delegate void Signal(nint connection, nint sender, nint path, nint api, nint member, nint parameters, nint data);
        [DllImport(Gio)] private static extern nint g_bus_get_sync(int busType, nint cancellable, nint error);
        [DllImport(Gio)] private static extern nint g_cancellable_new();
        [DllImport(Gio)] private static extern void g_cancellable_cancel(nint cancellable);
        [DllImport(Gio)] private static extern nint g_dbus_connection_get_unique_name(nint bus);
        [DllImport(Gio)] private static extern int g_dbus_connection_is_closed(nint bus);
        [DllImport(Gio)] private static extern uint g_dbus_connection_signal_subscribe(nint bus, string sender, string api,
            string member, string path, nint arg0, int flags, Signal callback, nint data, nint destroy);
        [DllImport(Gio)] private static extern void g_dbus_connection_signal_unsubscribe(nint bus, uint subscription);
        [DllImport(Gio)] private static extern nint g_dbus_connection_call_with_unix_fd_list_sync(nint bus, string destination,
            string path, string api, string method, nint args, nint replyType, int flags, int timeout, nint fds,
            nint returnedFds, nint cancellable, nint error);
        [DllImport(Gio)] private static extern nint g_unix_fd_list_new();
        [DllImport(Gio)] private static extern int g_unix_fd_list_append(nint list, int fd, nint error);
        [DllImport("libgobject-2.0.so.0")] private static extern void g_object_unref(nint obj);
        [DllImport(Glib)] private static extern nint g_main_context_new();
        [DllImport(Glib)] private static extern void g_main_context_push_thread_default(nint context);
        [DllImport(Glib)] private static extern void g_main_context_pop_thread_default(nint context);
        [DllImport(Glib)] private static extern int g_main_context_iteration(nint context, int mayBlock);
        [DllImport(Glib)] private static extern void g_main_context_wakeup(nint context);
        [DllImport(Glib)] private static extern void g_main_context_unref(nint context);
        [DllImport(Glib)] private static extern nint g_variant_new_string([MarshalAs(UnmanagedType.LPUTF8Str)] string text);
        [DllImport(Glib)] private static extern nint g_variant_new_boolean(int value);
        [DllImport(Glib)] private static extern nint g_variant_new_handle(int index);
        [DllImport(Glib)] private static extern nint g_variant_new_uint32(uint value);
        [DllImport(Glib)] private static extern nint g_variant_new_variant(nint value);
        [DllImport(Glib)] private static extern nint g_variant_new_dict_entry(nint key, nint value);
        [DllImport(Glib)] private static extern nint g_variant_new_tuple(nint[] children, nuint count);
        [DllImport(Glib)] private static extern nint g_variant_new_array(nint type, nint[] children, nuint count);
        [DllImport(Glib)] private static extern nint g_variant_lookup_value(nint dictionary, string key, nint type);
        [DllImport(Glib)] private static extern nint g_variant_get_type_string(nint value);
        [DllImport(Glib)] private static extern nint g_variant_get_child_value(nint value, nuint index);
        [DllImport(Glib)] private static extern nint g_variant_get_string(nint value, nint length);
        [DllImport(Glib)] private static extern uint g_variant_get_uint32(nint value);
        [DllImport(Glib)] private static extern nuint g_variant_n_children(nint value);
        [DllImport(Glib)] private static extern nint g_variant_ref(nint value);
        [DllImport(Glib)] private static extern void g_variant_unref(nint value);
    }
}
