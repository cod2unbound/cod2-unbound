using CoD2Unbound.Core;
using CoD2Unbound.Windows.Platform;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using static CoD2Unbound.Windows.Views.PagePresentation;

namespace CoD2Unbound.Windows.Views;

public sealed partial class SettingsPage
{
    private Cod2xMenuSession? menus;

    private void Cod2xMenus()
    {
        string game = session.Setup.DataPath;
        if (menus is null || menus.Game != game)
        {
            menus?.Cancel();
            menus = new(new WindowsCod2xStorage(session.HomePath, game), game, session.Hosting.LoopbackOnly);
            _ = FinishMenusAsync(menus, Cod2xMenuAction.Check);
        }
        var state = menus;
        FrameworkElement actions;
        if (state.Busy)
        {
            var progress = new ProgressRing { Width = 22, Height = 22, IsActive = true };
            Microsoft.UI.Xaml.Automation.AutomationProperties.SetName(progress, state.Message ?? "Checking…");
            actions = state.CanCancel ? Buttons(progress, Action("Cancel", () =>
            {
                state.Cancel();
                return Task.CompletedTask;
            }, exclusive: false)) : progress;
        }
        else if (state.Installed)
        {
            var remove = Action("Remove", () => StartAsync(Cod2xMenuAction.Remove));
            remove.IsEnabled = !session.ClientIsRunning;
            actions = Buttons(SettingStatus("Installed", true), remove);
        }
        else
        {
            var copy = Action(Cod2xMenuSession.Copy, () => StartAsync(Cod2xMenuAction.Copy));
            var download = Action("Download", () => StartAsync(Cod2xMenuAction.Download));
            copy.IsEnabled = !session.ClientIsRunning;
            download.IsEnabled = copy.IsEnabled && !session.Hosting.LoopbackOnly;
            actions = Buttons(copy, download);
        }
        Row(Cod2xMenuSession.Title, state.Detail, actions, SystemIcon("SystemGridView", 14));

        async Task StartAsync(Cod2xMenuAction action)
        {
            string? folder = null;
            if (action == Cod2xMenuAction.Copy)
            {
                folder = await shell.PickFolderAsync("Choose a Windows game folder with CoD2x", owner: windowId);
                if (folder == null) return;
            }
            if (detached || session.ClientIsRunning || state != menus || state.Busy) return;
            _ = FinishMenusAsync(state, action, folder);
            Render();
        }
    }

    private async Task FinishMenusAsync(Cod2xMenuSession state, Cod2xMenuAction action, string? folder = null)
    {
        await state.RunAsync(action, folder);
        if (!detached && menus == state && lastPane == 2)
            DispatcherQueue.TryEnqueue(Render);
    }
}
