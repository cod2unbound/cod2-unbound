using System.Collections.Immutable;
using CoD2Unbound.Core;

namespace CoD2Unbound.Linux;

internal enum LinuxQuitAnswer { Cancel, Primary, Secondary }
internal sealed record LinuxQuitQuestion(string Title, string Message, string Primary, string? Secondary = null);

/// <summary>Call from the window thread instead of nesting a close inside Desktop.RunAsync.
/// Only dispose the launcher after the desktop accepts the close.</summary>
internal sealed class LinuxQuit(LinuxDesktop desktop, Func<CancellationToken, Task<GameSessionState>> reconcile,
    Func<CancellationToken, ValueTask<ImmutableDictionary<string, HostedRunState>>> snapshot,
    Func<CancellationToken, Task<bool>> flush, Func<GameProcessIdentity, CancellationToken, Task<bool>> stopGame,
    Func<string, CancellationToken, Task> stopServer)
{
    internal static Task<bool> RequestAsync(LinuxLauncher launcher, Func<LinuxQuitQuestion, Task<LinuxQuitAnswer>> ask,
        CancellationToken token = default)
    {
        var session = launcher.Hosting.Session;
        var close = new LinuxQuit(launcher.Desktop, async ct =>
        {
            if (launcher.Updates.State.Phase is UpdatePhase.Installing or UpdatePhase.StoppingServers)
                throw new InvalidOperationException("Wait for the update to finish before closing the launcher.");
            await launcher.ReconcileAsync(ct);
            return launcher.Game;
        }, session.SnapshotAsync, async ct =>
        {
            await launcher.Preferences.FlushAsync(ct);
            return !launcher.Preferences.HasUnsavedChanges;
        }, launcher.CloseGameAsync, session.StopAsync);
        return close.RequestAsync(ask, token);
    }

    internal Task<bool> RequestAsync(Func<LinuxQuitQuestion, Task<LinuxQuitAnswer>> ask, CancellationToken token = default) =>
        desktop.RequestCloseAsync(() => ConfirmAsync(ask, token));

    private async Task<bool> ConfirmAsync(Func<LinuxQuitQuestion, Task<LinuxQuitAnswer>> ask, CancellationToken token)
    {
        var plan = new LauncherQuit();
        GameSessionState? confirmedGame = null;
        ImmutableDictionary<string, HostedRunState>? confirmedServers = null;
        GameProcessIdentity? stoppedGame = null;
        string? stoppedServer = null;
        bool settingsReady = false, activated = false;
        void Reopened() => activated = true;
        // RequestCloseAsync also vetoes the final close. Check earlier so a link arriving
        // during a question cannot cause a subsequent game or server stop.
        desktop.RaiseWindow += Reopened;
        try
        {
            while (!activated)
            {
                token.ThrowIfCancellationRequested();
                var game = await reconcile(token);
                var states = await snapshot(token);
                token.ThrowIfCancellationRequested();
                if (game.Quitting || activated) return false;
                var active = states.Where(pair => IsActive(pair.Value)).OrderBy(pair => pair.Key, StringComparer.Ordinal).ToArray();
                if ((stoppedGame is { } stopped && game.Games.Contains(stopped)) ||
                    (stoppedServer is not null && states.TryGetValue(stoppedServer, out var remaining) && IsActive(remaining)))
                    return false;
                if ((confirmedGame is not null && game.Games.Any(id => !confirmedGame.Games.Contains(id))) ||
                    (confirmedServers is not null && active.Any(pair => !SameServer(confirmedServers, pair.Key, pair.Value))))
                {
                    // Consent belongs to the processes that were on screen at the time.
                    plan.Cancel();
                    confirmedGame = null;
                    confirmedServers = null;
                }

                var step = plan.Next(game.Running, active.Length != 0);
                if (step == QuitPrompt.Game)
                {
                    // An independently opened client has no command pipe to this launcher.
                    bool owned = game.Games.Length == 1 && game.Activity?.Game == game.Games[0];
                    var question = new LinuxQuitQuestion("Call of Duty 2 is still running",
                        owned ? "Closing only the launcher leaves the game open." :
                        "Closing the launcher leaves the game open. Quit from the game menu to close it.",
                        "Close Launcher Only", owned ? "Close Both" : null);
                    var answer = await ask(question);
                    if (answer != LinuxQuitAnswer.Primary && !(owned && answer == LinuxQuitAnswer.Secondary))
                        return false;
                    confirmedGame = game;
                    plan.AnswerGame(answer == LinuxQuitAnswer.Primary ? GameQuitAnswer.LauncherOnly : GameQuitAnswer.Both);
                    continue;
                }
                if (step == QuitPrompt.Servers)
                {
                    var prompt = HostedClosePrompt.For(active.Select(pair => pair.Value.ServerName ?? "Local server").ToArray());
                    if (await ask(new(prompt.Title, prompt.Message, prompt.Action)) != LinuxQuitAnswer.Primary)
                        return false;
                    confirmedServers = states;
                    plan.AnswerServers();
                    continue;
                }
                if (!settingsReady)
                {
                    // Save errors propagate with edits intact. An invalid advanced draft
                    // can remain after a successful flush. Never discard it on cancellation.
                    bool saved = await flush(token);
                    token.ThrowIfCancellationRequested();
                    if (activated) return false;
                    if (!saved && await ask(new("Discard unsaved settings?",
                        "Some changes couldn’t be saved. Closing now will lose them.", "Discard and Close")) != LinuxQuitAnswer.Primary)
                        return false;
                    settingsReady = true;
                    continue;
                }

                switch (step)
                {
                    case QuitPrompt.StopGame:
                        if (game.Activity?.Game is not { } target || target != confirmedGame?.Activity?.Game ||
                            !await stopGame(target, token))
                            return false;
                        stoppedGame = target;
                        break;
                    case QuitPrompt.StopServers:
                        // ShutdownAsync permanently disables hosting. Leave that to DisposeAsync
                        // after commitment, so a new activation can still keep the launcher open.
                        stoppedServer = active[0].Key;
                        await stopServer(stoppedServer, token);
                        break;
                    case QuitPrompt.Exit:
                        return true;
                    default:
                        throw new InvalidOperationException("Unknown launcher close step.");
                }
            }
            return false;
        }
        finally { desktop.RaiseWindow -= Reopened; }
    }

    private static bool IsActive(HostedRunState state) =>
        state.Phase is HostedPhase.Starting or HostedPhase.Running or HostedPhase.Stopping;

    private static bool SameServer(ImmutableDictionary<string, HostedRunState> confirmed, string id, HostedRunState current) =>
        confirmed.TryGetValue(id, out var previous) && IsActive(previous) && previous.ServerName == current.ServerName &&
        (previous.Phase == HostedPhase.Starting || current.Phase == HostedPhase.Stopping || previous.Since == current.Since);
}
