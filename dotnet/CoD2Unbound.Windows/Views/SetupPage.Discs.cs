using CoD2Unbound.Core;
using CoD2Unbound.Windows.Platform;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;

namespace CoD2Unbound.Windows.Views;

public sealed partial class SetupPage
{
    private DiscInstall? discPlan;
    private string[] discSources = [];
    private string? saveDiscsTo;

    private void LeaveDiscs()
    {
        discPlan = null;
        discSources = [];
        saveDiscsTo = null;
    }

    private async void AddDisc(object sender, RoutedEventArgs args) => await shell.RunAsync(async () =>
    {
        if (await shell.PickFolderAsync() is not { } folder)
            return;
        StopSteamWatch();
        string[] sources = [.. discSources, folder];
        discPlan = await Task.Run(() => WindowsLauncherSession.ReadDiscs(sources));
        discSources = sources;
        focusPending = true;
        await RefreshAsync();
    });

    private void RenderDiscs(DiscInstall plan)
    {
        SetupTitle.Text = "Install from discs";
        SetupDescription.Text = "Choose your DVD or add the folders from your CDs. Setup copies only game archives.";
        string[] missing = plan.Missing;
        string detail = missing switch
        {
            [] => plan.Size,
            ["iw_15.iwd"] => "Add the version 1.3 folder with iw_15.iwd.",
            _ => "Add another disc or a folder from your copy."
        };
        var add = Action("Add Disc…", AddDisc);
        var choose = Action("Choose Folder…", async (_, _) => await shell.RunAsync(async () =>
        {
            if (await shell.PickFolderAsync() is { } path)
                saveDiscsTo = path;
            await RefreshAsync();
        }));
        var cancel = Action("Cancel", async (_, _) =>
        {
            LeaveDiscs();
            await RefreshAsync();
        });
        var install = Action("Install", async (_, _) => await shell.RunAsync(async () =>
        {
            if (saveDiscsTo is not { } parent)
                return;
            string game = await Task.Run(() => session.InstallDiscs(plan, parent));
            LeaveDiscs();
            await ChooseDataAsync(game);
        }));
        install.IsEnabled = missing.Length == 0 && saveDiscsTo is not null;
        focusTarget = missing.Length != 0 ? add : install.IsEnabled ? install : choose;
        var actions = new StackPanel { Orientation = Orientation.Horizontal, Spacing = 8,
            HorizontalAlignment = HorizontalAlignment.Right, Children = { cancel, install } };
        StepContent.Children.Add(GlassPanel(6, 12, Group(
            Row("folder", $"{16 - missing.Length} of 16 game archives found", detail, add),
            Row("folder", "Save to", saveDiscsTo ?? "Choose a folder for the new copy.", choose)), actions));
    }
}
