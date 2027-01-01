using System.Collections.Immutable;
using System.Globalization;
using CoD2Unbound.Core;
using CoD2Unbound.Windows.Platform;
using CoD2Unbound.Windows.ViewModels;
using Microsoft.UI;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Automation;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Media.Imaging;
using Windows.ApplicationModel.DataTransfer;

using static CoD2Unbound.Windows.Views.PagePresentation;

namespace CoD2Unbound.Windows.Views;

public sealed partial class SettingsPage : Page
{
    private readonly MainWindow shell;
    private readonly WindowId windowId;
    private readonly WindowsLauncherSession session;
    private readonly SettingsViewModel model;
    private CancellationTokenSource? saveDelay;
    private bool settingsSaveFailed;
    // Set when the Settings window closes: saves still running finish, but nothing touches the closed window.
    private bool detached;
    private int savesRunning;
    private TaskCompletionSource? savesSettled;
    private readonly Dictionary<string, Func<Task>> retryDirectSaves = [];
    private Control? saveEditor;
    private Border? updateCard;
    // Under the card after a confirmed install gave up because a server didn't stop: the shared core's reason.
    private InfoBar? updateReason;
    private TextBlock? updateMessage;
    private ProgressBar? updateProgress;
    private LauncherUpdateState? renderedUpdate;
    private GameSettings? previousDisplay;
    private string? advancedDraft;
    private string? advancedProblem;
    private int advancedReview;
    private int lastPane = -1;

    internal const string GameDataPane = "Game Data", UpdatesPane = "Updates";
    private const string SaveGameData = "Use This Folder";

    /// The chosen pane's name; the Settings window takes it as its title, as the Mac's does.
    internal event Action<string>? PaneChanged;
    internal string PaneTitle => (Panes.SelectedItem ?? Panes.Items[0]).Text;
    internal event Action? ContentResized;
    private readonly global::Windows.UI.ViewManagement.UISettings textSettings = new();
    private bool EnlargedText => textSettings.TextScaleFactor > 1;
    internal double HeaderHeight =>
        (EnlargedText ? PaneStrip.ActualHeight : Panes.ActualHeight + Panes.Margin.Top + Panes.Margin.Bottom) + 1;
    internal double PaneContentHeight => PaneBody.ActualHeight;

    internal SettingsPage(MainWindow shell, WindowsLauncherSession session, WindowId windowId, string? openPane = null)
    {
        this.shell = shell;
        this.session = session;
        this.windowId = windowId;
        model = new(session);
        InitializeComponent();
        if (textSettings.TextScaleFactor >= 2)
        {
            PaneStrip.HorizontalScrollBarVisibility = ScrollBarVisibility.Visible;
            PaneScroll.VerticalScrollBarVisibility = ScrollBarVisibility.Visible;
            PaneScroll.IsTabStop = true;
            AutomationProperties.SetName(PaneScroll, "Settings content");
        }
        PaneBody.SizeChanged += (_, _) => ContentResized?.Invoke();
        PaneStrip.SizeChanged += (_, _) =>
        {
            if (EnlargedText)
                ContentResized?.Invoke();
        };
        ActualThemeChanged += (_, _) => UpdateProgressTheme();
        model.RefreshData();
        RefreshDisplayRunning(session.ClientIsRunning);
        var initial = Panes.Items.FirstOrDefault(item => item.Text == openPane)
            ?? Panes.Items[Math.Clamp(Current.LastSettingsPane, 0, Panes.Items.Count - 1)];
        Panes.SelectedItem = initial;
        Loaded += (_, _) =>
        {
            if (Panes.SelectedItem is null)
                Panes.SelectedItem = initial;
        };
    }

    private GameSettings Current => model.Settings.Working;

    private async void OnPaneChanged(SelectorBar sender, SelectorBarSelectionChangedEventArgs args)
    {
        Feedback.IsOpen = false;
        PaneScroll.ChangeView(null, 0, null);
        Render();
        PaneChanged?.Invoke(PaneTitle);
        int pane = Panes.Items.IndexOf(Panes.SelectedItem);
        if (pane >= 0 && Current.LastSettingsPane != pane)
            await ChangeAsync(Current with { LastSettingsPane = pane });
    }

    private void Render()
    {
        if (detached)
            return;
        Fields.Children.Clear();
        graphicsChip = null;
        graphicsChoices = null;
        fillServerDownloads = null;
        updateCard = null;
        updateReason = null;
        int pane = Panes.Items.IndexOf(Panes.SelectedItem);
        if (pane >= 0 && lastPane != pane)
        {
            lastPane = pane;
            session.Opened(UsagePage.General + pane);
        }
        switch (pane)
        {
            case 0: General(); break;
            case 1: Display(); break;
            case 2: GameData(); break;
            case 3: Privacy(); break;
            case 4: Updates(); break;
            case 5: Advanced(); break;
            case 6: About(); break;
        }
    }

    private void General()
    {
        Group("Game");
        // The second sentence follows the player's answer to “Don’t ask again” on the switch question.
        Choice("Game version", session.AlwaysUseServerVersion
                ? "Used for the game’s own menu and for Original 1.3 servers. CoD2x servers always start CoD2x; to be asked first again, use Reset Warnings in Advanced."
                : "Used for the game’s own menu and for Original 1.3 servers. CoD2x servers need CoD2x: if you play Original 1.3, the launcher asks before it switches for that match.",
            ["CoD2x " + Cod2xFiles.Version, "Original 1.3"], (int)Current.Engine,
            async value => await ChangeAsync(Current with { Engine = (GameEdition)value }));
        Switch("Minimize CoD2 Unbound while the game is running", "It comes back when you close the game.",
            Current.HideWhilePlaying, value => ChangeAsync(Current with { HideWhilePlaying = value }));
        VoiceInput();
        Group("Launcher");
        Choice("Appearance", null, ["Match System", "Light", "Dark"], (int)Current.Appearance,
            async value => await ChangeAsync(Current with { Appearance = (LauncherAppearance)value }));
        Switch("Refresh the server list when Servers opens", "Off, nothing is contacted until you press Refresh.",
            Current.RefreshServersOnOpen, value => ChangeAsync(Current with { RefreshServersOnOpen = value }));
        var hint = new InfoBar
        {
            Title = "Looking for mouse, brightness, network, HUD or sound?",
            Message = "They live in your loadouts, so every loadout keeps its own.",
            IsOpen = true, IsClosable = false,
            ActionButton = Action("Open Configs", shell.OpenConfigsFromSettingsAsync)
        };
        hint.Margin = new Thickness(0, 16, 0, 0);
        Fields.Children.Add(hint);
    }

