using System.Globalization;
using CoD2Unbound.Core;

namespace CoD2Unbound.Linux;

internal sealed partial class Window
{
    LinuxHostedDashboard dashboard => launcher.Hosting.Dashboard;
    LinuxHostingProfiles? hostingProfiles;
    HostedServer hosted = null!; // Published with hostingProfiles once the store opens.
    HostedContent hostingContent = HostedContent.None;
    string hostingPort = "";
    bool hostingDraft, hostingDirty, hostingLoadFailed, hostingContentFailed, hostingEditing, hostingRotation;
    bool hostingFilesOpen, hostingExport, hostingMatchExport, hostingExportFailed;
    string? hostingExportPath;

    string HostingFolder => Path.Join(launcher.Hosting.Root, "servers", hosted.Id);
    HostedContentPresentation HostingPresentation => new(hosted, hostingContent);
    static bool HostingActive(LinuxHostedView view) =>
        view.State.Phase is HostedPhase.Starting or HostedPhase.Running or HostedPhase.Stopping;
    bool HostingDashboardVisible => hostingProfiles is not null && !hostingEditing && !hostingDraft &&
        HostingActive(dashboard.View(hosted));

    async Task PollHosting()
    {
        var session = launcher.Hosting.Session;
        long poll = dashboard.BeginPoll();
        await session.PollAsync();
        var snapshot = await session.SnapshotAsync();
        if (!dashboard.Observe(poll, snapshot)) return;
        foreach (var id in hostingRuns.Keys.ToArray())
            if (!snapshot.TryGetValue(id, out var state) ||
                state.Phase is not (HostedPhase.Starting or HostedPhase.Running or HostedPhase.Stopping))
                ForgetHostedRun(id);
        if (hostingLogRun is not null && HostingDashboardVisible && dashboard.View(hosted).Run == hostingLogRun)
            hostingLog = await Task.Run(() => HostedLogTail(HostingFolder));
    }

    async Task SelectHostedAsync(LinuxHostingProfiles profiles, HostedServer? selected)
    {
        hosted = selected ?? profiles.NewDraft(app.Settings.Engine);
        if (selected is not null) profiles.Select(selected.Id);
        hostingPort = hosted.Port.ToString(CultureInfo.InvariantCulture);
        hostingDraft = selected is null;
        hostingDirty = hostingEditing = hostingRotation = hostingFilesOpen = hostingExport = hostingExportFailed = false;
        hostingMatchExport = true;
        hostingExportPath = null;
        hostingMap = null;
        hostingAddresses = null;
        hostingLogRun = null;
        hostingLog = "";
        await ReadHostedContentAsync();
    }

    async Task LoadHosting()
    {
        // Never substitute an empty list after a failed read.
        hostingLoadFailed = true;
        var profiles = new LinuxHostingProfiles(launcher.Hosting);
        await profiles.ReloadAsync();
        await PollHosting();
        await SelectHostedAsync(profiles, profiles.Selected);
        hostingProfiles = profiles;
        hostingLoadFailed = false;
    }

    Task<bool> LeaveHostingAsync() => hostingDirty
        ? AskAsync("Discard changes?", "The changes to this server haven’t been saved.", "Discard")
        : Task.FromResult(true);

    void EditHosted(HostedServer edited)
    {
        hosted = edited;
        hostingDirty = true;
        hostingExportFailed = false;
        hostingExportPath = null;
    }

    Task ChangeHosted(HostedServer edited)
    {
        EditHosted(edited);
        return Task.CompletedTask;
    }

    ValueTask<FileStream> HostingLeaseAsync() =>
        LinuxGameSession.OpenLeaseAsync(launcher.Hosting.Root, ".hosting-start.lock", default);

    HostedServer? ReadHostingForm()
    {
        if (!int.TryParse(hostingPort, NumberStyles.None, CultureInfo.InvariantCulture, out int port) ||
            port is < 1025 or > 65535)
        {
            Notice("Choose a UDP port from 1025 to 65535.");
            return null;
        }
        if (HostingConfig.Safe(hosted.Name, 64).Length == 0)
        {
            Notice("Enter a server name.");
            return null;
        }
        if (HostingConfig.Password(hosted.JoinPassword) != hosted.JoinPassword ||
            HostingConfig.Password(hosted.AdminPassword) != hosted.AdminPassword)
        {
            Notice("Use up to 32 password characters with no spaces, quotes or semicolons.");
            return null;
        }
        return hosted with { Port = port };
    }

