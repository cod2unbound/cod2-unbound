using System.Text.Json;
using CoD2Unbound.Core;
using CoD2Unbound.Windows.Platform;
using CoD2Unbound.Windows.Views;
using CoD2Unbound.Windows.ViewModels;
using static CoD2Unbound.Windows.Views.PagePresentation;
using Microsoft.UI;
using Microsoft.UI.System;
using Microsoft.UI.Windowing;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Input;
using Microsoft.UI.Xaml.Media;
using Microsoft.Windows.Storage.Pickers;
using Windows.Graphics;

namespace CoD2Unbound.Windows;

public sealed partial class MainWindow : Window
{
    private readonly WindowsLauncherSession session = new();
    private readonly ThemeSettings windowTheme;
    private readonly bool useCustomTitleBar;
    private readonly LauncherCommandGate commands = new();
    private bool busy => commands.IsBusy;
    private Func<Task>? pendingNavigation;
    private bool dispatchingNavigation;
    private bool loaded;
    private (double Scale, ulong Screen, int Width, int Height) sizedFor;
    private readonly Microsoft.UI.Dispatching.DispatcherQueueTimer gameWatcher;
    private GameSessionState? lastGame;
    private string? lastMigrationProblem;
    private bool minimizedForGame;
    private bool flushedForClose;
    private bool closing;
    private bool closeRequested;
    private ServersPage? serversPage;
    private DateTimeOffset hostPolled;
    private DateTimeOffset? attemptedUpdate;
    private CancellationTokenSource? updateRequest;
    private TaskCompletionSource? updateFinished;
    private readonly DateTimeOffset firstUpdate = DateTimeOffset.UtcNow.AddSeconds(8);

    public MainWindow()
    {
        StartupTrace.Mark("window constructor");
        InitializeComponent();
        StartupTrace.Mark("window XAML");
        InitializeJumpTo();
        InitializeTitleBarContent();
        Problem.Margin = new Thickness(16, 0, 16, 0);
        bool windows11 = WindowsVersion.IsWindows11OrLater;
        if (windows11 && Microsoft.UI.Composition.SystemBackdrops.MicaController.IsSupported())
        {
            SystemBackdrop = new MicaBackdrop();
            SolidGround.Visibility = Visibility.Collapsed;
        }
        else if (!windows11)
        {
            StartupTrace.Mark("Windows 10 solid backdrop selected");
        }
        string assets = Path.Combine(AppContext.BaseDirectory, "Assets");
        AppWindow.SetIcon(Path.Combine(assets, "mark.ico"));
        useCustomTitleBar = AppWindowTitleBar.IsCustomizationSupported();
        if (useCustomTitleBar)
        {
            ExtendsContentIntoTitleBar = true;
            SetTitleBar(WindowBar);
            AppWindow.TitleBar.PreferredHeightOption = TitleBarHeightOption.Tall;
        }
        else
        {
            WindowBar.Visibility = Visibility.Collapsed;
        }
        windowTheme = ThemeSettings.CreateForWindowId(AppWindow.Id);
        windowTheme.Changed += OnSystemThemeChanged;
        Root.ActualThemeChanged += OnAppThemeChanged;
        gameWatcher = DispatcherQueue.CreateTimer();
        gameWatcher.Interval = TimeSpan.FromSeconds(1);
        gameWatcher.Tick += OnWatchGame;
        session.ClientStarted += OnClientStarted;
        session.Updates.Changed += OnUpdateChanged;
        session.PostToWindow = run => DispatcherQueue.TryEnqueue(() => run());
        session.GameFiles.Changed += OnGameFilesChanged;
        Activated += OnMainActivated;
        AppWindow.Closing += OnClosing;
        Closed += (_, _) =>
        {
            settingsWindow?.Close();
            CompositionTarget.Rendered -= OnFirstRendered;
#if UPDATE_FIXTURES
            CompositionTarget.Rendered -= OnFirstContentRendered;
#endif
            gameWatcher.Stop();
            serversPage?.StopRefresh();
            session.Reports.CancelCrash();
            session.Updates.Changed -= OnUpdateChanged;
            session.GameFiles.Changed -= OnGameFilesChanged;
            session.GameFiles.Cancel();
            if (updateRequest is { } request)
                request.Cancel();
            else if (session.Updates.State.Phase == UpdatePhase.Ready)
                _ = session.Updates.DiscardVerifiedAsync();
            windowTheme.Changed -= OnSystemThemeChanged;
        };
    }