    /// The switch question's “Don’t ask again” was just ticked in the main window: the line under Game version follows it.
    internal void RefreshGameVersion()
    {
        if (Panes.Items.IndexOf(Panes.SelectedItem) == 0)
            Render();
    }

    // Listing endpoints does not start capture. The game opens the selected name through SDL on its worker.
    private void VoiceInput()
    {
        Group("Voice chat · Original 1.3");
        var picker = new ComboBox { MaxWidth = 225 };
        AutomationProperties.SetName(picker, "Microphone");
        var choices = new List<string?>();
        bool filling = false;
        void Fill(IEnumerable<string> names)
        {
            filling = true;
            picker.Items.Clear();
            choices.Clear();
            void Add(string? value, string title)
            {
                choices.Add(value);
                picker.Items.Add(title);
            }
            Add(null, "System default");
            Add("off", "Off");
            foreach (var group in names.GroupBy(name => name, StringComparer.Ordinal))
                if (group.Count() == 1 && group.Key.Length is > 0 and <= 1019)
                    Add("name:" + group.Key, group.Key);
            if (!choices.Contains(Current.Microphone))
                Add(Current.Microphone, "Unavailable microphone");
            picker.SelectedIndex = choices.IndexOf(Current.Microphone);
            filling = false;
        }
        async Task RefreshAsync()
        {
            try
            {
                var devices = await global::Windows.Devices.Enumeration.DeviceInformation.FindAllAsync(
                    global::Windows.Devices.Enumeration.DeviceClass.AudioCapture);
                if (!detached && picker.IsLoaded && !picker.IsDropDownOpen)
                    Fill(devices.Where(device => device.IsEnabled).Select(device => device.Name));
            }
            catch (Exception error) when (error is UnauthorizedAccessException or System.Runtime.InteropServices.COMException)
            {
                // Default and Off are still available when Windows will not list endpoints.
            }
        }
        Fill([]);
        picker.Loaded += async (_, _) => await RefreshAsync();
        picker.DropDownClosed += async (_, _) => await RefreshAsync();
        picker.SelectionChanged += async (_, _) =>
        {
            if (!filling && picker.SelectedIndex >= 0)
                await ChangeAsync(Current with { Microphone = choices[picker.SelectedIndex] }, picker);
        };
        Row("Microphone", "Applies the next time you start the game. If your microphone is missing, voice input stays off until it returns.", picker);
    }

    private void GameData()
    {
        var data = model.Data;
        Group("Game files");
        var choose = Action("Change…", async () =>
        {
            if (await shell.PickFolderAsync(owner: windowId) is { } path)
            {
                await model.ChooseAsync(path);
                retryDirectSaves.Remove(SaveGameData);
                RefreshSaveFailure();
                Render();
            }
        });
        choose.IsEnabled = !session.Game.State.Running;
        var reveal = Action("Show in File Explorer", () => OpenAsync(data.Path));
        reveal.IsEnabled = data.State == SetupDataState.Found;
        var dataActions = Buttons(reveal, choose);
        if (model.HasPendingData)
        {
            var use = Action(SaveGameData, () => SaveDirectAsync(SaveGameData, async () =>
            {
                await model.SaveDataAsync();
                session.Record(new(UsageKind.SettingChanged, (int)UsageSetting.GameDataFolder));
                Render();
            }));
            use.IsEnabled = data.State == SetupDataState.Found && !session.Game.State.Running;
            dataActions = Buttons(use, Action("Cancel", () =>
            {
                retryDirectSaves.Remove(SaveGameData);
                RefreshSaveFailure();
                model.CancelDataChange();
                Render();
                return Task.CompletedTask;
            }));
        }
        bool found = data.State == SetupDataState.Found;
        string dataStatus = data.State switch
        {
            SetupDataState.Found => "Found",
            SetupDataState.Damaged or SetupDataState.UnfinishedSteam => "Incomplete",
            SetupDataState.PathTooLong => "Path too long",
            SetupDataState.InOwnFolder => "Can’t be used",
            _ => "Not found"
        };
        dataActions.Children.Insert(0, SettingStatus(dataStatus, found));
        Row("Game data", string.Join("\n", new[]
        {
            data.Path, data.Problem is { } wrong ? GameFilesWords.Shown(wrong) : (data.State == SetupDataState.Found ? SetupSession.FoundSummary : "")
        }.Where(line => line.Length != 0)), dataActions, Fluent("Folder", 14));
        GameFilesRow();
        Cod2xMenus();
        bool hasKey = session.Setup.HasStoredKey;
        var changeKey = Action(hasKey ? "Replace…" : "Add Key…", ReplaceKeyAsync);
        changeKey.IsEnabled = !session.ClientIsRunning;
        Row("CD key", hasKey ? "Stored only on this PC. " + CdKey.OnlineLater : "No key stored. The game needs one to join servers.",
            Buttons(SettingStatus(hasKey ? CdKey.LooksRight : "Missing", hasKey), changeKey), SystemIcon("SystemPermissions", 14));
        Fields.Children.Add(filesBanner);
        Group("Your files");
        Row("Check this PC", "Check graphics, free space and the game files.", Action("Check this PC", () =>
        {
            var check = session.CheckThisPC(data.Path);
            ShowFeedback(check.Detail, check.Problem is null ? InfoBarSeverity.Success : InfoBarSeverity.Error);
            return Task.CompletedTask;
        }), Fluent("ShieldCheckmark", 14));
        Row("Loadouts, demos and screenshots", session.HomePath,
            Action("Show Data Folder", () => OpenAsync(session.HomePath)), Fluent("Document", 14));
        ServerDownloadsRow();
        var versions = new StackPanel { Spacing = 4 };
        AddEdition(GameEdition.Cod2x, "CoD2x " + Cod2xFiles.Version);
        AddEdition(GameEdition.Original, "Original 1.3");
        if (versions.Children.Count > 0)
            Row("Game versions installed", null, versions, Fluent("Desktop", 14));
        var setupAgain = Action("Set Up Again…", ConfirmSetupAgainAsync);
        setupAgain.IsEnabled = !session.ClientIsRunning && !session.SetupUpdating;
        Row("Set up again", "Walks through game data and CD key once more. Your loadouts, demos and screenshots stay. You can cancel at any step.",
            setupAgain);

        void AddEdition(GameEdition edition, string name)
        {
            if (!session.HasClient(edition))
                return;
            var label = IconLabel("Check", name, 14);
            var check = (FontIcon)label.Children[0];
            check.Style = StyleFor("PositiveIcon");
            label.Spacing = 6;
            versions.Children.Add(label);
        }
    }

