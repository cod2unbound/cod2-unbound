using CoD2Unbound.Core;
using static Gtk;

namespace CoD2Unbound.Linux;

internal sealed partial class Window
{
    private bool settingsReportOpen;
    private List<string>? settingsLines;
    private List<string>? settingsCleared;
    private readonly HashSet<int> settingsRejected = [];

    nint SettingsPage()
    {
        var prefs = app.Preferences;
        var panes = LinuxSettingsSession.Panes;
        int selected = Math.Clamp(app.Settings.LastSettingsPane, 0, panes.Length - 1);
        List<nint> body =
        [
            Text("Settings", "title"),
            Segments([.. panes.Select((name, i) => Button(name, () => SettingsPaneAsync(i),
                i == selected ? "selected" : "quiet"))])
        ];
        if (prefs.SaveProblem is { } problem)
            body.Add(Card(Text(problem, "warning"), Row(
                Button("Try Again", () => prefs.FlushAsync()),
                Button("Discard Changes", async () =>
                {
                    if (await AskAsync("Discard changes?", "Return to the last saved launcher settings.", "Discard"))
                    {
                        SettingsClearEditor();
                        prefs.Discard();
                    }
                }, "danger"))));
        if (selected != 5 && SettingsOptionsDirty())
            body.Add(Row(Text("Some extra launch options are still being edited.", "warning"),
                Button("Review", () => SettingsPaneAsync(5))));
        body.Add(selected switch
        {
            1 => SettingsDisplay(),
            2 => SettingsData(),
            3 => SettingsPrivacy(),
            4 => SettingsUpdates(),
            5 => SettingsAdvanced(),
            6 => SettingsAbout(),
            _ => SettingsGeneral()
        });
        return Stack([.. body]);
    }

    private Task SettingsSaveAsync(GameSettings choice)
    {
        app.Preferences.Replace(choice);
        return app.Preferences.FlushAsync();
    }

    private Task SettingsPaneAsync(int index)
    {
        settingsReportOpen = false;
        if (index != 2) downloadReview = null;
        if (index != 2 && repairOpen) RepairClose();
        return SettingsSaveAsync(app.Settings with { LastSettingsPane = index });
    }

    private static string SettingsEdition(GameEdition edition) =>
        edition == GameEdition.Cod2x ? "CoD2x " + Cod2xFiles.Version : "Original 1.3";

    private nint SettingsConfigs(string description) => Card(Text(description, "muted"),
        Row(Button("Open Configs", () => { Navigate(LinuxPage.Configs); return Task.CompletedTask; })));

    private nint SettingsGeneral()
    {
        var prefs = app.Preferences;
        var editions = prefs.Editions;
        var value = app.Settings;
        var game = editions.IsEmpty ? Text("No game versions are installed.", "warning") :
            Row(Text("Game version"), Space(), Choices([.. editions.Select(SettingsEdition)], editions.IndexOf(value.Engine),
                index =>
                {
                    prefs.SwitchEdition(editions[index]);
                    return prefs.FlushAsync();
                }));
        return Stack(
            Text("Game", "heading"),
            Card(game, Text(prefs.AlwaysUseServerVersion
                    ? "The launcher switches versions for a server when needed. Reset Warnings in Advanced to be asked again."
                    : "This opens the game menu. If a server needs CoD2x, the launcher asks before switching from Original 1.3.",
                    "muted"),
                Separator(),
                Toggle("Hide CoD2 Unbound while the game is running", value.HideWhilePlaying,
                    on => SettingsSaveAsync(app.Settings with { HideWhilePlaying = on }))),
            Text("Launcher", "heading"),
            Card(Row(Text("Appearance"), Space(),
                    Choices(["Match System", "Light", "Dark"], LinuxSettingsSession.Appearances.IndexOf(value.Appearance),
                        i => SettingsSaveAsync(app.Settings with { Appearance = LinuxSettingsSession.Appearances[i] }))),
                Separator(),
                Toggle("Refresh the server list when Servers opens", value.RefreshServersOnOpen,
                    on => SettingsSaveAsync(app.Settings with { RefreshServersOnOpen = on }))),
            SteamLibraryGuide(),
            SettingsConfigs("Mouse, brightness, network, HUD and sound settings belong to each loadout."));
    }

