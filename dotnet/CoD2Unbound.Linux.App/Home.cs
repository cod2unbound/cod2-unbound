using CoD2Unbound.Core;
using static Gtk;

namespace CoD2Unbound.Linux;

internal sealed partial class Window
{
    private bool homeAllNews;
    private ConfigProfile[]? homeLoadouts;

    private nint HomePage()
    {
        if (home is not { } state)
            return Card(Text("Home", "title"), Button("Try again", async () => { home = await launcher.ReadHomeAsync(); }));
        var content = new List<nint>();
        var updateState = launcher.Updates.State;
        if (updateState is { Phase: UpdatePhase.Offered, Issue: UpdateIssue.None, Offer: { } offer })
            content.Add(Card(Row(Text(launcher.Updates.Status, "success"), Space(),
                Button(UpdateWords.WhatsNew, () => HomeNotes(offer.Version)),
                Button("Open Updates", () => HomeSettings(4), "primary"))));
        else if (state.Updated is { } updated && UpdateInstalledNotice.ShownIn(updateState))
        {
            Task Dismiss(bool show)
            {
                launcher.Home.DismissUpdate(updated);
                launcher.Updates.DismissNotice();
                if (show) return HomeNotes(updated.Version);
                return Task.CompletedTask;
            }
            var update = new List<nint> { Text(updated.HomeText, "success"), Space() };
            if (updated.StartServersTitle is { } start)
                update.Add(Button(start, async () =>
                {
                    if (!await launcher.StartStoppedServersAsync(updated))
                        Notice("The saved servers changed or couldn’t start. Review them in Hosting.");
                    await PollHosting();
                }));
            update.Add(Button(updated.WhatsNewTitle, () => Dismiss(true)));
            update.Add(Button(updated.DismissTitle, () => Dismiss(false), "quiet"));
            content.Add(Row([.. update]));
        }
        else if (updateState.Issue == UpdateIssue.Refused)
            content.Add(Card(Row(Text(launcher.Updates.Status, "warning"), Space(),
                Button(UpdateWords.Details, () => HomeSettings(4)))));
        if (state.Notice is { } note)
        {
            var exit = launcher.Game;
            var line = new List<nint> { Text(note.Message, "warning"), Space() };
            if (note.JoinAgain is { } address)
                line.Add(Button("Join again", () => ServerJoinAsync(address), enabled: state.CanLaunch && ServerAllowed(address)));
            string logs = Path.Join(app.Folders.State.Root, "logs");
            if (LinuxGameFiles.IsDirectory(logs))
                line.Add(Button("Show Logs", () => dialogs.ShowFolderAsync(logs)));
            line.Add(Button("Dismiss", () => { launcher.Home.DismissExit(exit); return Task.CompletedTask; }, "quiet"));
            content.Add(Card(Row([.. line])));
        }

        var activity = state.Activity;
        var lead = Text(activity.Lead.ToUpperInvariant(), "eyebrow");
        gtk_widget_set_margin_top(lead, 36);
        content.Add(lead);
        content.Add(Text(activity.Title.ToUpperInvariant(), activity.Game is null ? "home-title" : "title"));
        content.Add(Text(activity.Detail));
        if (activity.Game is { } game)
        {
            content.Add(Row(Button("Refresh status", () => launcher.ReconcileAsync()),
                Button(activity.Quitting ? "Closing…" : "Close Game", async () =>
                {
                    if (await AskAsync("Close Call of Duty 2?", "The launcher will stay open.", "Close Game") &&
                        !await launcher.CloseGameAsync(game))
                        Notice("The game didn’t close. Check whether it’s still running.");
                }, "danger", !activity.Quitting)));
            content.Add(Text("Settings you change apply next time.", "muted"));
        }
        else
        {
            var actions = new List<nint>
            {
                Button("Launch", LaunchAsync, "primary", state.CanLaunch),
                Button("Find a Server", () => HomeServers(ServerScope.All), "find-server")
            };
            if (!state.Installed.IsEmpty)
            {
                actions.Add(Text("Game version", "muted"));
                actions.Add(Select([.. state.Installed.Select(edition => edition == GameEdition.Original ? "Original 1.3" : "CoD2x")],
                    state.Installed.IndexOf(state.Selected), async index =>
                    {
                        homeLoadouts = null;
                        launcher.Preferences.SwitchEdition(state.Installed[index]);
                        await launcher.Preferences.FlushAsync();
                    }));
            }
            var buttons = Widget(Row([.. actions]), "home-actions");
            gtk_widget_set_margin_bottom(buttons, 24);
            content.Add(buttons);
            if (state.LaunchProblem is { } problem) content.Add(Text(problem, "warning"));
        }

        var loadout = state.ActiveLoadout is { } name ? ServerShort(name, 22) + " loadout" : "Choose a loadout";
        content.Add(Row(Button(loadout + " · " + state.Resolution, () =>
        {
            homeLoadouts = homeLoadouts is null ? [.. app.Configs.Store(state.Selected).List()] : null;
            return Task.CompletedTask;
        }, homeLoadouts is null ? "button" : "selected", activity.Game is null),
            Button(state.Display, () => HomeSettings(1))));
        if (homeLoadouts is { } profiles && activity.Game is null)
        {
            var choices = new List<nint> { Text("Use for your next game", "eyebrow") };
            foreach (var profile in profiles)
                choices.Add(Row(Button(ServerShort(profile.DisplayName, 36), () =>
                {
                    app.Configs.Select(app.Configs.Open(state.Selected), profile.Id);
                    homeLoadouts = null;
                    return Task.CompletedTask;
                }, profile.IsActive ? "selected" : "button"), Space(),
                    Text(LauncherText.Resolution(profile.RequestedResolution ?? app.Settings.Resolution), "muted")));
            choices.Add(Button("Edit loadouts in Configs", () => { homeLoadouts = null; return HomeNavigate(LinuxPage.Configs); }, "quiet"));
            content.Add(Card([.. choices]));
        }
        if ((state.DataAttention ?? LinuxGameFilesStatus.Read(app.Check).Attention) is { } attention)
            content.Add(Row(Text(attention, "warning"), Button("Game Data…", () => HomeSettings(2), enabled: activity.Game is null)));
        if (state.NeedsKey)
            content.Add(Row(Text("No CD key", "warning"), Button("Game Data…", () => HomeSettings(2), enabled: activity.Game is null)));

        var recent = new List<nint> { Row(Text("Jump back in", "heading"), Space(),
            Button("All Recent", () => HomeServers(ServerScope.Recent), "quiet", activity.Game is null)) };
        if (state.Recent.IsEmpty)
            recent.Add(Text("Servers you join appear here, ready to rejoin.", "muted"));
        foreach (var item in state.Recent)
        {
            string address = item.Server.Address;
            var line = new List<nint> { Stack(Text(ServerShort(item.Name, 34)), Text(item.Detail, "muted")), Space() };
            if (item.Played is { } played) line.Add(Text(played, "code"));
            if (item.Opens is { } scope) line.Add(Button("Show", () => HomeServers(scope, address), "quiet"));
            line.Add(Button("Join", () => ServerJoinAsync(address), enabled: state.CanLaunch && ServerAllowed(address)));
            recent.Add(Row([.. line]));
        }
        var summaries = Stack(Card([.. recent]), HomeMatch(state), HomeNews(state));
        gtk_widget_set_margin_top(summaries, 20);
        // Use the available content width, including changes when toggling the sidebar.
        // In a narrow window each summary gets the full width and its natural height.
        var page = shown;
        bool wide = false;
        On(summaries, "size-allocate", (SizeCallback)((widget, _, _) =>
        {
            bool columns = gtk_widget_get_allocated_width(widget) >= 960;
            if (columns == wide) return;
            wide = columns;
            // GTK ignores resize requests during allocation. The page may be
            // replaced before the next idle callback, taking its widgets with it.
            ui.Post(_ =>
            {
                if (closed || page != shown || wide != columns) return;
                gtk_orientable_set_orientation(widget, columns ? 0 : 1);
                gtk_box_set_homogeneous(widget, columns);
            }, null);
        }));
        content.Add(summaries);
        return Stack([.. content]);
    }

