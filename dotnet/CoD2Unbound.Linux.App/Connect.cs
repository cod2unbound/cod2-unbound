using System.Runtime.InteropServices;
using CoD2Unbound.Core;
using static Gtk;

namespace CoD2Unbound.Linux;

internal sealed partial class Window
{
    private readonly Lazy<ConfigRules> serverRules = new(ConfigRules.LoadBundled);

    private Task ServerJoinAsync(string address, GameEdition? requested = null) =>
        ReviewServerAsync(new(address, null),
            launcher.Servers.Scope == ServerScope.Favorites ? UsageJoin.Favorite : UsageJoin.List, requested);

    private static string ConnectWords((string Line, string? Meaning) words) =>
        words.Meaning is null ? words.Line : $"{words.Line} {words.Meaning}";

    private static string CodeAnswer(string address, bool answered) =>
        answered ? $"This code stands for {address}." :
        ConnectWords(new ServerConnectEntry(address, null, null, false, null, IsJoinCode: true).SilentWords);

    // Called by the explicit Review button. Receiving a link never starts a query.
    private Task JoinAsync(ServerLink link) => ReviewServerAsync(link.Target, UsageJoin.Link, link.Edition);

    private async Task ReviewServerAsync(ServerAddress target, UsageJoin source, GameEdition? requested,
        bool fromCode = false, LinuxHostedView? localRun = null)
    {
        if (!ServerAllowed(target.Address))
        {
            Notice("This address isn’t available in the current network mode.");
            return;
        }
        if (serverPolling is not null || launcher.Servers.Refreshing)
        {
            Notice("Stop the refresh or wait for it to finish before joining.");
            return;
        }
        if (!await LeaveOptionsAsync() || !await LeaveAdvancedBindsAsync()) return;

        var review = new LinuxConnectionReview(target, source, requested);
        try
        {
            // Always use one fresh observation for admission and the temporary loadout.
            // A missing reply must not silently reuse the previous server at this address.
            serverReadiness = null;
            var server = await launcher.Servers.RefreshServerAsync(review.Address);
            string? saved = null;
            bool canRemember = true;
            if (server?.PasswordRequired != false && (target.Password is null || source == UsageJoin.Link))
            {
                try { saved = await app.ServerPasswords.ReadAsync(review.Address); }
                catch (Exception error) when (error is IOException or UnauthorizedAccessException or NotSupportedException)
                {
                    canRemember = false;
                }
            }

            await launcher.ReconcileAsync();
            var context = launcher.ConnectionContext(hasSavedPassword: saved is not null);
            review.Confirm(context, server, alreadyLookedUp: true);
            if (review.Step == LinuxConnectionStep.PunkBuster)
            {
                if (!await AskAsync("This server needs PunkBuster",
                    $"{review.Address} requires PunkBuster. CoD2 Unbound doesn’t include it. You can only join if the server has since turned it off.",
                    "Try Anyway")) return;
                review.TryAnyway();
            }
            if (review.Step == LinuxConnectionStep.AddKey)
            {
                if (!await EditKeyAsync(joining: true)) return;
                review.KeyUpdated(app.Setup.HasStoredKey);
            }
            if (review.Step == LinuxConnectionStep.ConfirmVersion && !ConfirmServerVersion(review, context.Normal)) return;
            if (review.Step == LinuxConnectionStep.Password && !ConfirmServerPassword(review, target.Password, saved, canRemember))
                return;
            if (review.Step != LinuxConnectionStep.Ready || review.Edition is not { } edition)
            {
                Notice(review.Problem ?? "Check the server and try again.");
                return;
            }

            var ready = context.Running is null ? launcher.CheckServer(edition) : null;
            if (!ConfirmServerJoin(review, edition, ready, target.Password is not null || saved is not null ||
                server?.PasswordRequired == true, fromCode)) return;
            if (localRun is not null)
            {
                // A server can stop or restart while the player reviews the connection.
                await PollHosting();
                var latest = dashboard.View(hosted);
                if (!latest.CanJoin || latest.Run != localRun.Run || latest.Address != localRun.Address ||
                    latest.Engine != edition)
                {
                    Notice("The server changed. Check its status and try again.");
                    return;
                }
            }
            try { Notice(await launcher.JoinAsync(review, ready) ?? "Connecting…"); }
            catch (Exception error) when (GameStartFailure(error))
            {
                if (context.Running is null)
                    await LaunchRecoveryAsync(edition, error, joining: true);
                else
                    Notice("Couldn’t pass this connection to the running game. Check Home before trying again.");
            }
        }
        catch (ConfigProfileException)
        {
            Notice("Couldn’t use this loadout. Check it in Configs and try again.");
        }
        catch (InvalidOperationException)
        {
            Notice("Couldn’t complete the connection. Check the running game, game folder and loadout before trying again.");
        }
        finally { review.Cancel(); }
    }

