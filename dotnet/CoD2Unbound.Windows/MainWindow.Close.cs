using System.Collections.Immutable;
using System.Runtime.InteropServices;
using CoD2Unbound.Core;
using CoD2Unbound.Windows.Platform;
using CoD2Unbound.Windows.Views;
using Microsoft.UI.Dispatching;
using Microsoft.UI.Windowing;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using static CoD2Unbound.Windows.Views.PagePresentation;

namespace CoD2Unbound.Windows;

public sealed partial class MainWindow
{
    private WindowsSessionEnd? sessionEnd;
    private bool windowsSessionEnding;

    private async void OnClosing(AppWindow sender, AppWindowClosingEventArgs args)
    {
        if (flushedForClose || windowsSessionEnding || !loaded)
            return;
        args.Cancel = true;
        if (closing || closeRequested)
            return;

        var settings = settingsWindow;
        var mainRoot = Root.XamlRoot;
        var mainSheet = SheetPresentation.ActiveSheet(mainRoot);
        var settingsSheet = SheetPresentation.ActiveSheet(settings?.DialogRoot);
        StartupTrace.Mark($"launcher close requested busy={busy} settings={settings is not null}");
        if ((!CanDismiss(mainSheet) && KeepCloseModalOpen(this, mainRoot)) ||
            (settings is not null && !CanDismiss(settingsSheet) && KeepCloseModalOpen(settings, settings.DialogRoot)))
            return;
        if (updateRequest is not null && session.Updates.State.Phase == UpdatePhase.Installing)
        {
            OpenSettingsWindow(SettingsPage.UpdatesPane);
            ExplainCloseRefusal("The update is being installed. The launcher will close when Setup is ready.");
            return;
        }

        if (CampaignRunning)
        {
            ExplainCloseRefusal("Close single-player before quitting CoD2 Unbound.");
            return;
        }
        bool queued = busy;
        closeRequested = queued;
        if ((settingsSheet ?? mainSheet) is { } report && CanDismiss(report))
        {
            // The report holds nothing that was typed. Hide resolves it as Cancel so its
            // owning command can unwind before the windows are torn down.
            StartupTrace.Mark($"launcher close dismissing problem report owner={(settingsSheet is null ? "main" : "settings")}");
            report.Hide();
        }
        serversPage?.StopRefresh();
        if (updateRequest is { IsCancellationRequested: false } request)
        {
            StartupTrace.Mark($"launcher close cancelling update phase={session.Updates.State.Phase}");
            request.Cancel();
        }
        if (queued)
        {
            StartupTrace.Mark("launcher close queued behind command");
            return;
        }
        await CompleteCloseAsync();
    }

    private static bool CanDismiss(ContentDialog? sheet) => sheet is ProblemReportDialog or PlayerReportDialog { HasUnsent: false };

    private void ExplainCloseRefusal(string message)
    {
        StartupTrace.Mark("launcher close refused during installer handoff");
        if (settingsWindow is { IsInFront: true } settings)
            settings.Page.ShowCloseNotice(message);
        else
            ShowShellNotice(message, InfoBarSeverity.Informational);
    }

    internal static bool KeepCloseModalOpen(Window owner, XamlRoot? root)
    {
        var hwnd = WinRT.Interop.WindowNative.GetWindowHandle(owner);
        if (!IsWindowEnabled(hwnd))
        {
            const uint enabledPopup = 6;
            _ = SetForegroundWindow(GetWindow(hwnd, enabledPopup));
            StartupTrace.Mark($"close refused for native modal owner={owner.GetType().Name}");
            return true;
        }
        if (SheetPresentation.ActiveSheet(root) is null)
            return false;
        if (owner.AppWindow.Presenter is OverlappedPresenter { State: OverlappedPresenterState.Minimized } presenter)
            presenter.Restore();
        owner.Activate();
        _ = SetForegroundWindow(hwnd);
        StartupTrace.Mark($"close refused for sheet owner={owner.GetType().Name}");
        return true;
    }

    [DllImport("user32.dll")]
    [return: MarshalAs(UnmanagedType.Bool)]
    private static extern bool IsWindowEnabled(nint hwnd);

    [DllImport("user32.dll")]
    private static extern nint GetWindow(nint hwnd, uint command);

    private async Task CompleteCloseAsync()
    {
        closing = true;
        try
        {
            // Let the canceled app-window close finish before a clean close re-enters it.
            await Task.Yield();
            if (updateFinished is { } update)
                await update.Task;
            if (serversPage is { } servers)
                await servers.RefreshSettledAsync();
            if (!flushedForClose && !windowsSessionEnding)
                await ShowProblemAsync(ConfirmCloseAsync);
        }
        finally
        {
            closing = false;
            if (!flushedForClose && !windowsSessionEnding)
                foreach (string[] arguments in TakeLateStarts())
                    ReceiveActivation(arguments, bringForward: true);
        }
    }

