using CoD2Unbound.Windows.Views;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Input;

namespace CoD2Unbound.Windows;

public sealed partial class MainWindow
{
    private SettingsWindow? settingsWindow;
    private Task settingsClosed = Task.CompletedTask;
    private Control? focusBeforeSettings;
    private bool restoreFocusAfterSettings;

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
        focusBeforeSettings = DialogRoot is { } root ? FocusManager.GetFocusedElement(root) as Control : null;
        restoreFocusAfterSettings = false;
        var window = new SettingsWindow(this, session, Root.RequestedTheme, pane);
        settingsWindow = window;
        window.Closed += (_, _) =>
        {
            if (ReferenceEquals(settingsWindow, window))
                settingsWindow = null;
            StartupTrace.Mark("settings window closed");
            restoreFocusAfterSettings = true;
            RestoreFocusAfterSettings();
            settingsClosed = FinishSettingsAsync(window, settingsClosed);
        };
        window.Activate();
    }

    private void OnMainActivated(object sender, WindowActivatedEventArgs args)
    {
        StartupTrace.Mark($"main activation state={args.WindowActivationState}");
        if (args.WindowActivationState == WindowActivationState.Deactivated)
            return;
        RestoreFocusAfterSettings();
        settingsWindow?.Page.RefreshServerDownloads();
        // A file may have been put right meanwhile: an answer about the old one no longer counts.
        if (initialized && session.SetupComplete && !session.ReviewingSetup)
            _ = session.GameFiles.RefreshAsync(session.Setup.DataPath);
    }

    private void RestoreFocusAfterSettings()
    {
        if (!restoreFocusAfterSettings || IsClosing || !CanRestoreMainFocus("settings-close"))
            return;

        restoreFocusAfterSettings = false;
        var target = focusBeforeSettings;
        focusBeforeSettings = null;
        // Restore the keyboard route as soon as the shell is active, independently of Settings saves.
        if (target is not { IsLoaded: true, IsEnabled: true } || target.XamlRoot != DialogRoot ||
            !target.Focus(FocusState.Programmatic))
            FocusPageAction();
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