    private nint SettingsDisplay()
    {
        var prefs = app.Preferences;
        var modes = LinuxSettingsSession.Modes;
        var mode = app.Settings.Fullscreen;
        List<nint> actions = [Button("Restore Defaults", async () =>
        {
            await prefs.ResetDisplayAsync();
            await prefs.FlushAsync();
        }, enabled: !displayReadFailed)];
        if (prefs.CanUndoDisplayReset)
            actions.Add(Button("Undo", () =>
            {
                prefs.UndoDisplayReset();
                return prefs.FlushAsync();
            }, "quiet"));
        var controls = new List<nint>
        {
            Row(Text("Mode", "name"), Space(),
                Choices(["Borderless", "Full Screen", "Windowed"], modes.IndexOf(mode),
                    i => SettingsSaveAsync(app.Settings with { Fullscreen = modes[i] }))),
            Text(mode switch
            {
                "windowed" => "Play in a window on your desktop.",
                "exclusive" => "Use full screen at the game’s resolution.",
                _ => "Fill your desktop without a window border."
            }, "muted"),
            Separator(), Row(Text("Graphics", "name"), Space(), Text("DXVK Native · Vulkan", "muted"))
        };
        return Stack(Row(Text("Display", "heading"), Space(),
                Button("Refresh Displays", async () =>
                {
                    displayInventory = await LinuxDisplays.ReadAsync();
                    if (displayInventory.IsEmpty) Notice("Display information is unavailable. No settings have changed.");
                }, "quiet")),
            !displayReadFailed && display is { } screen && displayChoice is { } choice
                ? DisplaySizePanel(screen, choice, controls)
                : Card([.. controls, Separator(), displayReadFailed
                    ? Text("Couldn’t read the active loadout. Refresh Displays to try again.", "warning")
                    : Text("Display information is unavailable. Reconnect your screen and choose Refresh Displays.", "muted")]),
            Row([Text(launcher.Game.Running ? "The game is running. Changes apply when it next starts."
                : "Changes apply the next time the game starts.", "muted"), Space(), .. actions]),
            Text("Restoring defaults resets the launcher’s display mode and any resolution it controls. Loadout settings stay unchanged.", "muted"));
    }

    // GameFilesChecker delivers updates on the GTK thread. Keep the Stop button
    // and keyboard focus in place as progress arrives, including while paused.
    private Action? updateFileProgress;

    private void GameFilesChanged()
    {
        if (closed || !app.Ready) return;
        if (app.Check.IsChecking)
        {
            updateFileProgress?.Invoke();
            return;
        }
        if (launcher.Desktop.Page == LinuxPage.Home ||
            launcher.Desktop.Page == LinuxPage.Settings && app.Settings.LastSettingsPane == 2)
            Invalidate();
    }

    private nint GameFilesRow()
    {
        var check = app.Check;
        if (check.IsChecking)
        {
            nint bar = gtk_progress_bar_new();
            nint text = Text("", "muted");
            RecordingAccessible(bar, "Game files check");
            void Progress()
            {
                var current = LinuxGameFilesStatus.Read(check);
                gtk_progress_bar_set_fraction(bar, current.Fraction ?? 0);
                gtk_label_set_text(text, current.Detail);
            }
            updateFileProgress = Progress;
            On(bar, "destroy", (Click)((_, _) => updateFileProgress = null));
            Progress();
            return Stack(Row(Text("Game files"), Space(), Button("Stop Checking", () =>
            {
                check.Cancel();
                return Task.CompletedTask;
            })), bar, text);
        }

        var result = LinuxGameFilesStatus.Read(check);
        List<nint> actions = [Text("Game files"), Space()];
        if (result.Status is { } status)
            actions.Add(Text(status, check.Stopped is null && result.Warning is null && result.Attention is null
                ? "success" : "warning"));
        actions.Add(Button("Verify Game Files", () =>
        {
            check.Verify();
            return Task.CompletedTask;
        }, enabled: check.Folder.Length != 0));
        List<nint> rows = [Row([.. actions]), Text(result.Detail, check.Stopped is null ? "muted" : "warning")];
        if (result.Warning is { } warning) rows.Add(Text(warning, "warning"));
        if (result.Repair is { } repair) rows.Add(Text(repair));
        return Stack([.. rows]);
    }