    private void OnLoaded(object sender, RoutedEventArgs args)
    {
        if (loaded)
            return;
        loaded = true;
        StartupTrace.Mark("root loaded");
        ResizeForDisplay(startup: true);
        // Another screen, or this one with other room.
        AppWindow.Changed += (_, change) =>
        {
            if (change.DidPositionChange)
                ResizeForDisplay();
        };
        session.Reports.Facts.Window = WinRT.Interop.WindowNative.GetWindowHandle(this);
        sessionEnd = new(session.Reports.Facts.Window, EndWindowsSession);
        UpdateShellTheme();
        CompositionTarget.Rendered += OnFirstRendered;
    }

    private void OnFirstRendered(object? sender, RenderedEventArgs args)
    {
        CompositionTarget.Rendered -= OnFirstRendered;
        StartupTrace.Mark("first XAML frame");
        DispatcherQueue.TryEnqueue(InitializeFirstPage);
    }

    private async void InitializeFirstPage()
    {
        if (!Root.IsLoaded)
            return;
        await RunAsync(async () =>
        {
            await session.InitializeAsync();
            StartupTrace.Mark("session initialized");
            ApplyAppearance(session.Settings.Working.Appearance);
            if (!session.SetupUpdating)
                await ShowProblemAsync(() => Task.Run(() => session.Game.ReconcileAsync()));
            var route = session.SetupComplete ? LauncherPlace.Home : LauncherPlace.Setup;
            await NavigateAsync(route);
            initialized = true;
            ShowMigrationProblem();
            StartupTrace.Mark("first page ready");
#if UPDATE_FIXTURES
            SettingsFixture.ShowGameFiles(session.GameFiles, session.Setup.DataPath);
#endif
            // What an earlier check said. Nothing is checked by itself: a player set up before the check existed is asked nothing.
            if (session.SetupComplete)
                _ = session.GameFiles.RefreshAsync(session.Setup.DataPath);
            _ = session.RecordStartupAsync(route, (ContentFrame.Content as HomePage)?.StartupLayout);
#if UPDATE_FIXTURES
            CompositionTarget.Rendered += OnFirstContentRendered;
            await OpenFixturePlaceAsync();
#endif
            gameWatcher.Start();
            _ = RemoveInstalledNotificationsAsync();
        });
    }

#if UPDATE_FIXTURES
    /// Fixture builds only: the picture pass opens a page and a theme without clicking through the window
    /// (COD2_UNBOUND_TEST_START_PLACE = hosting, servers, library, gamedata or updates; COD2_UNBOUND_TEST_APPEARANCE = light or dark).
    private async Task OpenFixturePlaceAsync()
    {
        if (!WindowsLauncherSession.HasFixtureHome || !session.SetupComplete)
            return;
        switch (Environment.GetEnvironmentVariable("COD2_UNBOUND_TEST_APPEARANCE"))
        {
            case "light": ApplyAppearance(LauncherAppearance.Light); break;
            case "dark": ApplyAppearance(LauncherAppearance.Dark); break;
        }
        switch (Environment.GetEnvironmentVariable("COD2_UNBOUND_TEST_START_PLACE"))
        {
            case "hosting":
                await NavigateAsync(LauncherPlace.Servers, ServerScope.Hosting, refreshServers: false);
                break;
            case "servers":
                await NavigateAsync(LauncherPlace.Servers, ServerScope.All, refreshServers: false);
                if (ContentFrame.Content is ServersPage servers)
                    _ = servers.FixtureRefreshAndSelectAsync();
                break;
            case "library":
                LastLibrarySection = Views.LibrarySection.Demos;
                await NavigateAsync(LauncherPlace.Library);
                break;
            case "gamedata":
                await NavigateAsync(LauncherPlace.GameDataSettings);
                break;
            case "updates":
                await NavigateAsync(LauncherPlace.UpdateSettings);
                break;
        }
        StartupTrace.Mark("fixture place opened");
        // After the start-up command: the update states click and ask, which waits on a free shell.
        DispatcherQueue.TryEnqueue(async () =>
        {
            try { await OpenUpdateFixtureAsync(); }
            catch (Exception error) { StartupTrace.Mark($"update fixture failed: {error.GetType().Name} {error.Message}"); }
        });
    }

