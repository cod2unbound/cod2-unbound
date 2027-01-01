using CoD2Unbound.Core;

namespace CoD2Unbound.Linux;

internal sealed partial class Window
{
    // Do not display arbitrary exception text. It can include a command line or connection details.
    private static bool GameStartFailure(Exception error) => error is IOException or UnauthorizedAccessException
        or InvalidOperationException or LaunchPlanException or NotSupportedException;

    private async Task RunGameStartAsync(Func<Task<GameStartState>> start, bool recording = false)
    {
        if (campaignRunning) { Notice(CampaignBusy); return; }
        GameStartState result;
        try { result = await start(); }
        catch (Exception error) when (GameStartFailure(error))
        {
            await LaunchRecoveryAsync(app.Settings.Engine, error, recording: recording);
            return;
        }
        await LaunchProblemAsync(result, recording);
    }

    private Task LaunchProblemAsync(GameStartState result, bool recording = false)
    {
        switch (result)
        {
            case GameStartState.Started:
                break;
            case GameStartState.Attached:
            case GameStartState.AlreadyRunning:
                Notice("A game is already open. Close it before starting another game or watching a demo.");
                break;
            case GameStartState.NeedsSetup:
                Notice("Finish setup before starting the game.");
                break;
            default:
                return LaunchRecoveryAsync(app.Settings.Engine, recording: recording);
        }
        return Task.CompletedTask;
    }

    private async Task LaunchRecoveryAsync(GameEdition edition, Exception? error = null,
        bool recording = false, bool joining = false)
    {
        if (!app.Ready)
        {
            Notice("Finish setup before starting the game.");
            return;
        }
        if (launcher.Game.Running)
        {
            Notice("The running game changed. Check Home before trying again.");
            return;
        }

        // Demo playback selects its own edition after inspecting the file. A missing
        // default edition alone cannot explain a demo failure.
        if (recording) edition = app.Preferences.Editions.FirstOrDefault(edition);
        LaunchRecovery diagnosis;
        try { diagnosis = await app.Repair.DiagnoseAsync(edition); }
        catch (Exception problem) when (problem is IOException or UnauthorizedAccessException)
        {
            diagnosis = new(LaunchRecoveryKind.Folder, "Check access to the game folder and its drive.", app.Setup.DataPath);
        }
        if (closed) return;
        // The edition list comes from startup. A package can be moved or removed
        // after that check. Use the same file test as the process supervisor.
        if (diagnosis.Kind == LaunchRecoveryKind.Other && !app.Processes.Binaries.Any(binary =>
            binary.Role == EngineRole.Client && (recording || binary.Edition == edition) &&
            Path.IsPathFullyQualified(binary.Path) &&
            new LinuxGameFiles().IsRegularFile(Path.GetDirectoryName(binary.Path)!, Path.GetFileName(binary.Path))))
            diagnosis = new(LaunchRecoveryKind.MissingGame, "", null);

        string title = recording ? "Couldn’t watch the demo" : joining ? "Couldn’t join the server" : "Couldn’t start the game";
        string message = diagnosis.Message;
        string action;
        Func<Task> open;
        switch (diagnosis.Kind)
        {
            case LaunchRecoveryKind.Folder:
            case LaunchRecoveryKind.Files:
                action = "Check Game Data";
                open = StartRepairAsync;
                break;
            case LaunchRecoveryKind.MissingGame:
                message = recording ? "This installation has no game executable." :
                    $"This installation is missing {ServerEdition(edition)}.";
                message += " Reinstall CoD2 Unbound. " + launcher.Updates.Instructions;
                action = "Open Updates";
                open = () => HomeSettings(4);
                break;
            default:
                if (error is ConfigProfileException)
                {
                    message = "The selected loadout couldn’t be used. Check its settings and access to your profiles.";
                    action = "Open Configs";
                    open = () => HomeNavigate(LinuxPage.Configs);
                }
                else if (joining && error is InvalidOperationException)
                {
                    message = "The connection or game may have changed. Review the server and its loadout again before joining.";
                    action = "Open Servers";
                    open = () => HomeNavigate(LinuxPage.Servers);
                }
                else if (recording && error is not LaunchPlanException)
                {
                    message = "Check that the demo is complete and readable, and that its version of the game is installed.";
                    action = "Open Library";
                    open = () => HomeNavigate(LinuxPage.Library);
                }
                else
                {
                    message = app.Preferences.HasUnsavedChanges
                        ? "Save or discard your pending settings before starting the game."
                        : "Check your launch options, access to the game executable and write access to the game’s home folder.";
                    action = "Review Settings";
                    open = () => HomeSettings(5);
                }
                break;
        }

        List<nint> body = [Text(title, "heading"), Text(message)];
        if (diagnosis.Path is { } path) body.Add(Text(path, "code"));
        body.Add(Text("You can review a local problem report in About. Nothing is sent.", "muted"));
        string logs = Path.Join(app.Folders.State.Root, "logs");
        List<(string, int)> options = [("Review Report", 1)];
        if (LinuxGameFiles.IsDirectory(logs)) options.Add(("Show Logs", 2));
        // Recovery never repeats a launch, a connection or a demo handoff.
        switch (ServerQuestion(title, Scroll(Card([.. body])), action, options: options))
        {
            case -3:
                await open();
                break;
            case 1:
                await HomeSettings(6);
                settingsReportOpen = true;
                break;
            case 2:
                await dialogs.ShowFolderAsync(logs);
                break;
        }
    }
}
