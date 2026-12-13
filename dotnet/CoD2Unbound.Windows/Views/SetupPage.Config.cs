using System.Globalization;
using CoD2Unbound.Core;
using CoD2Unbound.Windows.Platform;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Automation;
using Microsoft.UI.Xaml.Automation.Peers;
using Microsoft.UI.Xaml.Controls;
using Microsoft.Windows.Storage.Pickers;
using static CoD2Unbound.Windows.Views.PagePresentation;

namespace CoD2Unbound.Windows.Views;

public sealed partial class SetupPage
{
    private static readonly Lazy<ConfigCatalog> SetupCatalog = new(ConfigCatalog.LoadBundled);
    private StackPanel? setupConfigPanel;
    private SetupConfigDraft? configDraft;
    private string? setupNameDraft;
    private string configGameFolder = "";
    private WindowsProfileCandidate? suggestedProfile;
    private Task<WindowsProfileCandidate?>? profileScan;
    private ImportSource? configSource;
    private string configFilename = "";
    private string? configProblem;
    private bool wantsConfig;

    private async Task FindSuggestedProfileAsync(StackPanel panel)
    {
        if (configGameFolder.Length == 0)
            return;
        string folder = configGameFolder;
        var scan = profileScan ??= Task.Run(() => WindowsProfiles.FindSetupProfile(WindowsInstalledProfiles.Files, folder));
        var result = await scan;
        if (Setup.Step == SetupStep.Personalize && ReferenceEquals(profileScan, scan) && ReferenceEquals(setupConfigPanel, panel))
        {
            suggestedProfile = result;
            if (panel.Children.Count == 2 && result is not null && configDraft is null && configProblem is null && !wantsConfig)
                panel.Children.Add(SuggestedProfileRow(result));
        }
    }

    private void RenderSetupConfig()
    {
        if (setupConfigPanel is not { } panel)
            return;
        // Publish the footer state before exposing the Ready badge to the visual and automation trees.
        UpdateContinue();
        panel.Children.Clear();
        const string title = "Your config";
        var heading = new TextBlock { Text = title, Style = StyleFor("BodyStrongTextBlockStyle"), Margin = new Thickness(6, 0, 0, 0) };
        AutomationProperties.SetHeadingLevel(heading, AutomationHeadingLevel.Level2);
        panel.Children.Add(heading);
        bool largeText = new global::Windows.UI.ViewManagement.UISettings().TextScaleFactor > 1.2;
        int columns = largeText ? 1 : 2;
        var options = new RadioButtons { MaxColumns = columns, HorizontalAlignment = HorizontalAlignment.Stretch };
        AutomationProperties.SetName(options, title);
        var defaults = Choice("The game’s defaults", "Start as the game ships. Change anything later in Configs.", "SetupConfigDefaults");
        var custom = Choice("My own config", "A .cfg file, or a player profile from a Windows install. You review it before anything is used.", "SetupConfigCustom");
        options.Items.Add(defaults);
        options.Items.Add(custom);
        int chosen = wantsConfig ? 1 : 0;
        options.SelectedIndex = chosen;
        (wantsConfig ? custom : defaults).IsChecked = true;
        bool restoring = false;
        options.SelectionChanged += (_, _) =>
        {
            // RadioButtons reports the selection it was made with again once its items are realized. Only a
            // change of choice acts, as on the Mac, where choosing the crate already selected does nothing: the
            // repeat must not open the file menu, clear a refused file or render the panel again.
            if (restoring || options.SelectedIndex == chosen)
                return;
            if (options.SelectedIndex == 1)
            {
                var picker = ConfigPicker();
                picker.Closed += (_, _) =>
                {
                    if (wantsConfig)
                        return;
                    restoring = true;
                    options.SelectedIndex = 0;
                    restoring = false;
                };
                picker.ShowAt(custom);
            }
            else if (options.SelectedIndex == 0)
            {
                ResetSetupConfig();
                RenderSetupConfig();
                (focusTarget ?? defaults).Focus(FocusState.Programmatic);
            }
        };
        ShareCells(options, columns, CrateGap);
        panel.Children.Add(options);
        focusTarget = wantsConfig ? custom : defaults;

        if (configProblem is { } problem)
        {
            var refused = new InfoBar
            {
                IsOpen = true, IsClosable = false, Severity = InfoBarSeverity.Error, Title = "Couldn’t read it",
                Message = problem + " You continue with the game’s defaults unless you choose another file.",
                ActionButton = ConfigPickerButton("Choose Another…", "SetupConfigChooseAnother")
            };
            AutomationProperties.SetAutomationId(refused, "SetupConfigRefused");
            panel.Children.Add(refused);
        }
        else if (configDraft is { } draft)
        {
            int count = draft.Review.SelectedIds.Count;
            string detail = draft.Accepted ? count == 1 ? "1 reviewed change goes into your Main loadout."
                : $"{count} reviewed changes go into your Main loadout."
                : "Review this config to choose what goes into your Main loadout.";
            var ready = draft.Accepted ? Status(SetupStatus.Ready, "Ready") : null;
            // A StackPanel has no UI Automation peer, so the ID goes on the badge's text, which assistive
            // technology reads as "Ready", as the Mac's status label reads.
            if (ready?.Children.OfType<TextBlock>().FirstOrDefault() is { } readyText)
                AutomationProperties.SetAutomationId(readyText, "SetupConfigReady");
            panel.Children.Add(Group(Row("doc", configFilename, detail, mono: true, trailing: ready)));
            if (draft.Accepted)
            {
                int omitted = draft.Review.Rows.Count(row => !draft.Review.SelectedIds.Contains(row.Id) &&
                    row.Candidate.Command.Kind is not (ConfigCommandKind.Comment or ConfigCommandKind.Empty));
                if (omitted > 0)
                    panel.Children.Add(Note($"{omitted} {(omitted == 1 ? "line" : "lines")} left out. Passwords and private file paths stay out."));
            }
            var actions = new StackPanel { Orientation = Orientation.Horizontal, Spacing = 8, HorizontalAlignment = HorizontalAlignment.Right };
            actions.Children.Add(ConfigAction("Review…", "SetupConfigReview", ReviewSetupConfigAsync));
            actions.Children.Add(ConfigPickerButton("Choose Another…", "SetupConfigChooseAnother"));
            panel.Children.Add(actions);
        }
        else if (suggestedProfile is { } profile)
            panel.Children.Add(SuggestedProfileRow(profile));

        static RadioButton Choice(string title, string detail, string id)
        {
            var choice = new RadioButton
            {
                Style = StyleFor("SetupCrate"), Content = new StackPanel
                {
                    Spacing = 6, Children =
                    {
                        new TextBlock { Text = title, Style = StyleFor("SetupCrateTitle") },
                        new TextBlock { Text = detail, Style = StyleFor("SetupCrateDetail") }
                    }
                }
            };
            AutomationProperties.SetName(choice, title);
            AutomationProperties.SetHelpText(choice, detail);
            AutomationProperties.SetAutomationId(choice, id);
            return choice;
        }
    }