    private void OnFirstContentRendered(object? sender, RenderedEventArgs args)
    {
        CompositionTarget.Rendered -= OnFirstContentRendered;
        StartupTrace.Mark("first content frame");
    }
#endif

    private void OnSizeChanged(object sender, SizeChangedEventArgs args)
    {
        ResizeForDisplay();
    }

    private void OnAppThemeChanged(FrameworkElement sender, object args) =>
        DispatcherQueue.TryEnqueue(() =>
        {
            UpdateShellTheme();
            if (initialized)
                _ = RefreshPlayerAsync();
        });

    private void OnSystemThemeChanged(ThemeSettings sender, object args) =>
        DispatcherQueue.TryEnqueue(() =>
        {
            UpdateShellTheme();
            if (initialized)
                _ = RefreshPlayerAsync();
            if (ContentFrame.Content is HomePage home)
                home.UpdateTheme();
            else if (ContentFrame.Content is ServersPage servers)
                servers.UpdateContrast();
            else if (ContentFrame.Content is SetupPage setup)
                setup.RenderBackdrop();
            settingsWindow?.Page.UpdateContrast();
        });

    internal ConfigSetupOrder SetupOrder { get; set; }
    internal bool IsHighContrast => windowTheme.HighContrast;
    internal ElementTheme DialogTheme => Root.RequestedTheme;
    // A sheet opens on the window the person is using: the Settings window while it is in front.
    internal XamlRoot DialogRoot => settingsWindow is { IsInFront: true } settings ? settings.DialogRoot : Root.XamlRoot;

    private void UpdateShellTheme()
    {
        var theme = Root.ActualTheme;
        var contrast = windowTheme.HighContrast;
        BrandWordmark.Source = new Microsoft.UI.Xaml.Media.Imaging.SvgImageSource(
            new Uri(theme == ElementTheme.Light ? "ms-appx:///Assets/wordmark-ink.svg" : "ms-appx:///Assets/wordmark.svg"));
        BrandWordmark.Visibility = IsVisible(!contrast);
        ContrastWordmark.Visibility = IsVisible(contrast);

        if (useCustomTitleBar)
            ApplyCaptionTheme(AppWindow.TitleBar, theme, contrast);
    }

    // WinRules: the smallest window is 1100 x 700, and never larger than the room its screen has: at 200 percent
    // a 1920 wide one has 960. The list at the left folds to its symbols there, so a page keeps its width.
    private const int MinimumWidth = 1100, MinimumHeight = 700;

