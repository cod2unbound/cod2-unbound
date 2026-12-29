/* A synthetic desktop for portal.sh. Only the private test bus owns this name. */
#include <gio/gio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define DESKTOP "/org/freedesktop/portal/desktop"
#define SERVICE "org.freedesktop.portal.Desktop"
#define REQUEST "org.freedesktop.portal.Request"
#define IN(t) "<arg type='" t "' direction='in'/>"
#define METHOD(name, arg) "<method name='" name "'>" IN("s") IN(arg) IN("a{sv}") "<arg type='o' direction='out'/></method>"
static const char xml[] =
    "<node><interface name='org.freedesktop.portal.FileChooser'>"
    METHOD("OpenFile", "s") METHOD("SaveFile", "s") "</interface>"
    "<interface name='org.freedesktop.portal.OpenURI'>"
    METHOD("OpenFile", "h") METHOD("OpenDirectory", "h") "</interface>"
    "<interface name='" REQUEST "'><method name='Close'/></interface></node>";

static GMainLoop *loop;
static GDBusNodeInfo *node;
static const GDBusInterfaceVTable methods;
static unsigned seen;

static void marker(const char *name)
{
    g_autofree char *path = g_build_filename(g_getenv("HOME"), name, NULL);
    g_assert_true(g_file_set_contents(path, "ok", 2, NULL));
}

static void call(GDBusConnection *bus, const char *sender, const char *path, const char *api, const char *method,
                 GVariant *args, GDBusMethodInvocation *invocation, gpointer unused)
{
    (void)unused;
    if (g_str_equal(api, REQUEST)) {
        g_assert_cmpstr(method, ==, "Close");
        g_assert_true(g_str_has_prefix(path, DESKTOP "/request/"));
        g_assert_cmpuint(seen, ==, 63);
        marker("closed");
        g_dbus_method_invocation_return_value(invocation, NULL);
        g_dbus_connection_flush_sync(bus, NULL, NULL);
        g_main_loop_quit(loop);
        return;
    }

    const char *parent, *title = NULL, *token;
    g_autoptr(GVariant) options = NULL;
    int index = -1;
    if (g_str_equal(api, "org.freedesktop.portal.OpenURI"))
        g_variant_get(args, "(&sh@a{sv})", &parent, &index, &options);
    else
        g_variant_get(args, "(&s&s@a{sv})", &parent, &title, &options);
    g_assert_cmpstr(parent, ==, "x11:123");
    g_assert_true(g_variant_lookup(options, "handle_token", "&s", &token));
    g_autofree char *id = g_strdelimit(g_strdup(sender + 1), ".", '_');
    g_autofree char *handle = g_strdup_printf(DESKTOP "/request/%s/%s", id, token);
    g_autofree char *folder = g_build_filename(g_getenv("HOME"), "Folder", NULL);
    g_autofree char *file = g_build_filename(folder, "100%2B + #1.CFG", NULL);
    g_autofree char *save = g_build_filename(folder, "fixture.zip", NULL);
    const char *selection = NULL;
    unsigned status = 0;
    if (!title) {
        gboolean reveal = g_str_equal(method, "OpenDirectory");
        GUnixFDList *fds = g_dbus_message_get_unix_fd_list(g_dbus_method_invocation_get_message(invocation));
        g_assert_cmpint(g_unix_fd_list_get_length(fds), ==, 1);
        int fd = g_unix_fd_list_get(fds, index, NULL);
        struct stat got, wanted;
        g_assert_cmpint(fstat(fd, &got), ==, 0);
        g_assert_cmpint(stat(reveal ? file : folder, &wanted), ==, 0);
        g_assert_true(got.st_dev == wanted.st_dev && got.st_ino == wanted.st_ino);
        close(fd);
        seen |= reveal ? 16 : 8;
    } else if (g_str_equal(title, "Cancel")) {
        g_assert_true(g_dbus_connection_register_object(bus, handle, node->interfaces[2], &methods, NULL, NULL, NULL));
        g_dbus_method_invocation_return_value(invocation, g_variant_new("(o)", handle));
        g_dbus_connection_flush_sync(bus, NULL, NULL);
        marker("waiting");
        return; /* No signal. The client must send Close on precisely this request. */
    } else if (g_str_equal(title, "Dismiss")) {
        status = 1;
        seen |= 32;
    } else if (g_str_equal(title, "Folder")) {
        gboolean directory = FALSE;
        g_assert_true(g_variant_lookup(options, "directory", "b", &directory) && directory);
        selection = folder;
        seen |= 1;
    } else {
        g_autoptr(GVariant) filters = g_variant_lookup_value(options, "filters", G_VARIANT_TYPE("a(sa(us))"));
        g_assert_nonnull(filters);
        if (g_str_equal(method, "SaveFile")) {
            const char *name;
            g_assert_true(g_variant_lookup(options, "current_name", "&s", &name));
            g_assert_cmpstr(name, ==, "fixture.zip");
            selection = save;
            seen |= 4;
        } else {
            g_assert_cmpstr(title, ==, "Config");
            selection = file;
            seen |= 2;
        }
    }

    GVariantBuilder results;
    g_variant_builder_init(&results, G_VARIANT_TYPE_VARDICT);
    if (selection) {
        g_autofree char *uri = g_filename_to_uri(selection, NULL, NULL);
        g_variant_builder_add(&results, "{sv}", "uris", g_variant_new_strv((const char *[]){uri}, 1));
    }
    /* Deliberately send the signal before the method reply to exercise the subscription race. */
    g_assert_true(g_dbus_connection_emit_signal(bus, sender, handle, REQUEST, "Response",
                                                g_variant_new("(ua{sv})", status, &results), NULL));
    g_dbus_method_invocation_return_value(invocation, g_variant_new("(o)", handle));
}

static const GDBusInterfaceVTable methods = { .method_call = call };

int main(void)
{
    const char *home = g_getenv("HOME"), *address = g_getenv("DBUS_SESSION_BUS_ADDRESS");
    if (!home || !address || !g_str_has_prefix(home, "/tmp/cod2-portal."))
        return 2;
    g_autofree char *local = g_strdup_printf("unix:path=%s/bus", home);
    if (!g_str_has_prefix(address, local) || strchr(address, ';') ||
        (address[strlen(local)] && address[strlen(local)] != ','))
        return 2;
    g_autoptr(GDBusConnection) bus = g_bus_get_sync(G_BUS_TYPE_SESSION, NULL, NULL);
    g_assert_nonnull(bus);
    node = g_dbus_node_info_new_for_xml(xml, NULL);
    g_assert_nonnull(node);
    for (int i = 0; i < 2; ++i)
        g_assert_true(g_dbus_connection_register_object(bus, DESKTOP, node->interfaces[i], &methods, NULL, NULL, NULL));
    g_autoptr(GVariant) reply = g_dbus_connection_call_sync(bus, "org.freedesktop.DBus", "/org/freedesktop/DBus",
        "org.freedesktop.DBus", "RequestName", g_variant_new("(su)", SERVICE, 4u), G_VARIANT_TYPE("(u)"), 0, 5000, NULL, NULL);
    g_assert_nonnull(reply);
    guint result;
    g_variant_get(reply, "(u)", &result);
    g_assert_cmpuint(result, ==, 1);
    loop = g_main_loop_new(NULL, FALSE);
    marker("ready");
    g_main_loop_run(loop);
    g_main_loop_unref(loop);
    g_dbus_node_info_unref(node);
    return 0;
}