    async Task<bool> SaveHostedAsync(LinuxHostingProfiles profiles, bool start)
    {
        if (ReadHostingForm() is not { } server) return false;
        var service = launcher.Hosting;
        if (start && service.LoopbackOnly && server.Reach == HostedReach.Listed)
        {
            Notice("A public server can’t start in local-only mode.");
            return false;
        }
        if (start && server.Reach == HostedReach.Listed &&
            !await AskAsync("Start a public server?", $"This server will announce itself on the public server list. Players can connect if your network allows UDP port {server.Port}.", "Start Server"))
            return false;

        await using var lease = await HostingLeaseAsync();
        if (start)
        {
            await ReadHostedContentAsync();
            if (hostingContentFailed || HostingActive(dashboard.View(server))) return false;
            var content = new HostedContentPresentation(server, hostingContent);
            if (content.MissingMod is { } missing) { Notice(missing); return false; }
            if (server.Rules == HostedRules.Public && !content.GameTypes.Any(type => type.Id == server.GameType) ||
                server.Rules == HostedRules.Zpam && !HostingCatalog.MatchModes.Any(mode => mode.Id == server.MatchMode))
            {
                Notice("Choose a game type or match mode for the selected rules.");
                return false;
            }
            if (server.AllowDownload && content.ShowsDownloadAddress && content.DownloadAddress.Problem is { } problem)
            {
                Notice(problem);
                return false;
            }
            if (!HostingConfig.Maps(server, hostingContent).SequenceEqual(server.Maps))
            {
                Notice("Review the map rotation. Some maps are missing or unavailable with the selected mod.");
                hostingRotation = true;
                return false;
            }
        }
        var saved = hostingDraft ? await profiles.CreateAsync(server) : await profiles.UpdateAsync(server);
        hosted = saved;
        hostingDraft = hostingDirty = hostingEditing = hostingExport = false;
        if (!start)
        {
            Notice("Server settings saved.");
            return true;
        }

        var binary = app.Processes.Binaries.FirstOrDefault(b => b.Edition == saved.Engine && b.Role == EngineRole.Dedicated);
        var state = await service.Session.StartAsync(saved, binary, app.Setup.DataPath, service.Root);
        dashboard.Started(saved, state);
        if (HostingActive(dashboard.View(saved)))
        {
            RememberHostedRun(saved);
            await PollHosting();
        }
        return true;
    }

    nint HostingPage(nint scopes)
    {
        if (hostingProfiles is not { } profiles)
        {
            if (hostingLoadFailed)
                return Stack(scopes, Card(Text("Couldn’t open your saved servers.", "warning"), Button("Try Again", LoadHosting)));
            Queue(LoadHosting, clear: false);
            return Stack(scopes, Card(Row(Icon("loader-circle"), Text("Opening saved servers…", "muted"))));
        }

        var create = Button("New Server", async () =>
        {
            if (await LeaveHostingAsync()) await SelectHostedAsync(profiles, null);
        });
        var export = Button(hostingDraft ? "Write a server.cfg…" : "Export Server…", () =>
        {
            hostingExport = !hostingExport;
            hostingMatchExport = true;
            return Task.CompletedTask;
        }, hostingExport ? "selected" : "quiet", !hostingContentFailed, "share-2");
        var toolbar = Adaptive(scopes, Grow(Row(Space(), export, create)), 780, 6);
        var rail = new List<nint> { Text("Your servers", "muted") };
        if (hostingDraft)
            rail.Add(Widget(Row(Icon("plus"), Box(true, 2, Text("New server", "name"),
                Text("Not saved yet", "muted"))), "draft"));
        foreach (var server in profiles.Servers)
        {
            var state = dashboard.View(server);
            string edition = state.Engine == GameEdition.Original ? "Original 1.3" : "CoD2x";
            var name = SingleLine(state.Name, "name");
            Gtk.gtk_label_set_max_width_chars(name, 16);
            var icon = HostingActive(state) ? Widget(Icon("server"), "success") : Icon("server");
            rail.Add(Tile(state.Name, Row(icon, Grow(Box(true, 2, name,
                Text($"{state.State.Phase} · {edition}", "muted")))), async () =>
            {
                if (!await LeaveHostingAsync()) return;
                await PollHosting();
                await SelectHostedAsync(profiles, server);
            }, !hostingDraft && hosted.Id == server.Id ? "selected" : "quiet"));
        }
        rail.Add(Button("Reload Servers", async () =>
        {
            if (!await LeaveHostingAsync()) return;
            await PollHosting();
            await profiles.ReloadAsync();
            await SelectHostedAsync(profiles, profiles.Selected);
        }, "quiet", icon: "refresh-cw"));

        var body = new List<nint>();
        var view = dashboard.View(hosted);
        if (HostingDashboardVisible)
            body.Add(HostingDashboard(profiles, view));
        else
        {
            if (HostingActive(view))
                body.Add(Row(Text("Saved changes apply to the next start.", "muted"), Space(),
                    Button("Back to Server", async () =>
                    {
                        if (await LeaveHostingAsync()) await SelectHostedAsync(profiles, profiles.Selected);
                    })));
            if (!hostingDirty && view.State.Problem is { } error) body.Add(Text(error, "warning"));
            if (!hostingDirty && view.State is { Phase: HostedPhase.PortBusy } busy)
            {
                body.Add(Text($"UDP port {hosted.Port} is in use.", "warning"));
                if (busy.NextPort is { } next)
                    body.Add(Row(Button($"Use {next} and Start", async () =>
                    {
                        hostingPort = next.ToString(CultureInfo.InvariantCulture);
                        EditHosted(hosted with { Port = next });
                        await SaveHostedAsync(profiles, true);
                    })));
            }
            body.Add(HostingForm(profiles, HostingActive(view)));
            if (hostingRotation) body.Add(HostingRotation());
            if (hostingFilesOpen) body.Add(HostingFiles(profiles, HostingActive(view)));
        }
        if (hostingContentFailed)
            body.Add(Row(Text("Couldn’t read this server’s custom files.", "warning"), Space(),
                Button("Try Again", ReadHostedContentAsync)));
        var actions = new List<nint>();
        if (!hostingDraft)
        {
            actions.Add(Button("Server Folder", () => ShowHostedFolderAsync(HostingFolder), "quiet"));
            actions.Add(Button("Logs", () => ShowHostedFolderAsync(Path.Join(HostingFolder, "logs")), "quiet"));
            if (!HostingActive(view))
            {
                actions.Add(Space());
                actions.Add(Button("Delete Server", () => RunHostedActionAsync(ShellCommand.DeleteHostedServer), "danger"));
            }
        }
        if (actions.Count > 0) body.Add(Row([.. actions]));
        if (hostingExport && (hostingDraft ? hosted : profiles.Selected) is { } source)
            body.Add(HostingExport(source));
        if (hostingExportPath is { } path)
            body.Add(Row(Text("Exported " + Path.GetFileName(path), "success"), Space(),
                Button("Show Export", () => dialogs.ShowFolderAsync(path))));
        return Stack(toolbar, WithSectionRail("Your servers", rail, Stack([.. body])));
    }

