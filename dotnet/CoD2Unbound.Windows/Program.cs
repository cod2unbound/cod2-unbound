using System.Collections.Concurrent;
using System.ComponentModel;
using System.Diagnostics;
using System.Runtime.InteropServices;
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
        // Before anything of the launcher starts: the uninstaller waits for this and there is no window.
        if (WindowsUninstall.Run([.. Environment.GetCommandLineArgs().Skip(1)]) is { } uninstall)
            return uninstall;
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
        var pending = new ConcurrentQueue<string[]>();
        Action? schedule = null;
        // Held to the end: the finalizer must not get what belongs to the window system after that has shut down.
        App? app = null;
        MainWindow? lastWindow = null;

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

            using var notifications = new WindowsUpdateNotifications(Enqueue);
            var initial = current.GetActivatedEventArgs();

            StartupTrace.Mark("AppLifecycle registration");
            WindowsRecycleBin.NoteSettings();
            bool gone = false;
            Application.Start(initialization =>
            {
                StartupTrace.Mark("Application.Start callback");
                var dispatcher = DispatcherQueue.GetForCurrentThread();
                SynchronizationContext.SetSynchronizationContext(new DispatcherQueueSynchronizationContext(dispatcher));
                app = new App(window =>
                {
                    lastWindow = window;
                    window.UpdateNotifications = notifications;
                    window.Closed += (_, _) =>
                    {
                        // The process can outlive its window. While it holds the key, a new start is handed to it
                        // and shows nothing.
                        try
                        {
                            current.UnregisterKey();
                            StartupTrace.Mark("AppLifecycle key released");
                        }
                        // Whatever Windows answers, what follows has to run: the late starts, and the end itself.
                        catch (Exception error) { StartupTrace.Mark($"AppLifecycle key kept hr=0x{error.HResult:X8}"); }
                        // Settings are saved and hosted servers have stopped by now. A start that came too late for
                        // this window gets a new launcher.
                        gone = true;
                        Volatile.Write(ref schedule, () => OpenAgain(window));
                        OpenAgain(window);
                        EndWithoutWaiting();
                    };
                    window.ReceiveActivation(ReadArguments(initial), bringForward: initial.Data is AppNotificationActivatedEventArgs);
                    Volatile.Write(ref schedule, () => dispatcher.TryEnqueue(Drain));
                    Drain();

                    void Drain()
                    {
                        while (!gone && pending.TryDequeue(out var arguments))
                            window.ReceiveActivation(arguments, bringForward: true);
                    }
                });
            });
            return 0;
        }
        finally
        {
            current.Activated -= Redirected;
            GC.KeepAlive(app);
            GC.KeepAlive(lastWindow);
        }

        void OpenAgain(MainWindow closed)
        {
            lock (pending)
            {
                List<string[]> starts = [.. closed.TakeLateStarts()];
                while (pending.TryDequeue(out var arguments))
                    starts.Add(arguments);
                if (starts.Count == 0 || closed.StaysClosed)
                    return;
                string?[] inputs = [.. starts.SelectMany(arguments => arguments).Distinct(StringComparer.Ordinal)];
                StartupTrace.Mark($"new launcher for starts during close count={starts.Count} inputs={inputs.Length}");
                // A launcher reads one input. The first process takes the key and the others hand theirs to it.
                foreach (string? input in inputs.Length == 0 ? [null] : inputs)
                {
                    var start = new ProcessStartInfo(Environment.ProcessPath!) { UseShellExecute = true };
                    if (input is not null)
                        start.ArgumentList.Add(input);
                    try { using var process = Process.Start(start); }
                    catch (Win32Exception error) { StartupTrace.Mark($"new launcher not started error={error.NativeErrorCode}"); }
                }
            }
        }

        void Redirected(object? sender, AppActivationArguments activation) => Enqueue(ReadArguments(activation));

        void Enqueue(string[] arguments)
        {
            pending.Enqueue(arguments);
            Volatile.Read(ref schedule)?.Invoke();
        }
    }

    /// <summary>At the end .NET waits, without a limit, for the object its finalizer is letting go. One that needs the
    /// thread of the closed window never gets it, and the program stayed for good, unseen; Setup, which waits for its end,
    /// gave the update up. Everything is saved and Setup is running when the window has closed, so the program ends
    /// itself if that takes too long.</summary>
    private static void EndWithoutWaiting() => new Thread(() =>
    {
        Thread.Sleep(5000);
        StartupTrace.Mark("ended without waiting for .NET");
        _ = TerminateProcess(-1, 0);
    }) { IsBackground = true }.Start();

    private static int Redirect(AppInstance owner, AppActivationArguments activation)
    {
        _ = AllowSetForegroundWindow(owner.ProcessId);
        Task redirect = Task.Run(async () => await owner.RedirectActivationToAsync(activation));
        // The documented WinUI pattern redirects off the STA while this thread services COM calls.
        var completed = ((IAsyncResult)redirect).AsyncWaitHandle;
        if (CoWaitForMultipleObjects(0, 15_000, 1, [completed.SafeWaitHandle.DangerousGetHandle()], out _) != 0)
            return 1;
        try { redirect.GetAwaiter().GetResult(); }
        catch (Exception error) when (error is COMException or IOException or UnauthorizedAccessException) { return 1; }
        return 0;
    }

    private static string[] ReadArguments(AppActivationArguments activation)
    {
        string[] arguments = ReadActivation(activation);
#if UPDATE_FIXTURES
        // The Fixture has its own Windows protocol registrations. The shared
        // activation parser still receives the standard game/setup URI.
        if (arguments is [var link])
            foreach (string scheme in new[] { "cod2", "cod2x", "cod2unbound" })
            {
                string prefix = scheme + "-test://";
                if (link.StartsWith(prefix, StringComparison.OrdinalIgnoreCase))
                    return [scheme + "://" + link[prefix.Length..]];
            }
#endif
        return arguments;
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
            return WindowsCommandLineActivation.ReadArguments(count,
                index => Marshal.PtrToStringUni(Marshal.ReadIntPtr(argv, index * IntPtr.Size)) ?? "");
        }
        finally { _ = LocalFree(argv); }
    }

    [DllImport("shell32.dll", CharSet = CharSet.Unicode, ExactSpelling = true)]
    private static extern nint CommandLineToArgvW(string commandLine, out int count);

    [DllImport("kernel32.dll")]
    private static extern nint LocalFree(nint memory);

    // -1 is this process.
    [DllImport("kernel32.dll")]
    [return: MarshalAs(UnmanagedType.Bool)]
    private static extern bool TerminateProcess(nint process, uint exitCode);

    [DllImport("ole32.dll")]
    private static extern int CoWaitForMultipleObjects(uint flags, uint timeout, uint count, nint[] handles, out uint index);

    [DllImport("user32.dll")]
    [return: MarshalAs(UnmanagedType.Bool)]
    private static extern bool AllowSetForegroundWindow(uint processId);
}
