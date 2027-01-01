using CoD2Unbound.Core;
using CoD2Unbound.Windows.Platform;
using CoD2Unbound.Windows.Views;
using Microsoft.UI.Xaml.Controls;

namespace CoD2Unbound.Windows;

public sealed partial class MainWindow
{
    internal bool CampaignRunning { get; private set; }
    private const string CampaignBusy = "Close single-player before starting another game.";

    internal void StartCampaign(CampaignProcess process, string[] arguments)
    {
        if (CampaignRunning || session.ClientIsRunning || IsClosing) return;
        // The shell owns the session even when Home is unloaded. Release the
        // command gate as soon as the choice has been made.
        _ = ShowProblemAsync(async () =>
        {
            CampaignRunning = true;
            try
            {
                if (ContentFrame.Content is HomePage home) home.RenderGameControls(session.Game.State);
                RefreshInstallAction();
                if (await process.PlayAsync(arguments) is { } problem)
                    throw new IOException(problem);
            }
            finally
            {
                CampaignRunning = false;
                if (!IsClosing)
                {
                    if (ContentFrame.Content is HomePage current) current.RenderGameControls(session.Game.State);
                    RefreshInstallAction();
                }
            }
        });
    }

    private const string ClosingGameNotice = "Closing Call of Duty 2…";
    private const string GameRunningNotice = "Call of Duty 2 is already running.";
    /// The last notice about the game that runs. It goes when that game has closed.
    private string? gameNotice;
    /// Join again, while the notice that offers it stands.
    private Button? joinAgain;
    private const string ReturnLabel = "Return to game";
    private const string ReturnGameNotice = "The game window couldn’t be brought forward. Switch to it from the taskbar.";

    internal void ReturnToGame()
    {
        if (session.Game.State.ActiveGame is not { } target)
            return;
        if (session.ReturnToRunningGame(target))
        {
            if (Problem.Message == ReturnGameNotice)
                Problem.IsOpen = false;
            MinimizeForGame();
        }
        else if (!session.Game.State.Quitting)
            ShowGameNotice(ReturnGameNotice, InfoBarSeverity.Warning);
    }

    private void MinimizeForGame()
    {
        if (session.Settings.Working.HideWhilePlaying &&
            WindowsRunningGameJoin.MinimizeLauncher(WinRT.Interop.WindowNative.GetWindowHandle(this)))
            minimizedForGame = true;
    }

    /// Try DirectX 7 / Try Direct3D 9 on Home's graphics message: one start in the other mode, as the core allows once.
    internal async Task RetryGraphicsAsync()
    {
        if (session.Game.State.Running)
            ShowGameNotice(GameRunningNotice, InfoBarSeverity.Informational);
        else
            await RunGameStartAsync(session.GraphicsRetryEdition,
                async () => await session.RetryGraphicsAsync() ?? GameStartState.AlreadyRunning);
        if (ContentFrame.Content is HomePage home)
            await home.RefreshPlayHistoryAsync();
    }

    internal async Task CloseActiveGameAsync()
    {
        if (session.Game.State.ActiveGame is { } target)
            await CloseGameAsync(target);
    }

    private async Task<bool> CloseGameAsync(GameProcessIdentity target)
    {
        ShowShellNotice(ClosingGameNotice, InfoBarSeverity.Informational);
        var wait = session.Game.QuitGameAsync(target);
        if (ContentFrame.Content is HomePage home)
            home.RenderGameControls(session.Game.State);
        bool closed;
        try { closed = await wait; }
        finally
        {
            if (Problem.Message == ClosingGameNotice)
                Problem.IsOpen = false;
            if (ContentFrame.Content is HomePage current)
                current.RenderGameControls(session.Game.State);
            await RefreshGameViewsAsync(session.Game.State, DateTimeOffset.UtcNow);
        }
        if (!closed)
            ShowGameNotice("The game didn't close. Switch to it and close it from its own menu.", InfoBarSeverity.Warning);
        return closed;
    }

    private async Task RefreshGameViewsAsync(GameSessionState state, DateTimeOffset now)
    {
        session.GameObserved(state);
        if (!state.Running && minimizedForGame)
        {
            minimizedForGame = false;
            StartupTrace.Mark($"main restore reason=game-exit settingsInFront={settingsWindow?.IsInFront == true}");
            WindowsRunningGameJoin.RestoreLauncher(WinRT.Interop.WindowNative.GetWindowHandle(this));
        }
        if (lastGame is { } previous && state.ShowsSame(previous))
        {
            if (ContentFrame.Content is HomePage current)
            {
                current.RefreshPlayingTime(state, now);
                if (previous.Quitting != state.Quitting)
                    current.RenderGameControls(state);
            }
            return;
        }
        bool ended = !state.Running && state.LastExit is not null;
        lastGame = state;
        if (!state.Running && gameNotice is { } about)
        {
            gameNotice = null;
            if (Problem.Message == about)
                Problem.IsOpen = false;
        }
        RefreshShellGameActions();
        if (state.LeftEarly is { } server)
            OfferJoinAgain(server);
        settingsWindow?.Page.RefreshDisplayRunning(state.Running);
        if (ended)
            settingsWindow?.Page.RefreshServerDownloads();
        playerCard?.UpdateRunning(state.Running);
        if (ContentFrame.Content is HomePage home)
        {
            if (ended)
                await home.RefreshPlayHistoryAsync();
            else
                await home.RenderSessionAsync(state);
        }
        if (ContentFrame.Content is LibraryPage library)
            library.UpdateGameState(state.Running, ended);
        if (ContentFrame.Content is ServersPage servers)
            await servers.UpdateGameStateAsync();
        if (ContentFrame.Content is ConfigsPage configs)
            configs.UpdateGameState(ended);
    }

    /// The game ended by itself seconds after a join: one sentence, and the way back.
    private void OfferJoinAgain(string address)
    {
        var known = session.Library.Cache.FirstOrDefault(server => ServerBrowser.TryAddress(server.Address) == address);
        var again = new Button { Content = "Join again" };
        again.Click += async (_, _) => await RunAsync(() => JoinFromShellAsync(address));
        ShowShellNotice(GameExit.LeftEarlyNotice(known is null ? address : QuakeColors.Plain(known.Name)), InfoBarSeverity.Informational);
        Problem.ActionButton = joinAgain = again;
    }

    /// A notice about the game that runs. One that arrives when that game has just closed isn't shown at all.
    private void ShowGameNotice(string message, InfoBarSeverity severity)
    {
        if (!session.ClientIsRunning)
            return;
        gameNotice = message;
        ShowShellNotice(message, severity);
    }

    internal void ShowShellNotice(string message, InfoBarSeverity severity)
    {
        Problem.Severity = severity;
        Problem.IsClosable = severity != InfoBarSeverity.Error;
        Problem.Message = message;
        joinAgain = null;
        RefreshShellGameActions();
        Problem.IsOpen = true;
    }

    private void RefreshShellGameActions()
    {
        bool playing = session.Game.State.Running;
        if (playing)
            joinAgain = null;
        Problem.ActionButton = playing ? Problem.ActionButton is { Content: ReturnLabel } shown ? shown : NewReturnButton()
            : joinAgain;
    }

    private Button NewReturnButton()
    {
        var button = new Button { Content = ReturnLabel };
        button.Click += (_, _) => ReturnToGame();
        return button;
    }
}