    private static TextBlock SettingStatus(string text, bool ready) => new()
    {
        Text = text,
        Style = StyleFor(ready ? "PositiveCaption" : "NegativeText"),
        VerticalAlignment = VerticalAlignment.Center
    };

    private async Task ReplaceKeyAsync()
    {
        if (await shell.EditCdKeyAsync())
        {
            Render();
            ShowFeedback("CD key saved.", InfoBarSeverity.Success);
        }
    }

    private async Task ConfirmSetupAgainAsync()
    {
        var dialog = Dialog("Run setup again?",
            Body("You’ll go through game data and CD key. Your loadouts, demos and screenshots stay, and you can cancel at any step."),
            "Set up again");
        if (await dialog.ShowSheetAsync() == ContentDialogResult.Primary)
            await shell.OpenSetupAgainAsync(LauncherPlace.GameDataSettings);
    }

    private void Privacy()
    {
        Fields.Children.Add(new InfoBar
        {
            Message = "CoD2 Unbound has no account. Its crash reports and usage data stay off unless you turn them on. The game and the launcher also contact the services listed below.",
            IsOpen = true, IsClosable = false, Severity = InfoBarSeverity.Informational
        });
        var reports = session.Reports;
        Group("Sharing");
        if (reports.CrashAvailable)
        {
            var crash = PrivacySwitch(PrivacyPresentation.CrashSwitch, Current.SendCrashReports, "H", session.SetCrashAsync);
            Row(PrivacyPresentation.CrashSwitch,
                "If the game crashes, the report includes what failed and when, a report number, the app and game versions, your Windows version and PC model, and the game’s report. Never your CD key or your Windows user name.",
                Buttons(PrivacyPresentation.PreviewButton(true, "F", shell, reports), crash));
        }
        Row(PrivacyPresentation.Cod2xSwitch,
            "Errors, crashes and freezes in CoD2x, sent by CoD2x to the people who make it. A report includes recent CoD2x log text and CoD2x’s IDs for this PC. A crash or freeze report can add selected game settings including your player name, a list of files and folders in the game’s main folder, and samples of the game’s memory. Changes apply the next time CoD2x starts.",
            PrivacySwitch(PrivacyPresentation.Cod2xSwitch, Current.SendCoD2xReports, "X", session.SetCoD2xReportsAsync));
#if COD2_CODX_147
        Row(TranslationConsent.Title, TranslationConsent.Description,
            PrivacySwitch(TranslationConsent.Title, Current.ShareCoD2xTranslations, "T", session.SetTranslationsAsync));
#endif
        if (reports.Usage.Available)
        {
            var usage = PrivacySwitch(PrivacyPresentation.UsageSwitch, reports.Usage.InstallNumber is not null, "U",
                value => session.SetUsageAsync(value, UsageSource.Settings));
            Row(PrivacyPresentation.UsageSwitch,
                "Which screens and features you use, how long games ran and the choices you pick, with your PC’s model and hardware, versions and country, to PostHog in the EU. Never your name, CD key, servers or configs.",
                Buttons(PrivacyPresentation.PreviewButton(false, "W", shell, reports), usage));
            if (reports.Usage.InstallNumber is { } id)
            {
                string full = id.ToString("D");
                var number = new TextBlock { Text = full[..8] + "…", Style = StyleFor("AddressText") };
                number.VerticalAlignment = VerticalAlignment.Center;
                AutomationProperties.SetName(number, "Install number " + full);
                ToolTipService.SetToolTip(number, full);
                const string resetNumber = "Reset Number";
                var reset = Action(resetNumber, () => SaveDirectAsync(resetNumber, async () =>
                {
                    await session.ResetUsageAsync();
                    Render();
                }));
                reset.Style = StyleFor("SubtleAction");
                reset.AccessKey = "R";
                AutomationProperties.SetName(reset, "Reset number");
                ToolTipService.SetToolTip(reset, "Make a new number, so later sessions don’t link to earlier ones");
                Row("Install number", PrivacyPresentation.NumberDetail, Buttons(number, reset));
            }
        }
        Group("On this PC");
        Switch("Match summaries", "Notes on how each match ran, so Check-up can advise you. Kept on this PC, the last 200 matches.", Current.MatchSummariesEnabled,
            value => ChangeAsync(Current with { MatchSummariesEnabled = value }));
        var delete = Action("Delete Summaries…", async () =>
        {
            int count = session.ReadMatches().Length;
            if (session.ClientIsRunning || count == 0 ||
                !await ConfirmAsync("Delete match summaries?",
                    count == 1 ? "Delete the one match summary on this PC?" : $"Delete all {count} match summaries on this PC?",
                    "Delete Summaries"))
                return;
            if (session.ClientIsRunning)
                return;
            await session.DeleteMatchHistoryAsync();
            Render();
            ShowFeedback("Match summaries deleted.", InfoBarSeverity.Success);
        });
        delete.Style = StyleFor("SubtleAction");
        delete.IsEnabled = !session.Game.State.Running && !session.ReadMatches().IsEmpty;
        Row("Saved match summaries", null, delete);

        Group("What CoD2 Unbound contacts");
        var contacts = new StackPanel();
        foreach (var (who, when) in new (string, string)[]
        {
            ("Master servers", "Activision’s and the CoD2x project’s, when the internet server list refreshes. The original game also asks Activision for its server list."),
            ("Activision’s key server", "When the game checks your key, as the original game does: your CD key, a hash of it, and whether the key may be checked anonymously."),
            ("Game servers", "The launcher asks listed servers, favorites and recent servers for their status when the list refreshes. The one you join gets your player name, a hash of your CD key, game settings and any server password you supplied. When you play with CoD2x, the server also gets the CoD2x protocol version and CoD2x’s IDs for this PC."),
            ("Addresses a server names", "A server can name a web address for the game to download maps and mods from, and with CoD2x, one to upload the match recording to."),
            ("The CoD2x project", "CoD2x checks for updates when the game’s menu opens. It sends your CoD2x version, a hash of your CD key if available, CoD2x’s own install number and IDs for this PC, and a short description of the system: its version, edition and build, its compatibility-mode settings, the country in its region settings, and whether it runs in a virtual machine or as administrator. It also sends how many times the hardware has changed and, after a change, the previous hardware ID and the old and new hardware details, serial numbers included. This is how CoD2x’s own update check works. CoD2x can also download missing zPAM files a server needs from the project’s site."),
            ("GitHub", "Used for updates, the news on Home, player setups in Configs and zPAM downloads for servers you host. In Report a Problem, Look on GitHub asks for open issues with a few of your words, and Open GitHub opens a form in your browser with what you wrote and the details you left ticked."),
            ("Steam", "Only if you choose to download the game from Steam in setup. The Steam app handles sign-in and downloads the game. The launcher never sees your Steam name or password."),
            ("Config links", "Only a link you paste into Configs to import from it."),
            ("cod2unbound.com, for reports", "When you open Report a Problem, to learn whether it takes reports, and when you send one: what you wrote and the details you left ticked, with keys, passwords and addresses blanked. It posts them as a public issue on GitHub. It counts reports under a scrambled code for your connection, by the hour and by the day, and doesn’t keep your network address. It also keeps a checksum of the text, so that the same report isn’t posted twice. Both go a day after the last report."),
            ("cod2unbound.com", "As a fallback for updates, the news on Home and the Player Setups catalogue. When you choose Share Setup: the cleaned config, the name you type, the game and app versions, and how many lines were left out and why. The setup is posted publicly on GitHub. Stop Sharing sends the request number and its private token."),
            ("The certificate’s issuer", "When an update’s signature is verified, Windows asks whether it is still valid. Nothing about you."),
            ("Servers you host", "Only while one runs. Set to The Internet, it lists itself on the master servers, with its settings and the names, scores and pings of the players on it. While its page is open, the launcher asks the CoD2x list which internet address this PC has, and looks for the server in the public list, again every three minutes. For a server on your network only, neither is asked. When a player joins an internet server you host, it asks Activision’s key server to check their key, sending the player’s network address, the mod it runs, a one-time number for the check, whether anonymous checks are allowed, and the player’s key hash if it has one. A CoD2x server set to The Internet can ask the CoD2x project about new versions, with its CoD2x version and platform. Its periodic check also lists any zPAM versions installed.")
        })
            PrivacyPresentation.AddContact(contacts, who, when);
        if (reports.CrashAvailable)
            PrivacyPresentation.AddContact(contacts, "Crash reports", "Only with the CoD2 Unbound crash reports switch on when you start the game and when it crashes. The launcher keeps track of reports Sentry has accepted to avoid sending them again.");
        PrivacyPresentation.AddContact(contacts, "CoD2x crash reports",
            "Only if the CoD2x crash reports switch was on when you started CoD2x. Error reports include the CoD2x version, what went wrong, where in CoD2x’s code, CoD2x’s install and hardware IDs for this PC, the system description, and recent CoD2x log text. Crash and freeze reports can also include the time, the game’s threads and samples of its memory, the program’s state, executable and folder paths, loaded modules and their paths, selected game settings including your player name, and a list of files and folders in the game’s main folder with file sizes when available. CoD2x tries sending reports waiting from earlier runs the next time it starts with the switch on.");
        if (TipPage.Link is not null)
            PrivacyPresentation.AddContact(contacts, TipPage.ContactName, TipPage.ContactText);
        if (reports.Usage.Available)
            PrivacyPresentation.AddContact(contacts, "PostHog, in the EU", "While you use the launcher, only if usage data is on. Usage events and a random install number.");
        Fields.Children.Add(PrivacyPresentation.GroupCard(contacts));
        Fields.Children.Add(new HyperlinkButton { Content = "Read the full privacy notice",
            NavigateUri = new Uri("https://cod2unbound.com/privacy") });
    }

