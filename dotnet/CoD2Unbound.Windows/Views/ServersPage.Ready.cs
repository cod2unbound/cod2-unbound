using CoD2Unbound.Core;
using CoD2Unbound.Windows.ViewModels;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Automation;
using Microsoft.UI.Xaml.Automation.Peers;
using Microsoft.UI.Xaml.Controls;
using static CoD2Unbound.Windows.Views.PagePresentation;

namespace CoD2Unbound.Windows.Views;

public sealed partial class ServersPage
{
    private const string DiscardChanges = "Anything you change in the game during this connection is discarded when you leave.";
    private ServerReadySession? readyCheck;
    private GameServer? readyServer;
    private ConfigCatalogMode ReadyMode { get; set; }
    private bool readyExpanded;
    private bool readyRefreshing;
    private bool readyWasPlaying;
    private string? readyActiveName;
    private string? readyChosenName;

    private ServerReadySession? CurrentReadyCheck(string address) =>
        readyCheck?.State.Address == ServerBrowser.TryAddress(address) ? readyCheck : null;

    private void ClearReadyCheck()
    {
        readyServer = null;
        readyCheck = null;
        readyExpanded = false;
        readyActiveName = readyChosenName = null;
        DetailReady.Content = null;
    }

    internal void RefreshActiveLoadout()
    {
        ClearReadyCheck();
        RenderDetails();
    }

    private void UpdateReadyCheck(GameServer server)
    {
        bool playing = model.GameRunning;
        if (readyWasPlaying && !playing)
            ClearReadyCheck();
        readyWasPlaying = playing;

        if (!ReferenceEquals(server, readyServer))
        {
            bool changedServer = readyServer?.Address != server.Address;
            var normal = session.Settings.Working.Engine;
            var edition = ServerAdmission.EditionFor(server.Fields.IsEmpty ? null : server, normal);
            if (!session.HasClient(edition))
                edition = normal;
            var mode = edition == GameEdition.Cod2x ? ConfigCatalogMode.Cod2x : ConfigCatalogMode.Stock;
            if (changedServer || mode != ReadyMode)
                ClearReadyCheck();
            readyServer = server;
            ReadyMode = mode;
            try
            {
                readyCheck ??= session.OpenServerReadySession(edition);
                readyCheck.Evaluate(server.Address, server.Fields.IsEmpty ? null : server, mode);
                if (!playing || readyActiveName is null)
                    readyActiveName = readyCheck.ActiveProfile?.DisplayName;
                if (!playing || readyChosenName is null)
                    readyChosenName = readyCheck.ChosenProfile?.DisplayName;
            }
            catch (Exception error) when (error is IOException or UnauthorizedAccessException or FormatException)
            {
                readyCheck = null;
            }
        }
        RenderReadyCheck();
    }

    private void UpdateJoinButton()
    {
        bool busy = refreshing is not null || readyRefreshing;
        JoinButton.IsEnabled = !busy;
        DetailRefresh.IsEnabled = refreshing is null;
        string label = refreshing is not null ? "Refreshing…" :
            readyRefreshing ? "Checking…" :
            model.GameRunning ? "Join" :
            readyCheck is { State.Report: { Status: ConfigReadyStatus.NeedsChanges, Fits: false }, Overrides.IsEmpty: true } ? "Join Anyway" :
            readyCheck is { ProfileId: not null, Overrides.IsEmpty: true } && readyChosenName is { } chosen ? $"Join with {chosen}" : "Join";
        JoinButtonLabel.Text = label;
        string? name = (ServerList.SelectedItem as ServerRow)?.Name;
        AutomationProperties.SetName(JoinButton, name is null ? label : $"{label} {name}");
    }