    private void ResizeForDisplay(bool startup = false)
    {
        double scale = Root.XamlRoot?.RasterizationScale ?? 1;
        if (AppWindow.Presenter is not OverlappedPresenter presenter)
            return;
        var screen = DisplayArea.GetFromWindowId(AppWindow.Id, startup ? DisplayAreaFallback.Primary : DisplayAreaFallback.Nearest);
        var work = screen.WorkArea;
        var now = (scale, screen.DisplayId.Value, work.Width, work.Height);
        if (!startup && sizedFor == now)
            return;
        bool sameScreen = sizedFor.Screen == screen.DisplayId.Value;
        sizedFor = now;
        presenter.PreferredMinimumWidth = Math.Min(Pixels(MinimumWidth), work.Width);
        presenter.PreferredMinimumHeight = Math.Min(Pixels(MinimumHeight), work.Height);
        if (startup)
        {
            int width = Math.Min(Pixels(1440), work.Width), height = Math.Min(Pixels(900), work.Height);
            AppWindow.MoveAndResize(new RectInt32(work.X + (work.Width - width) / 2, work.Y + (work.Height - height) / 2, width, height));
        }
        else if (sameScreen && presenter.State == OverlappedPresenterState.Restored &&
            (AppWindow.Size.Width > work.Width || AppWindow.Size.Height > work.Height))
        {
            // The screen itself became smaller. A window on its way to another screen keeps its size.
            int width = Math.Min(AppWindow.Size.Width, work.Width), height = Math.Min(AppWindow.Size.Height, work.Height);
            AppWindow.MoveAndResize(new RectInt32(Math.Clamp(AppWindow.Position.X, work.X, work.X + work.Width - width),
                Math.Clamp(AppWindow.Position.Y, work.Y, work.Y + work.Height - height), width, height));
        }

        int Pixels(int effectivePixels) => (int)Math.Ceiling(effectivePixels * scale);
    }

    private void OnFullScreen(KeyboardAccelerator sender, KeyboardAcceleratorInvokedEventArgs args)
    {
        AppWindow.SetPresenter(AppWindow.Presenter.Kind == AppWindowPresenterKind.FullScreen
            ? AppWindowPresenterKind.Default : AppWindowPresenterKind.FullScreen);
        sizedFor = default;
        ResizeForDisplay();
        args.Handled = true;
    }

    private async void OnNavigation(NavigationView sender, NavigationViewItemInvokedEventArgs args)
    {
        if (ReferenceEquals(args.InvokedItemContainer, HomeItem))
            await RequestPageAsync(LauncherPlace.Home);
        else if (ReferenceEquals(args.InvokedItemContainer, ServersItem))
            await RequestPageAsync(LauncherPlace.Servers);
        else if (ReferenceEquals(args.InvokedItemContainer, LibraryItem))
            await RequestPageAsync(LauncherPlace.Library);
        else if (ReferenceEquals(args.InvokedItemContainer, ConfigsItem))
            await RequestPageAsync(LauncherPlace.Configs);
        else if (ReferenceEquals(args.InvokedItemContainer, SettingsItem))
            OpenSettingsWindow(null);
        else if (args.InvokedItemContainer?.Tag is string address)
            await OpenServersAsync(ServerScope.Favorites, address);
    }

    private Task RequestPageAsync(LauncherPlace place, ServerScope? scope = null, string? address = null)
    {
        StartupTrace.Mark($"page requested {place} busy={busy}");
        return RequestNavigationAsync(() => NavigateAsync(place, scope, address));
    }

    // An in-flight command owns its current page. Keep the latest requested destination
    // until the command releases the shell, including any action for that destination.
    private async Task RequestNavigationAsync(Func<Task> navigate)
    {
        if (IsClosing)
            return;
        pendingNavigation = navigate;
        if (dispatchingNavigation)
            return;

        dispatchingNavigation = true;
        try
        {
            while (pendingNavigation is not null && !IsClosing)
                await RunAsync(async () =>
                {
                    var next = pendingNavigation;
                    pendingNavigation = null;
                    if (next is not null && !flushedForClose && !windowsSessionEnding)
                        await next();
                });
        }
        finally
        {
            pendingNavigation = null;
            dispatchingNavigation = false;
        }
    }

    internal Task OpenServersAsync(ServerScope scope, string? address = null) =>
        RequestPageAsync(LauncherPlace.Servers, scope, address);