    private nint SettingsData()
    {
        if (repairOpen) return RepairPanel();
        if (downloadReview is {} review) return DownloadPanel(review);
        var check = app.Check;
        var editions = app.Preferences.Editions;
        var data = app.Setup.DataPath;
        nint DataRow(string icon, params nint[] content) => Row(Icon(icon, 18), Grow(Box(true, 6, content)));

        return Stack(Text("Game data", "heading"),
            Card(DataRow("folder", Text(data, "code"),
                    Row(Button("Show in Files", () => dialogs.ShowFolderAsync(data)),
                        Button("Change Folder…", StartRepairAsync, enabled: !launcher.Game.Running),
                        Button("Set Up Again…", () => app.ReviewAsync(), enabled: !launcher.Game.Running && !check.IsChecking)),
                    Text(launcher.Game.Running ? "Close the game to change its folder." :
                        "Change the game folder without repeating setup. Your loadouts, demos and screenshots stay in place.", "muted")),
                Separator(),
                DataRow("shield-check", GameFilesRow()),
                Separator(),
                DataRow("layout-grid", Cod2xMenus()),
                Separator(),
                DataRow("key-round", KeyActions())),
            Text("Your files", "heading"),
            Card(DataRow("file",
                    Row(Text("Loadouts, demos and screenshots"), Space(),
                        Button("Show in Files", () => dialogs.ShowFolderAsync(app.Home))),
                    Text(app.Home, "code")),
                Separator(),
                DataRow("download", Row(Text("Maps and mods downloaded by the game"), Space(),
                    Button("Server Downloads…", () => { showTrash = false; downloadPage = 0; return ReadDownloadsAsync(); }))),
                Separator(),
                DataRow("cpu", Text("Game versions installed"),
                    Text(editions.IsEmpty ? "No games installed." : string.Join("   ·   ", editions.Select(SettingsEdition)), "muted"))));
    }

    LinuxMatchHistory? matchHistory;

    async Task RefreshSummaryPagesAsync()
    {
        home = null;
        InvalidateCheckupMatches();
        await RefreshLibraryMatchesAsync();
    }

    async Task DeleteMatchSummariesAsync()
    {
        if (launcher.Game.Running) return;
        matchHistory ??= new(app);
        var review = await matchHistory.ReviewAsync();
        if (!review.CanDelete(launcher.Game.Running))
        {
            Notice(review.State == MatchLibraryState.Unavailable
                ? "Your match history couldn’t be read." : "There are no match summaries to delete.");
            return;
        }
        bool confirmed = await AskAsync(review.DeleteTitle,
            "This deletes the entire local history. Check-up starts again from your next match. This can’t be undone.",
            "Delete");
        if (!confirmed) return;
        try
        {
            if (await matchHistory.DeleteAsync(review, confirmed))
            {
                await RefreshSummaryPagesAsync();
                Notice("Match summaries deleted.");
            }
        }
        catch (Exception e) when (e is IOException or UnauthorizedAccessException)
        {
            Notice("Couldn’t delete the reviewed history. Check folder access and review your matches again.");
            await RefreshSummaryPagesAsync();
        }
    }

