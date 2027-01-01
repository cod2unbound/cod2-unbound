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
        gtk_widget_set_margin_top(lead, 32);
        content.Add(lead);
        content.Add(Text(activity.Title.ToUpperInvariant(), activity.Game is null ? "home-title" : "title"));
        var detail = Text(activity.Detail, "lead");
        gtk_label_set_max_width_chars(detail, 56);
        gtk_widget_set_halign(detail, 1);
        content.Add(detail);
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
            if (CampaignProcess.Enabled)
                actions.Add(Button(campaignRunning ? "Playing single-player" : "Single-player", CampaignAsync, enabled: !campaignRunning));
            var buttons = Widget(Row([.. actions]), "home-actions");
            gtk_widget_set_margin_top(buttons, 12);
            gtk_widget_set_margin_bottom(buttons, 42);
            content.Add(buttons);
            if (state.LaunchProblem is { } problem) content.Add(Text(problem, "warning"));
        }

        var loadout = state.ActiveLoadout is { } name ? ServerShort(name, 22) + " loadout" : "Choose a loadout";
        var player = PlayerButton();
        gtk_widget_set_tooltip_text(player, "Player");
        var loadouts = Button(loadout + " · " + state.Resolution, () =>
        {
            homeLoadouts = homeLoadouts is null ? [.. app.Configs.Store(state.Selected).List()] : null;
            return Task.CompletedTask;
        }, homeLoadouts is null ? "button" : "selected", activity.Game is null, "layers");
        var options = new List<nint>();
        if (activity.Game is null && !state.Installed.IsEmpty)
        {
            var version = Select([.. state.Installed.Select(edition => edition == GameEdition.Original ? "Original 1.3" : "CoD2x")],
                state.Installed.IndexOf(state.Selected), async index =>
                {
                    homeLoadouts = null;
                    launcher.Preferences.SwitchEdition(state.Installed[index]);
                    await launcher.Preferences.FlushAsync();
                });
            RecordingAccessible(version, "Game version");
            gtk_widget_set_tooltip_text(version, "Game version");
            options.Add(Widget(Box(false, 4, Icon("gamepad-2"), version), "edition"));
        }
        options.Add(Button(state.Display, () => HomeSettings(1), icon: "monitor"));
        if (state.NeedsKey)
        {
            var key = Button("No CD key", () => HomeSettings(2), enabled: activity.Game is null, icon: "key-round");
            gtk_widget_set_tooltip_text(key, "Add a CD key in Game Data");
            options.Add(key);
        }
        var chips = Adaptive(Row(player, loadouts), Row([.. options]), 880);
        content.Add(Widget(chips, "chips"));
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

        var recent = new List<nint> { Row(Text("Jump back in", "heading"), Space(),
            Button("All Recent", () => HomeServers(ServerScope.Recent), "quiet", activity.Game is null)) };
        if (state.Recent.IsEmpty)
            recent.Add(HomePlaceholder("radio", "Servers you join appear here, ready to rejoin."));
        foreach (var item in state.Recent)
        {
            string address = item.Server.Address;
            var heading = new List<nint> { Grow(SingleLine(item.Name, "name")) };
            if (item.Played is { } played) heading.Add(Text(played, "stamp"));
            var info = item.Server.HasReply && item.Server.GameType != "—"
                ? item.Detail.Replace(" · " + GameModes.Long(item.Server.GameType) + " · ",
                    " · " + GameModes.Short(item.Server.GameType) + " · ", StringComparison.Ordinal)
                : item.Detail;
            var description = Grow(Box(true, 3, Box(false, 4, [.. heading]), Text(info, "muted")));
            var picture = Scene(item.Server.Map, 56);
            if (item.Opens is { } scope)
            {
                var more = Button("", () => HomeServers(scope, address), "thumbnail");
                gtk_button_set_image(more, picture);
                gtk_button_set_always_show_image(more, true);
                RecordingAccessible(more, "Show " + item.Name);
                gtk_widget_set_tooltip_text(more, "Show in Servers");
                picture = more;
            }
            var line = new List<nint> { picture, description };
            line.Add(Button("Join", () => ServerJoinAsync(address), "compact", state.CanLaunch && ServerAllowed(address)));
            recent.Add(Box(false, 6, [.. line]));
        }
        var jump = Card([.. recent]);
        gtk_widget_set_hexpand(jump, true);
        gtk_widget_set_size_request(jump, 386, -1);
        var match = HomeMatch(state);
        gtk_widget_set_size_request(match, 274, -1);
        gtk_widget_set_hexpand(match, true);
        var pair = Box(false, 16, jump, match);
        gtk_widget_set_hexpand(pair, true);
        var news = HomeNews(state);
        gtk_widget_set_hexpand(news, false);
        var summaries = Adaptive(pair, news, 970, 16, 272);
        gtk_widget_set_margin_top(summaries, 16);
        gtk_widget_set_size_request(summaries, -1, 252);
        content.Add(summaries);
        return Stack([.. content]);
    }

    nint HomePlaceholder(string icon, string detail)
    {
        var label = Text(detail, "muted");
        gtk_label_set_xalign(label, .5f);
        gtk_label_set_justify(label, 2);
        var empty = Box(true, 12, Icon(icon, 28), label);
        gtk_widget_set_margin_top(empty, 26);
        return Widget(empty, "placeholder");
    }

    private nint HomeMatch(LinuxHomeState state)
    {
        var heading = Row(Text("Last match", "heading"), Space(), Button("All Matches", async () =>
        {
            await LibraryTabAsync(null);
            Navigate(LinuxPage.Library);
        }, "quiet"));
        if (state.LastMatch is { } match)
            return Card(heading, Row(Scene(match.Map), Box(true, 4, Text(match.Title, "name"), Text(match.Played, "stamp"))),
                Separator(), Row(Icon("signal"), Text("Ping", "muted"), Space(), Text(match.Ping, "name")),
                Separator(), Row(Icon("network"), Text("Connection", "muted"), Space(),
                    match.Connection == "Steady"
                        ? Widget(Box(false, 5, Icon("circle-check", 15), Text(match.Connection, "success")), "success")
                        : Text(match.Connection)));
        if (state.MatchState is MatchLibraryState.Off or MatchLibraryState.OffWithHistory)
            return Card(heading, Text("Match summaries are off.", "muted"),
                Row(Button("Privacy settings…", () => HomeSettings(3))));
        if (state.MatchState == MatchLibraryState.Unavailable)
            return Card(heading, Text("Couldn’t read your match summaries.", "warning"),
                Row(Button("Try again", async () => { home = await launcher.ReadHomeAsync(); })));
        return Card(heading, HomePlaceholder("trophy", "After your first match, its ping and connection show up here."));
    }

    private nint HomeNews(LinuxHomeState state)
    {
        var items = homeAllNews ? state.AllNews : state.News;
        var rows = new List<nint> { Row(Text("What's New", "heading"), Space(),
            Button(homeAllNews ? "Show less" : "See All", () =>
            {
                if (!homeAllNews && !state.AllNews.Any(item => item.Date.HasValue))
                    return HomeNotes(LinuxTips.ReleaseVersion(launcher.Version, launcher.Updates.State));
                homeAllNews = !homeAllNews;
                return Task.CompletedTask;
            }, "quiet")) };
        foreach (var item in items.Where(item => homeAllNews || item.Date.HasValue))
        {
            var entry = Box(true, 3, Text(item.Stamp, "stamp"), Text(item.Title, "name"), Text(item.Summary, "muted"));
            var action = item.Destination;
            if (action == NewsDestination.None) rows.Add(entry);
            else rows.Add(Tile(item.Title, entry, () =>
            {
                switch (action)
                {
                    case NewsDestination.Configs: return HomeNavigate(LinuxPage.Configs);
                    case NewsDestination.Library: return HomeNavigate(LinuxPage.Library);
                    case NewsDestination.Servers: return HomeServers(ServerScope.All);
                    case NewsDestination.Updates: return item.Version is { } version ? HomeNotes(version) : HomeSettings(4);
                    case NewsDestination.Browser when item.BrowserLink is { } link:
                        if (launcher.Hosting.LoopbackOnly || gtk_show_uri_on_window(win, link.AbsoluteUri, 0, 0) == 0)
                            Notice("Couldn’t open this page in your browser.");
                        break;
                }
                return Task.CompletedTask;
            }, "news", action != NewsDestination.Browser || !launcher.Hosting.LoopbackOnly));
        }
        if (rows.Count == 1) rows.Add(Text("No news yet.", "muted"));
        else if (launcher.Servers.Library.DispatchesCheckedAt != null) rows.Add(Text(state.NewsFoot, "muted"));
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