    internal Task OpenCheckupAsync() => RequestNavigationAsync(async () =>
    {
        await NavigateAsync(LauncherPlace.Configs);
        if (ContentFrame.Content is ConfigsPage configs)
            configs.OpenCheckup();
    });

    internal Task OpenResolutionAsync() => RequestNavigationAsync(async () =>
    {
        BringMainWindowForward();
        await NavigateAsync(LauncherPlace.Configs);
        if (ContentFrame.Content is ConfigsPage configs)
            configs.OpenResolution();
    });

    internal async Task NavigateAsync(LauncherPlace place, ServerScope? scope = null, string? address = null,
        bool refreshServers = true, LauncherPlace cancelSetupTo = LauncherPlace.GameDataSettings)
    {
        StartupTrace.Mark($"page opening {place}");
        CloseJumpTo(restoreFocus: false);
        if (place is LauncherPlace.Settings or LauncherPlace.GameDataSettings or LauncherPlace.UpdateSettings)
        {
            // Settings is its own window, as on the Mac. The launcher window stays where it is, except
            // when it was showing Setup (cancelled Setup returns to Home behind the Settings window).
            if (ContentFrame.Content is SetupPage || ContentFrame.Content is null)
                await NavigateAsync(LauncherPlace.Home);
            OpenSettingsWindow(place switch
            {
                LauncherPlace.GameDataSettings => SettingsPage.GameDataPane,
                LauncherPlace.UpdateSettings => SettingsPage.UpdatesPane,
                _ => null
            });
            return;
        }
        Nav.IsPaneVisible = jumpEnabled = !session.SetupActive && place != LauncherPlace.Setup;
        if (Nav.IsPaneVisible)
        {
            await RefreshPlayerAsync();
            RefreshFavorites();
        }
        if (place is LauncherPlace.Home or LauncherPlace.Servers or LauncherPlace.Library or LauncherPlace.Configs)
            session.Opened(place switch
            {
                LauncherPlace.Home => UsagePage.Home,
                LauncherPlace.Servers => UsagePage.Servers,
                LauncherPlace.Library => UsagePage.Library,
                _ => UsagePage.Configs
            });
        if (place == LauncherPlace.Setup)
        {
            var page = new SetupPage(this, session, cancelSetupTo);
            ContentFrame.Content = page;
            await page.RefreshAsync();
        }
        else if (place == LauncherPlace.Home)
        {
            Nav.SelectedItem = HomeItem;
            var page = new HomePage(this, session);
            ContentFrame.Content = page;
            await page.RefreshAsync();
        }
        else if (place == LauncherPlace.Servers)
        {
            Nav.SelectedItem = ServersItem;
            var page = serversPage ??= new ServersPage(this, session);
            ContentFrame.Content = page;
            page.Open(scope, address, refreshServers);
        }
        else if (place == LauncherPlace.Library)
        {
            Nav.SelectedItem = LibraryItem;
            ContentFrame.Content = new LibraryPage(this, session);
        }
        else
        {
            nint owner = WinRT.Interop.WindowNative.GetWindowHandle(this);
            var model = await Task.Run(async () =>
            {
                var configs = new ConfigsViewModel(session, owner);
                await configs.LoadSharingAsync();
                return configs;
            });
            Nav.SelectedItem = ConfigsItem;
            ContentFrame.Content = new ConfigsPage(this, model);
        }
        object? content = ContentFrame.Content;
        DispatcherQueue.TryEnqueue(Microsoft.UI.Dispatching.DispatcherQueuePriority.Low, () =>
        {
            if (ReferenceEquals(ContentFrame.Content, content) && content is Page and not SetupPage &&
                CanRestoreMainFocus("navigation"))
            {
                FocusPageAction();
            }
        });
    }

