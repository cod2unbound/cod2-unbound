using System.Runtime.InteropServices;
using CoD2Unbound.Core;

namespace CoD2Unbound.Linux;

internal sealed partial class Window
{
    [DllImport("libgtk-3.so.0")] private static extern nint gtk_spinner_new();
    [DllImport("libgtk-3.so.0")] private static extern void gtk_spinner_start(nint spinner);

    private Cod2xMenuSession? menus;

    private nint Cod2xMenus()
    {
        string game = app.Setup.DataPath;
        if (menus is null || menus.Game != game)
        {
            menus?.Cancel();
            menus = new(new LinuxCod2xStorage(app.Home, game), game, launcher.Hosting.LoopbackOnly);
            _ = FinishMenusAsync(menus, Cod2xMenuAction.Check);
        }
        var state = menus;
        var title = Row(Icon("layout-grid"), Text(Cod2xMenuSession.Title));
        bool enabled = !launcher.Game.Running;
        nint actions;
        if (state.Busy)
        {
            nint progress = gtk_spinner_new();
            gtk_spinner_start(progress);
            RecordingAccessible(progress, state.Message ?? "Checking…");
            actions = state.CanCancel ? Row(title, Space(), progress, Button("Cancel", () =>
            {
                state.Cancel();
                return Task.CompletedTask;
            })) : Row(title, Space(), progress);
        }
        else if (state.Installed)
            actions = Row(title, Space(), Text("Installed", "success"),
                Button("Remove", () => StartAsync(Cod2xMenuAction.Remove), enabled: enabled));
        else
            actions = Row(title, Space(),
                Button(Cod2xMenuSession.Copy, () => StartAsync(Cod2xMenuAction.Copy), enabled: enabled),
                Button("Download", () => StartAsync(Cod2xMenuAction.Download), enabled: enabled && !launcher.Hosting.LoopbackOnly));
        return Card(actions, Text(state.Detail, "muted"));

        async Task StartAsync(Cod2xMenuAction action)
        {
            string? folder = null;
            if (action == Cod2xMenuAction.Copy)
            {
                folder = await dialogs.PickFolderAsync("Choose a Windows game folder with CoD2x");
                if (folder == null) return;
            }
            // Let GTK return to its event loop so that Cancel stays usable.
            if (!closed && !launcher.Game.Running && state == menus && !state.Busy)
                _ = FinishMenusAsync(state, action, folder);
        }
    }

    private async Task FinishMenusAsync(Cod2xMenuSession state, Cod2xMenuAction action, string? folder = null)
    {
        await state.RunAsync(action, folder);
        if (!closed && menus == state && launcher.Desktop.Page == LinuxPage.Settings && app.Settings.LastSettingsPane == 2)
            Invalidate();
    }
}
