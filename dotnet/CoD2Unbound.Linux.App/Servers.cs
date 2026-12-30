using System.Globalization;
using System.Runtime.InteropServices;
using CoD2Unbound.Core;
using static Gtk;

namespace CoD2Unbound.Linux;

internal sealed partial class Window
{
    private const int ServerPageSize = LinuxServerSelection.PageSize;
    private LinuxServerEntry? serverDraft;
    private string? checkedAddress, keyboardRow;
    private Func<bool>? finishWhileTyping;
    private string? VisibleSelection => serverSelection is null ? null :
        LinuxServerSelection.Resolve(launcher.Servers.Visible(), serverSelection, serverOffset).Row?.Address;
    private bool serverFilters, serverConnect, showHomeServer;
    private int serverOffset;
    private string? serverSelection, serverStatus;
    private ServerReadyWords? serverReadiness;
    private nint serverProgress;
    private CancellationTokenSource? serverPolling;

    private static string ServerShort(string text, int limit)
    {
        string line = text.ReplaceLineEndings(" ");
        int[] starts = StringInfo.ParseCombiningCharacters(line);
        return starts.Length <= limit ? line : line[..starts[limit]] + "…";
    }

    private bool ServerAllowed(string address) =>
        ServerBrowser.TryAddress(address) is { } key &&
        (!launcher.Hosting.LoopbackOnly || key.StartsWith("127.0.0.1:", StringComparison.Ordinal));

    [DllImport("libgtk-3.so.0")] private static extern nint gtk_clipboard_get(nint selection);
    [DllImport("libgtk-3.so.0")] private static extern void gtk_clipboard_set_text(nint clipboard, string text, int length);

    private Task ServerCopyAsync(string address, bool link = false)
    {
        string key = LaunchLink.CanonicalAddress(address);
        var server = ServerBrowser.SavedServer(launcher.Servers.Library, key);
        var edition = server.Fields.IsEmpty ? app.Settings.Engine :
            server.IsCod2x ? GameEdition.Cod2x : GameEdition.Original;
        string? value = link ? ServerAddress.JoinLink(key, edition) : key;
        nint clipboard = gtk_clipboard_get(gdk_atom_intern("CLIPBOARD", 0));
        if (value is null || clipboard == 0) Notice("Couldn’t copy the server address.");
        else
        {
            gtk_clipboard_set_text(clipboard, value, -1);
            Notice(link ? "Join link copied without a password." : "Server address copied.");
        }
        return Task.CompletedTask;
    }

    private void ServerScopeChanged(ServerScope scope)
    {
        launcher.Servers.Scope = scope;
        serverOffset = 0;
        serverFilters = serverConnect = showHomeServer = false;
        serverDraft = null;
        checkedAddress = keyboardRow = null;
        serverReadiness = null;
        serverSelection = null;
    }

    [DllImport(Toolkit)] static extern void gtk_entry_set_width_chars(nint widget, int width);
    int? serverSearchCursor;