    private nint SettingsPrivacy() => Stack(
        Text("On this computer", "heading"),
        Card(Toggle("Match summaries", app.Settings.MatchSummariesEnabled, async on =>
            {
                await SettingsSaveAsync(app.Settings with { MatchSummariesEnabled = on });
                await RefreshSummaryPagesAsync();
            }),
            Text("Keep local match details for Check-up. Turning this off leaves existing summaries in place.", "muted"),
            Row(Button("Delete Match Summaries…", DeleteMatchSummariesAsync, "danger", !launcher.Game.Running),
                Text(launcher.Game.Running ? "Quit the game before deleting summaries." : "", "muted"))),
        Text("Sharing", "heading"),
#if COD2_CODX_147
        Card(Toggle(TranslationConsent.Title, app.Settings.ShareCoD2xTranslations,
                on => SettingsSaveAsync(app.Settings.ShareTranslations(on))),
            Text(TranslationConsent.Description, "muted")),
#endif
        Card(Toggle("Send CoD2x crash reports to the CoD2x project", app.Settings.SendCoD2xReports, async on =>
            {
                if (on && !await AskAsync("Allow automatic CoD2x reports?",
                    "Starting with your next CoD2x game, reports may go to master.cod2x.me, including reports waiting from earlier games. Log text, command lines and memory samples can contain private information.",
                    "Allow Reports")) return;
                await SettingsSaveAsync(app.Settings with { SendCoD2xReports = on });
            }),
            Text("Off by default. Changes take effect the next time you start CoD2x. They don’t affect a running game or Original 1.3.", "muted"),
            Text("CoD2x can send errors during play and retry earlier crash reports on startup. These can include the game version, error message, system details and recent CoD2x log text."),
            Text("Crash and freeze reports can also include the time, server settings, file paths, command line, loaded modules, thread stack, registers and memory samples. These may contain private information.")),
        Card(Text("CoD2 Unbound crash reports and usage data"),
            Text("Automatic reporting to CoD2 Unbound is unavailable in this build. You can review a local problem report in About and choose where to save it.", "muted"),
            Row(Button("About", () => SettingsPaneAsync(6)))),
        Text("Other network activity", "heading"),
        Card(Text("Finding and playing on servers"),
            Text("Refreshing the list contacts master servers and asks game servers for their status. The game can contact Activision to check your CD key. A server you join receives your player name, settings, a key hash and any server password you supply.", "muted"),
            Text("Servers can direct the game to other sites for map and mod downloads. On CoD2x, a server can also specify where to upload a match recording.", "muted"),
            Text("CoD2x"),
            Text("CoD2x sends the game version and machine IDs to game servers. Its own update check sends the project these details, a key hash when available, the Linux kernel version, the region from your language settings and whether the game runs as administrator.", "muted"),
            Text("Hosting"),
            Text("A public server advertises itself to master servers and can share settings, player names, scores and pings. It can ask Activision to check joining players’ keys.", "muted"),
            Text("Launcher services"),
            Text("Updates, news, Player Setups and hosted server downloads can contact GitHub or cod2unbound.com. If you choose a Steam download during setup, Steam handles the account and download.", "muted")));

    private nint SettingsUpdates()
    {
        var state = launcher.Updates.State;
        var version = LinuxTips.ReleaseVersion(launcher.Version, state);
        var release = LinuxTips.Notes(state, launcher.Servers.Library).FirstOrDefault(item => item.Version == version);
        List<nint> content = [Text("Updates", "heading"), UpdateControls(), Text($"What's New in {version}", "heading")];
        if (release is null)
            content.Add(Card(Text("No notes for this version are saved on this computer.", "muted")));
        else
            foreach (var note in release.Notes)
                content.Add(Card(Text(note.Tag, "eyebrow"), Text(note.Title), Text(note.Detail, "muted")));
        return Stack([.. content]);
    }

    private void SettingsClearEditor()
    {
        settingsLines = settingsCleared = null;
        settingsRejected.Clear();
    }

    private static bool SettingsSensitive(string line)
    {
        if (line.Length > 2048 || line.Contains('\n') || line.Contains('\r') ||
            line.Contains("cod2key", StringComparison.OrdinalIgnoreCase) ||
            line.Contains("auth", StringComparison.OrdinalIgnoreCase)) return true;

        // The log filter omits entire command lines. Check the option itself so
        // normal +set and +seta entries can still be reviewed by AdvancedSettings.
        string option = line.Trim().Replace('\t', ' ');
        if (option.StartsWith("+set ", StringComparison.OrdinalIgnoreCase) ||
            option.StartsWith("+seta ", StringComparison.OrdinalIgnoreCase))
            option = option[(option.IndexOf(' ') + 1)..].TrimStart();
        return GameSessionLog.Filter(option, [], "") != option || PlayerReport.Clean(option) != option;
    }

    private static string SettingsOptionText(IEnumerable<string> lines) => string.Join('\n', lines).TrimEnd('\n');

    private bool SettingsOptionsDirty()
    {
        var prefs = app.Preferences;
        return settingsRejected.Count != 0 || prefs.AdvancedDraft != prefs.Working.Advanced ||
            prefs.Working.Advanced != prefs.Saved.Advanced ||
            (settingsLines is not null && SettingsOptionText(settingsLines) != prefs.Working.Advanced.TrimEnd('\n'));
    }