    private bool CanRestoreMainFocus(string reason)
    {
        // Navigation can finish after another window has taken keyboard focus.
        nint window = WinRT.Interop.WindowNative.GetWindowHandle(this);
        bool restore = window != 0 && window == GetForegroundWindow() && !IsIconic(window) && IsWindowVisible(window);
        StartupTrace.Mark($"main focus restore reason={reason} allowed={restore} settingsInFront={settingsWindow?.IsInFront == true}");
        return restore;
    }

    private void FocusPageAction()
    {
        if (ContentFrame.Content is Page page && FocusManager.FindFirstFocusableElement(page) is Control action)
            action.Focus(FocusState.Programmatic);
    }

    private void OnClientStarted()
    {
        session.GameFiles.SetGameRuns(true);
        MinimizeForGame();
    }

    private void OnGameFilesChanged()
    {
        settingsWindow?.Page.RefreshGameFiles();
        if (ContentFrame.Content is HomePage home)
            home.RefreshGameFiles();
    }

    internal async Task RefreshPlayerAsync(bool loadoutChanged = false)
    {
        var player = await session.ReadPlayerAsync();
        PlayerName.Inlines.Clear();
        AddGameName(PlayerName, player.Name, Root.ActualTheme, IsHighContrast);
        PaneLoadout.Text = player.Loadout ?? player.Key;
        Microsoft.UI.Xaml.Automation.AutomationProperties.SetItemStatus(PlayerPlate, $"{QuakeColors.Plain(player.Name)}, {PaneLoadout.Text}");
        if (!loadoutChanged)
            return;
        if (ContentFrame.Content is HomePage home)
            await home.RefreshAsync();
        else if (ContentFrame.Content is ConfigsPage configs)
            configs.RefreshActiveLoadout();
        else if (ContentFrame.Content is ServersPage servers)
            servers.RefreshActiveLoadout();
    }

    internal void RefreshFavorites()
    {
        while (Nav.MenuItems.Count > 4)
            Nav.MenuItems.RemoveAt(Nav.MenuItems.Count - 1);
        if (session.Library.Favorites.Count == 0)
            return;
        Nav.MenuItems.Add(new NavigationViewItemHeader { Content = "Favorites" });
        bool largeText = new global::Windows.UI.ViewManagement.UISettings().TextScaleFactor > 1.2;
        foreach (var favorite in session.Library.Favorites.Select(session.ServerForAddress)
            .OrderBy(row => QuakeColors.Plain(row.Name), StringComparer.CurrentCultureIgnoreCase).Take(12))
        {
            var icon = new SymbolIcon(Symbol.Favorite);
            string plain = QuakeColors.Plain(favorite.Name);
            string shortName = plain.Split('|', 2)[0].Trim();
            var title = new TextBlock
            {
                Text = shortName,
                TextWrapping = largeText ? TextWrapping.Wrap : TextWrapping.NoWrap,
                TextTrimming = largeText ? TextTrimming.None : TextTrimming.CharacterEllipsis
            };
            var content = Columns(8, new GridLength(1, GridUnitType.Star), GridLength.Auto);
            content.Children.Add(title);
            if (favorite.MaxPlayers > 0)
            {
                var count = new TextBlock
                {
                    Text = $"{favorite.PlayerCount}/{favorite.MaxPlayers}", Style = StyleFor("CaptionTextBlockStyle"),
                    VerticalAlignment = VerticalAlignment.Center
                };
                if (largeText)
                {
                    content.RowDefinitions.Add(new() { Height = GridLength.Auto });
                    content.RowDefinitions.Add(new() { Height = GridLength.Auto });
                    Grid.SetRow(count, 1);
                }
                Put(content, largeText ? 0 : 1, count);
            }
            var item = new NavigationViewItem
            {
                Content = content, Tag = favorite.Address, Icon = icon,
                SelectsOnInvoked = false
            };
            Microsoft.UI.Xaml.Automation.AutomationProperties.SetName(item, plain);
            Nav.MenuItems.Add(item);
        }
    }