    private nint ServersPage()
    {
        var browser = launcher.Servers;
        nint Tab(string label, ServerScope scope) => Button(label, () =>
        {
            ServerScopeChanged(scope);
            return Task.CompletedTask;
        }, browser.Scope == scope ? "selected" : "quiet");
        var content = new List<nint>();
        var scopes = Segments(Tab("All", ServerScope.All), Tab("Favorites", ServerScope.Favorites),
            Tab("Recent", ServerScope.Recent), Tab("Hosting", ServerScope.Hosting));
        if (browser.Scope == ServerScope.Hosting)
        {
            content.Add(scopes);
            content.Add(HostingPage());
            return Stack([.. content]);
        }
        bool busy = serverPolling is not null || browser.Refreshing;
        var rows = browser.Visible();
        var selection = LinuxServerSelection.Resolve(rows, serverSelection, serverOffset);
        serverOffset = selection.Offset;
        var selectedServer = LinuxServerSelection.Details(browser.Library, selection.Row, serverSelection, showHomeServer);
        showHomeServer = selection.Row is null && selectedServer is not null;
        if (selectedServer is null)
        {
            keyboardRow = null;
            serverSelection = null;
            serverReadiness = null;
        }

        var query = browser.Search;
        var search = Entry(query, "Search servers, maps or mods", value => browser.Search = value);
        gtk_entry_set_width_chars(search, 10);
        void Search()
        {
            if (query == browser.Search || searchBox != search || working || closed) return;
            var cursor = gtk_editable_get_position(search);
            bool editing = gtk_window_get_focus(win) == search;
            Queue(() =>
            {
                serverOffset = 0;
                showHomeServer = false;
                if (editing) serverSearchCursor = cursor;
                return Task.CompletedTask;
            });
        }
        // GtkSearchEntry coalesces typing and also fires when its clear icon is used.
        On(search, "search-changed", (Click)((_, _) => Search()));
        On(search, "activate", (Click)((_, _) => Search()));
        var refresh = Button(busy ? "Stop refreshing" : rows.Length == 1 ? "1 server" : $"{rows.Length} servers", () =>
        {
            if (serverPolling is not null || browser.Refreshing) ServerStopRefresh();
            else if (!busy) ServerBeginRefresh();
            return Task.CompletedTask;
        }, icon: busy ? "square" : "refresh-cw");
        if (!busy)
        {
            RecordingAccessible(refresh, "Refresh");
            gtk_widget_set_tooltip_text(refresh, $"Refresh · {rows.Length} of {browser.ScopedCount} servers");
        }
        var tools = Grow(Box(false, 7, search,
            Button(browser.Filters.Count == 0 ? "Filters" : $"Filters ({browser.Filters.Count})", () =>
            {
                serverFilters = !serverFilters;
                return Task.CompletedTask;
            }, serverFilters ? "selected" : "button", icon: "list-filter"),
            refresh, Button("Connect to Address…", () => ToggleServerConnect(!serverConnect),
                serverConnect ? "selected" : "button", icon: "plus")));
        content.Add(Widget(Adaptive(scopes, tools, 916, 8), "server-tools"));
        if (serverConnect) content.Add(ServerConnectCard(busy, refresh));
        if (serverFilters) content.Add(ServerFilterCard());

        var commands = new List<nint> { Text("Servers", "title"), Space() };
        if (browser.Filters.Count > 0 || !string.IsNullOrWhiteSpace(browser.Search))
            commands.Add(Button("Clear search and filters", async () =>
            {
                await browser.SetFiltersAsync(new());
                browser.Search = "";
                showHomeServer = false;
                serverOffset = 0;
            }, "quiet"));
        if (browser.Scope == ServerScope.Recent && browser.ScopedCount != 0)
            commands.Add(Button("Clear Recent", ClearRecentAsync, "quiet"));

        content.Add(Row([.. commands]));
        if (launcher.Hosting.LoopbackOnly)
            content.Add(Row(Icon("info"), Text("Offline mode. Only servers at 127.0.0.1 can be checked or joined.", "muted")));
        if (serverStatus is not null)
        {
            serverProgress = Text(serverStatus, "muted");
            On(serverProgress, "destroy", (Click)((widget, _) => { if (serverProgress == widget) serverProgress = 0; }));
            content.Add(serverProgress);
        }
        if (browser.Library.CachedAt is { } updated)
            content.Add(Text($"Last list refresh · {updated.ToLocalTime():g}", "muted"));
        if (showHomeServer)
            content.Add(Text("Opened from Home. This server is outside the current results.", "muted"));
        var inspector = selectedServer is null ? 0 : ServerDetails(selectedServer, busy);
        if (rows.IsEmpty)
        {
            var (heading, hint) = browser.Scope switch
            {
                _ when busy => ("Finding servers", "Results appear as servers answer."),
                _ when browser.ScopedCount != 0 => ("No matching servers", "Try a different search or clear the filters."),
                ServerScope.Favorites => ("No favorites yet", "Save a server to keep it here."),
                ServerScope.Recent => ("Nothing played yet", "Servers you join will appear here."),
                _ when launcher.Hosting.LoopbackOnly => ("No servers saved yet", "Enter a local server address to check it."),
                _ => ("No servers yet", "Refresh to ask the public master servers who’s online, or connect to a server by address.")
            };
            if (inspector != 0) content.Add(inspector);
            content.Add(Empty(busy ? "loader-circle" : browser.Scope == ServerScope.Favorites ? "star" :
                browser.Scope == ServerScope.Recent ? "history" : "radio", heading.ToUpperInvariant(), hint));
            return Stack([.. content]);
        }

        nint Column(nint child, int width)
        {
            gtk_widget_set_size_request(child, width, -1);
            return child;
        }
        nint Sort(string name, ServerSort order)
        {
            bool selected = browser.Sort == order;
            var button = Button(name + (selected ? browser.Ascending ? " ↑" : " ↓" : ""), () =>
            {
                browser.SortBy(order);
                serverOffset = 0;
                return SelectServer(null);
            }, "column", icon: "");
            gtk_button_set_alignment(button, 0, .5f);
            return button;
        }
        const int mapWidth = 72, playersWidth = 64, pingWidth = 76;
        var list = new List<nint> { Box(false, 10, Column(Text("Map", "muted"), mapWidth),
            Grow(Sort("Server", ServerSort.Name)), Column(Sort("Players", ServerSort.Players), playersWidth),
            Column(Sort("Ping", ServerSort.Ping), pingWidth), Column(Text(""), 32)) };
        foreach (var server in rows.Skip(serverOffset).Take(ServerPageSize))
        {
            var summary = new List<nint> { PlayerName(server.Name) };
            var facts = ServerFacts.From(server);
            if (server.HasReply)
            {
                var detail = SingleLine($"{MapCatalog.DisplayName(server.Map)} · {GameModes.Short(server.GameType)}", "muted");
                var badges = new List<nint> { detail, Text(facts.VersionLabel, "badge") };
                if (server.PasswordRequired)
                {
                    var locked = Icon("lock", 14);
                    gtk_widget_set_tooltip_text(locked, "Password required");
                    RecordingAccessible(locked, "Password required");
                    badges.Add(locked);
                }
                if (server.PunkBuster) badges.Add(Text("PunkBuster", "badge"));
                summary.Add(Box(false, 6, [.. badges]));
            }
            else summary.Add(Text(ServerBrowser.SavedServerStatus(browser.Library, server), "muted"));
            var players = Column(Text(server.HasReply ? $"{server.PlayerCount}/{server.MaxPlayers}" : "—",
                facts.Occupancy == ServerOccupancy.Full ? "danger" : "name"), playersWidth);
            var bars = Widget(Icon("signal", 17), !server.HasReply ? "muted" :
                facts.PingLevel >= 3 ? "success" : facts.PingLevel == 2 ? "warning" : "danger");
            var ping = Column(Box(false, 4, bars, Text(server.HasReply ? $"{server.Ping} ms" : "—", "stamp")), pingWidth);
            var row = Box(false, 10, Scene(server.Map, mapWidth), Grow(Box(true, 4, [.. summary])), players, ping);
            var details = Grow(Tile("Details · " + QuakeColors.Plain(server.Name), row,
                () => SelectServer(server.Address), "tile"));
            nint star = ServerStar(server.Address);
            ServerRowKeys(server.Address, details, star);
            if (keyboardRow == server.Address)
                On(details, "map", (Click)((widget, _) => gtk_widget_grab_focus(widget)));
            var item = Box(false, 2, details, star);
            if (serverSelection == server.Address) Widget(item, "current-server");
            list.Add(item);
        }
        keyboardRow = null;
        if (rows.Length > ServerPageSize)
            list.Add(Row(Button("Previous", () => { serverOffset -= ServerPageSize; return SelectServer(null); }, enabled: serverOffset > 0),
                Space(), Text($"{serverOffset + 1}–{Math.Min(rows.Length, serverOffset + ServerPageSize)} of {rows.Length}", "muted"), Space(),
                Button("Next", () => { serverOffset += ServerPageSize; return SelectServer(null); },
                    enabled: serverOffset + ServerPageSize < rows.Length)));
        var table = Widget(Box(true, 4, [.. list]), "server-table");
        gtk_widget_set_hexpand(table, true);
        if (inspector != 0)
        {
            gtk_widget_set_valign(inspector, 1);
            content.Add(Adaptive(table, inspector, 962, 16, 320, inspectorFirst: true));
        }
        else content.Add(table);
        return Stack([.. content]);
    }

