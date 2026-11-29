using CoD2Unbound.Windows.Views;

namespace CoD2Unbound.Windows;

public sealed partial class MainWindow
{
    private SettingsWindow? settingsWindow;
    private Task settingsClosed = Task.CompletedTask;

    /// Opens the one Settings window, or brings it forward on the given pane (a pane's visible name).
    internal void OpenSettingsWindow(string? pane)
    {
        if (closing || flushedForClose || !initialized || session.ReviewingSetup)
            return;
        CloseJumpTo(restoreFocus: false);
        if (settingsWindow is { } open)
        {
            if (!open.AppWindow.IsVisible)
                open.AppWindow.Show();
            open.Show(pane);
            return;
        }
        var window = new SettingsWindow(this, session, Root.RequestedTheme, pane);
        settingsWindow = window;
        window.Closed += (_, _) =>
        {
            if (ReferenceEquals(settingsWindow, window))
                settingsWindow = null;
            settingsClosed = FinishSettingsAsync(window, settingsClosed);
        };
        window.Activate();
    }

    private async Task FinishSettingsAsync(SettingsWindow window, Task earlier)
    {
        await earlier;
        // Every change saves itself; closing the window writes anything still waiting, as the Mac does.
        StartupTrace.Mark("settings close settling saves");
        await window.Page.SettledAsync();
        if (session.Settings is { } settings)
            await ShowProblemAsync(() => settings.FlushAsync());
        StartupTrace.Mark("settings close settled");
    }

    /// The launcher closes its Settings window, and waits for its saves, before it closes itself.
    private async Task<bool> CloseSettingsWindowAsync()
    {
        if (settingsWindow is { } window)
        {
            if (KeepCloseModalOpen(window, window.DialogRoot))
                return false;
            window.Close();
        }
        await settingsClosed;
        return true;
    }

    internal Task OpenSettingsPaneAsync(string pane)
    {
        OpenSettingsWindow(pane);
        return Task.CompletedTask;
    }

    internal Task OpenConfigsFromSettingsAsync() => RequestNavigationAsync(() =>
    {
        StartupTrace.Mark("main activation requested reason=settings-configs");
        BringMainWindowForward();
        return NavigateAsync(LauncherPlace.Configs);
    });
}
