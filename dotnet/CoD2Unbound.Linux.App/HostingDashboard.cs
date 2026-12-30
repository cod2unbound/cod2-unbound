using System.Net.NetworkInformation;
using System.Text;
using CoD2Unbound.Core;

namespace CoD2Unbound.Linux;

internal sealed partial class Window
{
    // A saved edit can change the next run's port, mod and edition while the
    // old one is still playing. Keep only the display details for this run.
    sealed record HostingRun(object Identity, HostedServer Settings, bool HasAdmin, string? Custom);
    readonly Dictionary<string, HostingRun> hostingRuns = new(StringComparer.OrdinalIgnoreCase);
    (object Run, HostedJoinAddresses Value)? hostingAddresses;
    object? hostingLogRun;
    string hostingLog = "";

    void RememberHostedRun(HostedServer saved)
    {
        var view = dashboard.View(saved);
        var summary = HostingCustom.RunningLine(saved, view.State.Content ?? HostedContent.None);
        var display = saved with { AdminPassword = "", JoinPassword = "", DownloadAddress = "" };
        ForgetHostedRun(saved.Id);
        if (!launcher.Hosting.LoopbackOnly)
        {
            hostingPublicList ??= new(launcher.Servers.Query, TimeProvider.System);
            hostingPublicList.Started(display);
        }
        hostingRuns[saved.Id] = new(view.Run, display, saved.AdminPassword.Length != 0, summary);
    }

    nint HostingDashboard(LinuxHostingProfiles profiles, LinuxHostedView view)
    {
        var board = view.Dashboard;
        if (!hostingRuns.TryGetValue(view.Id, out var run) || run.Identity != view.Run)
        {
            // Home may have restarted this profile after an update.
            RememberHostedRun(hosted);
            run = hostingRuns[view.Id];
        }
        var settings = run.Settings;
        bool admin = run.HasAdmin && view.CanAdvance;
        var reach = launcher.Hosting.LoopbackOnly ? "This computer" :
            settings.Reach == HostedReach.Listed ? "The Internet" : "My network";
        var edition = view.Engine == GameEdition.Original ? "Original 1.3" : "CoD2x";
        static nint Stat(string value, string caption) =>
            Grow(Widget(Box(true, 4, SingleLine(value, "heading"), Text(caption, "muted")), "stat"));
        var summary = Row(Stat(board.PlayerCount, "Players"),
            Grow(Widget(Row(Scene(view.State.Status?.Map ?? "", 64),
                Grow(Box(true, 4, SingleLine(board.Map, "heading"), Text(board.GameType, "muted")))), "stat")),
            Stat(edition, settings.Rules == HostedRules.Zpam ? "Competitive · zPAM" : "Public rules"),
            Stat(settings.Port.ToString(System.Globalization.CultureInfo.InvariantCulture), "UDP port"));
        var header = Box(true, 6, Row(Grow(SingleLine(view.Name, "heading")),
            Text(view.PhaseText, view.CanJoin ? "success" : "muted")),
            Row(Button("Refresh", PollHosting), Button("Next Map", async () =>
            {
                await PollHosting();
                var now = dashboard.View(hosted);
                if (!now.CanAdvance || now.Run != view.Run || !await launcher.Hosting.Session.NextMapAsync(now.Id))
                    Notice("The server couldn’t change maps.");
                await PollHosting();
            }, enabled: admin), Button(board.IsFull ? "Full" : "Join", async () =>
            {
                await PollHosting();
                var now = dashboard.View(hosted);
                if (now.Run == view.Run && now.CanJoin && !launcher.Game.Quitting)
                    await ReviewServerAsync(new(now.Address, null), UsageJoin.List, now.Engine, localRun: now);
                else Notice("The server changed. Check its status and try again.");
            }, "primary", view.CanJoin && !launcher.Game.Quitting),
                Space(), Button("Edit Settings", async () =>
                {
                    await SelectHostedAsync(profiles, profiles.Selected);
                    hostingEditing = true;
                }), Button("Stop Server", () => StopHostedAsync(view), "danger", view.CanStop)));
        List<nint> info = [Text("How to join", "heading"), Text(reach, "muted"), Text(view.Address, "code")];
        if (run.Custom is { } custom) info.Add(Text(custom, "muted"));
        if (!run.HasAdmin) info.Add(Text("Set an admin password for the next start to enable server controls.", "muted"));
        info.Add(Separator());
        info.Add(Row(Button("Copy Local Address", () => ServerCopyAsync(view.Address), "quiet"),
            Button(hostingAddresses?.Run == view.Run ? "Hide Network Addresses" : "Network Addresses", () =>
            {
                if (launcher.Hosting.LoopbackOnly || hostingAddresses?.Run == view.Run)
                {
                    hostingAddresses = null;
                    return Task.CompletedTask;
                }
                var addresses = NetworkInterface.GetAllNetworkInterfaces()
                    .Where(network => network.OperationalStatus == OperationalStatus.Up)
                    .SelectMany(network => network.GetIPProperties().UnicastAddresses)
                    .Select(item => item.Address.ToString());
                hostingAddresses = (view.Run, HostedJoinAddresses.From(settings, addresses, launcher.Hosting.LoopbackOnly));
                return Task.CompletedTask;
            }, "quiet", !launcher.Hosting.LoopbackOnly)));
        string? local = null;
        if (!launcher.Hosting.LoopbackOnly && view.State.Phase == HostedPhase.Running)
        {
            info.Add(Text("A join code is a short form of the server address. Anyone with the code can read the address. It contains no password.", "muted"));
            if (hostingAddresses is { } shown && shown.Run == view.Run && shown.Value.ThisPc == view.Address)
            {
                info.Add(Text("On your network", "heading"));
                if (shown.Value.Network.IsEmpty) info.Add(Text("No local network address is available.", "muted"));
                local = shown.Value.Network.FirstOrDefault();
                foreach (string endpoint in shown.Value.Network)
                    info.Add(HostingAddress(endpoint, view.Engine));
                if (!shown.Value.InLocalList)
                    info.Add(Text("Use a direct address or join code. This port is outside the game’s local search range.", "muted"));
            }
            HostingListing(info, profiles, view, settings, local);
        }
        var players = new List<nint> { Text("Players", "heading") };
        if (view.State.Status is not null && board.Players.IsEmpty)
            players.Add(Text("No players connected.", "muted"));
        foreach (var player in board.Players)
            players.Add(Row(Text(QuakeColors.Plain(player.Name)), Space(), Text($"Score {player.Score}  ·  {player.Ping} ms", "muted"),
                Button("Kick…", () => KickHostedAsync(view, settings, player), "danger", admin)));
        var log = Card(Row(Text("Server log", "heading"), Space(),
            Button(hostingLogRun == view.Run ? "Hide Log" : "Show Log", () =>
            {
                hostingLogRun = hostingLogRun == view.Run ? null : view.Run;
                return PollHosting();
            }, "quiet", icon: "square-terminal")),
            hostingLogRun == view.Run
                ? Text(hostingLog.Length > 0 ? hostingLog : "Waiting for the server log…", "code")
                : Text("Show recent messages from this server.", "muted"));
        var panels = Adaptive(Grow(Stack(Card([.. info]), Card([.. players]))), Grow(log), 930, 12);
        return Stack(header, summary, panels);
    }