    private nint HomeMatch(LinuxHomeState state)
    {
        var heading = Row(Text("Last match", "heading"), Space(), Button("All Matches", async () =>
        {
            await LibraryTabAsync(null);
            Navigate(LinuxPage.Library);
        }, "quiet"));
        if (state.LastMatch is { } match)
            return Card(heading, Row(Text(match.Title), Space(), Text(match.Played, "code")),
                Row(Text("Ping", "muted"), Text(match.Ping), Text("Connection", "muted"), Text(match.Connection)));
        if (state.MatchState is MatchLibraryState.Off or MatchLibraryState.OffWithHistory)
            return Card(heading, Text("Match summaries are off.", "muted"),
                Row(Button("Privacy settings…", () => HomeSettings(3))));
        if (state.MatchState == MatchLibraryState.Unavailable)
            return Card(heading, Text("Couldn’t read your match summaries.", "warning"),
                Row(Button("Try again", async () => { home = await launcher.ReadHomeAsync(); })));
        return Card(heading, Text("After your first match, its ping and connection show up here.", "muted"));
    }

    private nint HomeNews(LinuxHomeState state)
    {
        var rows = new List<nint> { Row(Text("What's New", "heading"), Space(),
            Button(homeAllNews ? "Show less" : "See all", () => { homeAllNews = !homeAllNews; return Task.CompletedTask; }, "quiet")) };
        foreach (var item in LinuxTips.News(state, homeAllNews))
        {
            rows.Add(Row(Text(item.Stamp, "code"), Text(item.Title)));
            if (item.Summary.Length != 0) rows.Add(Text(item.Summary, "muted"));
            switch (item.Destination)
            {
                case NewsDestination.Configs:
                    rows.Add(Row(Button("Open Configs", () => HomeNavigate(LinuxPage.Configs), "quiet"))); break;
                case NewsDestination.Library:
                    rows.Add(Row(Button("Open Library", () => HomeNavigate(LinuxPage.Library), "quiet"))); break;
                case NewsDestination.Servers:
                    rows.Add(Row(Button("Open Servers", () => HomeServers(ServerScope.All), "quiet"))); break;
                case NewsDestination.Updates:
                    rows.Add(Row(Button("Open Updates", () => HomeSettings(4), "quiet"))); break;
                case NewsDestination.Browser when item.BrowserLink is { } link:
                    rows.Add(Row(Text(link.Host, "code"), Button("Open in Browser", () =>
                    {
                        if (launcher.Hosting.LoopbackOnly || gtk_show_uri_on_window(win, link.AbsoluteUri, 0, 0) == 0)
                            Notice("Couldn’t open this page in your browser.");
                        return Task.CompletedTask;
                    }, "quiet", !launcher.Hosting.LoopbackOnly)));
                    break;
            }
        }
        string footer = !launcher.Updates.CanCheck && !launcher.Updates.State.IsBusy &&
            launcher.Servers.Library.DispatchesCheckedAt is null ? launcher.Updates.Instructions : state.NewsFoot;
        rows.Add(Row(Text(footer, "muted"), Space(),
            Button("What's New", () => HomeNotes(LinuxTips.ReleaseVersion(launcher.Version, launcher.Updates.State)), "quiet")));
        return Card([.. rows]);
    }

    private Task HomeNotes(string version)
    {
        aboutSection = AboutSection.Notes;
        releaseVersion = version;
        return HomeSettings(6);
    }

    private Task HomeNavigate(LinuxPage page)
    {
        Navigate(page);
        return Task.CompletedTask;
    }

    private async Task HomeSettings(int pane)
    {
        if (pane == 2)
        {
            downloadReview = null;
            if (repairOpen) RepairClose();
        }
        launcher.Preferences.Replace(launcher.Preferences.Working with { LastSettingsPane = pane });
        await launcher.Preferences.FlushAsync();
        Navigate(LinuxPage.Settings);
    }

    private Task HomeServers(ServerScope scope, string? address = null)
    {
        ServerScopeChanged(scope);
        serverSelection = address;
        showHomeServer = address is not null;
        return HomeNavigate(LinuxPage.Servers);
    }
}