    private ToggleSwitch PrivacySwitch(string name, bool value, string key, Func<bool, Task> save)
    {
        var control = new ToggleSwitch { OnContent = "On", OffContent = "Off", IsOn = value, MinWidth = 0, AccessKey = key };
        AutomationProperties.SetName(control, name);
        control.Toggled += async (_, _) =>
        {
            if (!control.IsEnabled)
                return;
            bool requested = control.IsOn;
            control.IsEnabled = false;
            try
            {
                await shell.RunAsync(() => SaveDirectAsync(name, () => save(requested)));
            }
            finally
            {
                control.IsEnabled = true;
                if (!detached && Panes.SelectedItem == Panes.Items[3])
                    Render();
            }
        };
        return control;
    }

    private void Updates()
    {
        updateCard = new Border { Style = StyleFor("FieldCard"), Padding = new Thickness(20, 16, 20, 16) };
        Fields.Children.Add(updateCard);
        updateReason = new InfoBar { Severity = InfoBarSeverity.Error, IsOpen = false, IsClosable = false };
        AutomationProperties.SetAutomationId(updateReason, "UpdateStopReason");
        Fields.Children.Add(updateReason);
        RenderUpdate(session.Updates.State);
        Switch("Check for updates automatically", "Once a day, when the launcher is open. Nothing is downloaded until you choose Install.", Current.CheckUpdatesAutomatically,
            value => ChangeAsync(Current with { CheckUpdatesAutomatically = value }));
        Group("Game versions");
        bool hasCod2x = session.HasClient(GameEdition.Cod2x);
        bool hasOriginal = session.HasClient(GameEdition.Original);
        Row(ConnectDialog.EditionName(GameEdition.Cod2x),
            hasCod2x ? "The version current CoD2x servers expect. Updates arrive with the app." : "Not included in this copy of the app.",
            hasCod2x ? SettingStatus("Current", true) : Caption("Not included"));
        Row(ConnectDialog.EditionName(GameEdition.Original),
            hasOriginal ? "The final official patch. It doesn’t change." : "Not included in this copy of the app.",
            Caption(hasOriginal ? "Final" : "Not included"));
        Fields.Children.Add(new HyperlinkButton
        {
            Content = "Release notes for every version",
            NavigateUri = WindowsReleaseAssets.ReleasesPage,
            HorizontalAlignment = HorizontalAlignment.Left
        });
    }

