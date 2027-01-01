using System.ComponentModel;
using CoD2Unbound.Core;
using CoD2Unbound.Windows.Views;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using static CoD2Unbound.Windows.Views.PagePresentation;

namespace CoD2Unbound.Windows;

public sealed partial class MainWindow
{
    private readonly ServerAdmission serverAdmission = new();

    internal void RefreshServerJoinEdition()
    {
        if (ContentFrame.Content is ServersPage servers)
            servers.RefreshActiveLoadout();
    }

    internal async Task<JoinStatus?> JoinServerAsync(ServerAddress target, UsageJoin source, GameEdition? requested = null,
        GameServer? known = null, ServerReadySession? readyCheck = null,
        string? loadoutId = null, bool alreadyLookedUp = false)
    {
        if (CampaignRunning)
        {
            ShowShellNotice(CampaignBusy, InfoBarSeverity.Informational);
            return null;
        }
        ClearProblem();
        if (!alreadyLookedUp)
        {
            known ??= session.Library.Cache.FirstOrDefault(server => ServerBrowser.TryAddress(server.Address) == target.Address);
            if (known is not null && known.Fields.IsEmpty)
                known = null;
            if (known is null)
            {
                known = await session.ServerQuery.ServerAsync(target.Address);
                serverAdmission.LookUpFinished(target.Address, cancelled: false);
            }
        }

        await session.Game.ReconcileAsync();
        if (!await AskBeforeJoinAsync(known, target.Address))
            return null;
        var normal = session.Settings.Working.Engine;
        var installed = Enum.GetValues<GameEdition>().Where(session.HasClient).ToHashSet();
        GameProcessIdentity? running = session.Game.State.ActiveGame;
        GameEdition? runningEdition = running is { } game ? session.RunningEdition(game) : null;
        var link = LaunchLink.Direct(target.Address, target.Password ?? "");
        serverAdmission.EndGame();
        if (alreadyLookedUp)
            serverAdmission.LookUpFinished(target.Address, cancelled: false);
        if (target.Invitation is not null && running is not null)
        {
            ShowGameNotice("Close the game before joining a private invitation.", InfoBarSeverity.Warning);
            return null;
        }
        var decision = serverAdmission.Evaluate(link, known, target.Invitation?.Edition ?? runningEdition ?? normal, installed,
            session.AlwaysUseServerVersion, advertisedEdition: requested);
        if (decision.Problem is { } problem)
        {
            session.ShowError(UsageProblem.ServerVersion);
            return new(problem);
        }
        if (target.Invitation is { } invite && (invite.Edition != decision.Edition || !installed.Contains(invite.Edition)))
        {
            ShowGameNotice("This invitation needs a matching game version.", InfoBarSeverity.Warning);
            return null;
        }
        if (running is not null && runningEdition is { } activeEdition && activeEdition != decision.Edition)
        {
            ShowGameNotice($"This server needs {ConnectDialog.EditionName(decision.Edition)}. Close the game before switching versions.", InfoBarSeverity.Warning);
            return null;
        }

        if (running is not null && runningEdition is { } runningMode && session.HasTemporaryServerLoadout(runningMode))
        {
            ShowGameNotice("Close the game to remove the temporary server settings before joining another server.", InfoBarSeverity.Warning);
            return null;
        }

        if (decision.Action == ServerAdmissionAction.ConfirmVersion &&
            !await ConfirmServerVersionAsync(known, target.Address, normal, decision.Edition, readyCheck, loadoutId))
            return null;

        (bool Remember, bool HadSaved)? preference = null;
        if (known?.PasswordRequired != false && (target.Password is null || source == UsageJoin.Link))
        {
            string? saved = null;
            try { saved = await session.ServerPasswords.ReadAsync(target.Address); }
            catch (Exception error) when (error is IOException or UnauthorizedAccessException or Win32Exception) { }
            if (known is not null || saved is not null)
            {
                string name = known is null ? target.Address : QuakeColors.Plain(known.Name);
                if (await PromptPasswordAsync(name, saved, target.Password) is not { } answer)
                    return null;
                target = target with { Password = answer.Password };
                link = LaunchLink.Direct(target.Address, answer.Password);
                preference = (answer.Remember, saved is not null);
            }
        }

        if (preference is { } choice && (choice.Remember || choice.HadSaved))
        {
            try { await session.ServerPasswords.RememberAsync(target.Address, choice.Remember ? target.Password : null); }
            catch (Exception error) when (error is IOException or UnauthorizedAccessException or Win32Exception)
            {
                ShowServerJoinWarning(choice.Remember
                    ? "The password couldn’t be saved in Windows Credential Manager, so it was used for this game only."
                    : "The password couldn’t be removed from Windows Credential Manager.");
            }
        }

        if (!Problem.IsOpen && known is not null && ServerFacts.From(known).Occupancy == ServerOccupancy.Full)
            ShowServerJoinWarning("This server is full. The game will still try to connect.");

        if (running is { } activeGame)
            return await DeliverServerJoinAsync(activeGame, link, decision.Edition, source, known);

        ServerLaunchLoadout? loadout;
        try
        {
            var mode = decision.Edition == GameEdition.Cod2x ? ConfigCatalogMode.Cod2x : ConfigCatalogMode.Stock;
            loadout = loadoutId is not null ? new(loadoutId) : readyCheck?.Prepare(link, known, mode);
        }
        catch (InvalidOperationException error)
        {
            ShowServerJoinWarning(error.Message);
            return null;
        }
        var start = await RunGameStartAsync(decision.Edition,
            () => session.JoinAsync(target, decision.Edition, source, known, loadout));
        return start switch
        {
            GameStartState.Started => session.Game.State.StatusOf("Launching Call of Duty 2…"),
            null => null,
            _ => session.Game.State.StatusOf(GameRunningNotice)
        };
    }