    private Task SelectServer(string? address)
    {
        serverSelection = address;
        showHomeServer = false;
        serverReadiness = null;
        return Task.CompletedTask;
    }

    // Leave text cursors, filters and ordinary button activation alone.
    private void ServerRowKeys(string address, params nint[] buttons)
    {
        CloseCallback key = (_, ev, _) =>
        {
            if (working || closed || gdk_event_get_keyval(ev, out uint value) == 0 ||
                gdk_event_get_state(ev, out uint state) == 0 || (state & 0x1C0000CD) != 0) return 0;
            string? symbol = Marshal.PtrToStringUTF8(gdk_keyval_name(value));
            if (symbol is not ("Up" or "Down")) return 0;
            var result = LinuxServerSelection.Resolve(launcher.Servers.Visible(), address, serverOffset,
                symbol == "Down" ? 1 : -1);
            if (result.Row is { } row)
                Queue(() => SelectServer(keyboardRow = row.Address));
            return 1;
        };
        foreach (var button in buttons) On(button, "key-press-event", key);
    }

    private nint ServerStar(string address)
    {
        bool favorite = launcher.Servers.IsFavorite(address);
        var star = Button("", () => launcher.Servers.ToggleFavoriteAsync(address),
            favorite ? "gold" : "quiet", icon: favorite ? "star-filled" : "star");
        string action = favorite ? "Remove from Favorites" : "Add to Favorites";
        RecordingAccessible(star, action);
        gtk_widget_set_tooltip_text(star, action);
        return star;
    }