    private void RenderUpdate(LauncherUpdateState state)
    {
        renderedUpdate = state;
        updateProgress = null;
        string current = session.Version;
        string version = state.AvailableVersion ?? current;
        string installed = $"CoD2 Unbound {current}";
        string available = $"CoD2 Unbound {version} is available";
        string? checkedAt = LastChecked(state.CheckedAt ?? session.Library.DispatchesCheckedAt);
        var actions = new StackPanel { Orientation = Orientation.Horizontal, Spacing = 8, VerticalAlignment = VerticalAlignment.Center };
        string title = available;
        string? message = null;
        bool showProgress = false;
        // What Install would do now (the Mac's affected servers): its title, whether it can run, and the servers it stops.
        var installAction = shell.CurrentInstallAction();
        var affected = ImmutableArray<UpdateHostedServer>.Empty;
        // A confirmed install that gave up because a server didn't stop: the shared core's pair and its reason.
        string? stopReason = null;

        if (session.SetupUpdating || state.Phase == UpdatePhase.Installing)
        {
            title = session.SetupUpdating ? "Installing the update…" : $"Installing {version}…";
            message = "The launcher reopens when it’s done.";
            showProgress = true;
        }
        else if (state.Issue == UpdateIssue.CheckUnavailable)
        {
            title = "Couldn’t check for updates";
            message = state.Message;
            AddAction("Try Again", "UpdateRetry");
        }
        else if (session.Updates.StopFailure is { } stop)
        {
            title = stop.Title;
            message = stop.Detail;
            stopReason = stop.Reason;
            AddAction(stop.TryAgainTitle, "UpdateRetry", install: state.Offer is not null);
        }
        else if (state.Issue == UpdateIssue.Refused)
        {
            title = $"CoD2 Unbound {version} wasn’t installed";
            message = $"This update didn’t pass CoD2 Unbound’s safety checks, so nothing was installed. You can get {version} from the website.";
            AddDownloadPage();
        }
        else if (state.Issue == UpdateIssue.ProtectedLocation)
        {
            message = $"This copy can’t update itself, because Windows protects the folder it’s installed in. Download {version} from the website and run it.";
            AddWhatsNew(version);
            AddDownloadPage();
        }
        else if (state.Issue == UpdateIssue.SetupFailed)
        {
            title = "The update didn’t finish.";
            message = session.InstallNeedsRepair ? "Run Setup again to repair CoD2 Unbound." :
                $"{current} is still installed and works.";
            AddAction("Try Again", "UpdateRetry");
            AddDownloadPage();
        }
        else if (state.Issue == UpdateIssue.Interrupted)
        {
            message = "The download stopped before it finished.";
            AddAction("Try Again", "UpdateRetry", install: true);
        }
        else if (state.Issue == UpdateIssue.Unexpected)
        {
            title = state.Offer is null ? installed : available;
            message = state.Message ?? "The update could not be completed.";
            AddAction("Try Again", "UpdateRetry", install: state.Offer is not null);
            if (state.Offer is not null)
                AddDownloadPage();
        }
        else if (session.InstalledNotice is { } notice && UpdateInstalledNotice.ShownIn(state))
        {
            // After the launcher's own update, for the rest of this opening (a newer release found replaces it).
            title = notice.SettingsTitle;
            string checkedLine = checkedAt ?? "Not checked yet.";
            message = notice.PreviousVersion.Length > 0 ? notice.SettingsDetail(checkedLine) : checkedLine;
            AddWhatsNew(current);
            AddAction(notice.CheckNowTitle, "UpdateCheck");
        }
        else
        {
            switch (state.Phase)
            {
                case UpdatePhase.Checking:
                    title = "Checking for updates…";
                    message = "Asking for the latest release.";
                    showProgress = true;
                    AddAction("Check Now", "UpdateCheck", enabled: false);
                    break;
                case UpdatePhase.Downloading:
                    message = DownloadMessage(state);
                    showProgress = true;
                    AddAction("Cancel", "UpdateCancel");
                    break;
                case UpdatePhase.Verifying:
                    message = "Checking the download is genuine…";
                    showProgress = true;
                    AddAction("Cancel", "UpdateCancel");
                    break;
                case UpdatePhase.StoppingServers:
                    message = state.Message;
                    showProgress = true;
                    AddAction("Cancel", "UpdateCancel");
                    break;
                case UpdatePhase.Ready:
                    affected = installAction.Servers;
                    title = $"CoD2 Unbound {version} is ready to install";
                    message = state.Hold == UpdateBlock.GameRunning ? "Close Call of Duty 2 to install it. The update waits until then."
                        : state.Hold is not null && affected.IsEmpty ? "Stop your hosted servers to install the update."
                        : $"Downloaded, {Megabytes(state.Offer!.Archive.Size)} MB." +
                            (affected.IsEmpty ? " Installing takes a few seconds and reopens the launcher." : "");
                    AddWhatsNew(version);
                    AddInstall();
                    break;
                case UpdatePhase.Offered:
                    affected = installAction.Servers;
                    message = state.Message ?? $"You have {current}." +
                        (affected.IsEmpty ? " Installing takes a few seconds and reopens the launcher." : "");
                    AddWhatsNew(version);
                    AddInstall();
                    break;
                case UpdatePhase.Installed:
                    title = UpdateWords.Updated(current);
                    message = checkedAt;
                    AddWhatsNew(current);
                    break;
                default:
                    title = UpdateWords.Standing(current, state.WasChecked);
                    message = checkedAt ?? "Not checked yet.";
                    AddAction("Check Now", "UpdateCheck");
                    break;
            }
        }

        var layout = Columns(16, GridLength.Auto, new GridLength(1, GridUnitType.Star), GridLength.Auto);
        Put(layout, 0, new Image
        {
            Source = new BitmapImage(new Uri(Path.Combine(AppContext.BaseDirectory, "Assets", "mark-48.png"))),
            Width = 48, Height = 48, VerticalAlignment = VerticalAlignment.Center
        });
        var words = new StackPanel { Spacing = 2, VerticalAlignment = VerticalAlignment.Center };
        words.Children.Add(new TextBlock { Text = title, Style = StyleFor("CardTitle"), TextWrapping = TextWrapping.Wrap });
        updateMessage = message is null ? null : Body(message);
        if (updateMessage is not null)
            words.Children.Add(updateMessage);
        if (showProgress)
        {
            updateProgress = new ProgressBar { Height = 3, Margin = new Thickness(0, 8, 0, 0),
                IsIndeterminate = state.ProgressPercent is null, Value = state.ProgressPercent ?? 0 };
            AutomationProperties.SetName(updateProgress, "Update progress");
            UpdateProgressTheme();
            words.Children.Add(updateProgress);
        }
        Put(layout, 1, words);
        if (actions.Children.Count != 0)
            Put(layout, 2, actions);
        updateCard!.Child = affected.IsEmpty || installAction.HostingNotice is not { } hostingNotice ? layout
            : new StackPanel { Children = { layout, HostingNotice(affected, hostingNotice) } } as UIElement;
        if (updateReason is not null)
        {
            updateReason.Message = stopReason ?? "";
            updateReason.IsOpen = stopReason is not null;
            updateReason.Visibility = stopReason is null ? Visibility.Collapsed : Visibility.Visible;
        }

        void AddAction(string label, string id, bool install = false, bool enabled = true, bool primary = false)
        {
            var action = Action(label, () => shell.RunUpdateAsync(install), exclusive: false);
            AutomationProperties.SetAutomationId(action, id);
            action.IsEnabled = enabled && session.CanCheckUpdates;
            action.Style = StyleFor(primary ? "AccentButtonStyle" : "MediumButton");
            actions.Children.Add(action);
        }

        // Install and Relaunch, or Stop Server(s) and Install… while servers you host run; unavailable while a game runs.
        void AddInstall() => AddAction(installAction.SettingsButtonTitle, "UpdateInstall", install: true,
            enabled: installAction.CanInstall, primary: installAction.CanInstall);

        void AddDownloadPage()
        {
            var target = state.ReleaseUrl ?? WindowsReleaseAssets.ReleasesPage;
            var action = Action("Open download page", () => OpenAsync(target.AbsoluteUri));
            action.Style = StyleFor("MediumButton");
            AutomationProperties.SetAutomationId(action, "UpdateDownloadPage");
            actions.Children.Add(action);
        }

        void AddWhatsNew(string release)
        {
            var action = Action("What’s New", () => shell.ShowReleaseNotesAsync(release));
            action.Style = StyleFor("MediumButton");
            AutomationProperties.SetAutomationId(action, "UpdateWhatsNew");
            actions.Children.Add(action);
        }
    }

