using CoD2Unbound.Core;
using CoD2Unbound.Windows.Platform;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;

namespace CoD2Unbound.Windows.Views;

public sealed partial class SetupPage
{
    private DiscInstall? discPlan;
    private DiscSelection discs = new();
    private string? saveDiscsTo;

    private void LeaveDiscs()
    {
        discPlan = null;
        discs.Dispose();
        discs = new();
        saveDiscsTo = null;
    }

    private async void AddDisc(object sender, RoutedEventArgs args) => await shell.RunAsync(async () =>
    {
        if (await shell.PickFolderAsync("Choose your DVD, a CD or a folder copied from a disc.") is not { } folder)
            return;
        StopSteamWatch();
        string previous = SetupDescription.Text;
        SetupDescription.Text = "Keep the disc in the drive until Setup finishes reading it.";
        try { discPlan = await Task.Run(() => WindowsLauncherSession.ReadDisc(discs, folder)); }
        catch
        {
            SetupDescription.Text = discs.CanEject ? "Check the disc and try again." : previous;
            throw;
        }
        focusPending = true;
        await RefreshAsync();
    });

    private void RenderDiscs(DiscInstall plan)
    {
        SetupTitle.Text = "Install from discs";
        SetupDescription.Text = discs.CanEject
            ? "You can eject this disc now. Setup keeps a temporary copy until you install or cancel."
            : "Choose your DVD or add your CDs one at a time. You can also use folders copied from the discs.";
        string[] missing = plan.Missing;
        string detail = missing switch
        {
            [] => plan.Size,
            ["iw_15.iwd"] when !plan.NeedsVolume => "Add the version 1.3 folder with iw_15.iwd.",
            _ => "Add another disc or a folder from your copy."
        };
        var add = Action("Add Disc…", AddDisc);
        var choose = Action("Choose Folder…", async (_, _) => await shell.RunAsync(async () =>
        {
            if (await shell.PickFolderAsync() is { } path)
                saveDiscsTo = path;
            await RefreshAsync();
        }));
        var cancel = Action("Cancel", async (_, _) => await shell.RunAsync(async () =>
        {
            LeaveDiscs();
            await RefreshAsync();
        }));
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