    private static string ServerEdition(GameEdition edition) => edition == GameEdition.Cod2x ? "CoD2x" : "Original 1.3";

    private bool ConfirmServerVersion(LinuxConnectionReview review, GameEdition normal)
    {
        string version = ServerEdition(review.Edition!.Value);
        nint remember = gtk_check_button_new_with_label("Always use the server version without asking");
        bool always = false;
        int answer = ServerQuestion("Switch version?", Card(Text(review.Address, "code"),
            Text($"Use {version} for this game? Your usual version stays {ServerEdition(normal)}."), remember),
            "Switch", () => always = gtk_toggle_button_get_active(remember) != 0);
        if (answer != -3) return false;
        review.ConfirmVersion(always);
        return true;
    }

    private bool ConfirmServerPassword(LinuxConnectionReview review, string? supplied, string? saved, bool canRemember)
    {
        nint password = gtk_entry_new();
        gtk_entry_set_visibility(password, false);
        gtk_entry_set_placeholder_text(password, "Server password");
        gtk_entry_set_text(password, supplied ?? saved ?? "");
        nint remember = gtk_check_button_new_with_label("Remember for this server on this computer");
        gtk_toggle_button_set_active(remember, saved is not null && supplied is null);
        gtk_widget_set_sensitive(remember, canRemember);
        List<nint> parts = [Text(ServerShort(review.Name, 46), "heading"), Text(review.Address, "code"), password, remember];
        if (!canRemember) parts.Add(Text("Password storage is unavailable. Use a password for this game only.", "warning"));
        else if (saved is not null) parts.Add(Text("Leave this unchecked to forget the saved password when you join.", "muted"));
        if (supplied is not null) parts.Add(Text("The link supplied a password. You can replace it before joining.", "muted"));
        nint validation = Text("", "warning");
        parts.Add(validation);
        int answer = ServerQuestion("Server password", Card([.. parts]), "Continue", () =>
        {
            review.SubmitPassword(Marshal.PtrToStringUTF8(gtk_entry_get_text(password)) ?? "",
                canRemember && gtk_toggle_button_get_active(remember) != 0);
            if (review.Problem is { } problem) gtk_label_set_text(validation, problem);
        }, retry: () => review.Step == LinuxConnectionStep.Password);
        return answer == -3;
    }

    private static IEnumerable<nint> ServerReadyText(ServerReadyWords words)
    {
        yield return Text(words.Title, "heading");
        if (words.Message is { } message) yield return Text(message);
        if (words.ServerSets is { } sets) yield return Text(sets, "warning");
        foreach (var change in words.Changes) yield return Text(change.Text, "warning");
        foreach (var fix in words.Fixes) yield return Text(fix, "muted");
    }