    private void RenderReadyCheck(string? restoreFocus = null)
    {
        if (readyServer is null)
            return;

        var panel = new StackPanel { Spacing = 6 };
        string? tone = null;
        Button? focus = null;
        string active = readyActiveName ?? "Your active loadout";
        string chosen = readyChosenName ?? "this";
        ConfigProfile? alternative = null;
        var report = readyCheck?.State.Report;
        if (readyCheck is { } check)
        {
            try
            {
                alternative = check.CompatibleAlternative(ReadyMode);
            }
            catch (Exception error) when (error is IOException or UnauthorizedAccessException)
            {
                report = null;
            }
        }

        var words = WordsFor(report, chosen);
        if (readyCheck is { Overrides.IsEmpty: false } fixedCheck && report is not null)
        {
            tone = "PositiveBrush";
            panel.Children.Add(ReadyHeading("Fixed for this server only", tone));
            panel.Children.Add(Caption($"{ServerReadyWords.Values(fixedCheck.Overrides, session.ServerCatalog, ReadyMode)} while you play here. Your “{chosen}” loadout is unchanged."));
            // What the fix can't change, which the player still has to know.
            foreach (var (_, text) in words.Changes.Where(change => !fixedCheck.Overrides.ContainsKey(change.Setting)))
            {
                var left = Caption(text);
                left.Foreground = ThemeBrush("caution", ActualTheme, shell.IsHighContrast);
                panel.Children.Add(left);
            }
            panel.Children.Add(Caption(DiscardChanges));
            focus = ReadyAction("Undo", UndoReadyChoiceAsync, "Undo the fix for this server");
            panel.Children.Add(focus);
        }
        else if (readyCheck?.ProfileId is not null && report is not null)
        {
            tone = "PositiveBrush";
            panel.Children.Add(ReadyHeading($"Using your “{chosen}” loadout for this game. {active} stays as it is.", tone));
            focus = ReadyAction("Undo", UndoReadyChoiceAsync, "Go back to your active loadout for this game");
            panel.Children.Add(focus);
            AddFinding(panel, words, alternative);
        }
        else
        {
            tone = words.Kind switch
            {
                ServerReadyKind.Matches or ServerReadyKind.ServerSets => "PositiveBrush",
                ServerReadyKind.NeedsChange => "caution",
                _ => null
            };
            focus = AddFinding(panel, words, alternative);
        }

        var card = ReadyCard(tone);
        card.Child = panel;
        DetailReady.Content = card;
        if (restoreFocus == "Undo")
            focus?.Focus(FocusState.Programmatic);
        else if (restoreFocus == "Join")
            JoinButton.Focus(FocusState.Programmatic);
    }

    private ServerReadyWords WordsFor(ConfigReadyReport? report, string loadout) =>
        ServerReadyWords.For(report, loadout, session.ServerCatalog, session.ServerRules, ReadyMode);

    /// <summary>In place of the ready check: no loadout gets the player into this server.</summary>
    private void RenderPunkBuster()
    {
        var card = ReadyCard(null);
        card.Child = new StackPanel
        {
            Spacing = 4,
            Children = { ReadyHeading("Needs PunkBuster"), Caption("This server lets nobody in without it, and CoD2 Unbound doesn’t include it.") }
        };
        DetailReady.Content = card;
    }

    private Border ReadyCard(string? tone) => new()
    {
        Background = ThemeBrush("FieldBrush", ActualTheme, shell.IsHighContrast),
        BorderBrush = ThemeBrush(tone ?? "ControlStrokeBrush", ActualTheme, shell.IsHighContrast),
        BorderThickness = new Thickness(1),
        CornerRadius = (CornerRadius)Application.Current.Resources["OverlayCornerRadius"],
        Padding = new Thickness(10, 8, 10, 8)
    };

    /// What the check found, and what can be done about it. The button is the one that asks the server again.
    private Button? AddFinding(StackPanel panel, ServerReadyWords words, ConfigProfile? alternative)
    {
        switch (words.Kind)
        {
            case ServerReadyKind.Unavailable:
                panel.Children.Add(ReadyHeading(words.Title));
                panel.Children.Add(Caption(words.Message!));
                return null;
            case ServerReadyKind.Unknown:
                return AddUnknown(panel, words);
            case ServerReadyKind.NeedsChange:
                AddNeedsChanges(panel, words, alternative);
                break;
            default:
                panel.Children.Add(ReadyHeading(words.Title, "PositiveBrush"));
                if (words.Kind == ServerReadyKind.ServerSets)
                    panel.Children.Add(Caption(ServerReadyWords.ServerSetsNote));
                break;
        }
        AddDetails(panel, words);
        return null;
    }

    private void AddNeedsChanges(StackPanel panel, ServerReadyWords words, ConfigProfile? alternative)
    {
        panel.Children.Add(ReadyHeading(words.Title, "caution"));
        foreach (var (_, text) in words.Changes)
            panel.Children.Add(Caption(text));

        if (!words.Fixes.IsEmpty)
            panel.Children.Add(ReadyAction("Fix for This Server Only", ConfirmReadyFixAsync, tooltip:
                "Use the server’s values while you play here only. Your loadout doesn’t change."));
        if (alternative is { } profile)
            panel.Children.Add(ReadyAction($"Use “{profile.DisplayName}”", () => ChangeReadyLoadoutAsync(profile.Id), tooltip:
                $"Your “{profile.DisplayName}” loadout already suits this server. Use it for this game only."));
    }

    private Button AddUnknown(StackPanel panel, ServerReadyWords words)
    {
        panel.Children.Add(ReadyHeading(words.Title));
        panel.Children.Add(Caption(words.Message!));
        var button = ReadyAction(readyRefreshing ? "Checking…" : "Check Again", CheckReadyAgainAsync, tooltip: "Ask this server for its current rules", requiresStopped: false);
        button.IsEnabled = !readyRefreshing;
        panel.Children.Add(button);
        return button;
    }