    private FrameworkElement SuggestedProfileRow(WindowsProfileCandidate profile) =>
        Group(Row("person", "A player profile is in your game folder",
            $"{profile.Name}, from the install you chose. Nothing in it changes.",
            ConfigAction("Use This Profile", "SetupConfigUseProfile", () => LoadProfileAsync(profile))));

    private Button ConfigAction(string title, string id, Func<Task> click)
    {
        var button = new Button { Content = title };
        AutomationProperties.SetAutomationId(button, id);
        button.Click += async (_, _) => await shell.RunAsync(click);
        return button;
    }

    private Button ConfigPickerButton(string title, string id)
    {
        var button = new Button { Content = title, Flyout = ConfigPicker() };
        AutomationProperties.SetAutomationId(button, id);
        return button;
    }

    private MenuFlyout ConfigPicker()
    {
        var picker = new MenuFlyout();
        Add("Choose a .cfg File…", async () =>
        {
            var files = new FileOpenPicker(shell.AppWindow.Id) { Title = "Choose a .cfg file" };
            files.FileTypeFilter.Add(".cfg");
            if (await files.PickSingleFileAsync() is { } file)
            {
                string name = Path.GetFileName(file.Path);
                await LoadSetupConfigAsync(name, new("File", name, ImportSourceIcon.Document),
                    _ => new ConfigImportInput.File(new Uri(file.Path)));
            }
        });
        Add("Choose a Player Profile Folder…", async () =>
        {
            var folders = new FolderPicker(shell.AppWindow.Id);
            if (await folders.PickSingleFolderAsync() is { } folder)
            {
                string name = Path.GetFileName(folder.Path.TrimEnd(Path.DirectorySeparatorChar));
                await LoadSetupConfigAsync(name, new("Windows profile", name, ImportSourceIcon.Person), token =>
                {
                    var found = WindowsProfiles.Find(WindowsInstalledProfiles.Files, [], [folder.Path], cancellationToken: token);
                    var profile = found.Profiles.FirstOrDefault(candidate => !candidate.IsBackup) ??
                        throw new ConfigImportException(ConfigImportFailure.MissingEntry);
                    return ProfileInput(profile);
                });
            }
        });
        return picker;

        void Add(string title, Func<Task> action)
        {
            var item = new MenuFlyoutItem { Text = title };
            item.Click += async (_, _) => await shell.RunAsync(action);
            picker.Items.Add(item);
        }
    }