    private async void OnWatchGame(Microsoft.UI.Dispatching.DispatcherQueueTimer sender, object args)
    {
        if (busy || closing)
            return;
        if (session.SetupUpdating)
        {
            session.RefreshUpdateOutcome();
            await session.RecordInstalledUpdateAsync();
            if (!IsClosing)
                RefreshUpdateViews(session.Updates.State);
            return;
        }
        if (!session.SetupComplete)
            return;
        if (session.Updates.State.Phase == UpdatePhase.Ready)
            session.Updates.RefreshInstallBlock(session.UpdateInstaller.Observe());
        bool checkForUpdates = false;
        await RunAsync(async () =>
        {
            await session.Game.ReconcileAsync();
            ShowMigrationProblem();
            var state = session.Game.State;
            session.GameFiles.SetGameRuns(state.Running);
            bool sameRunningState = lastGame?.Running == state.Running;
            var now = DateTimeOffset.UtcNow;
            await RefreshGameViewsAsync(state, now);
            if (session.Hosting.HasActiveServers && now - hostPolled >= TimeSpan.FromSeconds(3))
            {
                hostPolled = now;
                await session.Hosting.PollAsync();
                if (ContentFrame.Content is ServersPage hosting)
                    await hosting.UpdateHostingStateAsync();
            }
            RefreshInstallAction();
            checkForUpdates = sameRunningState && session.CanAutoCheckUpdates &&
                session.Settings.Working.CheckUpdatesAutomatically && updateRequest is null &&
                session.Updates.State.Phase is not (UpdatePhase.Installed or UpdatePhase.Ready or UpdatePhase.Installing) &&
                now >= firstUpdate &&
                LauncherUpdates.AutoCheckDue(now, attemptedUpdate, session.Library.DispatchesCheckedAt, state.Running);
        }, clearProblem: false, waitForBusyCommand: false);
        // The update request owns its cancellation and completion independently of shell commands.
        if (checkForUpdates && !IsClosing && updateRequest is null)
        {
            attemptedUpdate = DateTimeOffset.UtcNow;
            await ShowProblemAsync(() => RunUpdateOperationAsync(install: false, automatic: true));
        }
    }

    private void ShowMigrationProblem()
    {
        string? problem = session.MigrationProblem;
        if (problem == lastMigrationProblem)
            return;
        if (problem is not null)
            ShowShellNotice(problem, InfoBarSeverity.Error);
        else if (Problem.Message == lastMigrationProblem)
            Problem.IsOpen = false;
        lastMigrationProblem = problem;
    }

    private void OnUpdateChanged(LauncherUpdateState state) =>
        DispatcherQueue.TryEnqueue(() =>
        {
            if (flushedForClose || windowsSessionEnding)
                return;
            session.ObserveUpdate(state);
            RefreshUpdateViews(state);
        });

    private void RefreshUpdateViews(LauncherUpdateState state, bool force = false)
    {
        settingsWindow?.Page.RefreshUpdates(state, force);
        if (ContentFrame.Content is HomePage home)
            home.RefreshUpdate(state);
    }

    private async Task CheckUpdatesAndRefreshNewsAsync(bool automatic, CancellationToken cancellationToken)
    {
        string? version = await session.CheckUpdatesAsync(automatic, cancellationToken);
        if (ContentFrame.Content is HomePage home)
            home.RenderNews();
        if (!cancellationToken.IsCancellationRequested)
            await NotifyUpdateAsync(version);
    }

    /// Check, install or cancel, from Settings › Updates and its shortcuts. An install asks first when servers you
    /// host run, unless the caller already asked (Home, the release notes) and passes the confirmed action.
    internal async Task RunUpdateAsync(bool install, UpdateInstallAction? confirmed = null)
    {
        if (updateRequest is not null)
        {
            if (confirmed is null && session.Updates.State.CanCancel)
                updateRequest.Cancel();
            return;
        }
        if (!session.CanCheckUpdates || IsClosing)
            return;
        if (install && session.Updates.State.Offer is not null && confirmed is null)
        {
            confirmed = await ConfirmInstallAsync();
            if (confirmed is null || updateRequest is not null || IsClosing)
                return;
        }
        await RunUpdateOperationAsync(install, automatic: false, confirmed);
    }