    Task CopyHostedLink(string endpoint, GameEdition engine)
    {
        nint clipboard = gtk_clipboard_get(gdk_atom_intern("CLIPBOARD", 0));
        if (clipboard == 0 || ServerAddress.JoinLink(endpoint, engine) is not { } link)
            Notice("Couldn’t copy the join link.");
        else
        {
            gtk_clipboard_set_text(clipboard, link, -1);
            Notice("Join link copied without a password.");
        }
        return Task.CompletedTask;
    }

    async Task KickHostedAsync(LinuxHostedView shown, HostedServer running, HostedStatusPlayer player)
    {
        if (!await AskAsync($"Kick {QuakeColors.Plain(player.Name)}?", $"This player {HostedKick.JoinAgain(running)}.", "Kick")) return;
        await PollHosting();
        var now = dashboard.View(hosted);
        if (now.Run != shown.Run || !now.CanAdvance ||
            !now.Dashboard.Players.Select(p => (p.Id, p.Name)).SequenceEqual(shown.Dashboard.Players.Select(p => (p.Id, p.Name))))
        {
            Notice(HostedKick.Notice(HostedKickOutcome.Changed)!);
            return;
        }
        var result = await launcher.Hosting.Session.KickAsync(shown.Id, player);
        if (HostedKick.Notice(result) is { } message) Notice(message);
        await PollHosting();
    }

    async Task StopHostedAsync(LinuxHostedView shown)
    {
        await PollHosting();
        var prompt = dashboard.View(hosted);
        if (!prompt.CanStop || prompt.Run != shown.Run) return;
        if (!await AskAsync("Stop server?", prompt.StopMessage, "Stop Server")) return;
        await PollHosting();
        if (!dashboard.ConfirmsStop(prompt))
        {
            Notice("The server or player count changed. Check it before stopping.");
            return;
        }
        dashboard.Stopping(prompt.Id);
        await launcher.Hosting.Session.StopAsync(prompt.Id);
        await PollHosting();
        await ReadHostedContentAsync();
    }

    // Only the launcher's filtered output, never the game's raw log or server.cfg.
    static string HostedLogTail(string folder)
    {
        try
        {
            using var parent = LinuxGameFiles.OpenDirectory(folder, "logs");
            var directory = LinuxGameFiles.Descriptor(parent);
            string? last = Directory.EnumerateFiles(directory, "engine-*.log")
                .Select(path => Path.GetFileName(path))
                .Where(LinuxLaunchFiles.IsLogName)
                .Max(StringComparer.Ordinal);
            if (last is null) return "";
            using var file = LinuxGameFiles.Open(parent, last);
            long end = file.Length;
            int count = (int)Math.Min(end, 8192);
            long start = end - count;
            file.Position = start;
            byte[] data = new byte[count];
            file.ReadExactly(data);
            string text = Encoding.UTF8.GetString(data);
            return string.Join('\n', text.Split('\n').Skip(start == 0 ? 0 : 1)
                .Where(line => line.Length != 0).TakeLast(12)
                .Select(line => ServerShort(GameSessionLog.Filter(line, [], folder), 144)));
        }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException)
        {
            return "Couldn’t open the server log.";
        }
    }
}