    /// <summary>Asks what would only come up once the game has started: a server that needs PunkBuster sends the player
    /// away, and without a CD key the game joins nothing. False when the player doesn't go on.</summary>
    private async Task<bool> AskBeforeJoinAsync(GameServer? server, string address)
    {
        string? name = server is null ? null : QuakeColors.Plain(server.Name);
        bool tryAnyway = false;
        if (ServerAdmission.Asks(server, session.Setup.HasStoredKey) == JoinQuestion.PunkBuster)
        {
            if (!await ConfirmPunkBusterAsync(name ?? address))
                return false;
            tryAnyway = true;
        }
        if (ServerAdmission.Asks(server, session.Setup.HasStoredKey, tryAnyway) != JoinQuestion.CdKey)
            return true;
        if (session.ClientIsRunning)
        {
            ShowServerJoinWarning("Joining a server needs your CD key. Close the game, then join again to add it.");
            return false;
        }
        return await EditCdKeyAsync(name is null ? address : $"“{name}”");
    }

    private async Task<bool> ConfirmPunkBusterAsync(string name)
    {
        var dialog = new ContentDialog
        {
            XamlRoot = DialogRoot, RequestedTheme = DialogTheme, Title = $"“{name}” needs PunkBuster",
            Content = Caption("Try Anyway helps only if the server has switched PunkBuster off since it last answered."),
            PrimaryButtonText = "Back to Servers", SecondaryButtonText = "Try Anyway", DefaultButton = ContentDialogButton.Primary
        }.WithSymbol("SystemShield", "This server lets nobody in without PunkBuster, an anti-cheat program. CoD2 Unbound doesn’t include it, so the server would send you away.");
        switch (await ShowShellSheetAsync(dialog))
        {
            case ContentDialogResult.Secondary:
                return true;
            case ContentDialogResult.Primary when ContentFrame.Content is not ServersPage:
                await NavigateAsync(LauncherPlace.Servers, refreshServers: false);
                break;
        }
        return false;
    }

    private async Task<JoinStatus?> DeliverServerJoinAsync(GameProcessIdentity game, LaunchLink link, GameEdition edition,
        UsageJoin source, GameServer? known)
    {
        var delivery = await session.DeliverJoinAsync(game, link, edition, source, known);
        if (delivery == GameLinkDelivery.Delivered)
            return new("Sent the server link to Call of Duty 2.", game);
        ShowGameNotice(delivery == GameLinkDelivery.Pending
            ? "The game hasn't finished starting. Open the server link again after the menu appears."
            : "Could not deliver the server link to the game. Try again after the menu appears.", InfoBarSeverity.Warning);
        return null;
    }

    private async Task<(string Password, bool Remember)?> PromptPasswordAsync(string name, string? saved, string? supplied)
    {
        var dialog = new ServerPasswordDialog(name, saved, supplied) { XamlRoot = DialogRoot, RequestedTheme = DialogTheme };
        return await ShowShellSheetAsync(dialog) == ContentDialogResult.Primary ? (dialog.Password, dialog.Remember) : null;
    }

    private async Task<bool> ConfirmServerVersionAsync(GameServer? server, string address, GameEdition normal, GameEdition needed,
        ServerReadySession? readyCheck, string? loadoutId)
    {
        string version = ConnectDialog.EditionName(needed);
        string usual = normal == GameEdition.Cod2x ? "CoD2x" : ConnectDialog.EditionName(normal);
        string name = server is null ? address : QuakeColors.Plain(server.Name);
        string? loadout = loadoutId is null ? readyCheck?.ChosenProfile?.DisplayName ?? (await session.ReadLoadoutAsync())?.DisplayName :
            (await session.ReadLoadoutChoicesAsync()).FirstOrDefault(profile => profile.Id == loadoutId)?.DisplayName;
        string explanation = $"You normally play {usual}. CoD2 Unbound will start {version} for this match and go back to {usual} afterwards.";
        if (loadout is not null)
            explanation += $" Your {loadout} loadout works on both.";
        var remember = new CheckBox { Content = "Don’t ask again; always join CoD2x servers with CoD2x" };
        var dialog = new ContentDialog
        {
            XamlRoot = DialogRoot, RequestedTheme = DialogTheme, Title = $"“{name}” runs {version}",
            Content = remember,
            PrimaryButtonText = $"Join with {version}", CloseButtonText = "Cancel", DefaultButton = ContentDialogButton.Primary
        }.WithSymbol("FluentGauge", explanation).WithWidth("ServerEditionSheetWidth");
        // A dialog focuses its content first, which here is the check box; the question starts on its default button.
        dialog.Opened += (_, _) => dialog.FocusPrimaryButton();
        if (await ShowShellSheetAsync(dialog) != ContentDialogResult.Primary)
            return false;
        if (remember.IsChecked == true)
        {
            await session.RememberServerVersionChoiceAsync();
            settingsWindow?.Page.RefreshGameVersion();
        }
        return true;
    }

    private void ShowServerJoinWarning(string message) => ShowShellNotice(message, InfoBarSeverity.Warning);
}