    private async Task ConfirmCloseAsync()
    {
        var plan = new LauncherQuit();
        ImmutableArray<GameProcessIdentity> confirmedGames = [];
        if (session.Settings is not null)
            await session.Game.ReconcileAsync();
        while (!windowsSessionEnding)
        {
            var games = session.Game.State.Games;
            var servers = session.Hosting.ActiveNames;
            switch (plan.Next(!games.IsEmpty, !servers.IsEmpty))
            {
                case QuitPrompt.Game:
                    var answer = await AskCloseAsync("Call of Duty 2 is still running",
                        "Closing CoD2 Unbound leaves the game open.", "Close Launcher Only", "Close Both");
                    if (answer == ContentDialogResult.None)
                        return;
                    confirmedGames = games;
                    plan.AnswerGame(answer == ContentDialogResult.Primary ? GameQuitAnswer.LauncherOnly : GameQuitAnswer.Both);
                    break;
                case QuitPrompt.Servers:
                    var prompt = HostedClosePrompt.For(servers);
                    if (await AskCloseAsync(prompt.Title, prompt.Message, prompt.Action) != ContentDialogResult.Primary)
                        return;
                    plan.AnswerServers();
                    break;
                case QuitPrompt.StopGame:
                    if (games.Any(game => !confirmedGames.Contains(game)))
                    {
                        plan.Cancel();
                        break;
                    }
                    foreach (var game in games)
                        if (!await CloseGameAsync(game))
                            return;
                    break;
                case QuitPrompt.StopServers:
                case QuitPrompt.Exit:
                    if (!await CloseSettingsWindowAsync())
                        return;
                    if (session.Settings is { } settings)
                        await settings.FlushAsync();
                    await session.Hosting.ShutdownAsync();
#if UPDATE_FIXTURES
                    // Stands in for hosted servers that take this many milliseconds to stop.
                    if (int.TryParse(Environment.GetEnvironmentVariable("COD2_UNBOUND_TEST_CLOSE_DELAY"), out int delay))
                        await Task.Delay(delay);
#endif
                    await ReleaseClosedPagesAsync();
                    flushedForClose = true;
                    StartupTrace.Mark("launcher close committed");
                    Close();
                    return;
            }
        }
    }

    /// <summary>Pages, sheets and rows that were closed earlier hold objects of the window system until .NET's finalizer
    /// lets them go. Once the last window has closed that system is gone, and letting go then crashes. So the finalizer
    /// does its work now, while this thread still serves it, and nothing is collected on the way out.</summary>
    private static async Task ReleaseClosedPagesAsync()
    {
        const long roomToClose = 32 << 20;
#if UPDATE_FIXTURES
        HeldRelease.Make(DispatcherQueue.GetForCurrentThread());
#endif
        try
        {
            await Task.Run(() =>
            {
                GC.Collect();
                GC.WaitForPendingFinalizers();
                bool quiet = GC.TryStartNoGCRegion(roomToClose);
                // Starting it can collect once more.
                GC.WaitForPendingFinalizers();
                StartupTrace.Mark($"closed pages released quiet={quiet}");
            }).WaitAsync(TimeSpan.FromSeconds(2));
        }
        catch (Exception error) when (error is TimeoutException or InvalidOperationException)
        {
            StartupTrace.Mark($"closed pages not released error={error.GetType().Name}");
        }
    }

#if UPDATE_FIXTURES
    /// Stands in for an object whose letting go takes this many milliseconds, or, with "window", waits for the window's
    /// thread like many objects of the window system.
    private sealed class HeldRelease(int milliseconds, DispatcherQueue? window)
    {
        [System.Runtime.CompilerServices.MethodImpl(System.Runtime.CompilerServices.MethodImplOptions.NoInlining)]
        internal static void Make(DispatcherQueue window)
        {
            string? hold = Environment.GetEnvironmentVariable("COD2_UNBOUND_TEST_HELD_RELEASE");
            if (hold == "window")
                _ = new HeldRelease(0, window);
            else if (int.TryParse(hold, out int time))
                _ = new HeldRelease(time, null);
        }

        ~HeldRelease()
        {
            StartupTrace.Mark($"held release begins milliseconds={milliseconds} window={window is not null}");
            Thread.Sleep(milliseconds);
            if (window is not null)
            {
                // Longer than the launcher waits, so that the window is gone when this asks for its thread.
                Thread.Sleep(3000);
                using var answered = new ManualResetEvent(false);
                window.TryEnqueue(() => answered.Set());
                answered.WaitOne();
            }
            StartupTrace.Mark("held release ends");
        }
    }
#endif

    private async Task<ContentDialogResult> AskCloseAsync(string title, string message, string primary, string secondary = "")
    {
        WindowsRunningGameJoin.RestoreLauncher(WinRT.Interop.WindowNative.GetWindowHandle(this));
        Activate();
        var dialog = new ContentDialog
        {
            XamlRoot = DialogRoot, RequestedTheme = DialogTheme, Title = title, Content = Body(message),
            PrimaryButtonText = primary, SecondaryButtonText = secondary, CloseButtonText = "Cancel",
            DefaultButton = ContentDialogButton.Primary
        }.AsAlert();
        var answer = await ShowShellSheetAsync(dialog);
        // Those starts brought this question forward, and the player chose to close all the same.
        if (answer != ContentDialogResult.None)
            lateStarts.Clear();
        return answer;
    }

    private void EndWindowsSession()
    {
        windowsSessionEnding = true;
        closeRequested = false;
        using var deadline = new CancellationTokenSource(TimeSpan.FromSeconds(2));
        // Windows can end the session as soon as this callback returns. Give owned servers
        // and local settings a bounded opportunity to finish without opening any dialog.
        var token = deadline.Token;
        var settings = session.Settings;
        try
        {
            Task.Run(() => Task.WhenAll(session.Hosting.ShutdownForSessionEndAsync(token),
                settings?.FlushAsync(token) ?? Task.CompletedTask), token).WaitAsync(token).GetAwaiter().GetResult();
        }
        catch (Exception error) when (error is OperationCanceledException or IOException or UnauthorizedAccessException
            or System.Runtime.InteropServices.COMException or System.ComponentModel.Win32Exception) { }
    }
}