    private Task ToggleServerConnect(bool open)
    {
        serverConnect = open;
        serverDraft = open && VisibleSelection is { } address
            ? LinuxServerEntry.From(ServerConnectEntry.Parse(address, "")) : null;
        checkedAddress = null;
        return Task.CompletedTask;
    }

    private nint ServerConnectCard(bool busy, nint refresh)
    {
        string input = serverDraft?.Input ?? "";
        const string hint = "Links are hidden because they may include a password. Only Join uses the password.";
        static string Preview(string value)
        {
            // Decoding is local. Checking the server or joining still requires
            // an explicit action and must pass ServerAllowed below.
            var entry = ServerConnectEntry.Parse(value, "");
            if (entry.IsJoinCode)
                return entry.Address is { } address ? CodeAnswer(address, true) : ConnectWords(entry.InvalidWords);
            return entry.Edition is { } edition && entry.Address is { } endpoint
                ? $"{endpoint} · {ServerEdition(edition)}" : hint;
        }
        var destination = Text(Preview(input), "muted");
        var password = gtk_entry_new();
        bool hidden = false;
        nint addressEntry = 0;
        addressEntry = Entry(input, "Address or join code", value =>
        {
            // Editing a pasted link must not expose its password or send one to another endpoint.
            serverDraft = LinuxServerEntry.From(ServerConnectEntry.Parse(value, ""));
            checkedAddress = null;
            hidden = value.Length != 0 && (hidden || value.Contains("://", StringComparison.Ordinal));
            gtk_entry_set_visibility(addressEntry, !hidden);
            gtk_entry_set_text(password, "");
            gtk_label_set_text(destination, Preview(value));
        });
        inputs.Add(password);
        gtk_entry_set_placeholder_text(password, "Optional password");
        gtk_entry_set_visibility(password, false);
        Task WithAddress(Func<ServerAddress, ServerConnectEntry, Task> work, bool join = false)
        {
            string secret = join ? Marshal.PtrToStringUTF8(gtk_entry_get_text(password)) ?? "" : "";
            string value = Marshal.PtrToStringUTF8(gtk_entry_get_text(addressEntry)) ?? "";
            var entry = ServerConnectEntry.Parse(value, secret);
            if (entry.Target is not { } target || target.Password?.Length > 127)
            {
                Notice(entry.PasswordProblem ?? (entry.Target?.Password?.Length > 127 ? "The password can contain up to 127 characters." :
                    entry.InvalidAddress ? ConnectWords(entry.InvalidWords) :
                    "Enter a host name or IP address, with an optional port from 1 to 65535, or a valid join link."));
                return Task.CompletedTask;
            }
            if (!ServerAllowed(target.Address))
            {
                Notice("Only 127.0.0.1 is available in offline mode.");
                return Task.CompletedTask;
            }
            serverDraft = LinuxServerEntry.From(entry);
            return work(target, entry);
        }
        Task Join() => WithAddress((target, entry) =>
            ReviewServerAsync(target, entry.Edition is null ? UsageJoin.TypedAddress : UsageJoin.Link,
                entry.Edition, entry.IsJoinCode), join: true);
        void Submit()
        {
            if (serverPolling is null && !launcher.Servers.Refreshing) Queue(Join);
        }
        On(addressEntry, "activate", (Click)((_, _) => Submit()));
        On(password, "activate", (Click)((_, _) => Submit()));
        nint joinButton = Button("Join…", Join, "primary", !busy);
        nint check = Button("Check server", () => WithAddress((target, entry) =>
        {
            ServerBeginRefresh([target.Address], entry.IsJoinCode);
            checkedAddress = target.Address;
            return Task.CompletedTask;
        }), enabled: !busy);
        // Keep incomplete text in its existing GTK field during a background
        // refresh. Rebuilding the list here would also destroy that field.
        if (busy)
        {
            finishWhileTyping = () =>
            {
                nint focus = gtk_window_get_focus(win);
                if (focus != addressEntry && focus != password) return false;
                gtk_widget_set_sensitive(joinButton, true);
                gtk_widget_set_sensitive(check, true);
                gtk_button_set_label(refresh, "Show results");
                if (serverProgress != 0) gtk_label_set_text(serverProgress, serverStatus ?? "");
                return true;
            };
            On(addressEntry, "destroy", (Click)((_, _) => finishWhileTyping = null));
        }
        var card = new List<nint>
        {
            Text("Connect to Address", "heading"),
            Text("Accepts a join code, an address, a name with a port, or a cod2x:// or cod2:// link.", "muted"),
            destination, Row(addressEntry, password),
            Row(joinButton, check,
                Button("Add to Favorites", () => WithAddress((target, _) => launcher.Servers.AddFavoriteAsync(target.Address))),
                Space(), Button("Cancel", () => ToggleServerConnect(false), "quiet"))
        };
        if (!busy && checkedAddress is { } endpoint && serverDraft?.Address == endpoint)
        {
            var answer = ServerBrowser.SavedServer(launcher.Servers.Library, endpoint);
            if (answer.HasReply && !launcher.Servers.Library.SilentAddresses.Contains(endpoint))
            {
                var reply = Text($"{endpoint} · {ServerShort(QuakeColors.Plain(answer.Name), 36)} · " +
                    $"{MapCatalog.DisplayName(answer.Map)} · {answer.PlayerCount}/{answer.MaxPlayers} · {answer.Ping} ms" +
                    (answer.PasswordRequired ? " · Password" : "") + (answer.PunkBuster ? " · PunkBuster" : ""), "muted");
                On(addressEntry, "changed", (Click)((_, _) => gtk_label_set_text(reply, "")));
                card.Add(reply);
            }
        }
        var recent = launcher.Servers.Library.Recent.Where(ServerAllowed).Take(4).ToArray();
        if (recent.Length > 0) card.Add(Text("RECENT ADDRESSES", "eyebrow"));
        foreach (var address in recent)
            card.Add(Button(address, () =>
            {
                serverDraft = LinuxServerEntry.From(ServerConnectEntry.Parse(address, ""));
                checkedAddress = null;
                return Task.CompletedTask;
            }, "quiet"));
        return Card([.. card]);
    }