    /// Below the update card's row: each running server and its players, and what installing does to them.
    private static StackPanel HostingNotice(ImmutableArray<UpdateHostedServer> servers, string notice)
    {
        var panel = new StackPanel();
        // The divider runs edge to edge across the card, as on the Mac.
        panel.Children.Add(new Border { Height = 1, Style = StyleFor("CardDivider"), Margin = new Thickness(-20, 16, -20, 0) });
        var row = Columns(12, GridLength.Auto, new GridLength(1, GridUnitType.Star));
        row.Margin = new Thickness(0, 12, 0, 0);
        AutomationProperties.SetAutomationId(row, "UpdateHostingNotice");
        var icon = Fluent("Warning", 16);
        icon.Style = StyleFor("UpdateNoticeIcon");
        icon.VerticalAlignment = VerticalAlignment.Top;
        icon.Margin = new Thickness(0, 2, 0, 0);
        AutomationProperties.SetAccessibilityView(icon, Microsoft.UI.Xaml.Automation.Peers.AccessibilityView.Raw);
        Put(row, 0, icon);
        var words = new StackPanel { Spacing = 5 };
        foreach (var server in servers)
            words.Children.Add(new TextBlock { Text = server.Summary, Style = StyleFor("UpdateServerText") });
        words.Children.Add(Body(notice));
        Put(row, 1, words);
        panel.Children.Add(row);
        return panel;
    }

    private static string? LastChecked(DateTimeOffset? time)
    {
        if (time is null)
            return null;
        var local = time.Value.ToLocalTime();
        return local.Date == DateTime.Today ? $"Last checked today at {local:t}." : $"Last checked {local:d} at {local:t}.";
    }

    private static string Megabytes(long size) => Math.Round(size / 1048576d).ToString(CultureInfo.CurrentCulture);
    private static string DownloadMessage(LauncherUpdateState state) =>
        $"Downloading {state.AvailableVersion}… {Megabytes(state.DownloadedBytes)} of {Megabytes(state.Offer!.Archive.Size)} MB";

    private void UpdateProgressTheme()
    {
        foreach (var bar in new[] { updateProgress, filesProgress })
        {
            if (bar is null)
                continue;
            if (shell.IsHighContrast)
                bar.ClearValue(ProgressBar.ForegroundProperty);
            else
                bar.Foreground = ThemeBrush("LauncherSelectionPillBrush", ActualTheme, false);
        }
    }

    internal void UpdateContrast() => UpdateProgressTheme();