    private List<string> SettingsOptionRows()
    {
        if (settingsLines is not null) return settingsLines;
        var rows = app.Preferences.AdvancedDraft.ReplaceLineEndings("\n").Split('\n').ToList();
        for (int i = 0; i < rows.Count; ++i)
        {
            if (!SettingsSensitive(rows[i])) continue;
            rows[i] = "";
            settingsRejected.Add(i);
        }
        if (settingsRejected.Count != 0) settingsLines = rows;
        return rows;
    }

    private async Task<bool> SettingsSaveOptionsAsync()
    {
        var rows = SettingsOptionRows();
        if (settingsRejected.Count != 0 || rows.Any(SettingsSensitive))
        {
            Notice("Replace or clear blocked rows in Settings › Advanced before saving.");
            return false;
        }
        var prefs = app.Preferences;
        var reviewed = await prefs.EditAdvancedAsync(SettingsOptionText(rows));
        if (reviewed.Candidate is null || reviewed.Problem is not null)
        {
            Notice("Check the extra launch options in Settings › Advanced.");
            return false;
        }
        // Keep the draft recoverable if writing the settings fails.
        await prefs.FlushAsync();
        SettingsClearEditor();
        return true;
    }

    private async Task<bool> SettingsDiscardOptionsAsync()
    {
        var prefs = app.Preferences;
        if (prefs.AdvancedDraft != prefs.Working.Advanced || prefs.Working.Advanced != prefs.Saved.Advanced)
        {
            // Discard only the launch options. Other pending preferences can have
            // their own outstanding save or retry.
            if (prefs.Saved.Advanced.Split('\n').Any(SettingsSensitive) ||
                (await prefs.EditAdvancedAsync(prefs.Saved.Advanced)).Candidate is null)
            {
                Notice("Review your saved launch options in Settings › Advanced before continuing.");
                return false;
            }
        }
        SettingsClearEditor();
        return true;
    }

    private async Task<bool> LeaveOptionsAsync()
    {
        if (!SettingsOptionsDirty()) return true;
        var answer = await AskQuitAsync(new("Save extra launch options?",
            "Save your edits or discard them and keep the last saved options. Cancel to continue editing.",
            "Save Options", "Discard Edits"));
        return answer switch
        {
            LinuxQuitAnswer.Primary => await SettingsSaveOptionsAsync(),
            LinuxQuitAnswer.Secondary => await SettingsDiscardOptionsAsync(),
            _ => false
        };
    }

    private nint SettingsAdvanced()
    {
        var prefs = app.Preferences;
        var lines = SettingsOptionRows();
        const string help = "Enter one setting and its value per row. Do not enter passwords or keys.";
        const string blocked = "Private or unsupported text was blocked. Clear the affected row before retyping it.";
        var status = Text(settingsRejected.Count == 0 ? help : blocked, "muted");
        List<nint> editor = [status];
        for (int i = 0; i < lines.Count; ++i)
        {
            int row = i;
            nint input = 0;
            bool masked = false;
            input = Entry(lines[row], settingsRejected.Contains(row) ? "Blocked row · enter a replacement" : "developer 0", value =>
            {
                settingsCleared = null;
                settingsLines = lines;
                // Keep a blocked entry masked until fully cleared so deleting a
                // private setting name cannot expose its value. Never retain it
                // in the draft, the undo buffer, or the preferences session.
                masked = value.Length != 0 && (masked || SettingsSensitive(value));
                Gtk.gtk_entry_set_visibility(input, !masked);
                if (masked)
                {
                    settingsRejected.Add(row);
                    lines[row] = "";
                }
                else
                {
                    settingsRejected.Remove(row);
                    lines[row] = value;
                }
                Gtk.gtk_label_set_text(status, settingsRejected.Count == 0 ? help : blocked);
            });
            editor.Add(Row(Text($"{row + 1}", "muted"), input));
        }
        if (prefs.AdvancedProblem is { } problem)
            editor.Add(Text(SettingsSensitive(problem) ? "Check the format of your extra launch options." : problem, "warning"));
        else if (!prefs.LoadoutOwnedLines.IsEmpty && settingsLines is null)
            editor.Add(Text($"Your loadout controls lines {string.Join(", ", prefs.LoadoutOwnedLines)}.", "muted"));

        editor.Add(Row(
            Button("Add Row", () =>
            {
                lines.Add("");
                settingsLines = lines;
                return Task.CompletedTask;
            }),
            Button(settingsCleared is null ? "Clear" : "Undo Clear", () =>
            {
                if (settingsCleared is { } previous)
                {
                    settingsLines = previous;
                    settingsCleared = null;
                }
                else
                {
                    settingsCleared = lines;
                    settingsLines = [""];
                }
                settingsRejected.Clear();
                return Task.CompletedTask;
            }, "quiet"),
            Space(),
            Button("Discard Edits", async () => { await SettingsDiscardOptionsAsync(); }, "quiet"),
            Button("Save Options", async () =>
            {
                if (await SettingsSaveOptionsAsync()) Notice("Launch options saved.");
            }, "primary")));
        return Stack(Text("Extra launch options", "heading"), Card([.. editor]),
            Text("Troubleshooting", "heading"),
            Card(Row(Text("Local game logs"), Space(), Button("Show in Files",
                    () => dialogs.ShowFolderAsync(Path.Join(app.Folders.State.Root, "logs")))),
                Separator(),
                Row(Text("Show dismissed warnings again"), Space(), Button("Reset Warnings", async () =>
                {
                    prefs.ResetWarnings();
                    await prefs.FlushAsync();
                    Notice("Warnings restored.");
                }, enabled: !app.Settings.DismissedWarnings.IsEmpty)),
                Separator(),
                Row(Text("Launcher settings"), Space(), Button("Reset Settings…", async () =>
                {
                    if (!await AskAsync("Reset launcher settings?",
                        "Restore defaults and discard edited launch options. Your loadouts, demos and screenshots stay in place.",
                        "Reset Settings")) return;
                    SettingsClearEditor();
                    prefs.Reset();
                    await prefs.FlushAsync();
                    Notice("Launcher defaults restored.");
                }, "danger"))));
    }