    private Task LoadProfileAsync(WindowsProfileCandidate profile, bool showReview = true) =>
        LoadSetupConfigAsync(Path.GetFileName(profile.ConfigPath),
            new("Windows profile", $"{profile.Name}/{Path.GetFileName(profile.ConfigPath)}", ImportSourceIcon.Person),
            _ => ProfileInput(profile), showReview);

    private static ConfigImportInput ProfileInput(WindowsProfileCandidate profile) =>
        new ConfigImportInput.Folder(new Uri(Path.GetDirectoryName(profile.ConfigPath)!), Path.GetFileName(profile.ConfigPath));

    private async Task LoadSetupConfigAsync(string filename, ImportSource source,
        Func<CancellationToken, ConfigImportInput> input, bool showReview = true)
    {
        ResetSetupConfig();
        wantsConfig = true;
        UpdateContinue();
        configFilename = filename;
        configSource = source;
        var store = session.SetupProfileStore();
        using var deadline = new CancellationTokenSource(TimeSpan.FromSeconds(30));
        try
        {
            configDraft = await Task.Run(async () =>
            {
                var catalog = new ConfigImportCatalogAdapter(SetupCatalog.Value);
                var loader = new ConfigImportLoader(catalog, new WindowsConfigImportFiles());
                var bundle = await loader.LoadAsync(input(deadline.Token), store.Dialect, deadline.Token);
                return SetupConfigDraft.Create(new ConfigImportSession(bundle, store.Dialect, catalog, "Main",
                    ConfigImportPlatform.Windows, ConfigImportPlatform.Windows), store);
            }, deadline.Token);
            if (configDraft is null)
                configProblem = $"{filename} has no settings or key bindings to bring in.";
        }
        catch (OperationCanceledException) when (deadline.IsCancellationRequested)
        {
            configProblem = "The config took too long to read.";
        }
        catch (Exception error) when (ImportReviewDialog.ImportProblem(error))
        {
            configProblem = error.Message;
        }
        if (configProblem is not null)
        {
            wantsConfig = false;
            session.ShowError(UsageProblem.Import);
        }
        RenderSetupConfig();
        if (showReview && configDraft is not null)
            await ReviewSetupConfigAsync();
    }

    private async Task ReviewSetupConfigAsync()
    {
        if (configDraft is not { } draft || configSource is not { } source || nameEditor is null)
            return;
        var review = draft.Review;
        var previousMode = review.Mode;
        var previousSelection = review.SelectedIds;
        bool accepted = false;
        var catalog = SetupCatalog.Value;
        var mode = review.Dialect == ConfigDialect.Cod2x ? ConfigCatalogMode.Cod2x : ConfigCatalogMode.Stock;
        var model = new ConfigStudioModel(catalog, mode, CultureInfo.CurrentCulture);
        await ImportReviewDialog.ShowAsync(shell, "Review this config", "Main", source, catalog,
            _ => Task.FromResult(review), _ =>
            {
                setupNameDraft = draft.Accept(nameEditor?.NameText ?? setupNameDraft ?? "");
                if (nameEditor is not null)
                    nameEditor.NameText = setupNameDraft;
                accepted = true;
                return Task.CompletedTask;
            }, () => session.ClientIsRunning ? ConfigProfileException.ReadOnlyWhilePlaying : null,
            row => ImportReviewDialog.ReviewCopy(row, model, session.Settings.Working.Dpi),
            () => session.ShowError(UsageProblem.Import));
        if (!accepted)
        {
            if (previousMode == ConfigImportMode.Everything)
                review.SetMode(previousMode);
            else
                review.ReplaceSelection(previousSelection);
        }
        UpdateNameOrigin();
        RenderSetupConfig();
        if (setupConfigPanel?.Children.LastOrDefault() is StackPanel actions && actions.Children.FirstOrDefault() is Button reviewButton)
            reviewButton.Focus(FocusState.Programmatic);
    }

    private void UpdateNameOrigin() =>
        nameEditor?.ShowConfigOrigin(configDraft?.ImportedName is { } imported && nameEditor.NameText == imported);

    private void ResetSetupConfig()
    {
        if (configDraft is { } draft && nameEditor is { } editor)
            editor.NameText = setupNameDraft = draft.RestoreName(editor.NameText);
        wantsConfig = false;
        configDraft = null;
        configSource = null;
        configProblem = null;
        UpdateNameOrigin();
    }
}