    internal void RefreshUpdates(LauncherUpdateState state, bool force = false)
    {
        if (updateCard is null || (state == renderedUpdate && !force))
            return;
        if (state.Phase == UpdatePhase.Downloading && renderedUpdate?.Phase == UpdatePhase.Downloading && updateProgress is not null)
        {
            renderedUpdate = state;
            updateProgress.Value = state.ProgressPercent ?? 0;
            if (updateMessage is not null)
                updateMessage.Text = DownloadMessage(state);
            return;
        }
        RenderUpdate(state);
    }

    private void Advanced()
    {
        Group("Additional game options");
        var draft = new TextBox
        {
            Text = advancedDraft ?? Current.Advanced, AcceptsReturn = true, MinHeight = 112,
            MaxHeight = 240, TextWrapping = TextWrapping.Wrap
        };
        AutomationProperties.SetName(draft, "Additional game options");
        var problem = Caption(advancedProblem ?? "");
        problem.Style = StyleFor("NegativeText");
        problem.Visibility = IsVisible(problem.Text.Length > 0);
        const string optionsHelp = "Passed to the game when it starts, one setting and its value per line.";
        var help = Caption(optionsHelp);
        help.VerticalAlignment = VerticalAlignment.Center;
        string? cleared = null;
        var clear = new Button { Content = "Clear", IsEnabled = draft.Text.Length > 0, VerticalAlignment = VerticalAlignment.Center };
        clear.Click += (_, _) =>
        {
            if (cleared is { } previous)
            {
                draft.Text = previous;
                SetUndo(null);
            }
            else
            {
                SetUndo(draft.Text);
                draft.Text = "";
            }
        };
        draft.TextChanged += async (_, _) =>
        {
            if (draft.Text.Length > 0)
                SetUndo(null);
            clear.IsEnabled = cleared is not null || draft.Text.Length > 0;
            int reviewId = ++advancedReview;
            string text = advancedDraft = draft.Text.ReplaceLineEndings("\n");
            await shell.ShowProblemAsync(async () =>
            {
                var review = await session.ReviewAdvancedAsync(text, Current);
                if (reviewId != advancedReview || advancedDraft != text)
                    return;
                advancedProblem = review.Problem;
                problem.Text = review.Problem ?? (review.LoadoutOwnedLines.IsEmpty ? "" :
                    $"These lines are controlled by your loadout: {string.Join(", ", review.LoadoutOwnedLines)}.");
                problem.Visibility = IsVisible(problem.Text.Length > 0);
                if (review.Candidate is not null)
                    await ChangeAsync(Current with { Advanced = text }, draft);
            });
        };
        var editor = new StackPanel { Spacing = 8 };
        editor.Children.Add(draft);
        editor.Children.Add(problem);
        var actions = Columns(12, new GridLength(1, GridUnitType.Star), GridLength.Auto);
        Put(actions, 0, help);
        Put(actions, 1, clear);
        editor.Children.Add(actions);
        Fields.Children.Add(new Border { Style = StyleFor("FieldCard"), Child = editor });

        void SetUndo(string? previous)
        {
            cleared = previous;
            help.Text = previous is null ? optionsHelp : "Cleared.";
            clear.Content = previous is null ? "Clear" : "Undo";
        }

        Group("Logs and reset");
        var logs = Action("Open Last Game Log", async () =>
        {
            if (LatestGameLog() is { } path)
                await OpenAsync(path);
            else
                ShowFeedback("There’s no game log yet.", InfoBarSeverity.Informational);
        });
        var copyLog = Action("Copy Last Game Log", async () =>
        {
            if (await session.ReadLatestLogAsync() is { } log)
            {
                var content = new DataPackage();
                content.SetText(log);
                Clipboard.SetContent(content);
                ShowFeedback("Copied the game log.", InfoBarSeverity.Success);
            }
        });
        Row("Logs", "The last 10 game sessions, up to 20 MiB on this PC.", Buttons(logs, copyLog));
        var warnings = Action("Reset Warnings", async () =>
        {
            await ChangeAsync(Current with { DismissedWarnings = [] });
            Render();
        });
        warnings.IsEnabled = !Current.DismissedWarnings.IsEmpty;
        int dismissed = Current.DismissedWarnings.Count;
        Row("Warnings you dismissed", "Brings back every “Don’t ask again” prompt." + dismissed switch
        {
            0 => " None are turned off now.",
            1 => " One is turned off now.",
            _ => $" {dismissed} are turned off now."
        }, warnings);
        var reset = Action("Reset Settings…", async () =>
        {
            if (!await ConfirmAsync("Reset launcher settings?",
                "Everything in the Settings window goes back to how it started. Loadouts, demos, screenshots and your CD key stay.", "Reset Settings"))
                return;
            advancedDraft = advancedProblem = null;
            previousDisplay = null;
            model.Settings.Reset(new GameSettings());
            await ChangeAsync(Current);
            Render();
            if (!settingsSaveFailed)
                ShowFeedback("Settings are back to how they started.", InfoBarSeverity.Success);
        });
        reset.Style = StyleFor("NegativeButton");
        Row("Launcher settings", "Returns everything in this window to how it started. Loadouts, demos, screenshots and your CD key stay.", reset);
    }

    private string? LatestGameLog()
    {
        string folder = session.LogsPath;
        if (!Directory.Exists(folder))
            return null;
        using var root = new WindowsFiles.DirectoryHandles(folder);
        return new DirectoryInfo(folder).EnumerateFiles("engine-*.log")
            .Where(file => (file.Attributes & FileAttributes.ReparsePoint) == 0)
            .OrderByDescending(file => file.LastWriteTimeUtc)
            .ThenByDescending(file => file.Name, StringComparer.Ordinal)
            .FirstOrDefault()?.FullName;
    }

    private Task ChangeAsync(GameSettings settings, Control? editor = null)
    {
        bool editionChanged = settings.Engine != model.Settings.Working.Engine;
        model.Settings.Replace(settings);
        shell.ApplyAppearance(settings.Appearance);
        if (editionChanged)
            shell.RefreshServerJoinEdition();
        if (editor is not null)
            saveEditor = editor;
        return SaveChangesAsync();
    }

    /// Called as the Settings window closes, before its owner flushes the settings.
    internal void Detach()
    {
        detached = true;
        menus?.Cancel();
    }