    private void AddDetails(StackPanel panel, ServerReadyWords words)
    {
        var link = new HyperlinkButton { Content = readyExpanded ? "Hide Details" : "Details", Padding = new Thickness(0, 4, 0, 4) };
        var details = new StackPanel { Spacing = 4, Visibility = IsVisible(readyExpanded) };
        link.Click += (_, _) =>
        {
            readyExpanded = !readyExpanded;
            link.Content = readyExpanded ? "Hide Details" : "Details";
            details.Visibility = IsVisible(readyExpanded);
        };
        if (words.Message is { } message)
            details.Children.Add(Caption(message));
        if (words.ServerSets is { } sets)
            details.Children.Add(Caption(sets));
        foreach (string line in words.Exact)
        {
            var text = MonoCaption(line);
            text.TextWrapping = TextWrapping.Wrap;
            text.IsTextSelectionEnabled = true;
            details.Children.Add(text);
        }
        panel.Children.Add(link);
        panel.Children.Add(details);
    }

    private TextBlock ReadyHeading(string title, string color = "BodyBrush")
    {
        var label = Caption(title);
        label.FontWeight = Microsoft.UI.Text.FontWeights.SemiBold;
        label.Foreground = ThemeBrush(color, ActualTheme, shell.IsHighContrast);
        AutomationProperties.SetLiveSetting(label, AutomationLiveSetting.Polite);
        return label;
    }

    private Button ReadyAction(string title, Func<Task> action, string? name = null, string? tooltip = null,
        bool requiresStopped = true)
    {
        bool blocked = requiresStopped && model.GameRunning;
        var button = new Button { Content = title, Style = StyleFor("SmallAction"), IsEnabled = !blocked };
        if (name is not null)
            AutomationProperties.SetName(button, name);
        if (blocked)
        {
            AutomationProperties.SetHelpText(button, ConfigProfileException.ReadOnlyWhilePlaying);
            ToolTipService.SetToolTip(button, ConfigProfileException.ReadOnlyWhilePlaying);
        }
        else if (tooltip is not null)
            ToolTipService.SetToolTip(button, tooltip);
        button.Click += async (_, _) => await action();
        return button;
    }

    private Task CheckReadyAgainAsync() => shell.RunAsync(async () =>
    {
        if (readyCheck is not { } check || readyServer is not { } server)
            return;
        readyRefreshing = true;
        RenderReadyCheck();
        UpdateJoinButton();
        try
        {
            var mode = ReadyMode;
            await check.RefreshAsync(server.Address, mode);
            if (check.Observation is { } observation)
            {
                await session.RememberServerAsync(observation);
                Render();
                shell.RefreshFavorites();
            }
        }
        finally
        {
            readyRefreshing = false;
            RenderReadyCheck();
            UpdateJoinButton();
        }
    });

    private Task ConfirmReadyFixAsync() => shell.RunAsync(async () =>
    {
        if (session.ClientIsRunning || readyServer is null || readyCheck is not { State.Report: { } report } check)
            return;
        string loadout = check.ChosenProfile?.DisplayName ?? "";
        var details = Body($"While you play on {QuakeColors.Plain(readyServer.Name)}, the game uses {string.Join(", ", WordsFor(report, loadout).Fixes)}. " +
            $"Your “{loadout}” loadout doesn’t change. {DiscardChanges}");
        var dialog = new ContentDialog
        {
            XamlRoot = XamlRoot, RequestedTheme = shell.DialogTheme, Title = "Fix for this server only?",
            PrimaryButtonText = "Fix for This Server Only", CloseButtonText = "Cancel",
            DefaultButton = ContentDialogButton.Primary, Content = details
        };
        if (await dialog.ShowSheetAsync() == ContentDialogResult.Primary && ReferenceEquals(check, readyCheck) && !session.ClientIsRunning)
        {
            check.Fix();
            RenderReadyCheck("Undo");
            UpdateJoinButton();
        }
    });

    private Task UndoReadyChoiceAsync() => ChangeReadyLoadoutAsync(null);

    private Task ChangeReadyLoadoutAsync(string? id) => shell.RunAsync(() =>
    {
        if (session.ClientIsRunning || readyCheck is not { } check)
            return Task.CompletedTask;
        check.UseLoadout(id, ReadyMode);
        readyChosenName = check.ChosenProfile?.DisplayName;
        UpdateJoinButton();
        RenderReadyCheck(id is null ? "Join" : "Undo");
        return Task.CompletedTask;
    });
}