    private nint ServerFilterCard()
    {
        var browser = launcher.Servers;
        var choice = browser.Filters;
        Task Save(ServerFilters filters)
        {
            serverOffset = 0;
            showHomeServer = false;
            return browser.SetFiltersAsync(filters);
        }
        var modes = new[] { "sd", "tdm", "dm", "ctf", "hq" }
            .Concat(browser.Library.Cache.Select(server => server.GameType.ToLowerInvariant()))
            .Append(choice.Mode ?? "").Where(mode => mode.Length != 0 && mode != "—")
            .Distinct(StringComparer.Ordinal).Order(StringComparer.Ordinal).ToArray();
        var limits = ServerFilters.PingLimits;
        return Card(Row(Text("Filters", "heading"), Space(), Button("Reset", () => Save(new()), "quiet")),
            Row(Select(["Any version", "CoD2x", "Original 1.3"], (int)choice.Version,
                    i => Save(choice with { Version = (ServerEditionFilter)i })),
                Select(["Any mode", .. modes.Select(GameModes.Long)], Array.IndexOf(modes, choice.Mode ?? "") + 1,
                    i => Save(choice with { Mode = i == 0 ? null : modes[i - 1] })),
                Select(["Any ping", .. limits.Select(ping => $"Under {ping} ms")], limits.IndexOf(choice.MaxPing ?? -1) + 1,
                    i => Save(choice with { MaxPing = i == 0 ? null : limits[i - 1] }))),
            Row(Toggle("Hide empty", choice.HideEmpty, value => Save(choice with { HideEmpty = value })),
                Toggle("Hide full", choice.HideFull, value => Save(choice with { HideFull = value })),
                Toggle("Hide passworded", choice.HidePassworded, value => Save(choice with { HidePassworded = value })),
                Toggle("Hide PunkBuster", choice.HidePunkbuster, value => Save(choice with { HidePunkbuster = value }))));
    }

