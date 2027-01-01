using System.Collections.Immutable;
using CoD2Unbound.Core;
using CoD2Unbound.Windows.Views;
using Microsoft.UI.Xaml.Automation;
using Microsoft.UI.Xaml.Controls;
using static CoD2Unbound.Windows.Views.PagePresentation;

namespace CoD2Unbound.Windows;

/// Installing an update while servers you host run (the Mac's requestUpdateInstallation): the button titles, the
/// question and the stop-then-install order all come from the core's UpdateInstallAction.
public sealed partial class MainWindow
{
    private string? installActionShown;

    /// What installing would do now: the game, the hosted servers in their saved order, and the offer.
    internal UpdateInstallAction CurrentInstallAction()
    {
        var (activity, servers) = ObserveInstall();
        return session.Updates.GetInstallAction(activity, servers);
    }

    private (LauncherActivity Activity, ImmutableArray<UpdateHostedServer> Servers) ObserveInstall() =>
        UpdateFixture.Observe(CampaignRunning ? session.UpdateInstaller.Observe() with { GameRunning = true }
            : session.UpdateInstaller.Observe(), session.Hosting.UpdateServers);

    /// On an install click: a fresh action, and its question when servers run. Null when the player chose Cancel
    /// or nothing can be installed now. The positive answer keeps the action taken before the question.
    private async Task<UpdateInstallAction?> ConfirmInstallAsync()
    {
        var action = CurrentInstallAction();
        if (action.Confirmation is not { } question)
            return action.CanInstall ? action : null;
        var dialog = new ContentDialog
        {
            XamlRoot = DialogRoot, RequestedTheme = DialogTheme, Title = question.Title, Content = Body(question.Message),
            PrimaryButtonText = question.ActionTitle, CloseButtonText = question.CancelTitle,
            DefaultButton = ContentDialogButton.Close
        }.AsAlert(destructive: true);
        AutomationProperties.SetAutomationId(dialog, "UpdateStopServersQuestion");
        dialog.Opened += (_, _) => StartupTrace.Mark($"update question shown servers={action.Servers.Length}");
        return await ShowShellSheetAsync(dialog) == ContentDialogResult.Primary ? action : null;
    }

    /// Re-renders the update card and Home's pill when the button title, its availability or the listed servers
    /// change (a game or a server started or stopped, a player joined), as the Mac's views follow the model.
    private void RefreshInstallAction()
    {
        var action = CurrentInstallAction();
        string shown = string.Join("\n", new[] { action.SettingsButtonTitle, action.CanInstall ? "1" : "0" }
            .Concat(action.Servers.Select(server => server.Summary)));
        if (shown == installActionShown)
            return;
        installActionShown = shown;
        RefreshUpdateViews(session.Updates.State, force: true);
    }

    /// Home's Install Update: the question on Home when servers run, then the install from Settings › Updates.
    internal async Task InstallOfferedUpdateAsync()
    {
        if (session.Updates.State.Offer is null || updateRequest is not null)
            return;
        if (await ConfirmInstallAsync() is not { } action)
            return;
        await NavigateAsync(LauncherPlace.UpdateSettings);
        await RunUpdateAsync(install: true, action);
    }

    private async Task<LauncherUpdateState> InstallAsync(UpdateInstallAction action, CancellationToken token)
    {
        // The next opening says which of them are still stopped (Home's "Updated to …" line).
        session.NoteServersStoppedForUpdate(action.Servers.Select(server => server.Id));
        var result = await session.Updates.InstallAsync(UpdateFixture.Adapter(session.UpdateInstaller), action, ObserveInstall,
            UpdateFixture.StopServer(session.Hosting.StopAsync), token);
        if (result.Phase != UpdatePhase.Installing)
            await session.KeepUpdateListAsync();
        // Servers the update stopped stay stopped: show it where Hosting is open.
        if (result.Phase != UpdatePhase.Installing && !action.Servers.IsEmpty && ContentFrame.Content is ServersPage servers)
            await servers.UpdateHostingStateAsync();
        RefreshInstallAction();
        return result;
    }
}