    async Task ShowHostedFolderAsync(string folder)
    {
        if (LinuxGameFiles.IsDirectory(folder)) await dialogs.ShowFolderAsync(folder);
        else Notice("This folder is created when the server starts.");
    }

    bool CanRunHostedAction(ShellCommand command)
    {
        if (launcher.Desktop.Page != LinuxPage.Servers || launcher.Servers.Scope != ServerScope.Hosting ||
            hostingProfiles is null || !hostingDraft && hostingProfiles.Selected?.Id != hosted.Id) return false;
        return command switch
        {
            ShellCommand.ContextMenu => true,
            ShellCommand.RevealHostedServer => !hostingDraft,
            ShellCommand.DeleteHostedServer => !hostingDraft && !HostingActive(dashboard.View(hosted)),
            ShellCommand.RevealHostedExport => hostingExportPath is not null,
            ShellCommand.ExportHostedServer => !hostingContentFailed,
            ShellCommand.RetryHostedExport => hostingExportFailed && !hostingContentFailed,
            _ => false
        };
    }

    nint HostedActionsMenu()
    {
        List<nint> options = [Row(Text(QuakeColors.Plain(hosted.Name), "heading"), Space(),
            Button("Cancel", () => { hostedMenu = false; return Task.CompletedTask; }))];
        foreach (var target in LinuxJump.HostingActions(CanRunHostedAction))
        {
            var command = Enum.Parse<ShellCommand>(target.Id);
            options.Add(Row(Button(target.Title, () => Execute(command)), Space(), Text(target.Keys, "code")));
        }
        return Card([.. options]);
    }

    async Task RunHostedActionAsync(ShellCommand action)
    {
        if (!CanRunHostedAction(action) || hostingProfiles is not { } profiles) return;
        switch (action)
        {
            case ShellCommand.ExportHostedServer:
            case ShellCommand.RetryHostedExport:
                // Retry always returns to review, including the choice about passwords.
                hostingExport = true;
                if (action == ShellCommand.ExportHostedServer) hostingMatchExport = true;
                break;
            case ShellCommand.RevealHostedServer:
                await ShowHostedFolderAsync(HostingFolder);
                break;
            case ShellCommand.RevealHostedExport:
                if (hostingExportPath is { } path) await dialogs.ShowFolderAsync(path);
                break;
            case ShellCommand.DeleteHostedServer:
            {
                if (!await AskAsync("Delete server?", "The saved profile and any edits will be removed. Its files and logs will stay on this computer.", "Delete Server")) return;
                await using var lease = await HostingLeaseAsync();
                await profiles.DeleteAsync(hosted.Id);
                await SelectHostedAsync(profiles, profiles.Selected);
                break;
            }
        }
    }
}