    /// Completes when every save this page started has finished.
    internal Task SettledAsync() => savesRunning == 0
        ? Task.CompletedTask
        : (savesSettled ??= new(TaskCreationOptions.RunContinuationsAsynchronously)).Task;

    private void EndSave()
    {
        if (--savesRunning == 0 && savesSettled is { } settled)
        {
            savesSettled = null;
            settled.SetResult();
        }
    }

    private async Task SaveChangesAsync(bool immediately = false)
    {
        savesRunning++;
        var before = model.Settings.Saved;
        saveDelay?.Cancel();
        using var delay = new CancellationTokenSource();
        saveDelay = delay;
        try
        {
            if (immediately)
                await model.Settings.FlushAsync(delay.Token);
            else
                await model.Settings.SaveAfterQuietAsync(delay.Token);
            foreach (var item in UsageEvent.Changed(before, model.Settings.Saved))
                session.Record(item);
            if (ReferenceEquals(saveDelay, delay))
                settingsSaveFailed = false;
        }
        catch (OperationCanceledException) when (delay.IsCancellationRequested) { }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException)
        {
            if (ReferenceEquals(saveDelay, delay))
            {
                settingsSaveFailed = true;
                session.ShowError(UsageProblem.SaveSettings);
            }
        }
        finally
        {
            if (ReferenceEquals(saveDelay, delay))
            {
                saveDelay = null;
                RefreshSaveFailure();
            }
            EndSave();
        }
    }

    private async Task SaveDirectAsync(string name, Func<Task> save)
    {
        savesRunning++;
        try
        {
            await save();
            retryDirectSaves.Remove(name);
        }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException)
        {
            retryDirectSaves[name] = save;
            session.ShowError(UsageProblem.SaveSettings);
        }
        finally { EndSave(); }
        RefreshSaveFailure();
    }

    private void RefreshSaveFailure()
    {
        if (detached)
            return;
        bool failed = settingsSaveFailed || retryDirectSaves.Count > 0;
        bool reveal = failed && !SaveFailure.IsOpen;
        SaveFailure.IsOpen = failed;
        if (lastPane == 1 && displaySaved is { } saved)
            saved.Visibility = IsVisible(!failed && Current == model.Settings.Saved);
        if (reveal && SaveFailure.IsLoaded)
            SaveFailure.StartBringIntoView();
    }

    private async void OnRetrySave(object sender, RoutedEventArgs args)
    {
        await shell.RunAsync(async () =>
        {
            if (settingsSaveFailed)
                await SaveChangesAsync(immediately: true);
            if (!settingsSaveFailed && retryDirectSaves.Count > 0)
            {
                foreach (var (name, retry) in retryDirectSaves.ToArray())
                    await SaveDirectAsync(name, retry);
                if (lastPane == 3)
                    Render();
            }
            if (!SaveFailure.IsOpen && saveEditor is { IsLoaded: true } editor)
                editor.Focus(FocusState.Programmatic);
        });
    }

    private void Group(string name) => Fields.Children.Add(new TextBlock
    {
        Text = name, Style = StyleFor("BodyStrongTextBlockStyle"),
        Margin = new Thickness(0, Fields.Children.Count == 0 ? 4 : 16, 0, 4)
    });

    // Rows that follow one another share one rounded group with hairlines between them,
    // as the Mac's grouped Form draws them (SettingsWin board).
    private void Row(string label, string? description = null, FrameworkElement? action = null, FontIcon? symbol = null, UIElement? below = null)
    {
        if (Fields.Children.Count == 0 || Fields.Children[^1] is not Border { Tag: RowGroupTag, Child: StackPanel rows })
        {
            rows = new StackPanel();
            var card = PrivacyPresentation.GroupCard(rows);
            card.Tag = RowGroupTag;
            Fields.Children.Add(card);
        }
        else
            rows.Children.Add(new Border { Style = StyleFor("CardDivider"), Height = 1, Margin = new Thickness(16, 0, 16, 0) });
        rows.Children.Add(SettingRow(label, description, action, grouped: true, symbol: symbol, below: below));
    }

    private const string RowGroupTag = "settings-row-group";

    // The Mac draws a short set of choices as a segmented control (SettingsWin board).
    private void Choice(string label, string? description, string[] options, int selected, Func<int, Task> change)
    {
        var choice = Tabs(options, selected, index => _ = change(index));
        choice.HorizontalAlignment = HorizontalAlignment.Right;
        AutomationProperties.SetName(choice, label);
        Row(label, description, choice);
    }

    private void Switch(string label, string? description, bool value, Func<bool, Task> change)
    {
        var control = new ToggleSwitch { OnContent = "On", OffContent = "Off", IsOn = value, MinWidth = 0 };
        AutomationProperties.SetName(control, label);
        control.Toggled += async (_, _) => await change(control.IsOn);
        Row(label, description, control);
    }

    private Button Action(string label, Func<Task> run, bool exclusive = true)
    {
        var button = new Button { Content = label };
        button.Click += async (_, _) =>
        {
            if (exclusive)
                await shell.RunAsync(run);
            else
                await shell.ShowProblemAsync(run);
        };
        return button;
    }

    private void ShowFeedback(string message, InfoBarSeverity severity)
    {
        Feedback.Severity = severity;
        Feedback.Message = message;
        Feedback.IsOpen = true;
    }

    internal void ShowCloseNotice(string message) => ShowFeedback(message, InfoBarSeverity.Informational);

    private ContentDialog Dialog(string title, object content, string primary) => new()
    {
        XamlRoot = XamlRoot, RequestedTheme = shell.DialogTheme, Title = title, Content = content, PrimaryButtonText = primary,
        CloseButtonText = "Cancel", DefaultButton = ContentDialogButton.Primary
    };

    // A single decision is the Mac's alert, not a sheet (AllSheets, Alerts).
    private async Task<bool> ConfirmAsync(string title, string message, string primary)
    {
        var dialog = Dialog(title, Caption(message), primary).AsAlert(destructive: true);
        dialog.DefaultButton = ContentDialogButton.Close;
        return await dialog.ShowSheetAsync() == ContentDialogResult.Primary;
    }
}