    private bool ConfirmServerJoin(LinuxConnectionReview review, GameEdition edition, ServerReadySession? ready, bool password,
        bool fromCode)
    {
        var mode = edition == GameEdition.Cod2x ? ConfigCatalogMode.Cod2x : ConfigCatalogMode.Stock;
        ready?.Evaluate(review.Address, review.Observation, mode);
        var catalog = configCatalog.Value;
        var rules = serverRules.Value;
        bool details = false;
        while (true)
        {
            List<nint> body = [Text(ServerShort(review.Name, 48), "heading"),
                Text($"{review.Address} · {ServerEdition(edition)}", "code")];
            if (fromCode)
                body.Add(Text(CodeAnswer(review.Address, review.Observation is not null),
                    review.Observation is null ? "warning" : "muted"));
            if (review.Observation is { } server)
            {
                body.Add(Text($"{MapCatalog.DisplayName(server.Map)} · {GameModes.Long(server.GameType)} · " +
                    $"{server.PlayerCount}/{server.MaxPlayers} players · {server.Ping} ms"));
                if (server.CustomContentLine is { } extra) body.Add(Text(extra, "muted"));
                if (ServerFacts.From(server).Occupancy == ServerOccupancy.Full)
                    body.Add(Text("The server is full. The game will still try to connect.", "warning"));
            }
            else if (!fromCode) body.Add(Text("No reply. Check the address and port before trying to join.", "warning"));
            if (password) body.Add(Text("A server password will be sent to this address.", "warning"));

            List<(string, int)> options = [];
            if (ready is null) body.Add(Text("The running game will connect using its current loadout."));
            else
            {
                string name = ready.ChosenProfile?.DisplayName ?? "Current";
                var words = ServerReadyWords.For(ready.State.Report, name, catalog, rules, mode);
                body.Add(Separator());
                body.Add(Text($"Loadout · {name}" + (ready.ProfileId is null ? "" : " · this game only")));
                if (ready.Overrides.IsEmpty)
                {
                    body.AddRange(ServerReadyText(words));
                    if (ready.State.Report is { Status: not ConfigReadyStatus.Unknown, Fixes.IsEmpty: false })
                        options.Add(("Fix for This Server Only", 1));
                }
                else
                {
                    body.Add(Text("Temporary settings for this server only", "heading"));
                    body.Add(Text(ServerReadyWords.Values(ready.Overrides, catalog, mode)));
                    body.Add(Text("Your saved loadout stays unchanged. Other server rules still apply.", "muted"));
                    if (words.ServerSets is { } sets) body.Add(Text(sets, "warning"));
                    foreach (var change in words.Changes.Where(c => !ready.Overrides.ContainsKey(c.Setting)))
                        body.Add(Text(change.Text, "warning"));
                }
                options.Add(("Loadout…", 2));
                if (!ready.Overrides.IsEmpty || ready.ProfileId is not null) options.Add(("Undo", 3));
                if (!words.Exact.IsEmpty)
                {
                    options.Add((details ? "Hide details" : "Details", 4));
                    if (details) body.AddRange(words.Exact.Select(line => Text(line, "muted")));
                }
            }
            string join = ready switch
            {
                { State.Report: { Status: ConfigReadyStatus.NeedsChanges, Fits: false }, Overrides.IsEmpty: true } => "Join Anyway",
                { ProfileId: not null, Overrides.IsEmpty: true, ChosenProfile: { } chosen } =>
                    $"Join with {ServerShort(chosen.DisplayName, 30)}",
                _ => "Join"
            };
            int action = ServerQuestion("Connect to Address", Scroll(Card([.. body])), join, options: options);
            if (action == -3) return true;
            if (ready is null || action < 1) return false;
            switch (action)
            {
                case 1:
                    ready.Fix();
                    break;
                case 2:
                    var profiles = app.Configs.Store(edition).List();
                    nint choices = gtk_combo_box_text_new();
                    gtk_combo_box_text_append_text(choices, $"Active loadout · {ready.ActiveProfile?.DisplayName ?? "Default"}");
                    int selected = 0;
                    for (int i = 0; i < profiles.Length; i++)
                    {
                        gtk_combo_box_text_append_text(choices, ServerShort(profiles[i].DisplayName, 45));
                        if (profiles[i].Id == ready.ProfileId) selected = i + 1;
                    }
                    gtk_combo_box_set_active(choices, selected);
                    var alternative = ready.CompatibleAlternative(mode);
                    string message = alternative is null ? "Choose a loadout for this game only." :
                        $"“{alternative.DisplayName}” matches the listed rules.";
                    if (ServerQuestion("Choose Loadout", Card(Text(message), choices), "Use for This Game",
                        () => selected = gtk_combo_box_get_active(choices)) == -3 && selected >= 0)
                        ready.UseLoadout(selected == 0 ? null : profiles[selected - 1].Id, mode);
                    break;
                case 3:
                    ready.Undo(mode);
                    break;
                case 4:
                    details = !details;
                    break;
            }
        }
    }

    // Shell actions are serialized. Read modal controls directly while their widgets are alive.
    private int ServerQuestion(string title, nint content, string accept, Action? accepted = null,
        Func<bool>? retry = null, List<(string Label, int Response)>? options = null)
    {
        nint dialog = gtk_dialog_new();
        try
        {
            gtk_window_set_transient_for(dialog, win);
            gtk_window_set_modal(dialog, true);
            gtk_window_set_title(dialog, title);
            gtk_container_add(gtk_dialog_get_content_area(dialog), content);
            gtk_dialog_add_button(dialog, "Cancel", -6);
            if (options is not null)
            {
                gtk_window_set_default_size(dialog, 650, 435);
                foreach (var option in options) gtk_dialog_add_button(dialog, option.Label, option.Response);
            }
            Widget(gtk_dialog_add_button(dialog, accept, -3), "primary");
            gtk_dialog_set_default_response(dialog, -6);
            gtk_widget_show_all(dialog);
            while (true)
            {
                int response = gtk_dialog_run(dialog);
                if (response != -3) return response;
                accepted?.Invoke();
                if (retry?.Invoke() != true) return response;
            }
        }
        finally { gtk_widget_destroy(dialog); }
    }
}