    private nint ServerDetails(GameServer server, bool busy)
    {
        var copy = Button("", () => ServerCopyAsync(server.Address), "quiet", icon: "copy");
        RecordingAccessible(copy, "Copy Address");
        gtk_widget_set_tooltip_text(copy, "Copy Address");
        var close = Button("", () => SelectServer(null), "quiet", icon: "x");
        RecordingAccessible(close, "Close details");
        gtk_widget_set_tooltip_text(close, "Close details");
        var parts = new List<nint> { Scene(server.Map, 286) };
        if (server.HasReply)
            parts.Add(Text($"{MapCatalog.DisplayName(server.Map)} · {GameModes.Long(server.GameType)}".ToUpperInvariant(), "map-name"));
        parts.Add(Row(Grow(SingleLine(QuakeColors.Plain(server.Name), "heading")), close));
        parts.Add(Box(false, 4, Text(server.Address, "code"), copy));
        var library = launcher.Servers.Library;
        if (library.Played.TryGetValue(server.Address, out var time))
            parts.Add(Text($"Last joined · {time.ToLocalTime():g}", "muted"));
        if (server.HasReply)
        {
            if (library.SilentAddresses.Contains(server.Address))
                parts.Add(Text("No reply at the last check. Showing earlier information.", "warning"));
            var facts = ServerFacts.From(server);
            nint Fact(string caption, string value) => Grow(Box(true, 2, Text(caption, "muted"), SingleLine(value, "name")));
            parts.Add(Row(Fact("Version", facts.VersionLabel), Fact("Mod", string.IsNullOrEmpty(server.Mod) ? "None" : server.Mod)));
            parts.Add(Row(Fact("Access", facts.Access), Fact("Ping", $"{server.Ping} ms")));
            if (server.CustomContentLine is { } extra) parts.Add(Text(extra, "muted"));
            if (server.PunkBuster) parts.Add(Text("This server requires PunkBuster. CoD2 Unbound doesn’t include it.", "warning"));
            if (!server.Players.IsEmpty)
            {
                nint Number(string value)
                {
                    var label = Text(value, "code");
                    gtk_label_set_xalign(label, 1);
                    gtk_widget_set_size_request(label, 46, -1);
                    return label;
                }
                var roster = new List<nint> { Row(Grow(Text($"Roster · {server.PlayerCount}/{server.MaxPlayers}", "muted")),
                    Number("Score"), Number("Ping")) };
                foreach (var player in server.Players)
                    roster.Add(Row(Grow(PlayerName(player.Name)), Number(player.Score.ToString()), Number(player.Ping.ToString())));
                parts.Add(Separator());
                parts.Add(Box(true, 6, [.. roster]));
            }
        }
        else
        {
            parts.Add(Text(ServerBrowser.SavedServerStatus(launcher.Servers.Library, server), "heading"));
            parts.Add(Text(ServerBrowser.SavedServerHelp(launcher.Servers.Library, server), "muted"));
        }
        bool available = ServerAllowed(server.Address) && !busy;
        var actions = new List<nint>
        {
            Button("Copy Join Link", () => ServerCopyAsync(server.Address, link: true), "quiet"),
            Button("Refresh", () => { ServerBeginRefresh([server.Address]); return Task.CompletedTask; }, "quiet", available)
        };
        parts.Add(Box(false, 4, [.. actions]));
        actions.Clear();
        if (server.HasReply && !library.SilentAddresses.Contains(server.Address) && !server.PunkBuster && !launcher.Game.Running)
            actions.Add(Button("Check loadout", () =>
            {
                var edition = ServerAdmission.EditionFor(server, app.Settings.Engine);
                var mode = edition == GameEdition.Cod2x ? ConfigCatalogMode.Cod2x : ConfigCatalogMode.Stock;
                var check = launcher.CheckServer(edition);
                var report = check.Evaluate(server.Address, server, mode).Report;
                serverReadiness = ServerReadyWords.For(report, check.ChosenProfile?.DisplayName ?? "Current",
                    configCatalog.Value, serverRules.Value, mode);
                return Task.CompletedTask;
            }, enabled: !busy));
        if (actions.Count > 0) parts.Add(Row([.. actions]));
        if (serverReadiness is { } result)
            parts.AddRange(ServerReadyText(result));
        parts.Add(Row(Grow(Button("Join", () => ServerJoinAsync(server.Address), "primary", available)), ServerStar(server.Address)));
        return Widget(Box(true, 8, [.. parts]), "inspector");
    }

