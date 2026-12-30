using CoD2Unbound.Core;
using System.Net.NetworkInformation;
using static Gtk;

namespace CoD2Unbound.Linux;

internal sealed partial class Window
{
    static int Main(string[] args)
    {
        bool initialized = false;
        try
        {
            if (LinuxDisplays.TryRunProbe(args)) return 0;
            SetIdentity();
            if (gtk_init_check(0, 0) == 0)
            {
                Console.Error.WriteLine("Open CoD2 Unbound from a graphical desktop.");
                return 1;
            }
            initialized = true;
            // gtk_init derives a capitalized default class from the process name.
            gdk_set_program_class(DesktopId);
            gtk_window_set_default_icon_from_file(Path.Combine(AppContext.BaseDirectory, "Assets", "mark-372.png"), 0);
            return Run(args);
        }
        catch (Exception error)
        {
            // Neither invocation arguments nor raw filesystem errors belong in logs.
            const string message = "CoD2 Unbound couldn’t start. Check that the installation is complete and your settings folder is writable.";
            Console.Error.WriteLine($"{message} ({error.GetType().Name})");
            if (initialized)
            {
                var dialog = gtk_dialog_new();
                gtk_window_set_title(dialog, "CoD2 Unbound");
                gtk_container_add(gtk_dialog_get_content_area(dialog), gtk_label_new(message));
                gtk_dialog_add_button(dialog, "Close", -7);
                gtk_widget_show_all(dialog);
                gtk_dialog_run(dialog);
                gtk_widget_destroy(dialog);
            }
            return 1;
        }
    }

    static int Run(string[] args)
    {
        var ui = new GtkContext();
        Window? window = null;
        var owner = LinuxInstance.StartAsync(args, request => ui.Post(_ =>
        {
            if (window is null || window.closed) return;
            window.launcher.Desktop.Receive(request);
            window.Invalidate();
        }, null)).GetAwaiter().GetResult();
        if (owner is null) return 0;
        LinuxLauncher? launcher = null;
        try
        {
            string root = AppContext.BaseDirectory;
            var paths = LinuxFolders.FromEnvironment();
            var storage = new LinuxPrivateStore(paths.Config);
            var app = new LinuxLauncherSession(paths, root, LinuxInstallation.Binaries(root),
                storage, action => ui.Post(_ => action(), null));
            bool isolated = NetworkInterface.GetAllNetworkInterfaces().All(
                network => network.NetworkInterfaceType == NetworkInterfaceType.Loopback);
            var version = typeof(Window).Assembly.GetName().Version!.ToString(3);
            launcher = LinuxLauncher.OpenAsync(app, version, LinuxInstallation.UpdatePolicy(root),
                storage.HasStoredKey, isolated).GetAwaiter().GetResult();
            var panels = LinuxDisplays.ReadAsync().GetAwaiter().GetResult();
            SynchronizationContext.SetSynchronizationContext(ui);
            window = new Window(launcher, ui, panels);
            if (owner.Initial is { } initial) launcher.Desktop.Receive(initial);
            window.Invalidate();
            gtk_main();
            return 0;
        }
        finally
        {
            SynchronizationContext.SetSynchronizationContext(null);
            window?.ReleaseTheme();
            if (window != null)
                foreach (var drawing in window.drawings.Values) g_object_unref(drawing);
            owner.DisposeAsync().AsTask().GetAwaiter().GetResult();
            launcher?.DisposeAsync().AsTask().GetAwaiter().GetResult();
        }
    }
}
