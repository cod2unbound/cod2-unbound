using CoD2Unbound.Core;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Automation;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Media;
using Microsoft.UI.Xaml.Media.Imaging;
using Microsoft.UI.Xaml.Shapes;
using static CoD2Unbound.Windows.Views.PagePresentation;

namespace CoD2Unbound.Windows.Views;

/// The hero shows the launcher title or the current game, the pair of
/// buttons and their hint; and the toast for a game that closed unexpectedly (or, on a failed graphics
/// start, the message HomePage.Graphics shows in its place).
public sealed partial class HomePage
{
    private const string PlayingHint = "The game is running. Settings you change apply next time.";
    private const string CloseGameHint = "Closes Call of Duty 2. The launcher stays open.";
    private const string CrashNotice = "The game closed unexpectedly. Your settings and loadouts are safe.";
    private string? artworkMap;
    private TextBlock? playingTime;
    private DateTimeOffset nextPlayingUpdate;
    private GameExit? shownExit;
    private GameExit? dismissedExit;
    private string? crashReport;

    private GameServer? HeroServer(GameSessionState game) => game.Running && game.Activity?.ServerAddress is { } address
        ? session.ServerForAddress(address) : null;

    private static string? KnownMap(GameServer? server) =>
        server is null || server.Map == "Unknown" ? null : MapCatalog.Key(server.Map);

    internal async Task RenderSessionAsync(GameSessionState game)
    {
        game = HomeFixture.Observe(game, session.Library.Recent.FirstOrDefault());
        var server = HeroServer(game);
        string? map = KnownMap(server);
        string lead = game.Running ? "In the field now" : model.LastServer is null ? "Ready to play" : "Welcome back";
        HeroLead.Text = (map is not null && MapCatalog.Region(map) is { } region ? lead + " · " + region : lead).ToUpperInvariant();
        HeroTitle.Text = (map is null ? "CoD2 Unbound" : MapCatalog.DisplayName(map)).ToUpperInvariant();
        AutomationProperties.SetName(HeroTitle, map is null ? "CoD2 Unbound" : MapCatalog.DisplayName(map));
        RenderHeroDetail(game);
        RenderGameControls(game);
        RenderExit(game);
        Arrange();
        // A server joined by address with no match summary has no known map: the backdrop keeps the scene.
        string? artMap = game.Running ? map ?? KnownMap(model.LastServer) :
            session.Setup.DataPath.Length > 0 ? "mp_toujane" : null;
        if (artMap == artworkMap)
            return;
        artworkMap = artMap;
        var art = artMap is null ? null : await model.ReadArtAsync(artMap);
        if (artMap != artworkMap)
            return;
        if (art is not null)
            ApplyArtwork(art);
        else if (HeroArt.Source is WriteableBitmap)
        {
            HeroArt.Source = null;
            artworkLuminance = null;
            RenderBackdrop();
        }
    }

    /// An idle introduction, or the running game and its elapsed time.
    private void RenderHeroDetail(GameSessionState game)
    {
        HeroMeta.Children.Clear();
        playingTime = null;
        var server = HeroServer(game);
        HeroMeta.Visibility = IsVisible(game.Running);
        HeroDetail.Visibility = IsVisible(!game.Running);
        if (!game.Running)
        {
            HeroDetail.Text = model.LastServer is null
                ? "You’re set up. Launch opens the game at its own menu. Or pick a server here first."
                : "Launch opens the game at its own menu: join, host or change your options.";
            return;
        }
        if (server is not null)
        {
            var name = MetaText();
            AddGameName(name, server.Name, ActualTheme, shell.IsHighContrast);
            AddMeta(name);
            if (server.GameType != "—")
                AddMeta(MetaText(GameModes.Long(server.GameType)));
        }
        else if (game.Activity?.DemoName is { } demo)
            AddMeta(MetaText("Demo: " + demo));
        playingTime = MetaText();
        AddMeta(playingTime);
        nextPlayingUpdate = default;
        RefreshPlayingTime(game, DateTimeOffset.UtcNow);
        AutomationProperties.SetName(HeroMeta, string.Join(", ", HeroMeta.Children.OfType<TextBlock>().Select(text => text.Text)));
    }

    private TextBlock MetaText(string text = "") => new()
    {
        Text = text, Style = StyleFor("BodyTextBlockStyle"), Foreground = Ink("HeroInkBrush"), TextWrapping = TextWrapping.NoWrap,
        VerticalAlignment = VerticalAlignment.Center
    };

    /// A launcher brush in this page's appearance (the page may differ from the system's).
    private Brush Ink(string key) => ThemeBrush(key, ActualTheme, shell.IsHighContrast);

    private void AddMeta(TextBlock item)
    {
        if (HeroMeta.Children.Count > 0)
            HeroMeta.Children.Add(new Ellipse
            {
                Width = 4, Height = 4, VerticalAlignment = VerticalAlignment.Center,
                Fill = Ink("TertiaryBrush")
            });
        HeroMeta.Children.Add(item);
    }

    internal void RefreshPlayingTime(GameSessionState game, DateTimeOffset now)
    {
        game = HomeFixture.Observe(game, session.Library.Recent.FirstOrDefault());
        if (playingTime is null || now < nextPlayingUpdate)
            return;
        playingTime.Text = game.PlayingFor(now) ?? "";
        nextPlayingUpdate = now.AddSeconds(30);
    }