    private async Task RunUpdateOperationAsync(bool install, bool automatic, UpdateInstallAction? confirmed = null)
    {
        using var request = new CancellationTokenSource();
        var finished = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        updateRequest = request;
        updateFinished = finished;
        StartupTrace.Mark($"update operation started install={install} automatic={automatic}");
        try
        {
            if (install && confirmed is not null)
            {
                var result = await InstallAsync(confirmed, request.Token);
                if (result.Phase == UpdatePhase.Installing)
                {
                    if (!await CloseSettingsWindowAsync())
                        return;
                    await session.Reports.Usage.FlushAsync();
                    await ReleaseClosedPagesAsync();
                    flushedForClose = true;
                    Close();
                }
            }
            else
                await CheckUpdatesAndRefreshNewsAsync(automatic, request.Token);
        }
        finally
        {
            StartupTrace.Mark($"update operation settled cancelled={request.IsCancellationRequested} phase={session.Updates.State.Phase}");
            updateRequest = null;
            updateFinished = null;
            finished.SetResult();
        }
    }

    internal void ApplyAppearance(LauncherAppearance appearance)
    {
        Root.RequestedTheme = appearance switch
        {
            LauncherAppearance.Light => ElementTheme.Light,
            LauncherAppearance.Dark => ElementTheme.Dark,
            _ => ElementTheme.Default
        };
        settingsWindow?.ApplyTheme(Root.RequestedTheme);
    }

    internal bool IsBusy => busy;
    internal bool IsClosing => closing || closeRequested || flushedForClose || windowsSessionEnding;
    internal void ClearProblem() => Problem.IsOpen = false;

    internal async Task<string?> PickFolderAsync(string title = "Choose the Call of Duty 2 folder", WindowId? owner = null)
    {
        if (IsClosing)
            return null;
        var picker = new FolderPicker(owner ?? AppWindow.Id) { Title = title };
        return (await picker.PickSingleFolderAsync())?.Path;
    }

    internal async Task RunAsync(Func<Task> action, bool clearProblem = true, bool waitForBusyCommand = true)
    {
        if (!await commands.EnterAsync(() => IsClosing, waitForBusyCommand))
            return;
        if (clearProblem)
            Problem.IsOpen = false;
        try { await ShowProblemAsync(action); }
        finally
        {
            commands.Leave();
            // Jump can reopen as a sheet closes, before the owning command releases busy.
            if (jumpOpen && !jumpSettings && !IsClosing)
                RenderJumpResults(preserveSelection: true);
            if (closeRequested)
            {
                closeRequested = false;
                if (!flushedForClose && !windowsSessionEnding)
                    await CompleteCloseAsync();
            }
            if (!flushedForClose && !windowsSessionEnding)
            {
                SchedulePendingJump();
                ScheduleActivation();
                RefreshTaskbarJumpList();
            }
            if (!flushedForClose && !windowsSessionEnding && closingHomeSheet)
                await ResumeHomeShortcutAsync();
        }
    }

    internal async Task ShowProblemAsync(Func<Task> action)
    {
        try { await action(); }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException or JsonException
            or ArgumentException or FormatException or LaunchPlanException or System.Runtime.InteropServices.COMException
            or System.ComponentModel.Win32Exception
            or ConfigDirectoryException or ConfigImportSessionException or ConfigBindingException or ConfigEditException)
        {
            ShowShellNotice(error.Message, InfoBarSeverity.Error);
            if (error.Message == MediaRow.PlayBlocked && session.ClientIsRunning)
                gameNotice = error.Message;
        }
    }

}

internal enum LauncherPlace { Setup, Home, Settings, GameDataSettings, UpdateSettings, Servers, Library, Configs }