    private nint SettingsAbout()
    {
        var report = launcher.ProblemReport();
        string version = report.Facts.GetValueOrDefault(ReportFact.App, "Linux");
        List<nint> body =
        [
            Card(Row(BrandMark(52), Box(true, 4, Text("CoD2 Unbound", "heading"), Text($"Version {version}", "code"))),
                Text("Call of Duty 2 multiplayer for Linux. You bring your own copy of the game."),
                Row(Button("Updates", () => SettingsPaneAsync(4)),
                    Button("Copy Version Info", async () =>
                    {
                        var details = await CurrentReportAsync();
                        Notice(CopyReportText(details.Details) ? "Version information copied." : "Couldn’t copy version information.");
                    })),
                Row(Button("Report a Problem…", OpenReportFormAsync),
                    Button(settingsReportOpen ? "Hide Report" : "Review Problem Report…", () =>
                    {
                        settingsReportOpen = !settingsReportOpen;
                        return Task.CompletedTask;
                    })))
        ];
        if (settingsReportOpen)
            body.Add(Card(Text("Local problem report", "heading"), Text(report.Details, "code"),
                Text("The ZIP also includes selected launcher settings and the last game file check, if available.", "muted"),
                Text("When you save, the launcher includes up to five records of the last minute before a game error, crash or freeze. They show the game start time (UTC), game state, frame and network statistics, and error categories.", "muted"),
                Text("No session logs, chat, credentials, folder paths, player names or extra launch options are included.", "muted"),
                Text("The ZIP is separate from your written description. Choose a new file name. Nothing is uploaded."),
                Row(Button(ProblemReportWords.Action, async () =>
                {
                    var now = DateTimeOffset.Now;
                    string suggested = ProblemReportWords.FileName(ProblemReportWords.Stamp(now));
                    var path = await dialogs.SaveFileAsync(ProblemReportWords.Title, suggested);
                    if (path is null) return;
                    await report.SaveAsync(path, now);
                    Notice("Problem report saved locally.");
                }, "primary"))));
        body.Add(CreditsPanel());
        body.Add(Card(Text("Built on", "heading"),
            Text("GTK · .NET · SDL · DXVK Native · Vulkan", "muted"),
            Separator(),
            Text("Call of Duty is a registered trademark of Activision Publishing, Inc. CoD2 Unbound is an independent community project. Activision does not endorse it.", "muted")));
        return Stack([.. body]);
    }
}
