using System.Collections.Concurrent;
using System.Runtime.InteropServices;
using CoD2Unbound.Core;
using CoD2Unbound.Windows.Platform;
using Microsoft.UI.Dispatching;
using Microsoft.UI.Xaml;
using Microsoft.Windows.AppLifecycle;
using Microsoft.Windows.AppNotifications;
using Windows.ApplicationModel.Activation;

namespace CoD2Unbound.Windows;

internal static class Program
{
    [STAThread]
    private static int Main()
    {
        // Older shortcuts and shell activations can start inside the directory Setup replaces.
        Environment.CurrentDirectory = Environment.SystemDirectory;
#if UPDATE_FIXTURES
        if (!WindowsFixtureLaunch.Initialize())
        {
            WindowsFixtureLaunch.ExplainMissingSettings();
            return 2;
        }
#endif
        StartupTrace.Mark("managed entry");
#if UPDATE_FIXTURES
        if (Environment.GetCommandLineArgs().Skip(1).ToArray() is ["--style-parts", .. var options])
        {
            if (options is not ([] or ["light"] or ["dark"]))
                return 2;
            WinRT.ComWrappersSupport.InitializeComWrappers();
            Application.Start(_ => new App(options is ["light"] ? ElementTheme.Light : ElementTheme.Dark));
            return 0;
        }
#endif
        if (Platform.WindowsInstallRecovery.RedirectInterruptedStart())
            return 0;

        WinRT.ComWrappersSupport.InitializeComWrappers();
        var current = AppInstance.GetCurrent();
        var pending = new ConcurrentQueue<LauncherArguments>();
        Action? schedule = null;

        // Subscribe before making the key discoverable, including during XAML startup.
        current.Activated += Redirected;
        try
        {
            string instanceKey = WindowsInstallIdentity.AppId;
#if UPDATE_FIXTURES
            instanceKey += "." + WindowsFixtureLaunch.KeySlot;
#endif
            var owner = AppInstance.FindOrRegisterForKey(instanceKey);
            if (!owner.IsCurrent)
                return Redirect(owner, current.GetActivatedEventArgs());

            using var notifications = new WindowsUpdateNotifications(arguments => Enqueue(new(arguments)));
            var initial = current.GetActivatedEventArgs();

            StartupTrace.Mark("AppLifecycle registration");
            Application.Start(initialization =>
            {
                StartupTrace.Mark("Application.Start callback");
                var dispatcher = DispatcherQueue.GetForCurrentThread();
                SynchronizationContext.SetSynchronizationContext(new DispatcherQueueSynchronizationContext(dispatcher));
                _ = new App(window =>
                {
                    window.UpdateNotifications = notifications;
                    window.ReceiveActivation(ReadArguments(initial), bringForward: initial.Data is AppNotificationActivatedEventArgs);
                    Volatile.Write(ref schedule, () => dispatcher.TryEnqueue(Drain));
                    Drain();

                    void Drain()
                    {
                        while (pending.TryDequeue(out var arguments))
                            window.ReceiveActivation(arguments, bringForward: true);
                    }
                });
            });
            return 0;
        }
        finally { current.Activated -= Redirected; }

        void Redirected(object? sender, AppActivationArguments activation) => Enqueue(ReadArguments(activation));

        void Enqueue(LauncherArguments arguments)
        {
            pending.Enqueue(arguments);
            Volatile.Read(ref schedule)?.Invoke();
        }
    }

    private static int Redirect(AppInstance owner, AppActivationArguments activation)
    {
        _ = AllowSetForegroundWindow(owner.ProcessId);
        Task redirect = Task.Run(async () => await owner.RedirectActivationToAsync(activation));
        // The documented WinUI pattern redirects off the STA while this thread services COM calls.
        var completed = ((IAsyncResult)redirect).AsyncWaitHandle;
        if (CoWaitForMultipleObjects(0, 15_000, 1, [completed.SafeWaitHandle.DangerousGetHandle()], out _) != 0)
            return 1;
        try { redirect.GetAwaiter().GetResult(); }
        catch (COMException) { return 1; }
        return 0;
    }

    private static LauncherArguments ReadArguments(AppActivationArguments activation)
    {
        string[] arguments = ReadActivation(activation);
        var launch = activation.Data is ILaunchActivatedEventArgs
            ? LauncherArguments.FromCommandLine(arguments)
            : new LauncherArguments(arguments);
        if (activation.Data is ILaunchActivatedEventArgs && launch.Activations.Length > 1)
            return launch with { Activations = [""] };
#if UPDATE_FIXTURES
        // The Fixture has its own Windows protocol registrations. The shared
        // activation parser still receives the standard game/setup URI.
        if (launch.Activations is [var link])
            foreach (string scheme in new[] { "cod2", "cod2x", "cod2unbound" })
            {
                string prefix = scheme + "-test://";
                if (link.StartsWith(prefix, StringComparison.OrdinalIgnoreCase))
                    return launch with { Activations = [scheme + "://" + link[prefix.Length..]] };
            }
#endif
        return launch;
    }

    private static string[] ReadActivation(AppActivationArguments activation) => activation.Data switch
    {
        AppNotificationActivatedEventArgs notification => WindowsUpdateNotifications.ReadArguments(notification),
        ILaunchActivatedEventArgs launch => ReadCommandLine(launch.Arguments),
        IFileActivatedEventArgs files => [.. files.Files.Select(file => file.Path)],
        IProtocolActivatedEventArgs protocol => [protocol.Uri.OriginalString],
        _ => []
    };

    private static string[] ReadCommandLine(string commandLine)
    {
        // For an unpackaged Launch, the SDK forwards GetCommandLineW, including argv[0].
        nint argv = CommandLineToArgvW(commandLine, out int count);
        if (argv == 0)
            return [];
        try
        {
            if (count < 2)
                return [];
            var arguments = new string[count - 1];
            for (int i = 1; i < count; i++)
                arguments[i - 1] = Marshal.PtrToStringUni(Marshal.ReadIntPtr(argv, i * IntPtr.Size)) ?? "";
            return arguments is ["----AppNotificationActivated:"] ? [] : arguments;
        }
        finally { _ = LocalFree(argv); }
    }

    [DllImport("shell32.dll", CharSet = CharSet.Unicode, ExactSpelling = true)]
    private static extern nint CommandLineToArgvW(string commandLine, out int count);

    [DllImport("kernel32.dll")]
    private static extern nint LocalFree(nint memory);

    [DllImport("ole32.dll")]
    private static extern int CoWaitForMultipleObjects(uint flags, uint timeout, uint count, nint[] handles, out uint index);

    [DllImport("user32.dll")]
    [return: MarshalAs(UnmanagedType.Bool)]
    private static extern bool AllowSetForegroundWindow(uint processId);
}