    internal string StartupLayout => model.Game.Running ? "GameRunning" : model.LastServer is null ? "First" : "Returning";

    /// Launch and Find a Server while idle. Return to Game and Close Game while playing.
    internal void RenderGameControls(GameSessionState game)
    {
        game = HomeFixture.Observe(game, session.Library.Recent.FirstOrDefault());
        string? reason = model.LaunchProblem;
        bool running = game.Running;
        LaunchButton.Visibility = IsVisible(!running);
        FindServerButton.Visibility = IsVisible(!running);
        CampaignButton.Visibility = IsVisible(!running && CampaignProcess.Enabled);
        CampaignButton.IsEnabled = !shell.CampaignRunning;
        CampaignLabel.Text = shell.CampaignRunning ? "Playing single-player" : "Single-player";
        AutomationProperties.SetName(CampaignButton, CampaignLabel.Text);
        ReturnGameButton.Visibility = CloseGameButton.Visibility = IsVisible(running);
        LaunchButton.IsEnabled = reason is null;
        FindServerButton.IsEnabled = !running;
        CloseGameButton.IsEnabled = !game.Quitting;
        CloseGameLabel.Text = game.Quitting ? "Closing…" : "Close Game";
        AutomationProperties.SetName(CloseGameButton, game.Quitting ? "Closing…" : "Close game");
        ToolTipService.SetToolTip(CloseGameButton, CloseGameHint);
        AutomationProperties.SetHelpText(CloseGameButton, CloseGameHint);
        AutomationProperties.SetHelpText(ReturnGameButton, running ? PlayingHint : "");

        LaunchHint.Text = running ? PlayingHint : "Ctrl+Enter";
        AutomationProperties.SetName(LaunchHint, running ? PlayingHint : "Control Enter launches to the game menu");
        LaunchHint.Visibility = IsVisible(running || (reason is null && !CampaignProcess.Enabled));
        AutomationProperties.SetHelpText(LaunchButton, reason ?? "");
        ToolTipService.SetToolTip(LaunchButton, reason);
        RenderChips();
        RenderRecentState(reason);
    }

    // MARK: Toast (NoticeBanner on the Mac)

    private void RenderExit(GameSessionState game)
    {
        if (game.Running)
        {
            if (shownGraphics is not null && Toast.IsOpen && Toast.Content is not null)
                HideGraphicsNotice();
            else if (shownExit is not null && ToastReport.Visibility == Visibility.Visible)
                HideToast();
            return;
        }
        if (RenderGraphicsNotice(game))
            return;
        if (game.LastExit is { Unexpected: true } exit && exit != dismissedExit && exit != shownExit)
        {
            shownExit = exit;
            crashReport = exit.Report is { } report && File.Exists(report) ? report : null;
            ShowToast(CrashNotice, warning: true, crashReport);
        }
    }

    /// Shows a short message at the bottom of Home (a join that didn't start, the game that closed).
    internal void ShowToast(string message, bool warning, string? report = null)
    {
        ResetToast();
        Toast.Severity = warning ? InfoBarSeverity.Warning : InfoBarSeverity.Informational;
        Toast.Message = message;
        string fileName = System.IO.Path.GetFileName(report) ?? "";
        ToastReport.Content = fileName.StartsWith("engine-", StringComparison.Ordinal) || fileName.StartsWith("game-", StringComparison.Ordinal)
            ? "Show Game Log" : "Show Crash Report";
        ToastReport.Visibility = IsVisible(report is not null);
        Toast.IsOpen = true;
    }

    private void HideToast() => Toast.IsOpen = false;

    // The InfoBar's own close button: the notice stays dismissed for this exit.
    private void OnToastClosed(InfoBar sender, InfoBarClosedEventArgs args)
    {
        if (args.Reason != InfoBarCloseReason.CloseButton)
            return;
        dismissedExit = shownExit;
        if (Toast.Content is not null && shownGraphics is { } graphics)
        {
            session.DismissGraphicsNotice(graphics);
            ResetToast();
        }
    }

    private async void OnShowCrashReport(object sender, RoutedEventArgs args)
    {
        if (crashReport is not { } report)
            return;
        await shell.RunAsync(() =>
        {
            if ((File.GetAttributes(report) & (FileAttributes.Directory | FileAttributes.ReparsePoint)) != 0)
                throw new IOException("This report isn’t a regular file.");
            return OpenAsync(report);
        });
    }

    // MARK: Actions

    private async void OnLaunch(object sender, RoutedEventArgs args) => await shell.LaunchFromHomeAsync();

    private Task JoinRecentAsync(string address) => shell.RunAsync(async () =>
    {
        if (!model.CanLaunch)
            return;
        var status = await shell.JoinServerAsync(new(address, null), UsageJoin.List);
        session.Setup.RefreshSavedData();
        if (model.Game.Running)
            await RenderPlayHistoryAsync();
        else
            await RenderSessionAsync(model.Game);
        if (status is { Game: null } && !model.Game.Running)
            ShowToast(status.Text, warning: true);
    });

    private async void OnFindServer(object sender, RoutedEventArgs args) => await shell.OpenServersAsync(ServerScope.All);

    private void OnReturnGame(object sender, RoutedEventArgs args) => shell.ReturnToGame();

    private async void OnCloseGame(object sender, RoutedEventArgs args) => await shell.RunAsync(shell.CloseActiveGameAsync);
}