    private void ServerRefreshOnOpen()
    {
        if (app.Ready && launcher.Desktop.Review is null && launcher.Servers.ShouldRefreshOnOpen(app.Settings.RefreshServersOnOpen))
        {
            ServerBeginRefresh();
            Invalidate();
        }
    }

    private void ServerStopRefresh()
    {
        serverPolling?.Cancel();
        launcher.Servers.StopRefresh();
    }

    private void ServerBeginRefresh()
    {
        if (launcher.Servers.Scope == ServerScope.Hosting) return;
        if (!launcher.Hosting.LoopbackOnly)
        {
            ServerBeginRefresh(null);
            return;
        }
        var library = launcher.Servers.Library;
        ServerBeginRefresh([.. library.Favorites.Concat(library.Recent).Concat(library.Cache.Select(item => item.Address))
            .Where(ServerAllowed).Select(LaunchLink.CanonicalAddress).Distinct(StringComparer.Ordinal)]);
    }

    private void ServerBeginRefresh(string[]? addresses, bool fromCode = false)
    {
        if (serverPolling is not null || launcher.Servers.Refreshing) return;
        if (addresses is { Length: 0 })
        {
            serverStatus = "Enter a local server address to check it.";
            return;
        }
        checkedAddress = null;
        serverReadiness = null;
        serverStatus = addresses is null ? "Asking master servers and saved servers…" : "Checking servers…";
        serverPolling = new();
        _ = ServerPollAsync(addresses, serverPolling, fromCode);
    }

    // Let the button callback finish first so Stop and navigation remain available.
    private async Task ServerPollAsync(string[]? addresses, CancellationTokenSource request, bool fromCode)
    {
        try
        {
            await Task.Yield();
            request.Token.ThrowIfCancellationRequested();
            if (addresses is null)
            {
                if (launcher.Hosting.LoopbackOnly) return;
                bool firstReply = true;
                var progress = new Progress<ServerRefreshState>(state =>
                {
                    if (closed || serverPolling != request || !state.Refreshing || request.IsCancellationRequested) return;
                    serverStatus = $"{state.Finished} of {state.Asked} checked · {state.Answered} answered";
                    if (serverProgress != 0) gtk_label_set_text(serverProgress, serverStatus);
                    // Rebuilding the whole view on every packet would discard focus and scrolling.
                    if (firstReply && state.Answered > 0 && !serverConnect && serverSelection is null &&
                        !PlayerOpen && !jumpOpen && !showHelp && launcher.Desktop.Page == LinuxPage.Servers &&
                        launcher.Servers.Scope == ServerScope.All &&
                        !inputs.Contains(gtk_window_get_focus(win)))
                    {
                        firstReply = false;
                        Invalidate();
                    }
                });
                await launcher.Servers.RefreshAsync(progress, request.Token);
                serverStatus = launcher.Servers.Latest?.Message ?? "Refresh finished.";
            }
            else
            {
                int answered = 0;
                foreach (string address in addresses)
                {
                    request.Token.ThrowIfCancellationRequested();
                    if (ServerAllowed(address) && await launcher.Servers.RefreshServerAsync(address, request.Token) is not null)
                        answered++;
                }
                if (fromCode && addresses.Length == 1)
                    serverStatus = (answered == 0 ? "" : "Server answered. ") + CodeAnswer(addresses[0], answered != 0);
                else
                    serverStatus = addresses.Length == 1
                        ? answered == 0 ? "No reply. Check the address and port. You can still try to join." : "Server answered."
                        : $"{answered} of {addresses.Length} servers answered.";
            }
        }
        catch (OperationCanceledException) { checkedAddress = null; serverStatus = "Refresh stopped."; }
        catch (Exception) { checkedAddress = null; serverStatus = "Couldn’t refresh servers. Check the connection and try again."; }
        finally
        {
            serverPolling = null;
            request.Dispose();
            if (!closed && launcher.Desktop.Page == LinuxPage.Servers && launcher.Servers.Scope != ServerScope.Hosting &&
                finishWhileTyping?.Invoke() != true)
                Invalidate();
        }
    }
}
