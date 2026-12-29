using CoD2Unbound.Core;

namespace CoD2Unbound.Linux;

internal sealed partial class Window
{
    async Task ReadHostedContentAsync()
    {
        hostingContent = HostedContent.None;
        hostingContentFailed = false;
        if (hostingDraft) return;
        try
        {
            var folder = HostingFolder;
            hostingContent = await Task.Run(() => launcher.Hosting.Files.ReadContent(folder));
        }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException)
        {
            hostingContentFailed = true;
        }
    }

    nint HostingFiles(LinuxHostingProfiles profiles, bool active)
    {
        var content = HostingPresentation;
        var body = new List<nint>
        {
            Row(Text("Custom files", "heading"), Space(),
                Button("Add Map File…", () => EditHostingFilesAsync(profiles, false), enabled: !active && !hostingContentFailed),
                Button("Add Mod Folder…", () => EditHostingFilesAsync(profiles, true), enabled: !active && !hostingContentFailed)),
            Text(active ? "Stop the server to change its files." :
                "Choose a map archive (.iwd) or a mod folder. The launcher copies it into this server’s own folder.", "muted")
        };
        foreach (var file in content.Files)
        {
            body.Add(Separator());
            body.Add(Row(Text(file.Badge, "eyebrow"), Text(file.DisplayName), Space(),
                Text(HostingCustom.Size(file.Bytes), "code"),
                Button("Remove File", () => EditHostingFilesAsync(profiles, false, file), "danger", !active)));
            body.Add(Text(file.Detail, "muted"));
        }
        if (!hostingContent.IsEmpty) body.Add(Text(content.Footer, "muted"));
        return Card([.. body]);
    }

    async Task EditHostingFilesAsync(LinuxHostingProfiles profiles, bool mod, HostedFile? remove = null)
    {
        string? path = null;
        if (remove is not null)
        {
            if (!await AskAsync($"Remove “{remove.Name}”?", "This removes the copy on this server and any unavailable maps from the rotation.", "Remove")) return;
        }
        else
        {
            path = mod ? await dialogs.PickFolderAsync("Choose a mod folder")
                : await dialogs.OpenFileAsync("Choose a map archive", [".iwd"]);
            if (path is null) return;
        }
        if (hostingDraft || hostingDirty)
        {
            if (!await AskAsync("Save server first?", "File changes apply to the saved server.", "Save Server") ||
                !await SaveHostedAsync(profiles, false)) return;
        }
        await using var lease = await HostingLeaseAsync();
        if (HostingActive(dashboard.View(hosted))) { Notice("Stop the server before changing its files."); return; }
        await ReadHostedContentAsync();
        if (hostingContentFailed) return;

        var folder = HostingFolder;
        var editor = new HostedContentEditor(launcher.Hosting.Files.ContentStore);
        HostedFilesEdit edit;
        if (remove is not null)
        {
            if (!hostingContent.Files.Any(file => file.Id == remove.Id && file.Name == remove.Name &&
                file.Bytes == remove.Bytes && file.Copied.SequenceEqual(remove.Copied)))
            {
                Notice("The server files changed. Check the list again.");
                return;
            }
            edit = await Task.Run(() => editor.Remove(hosted, folder, hostingContent, remove, running: false));
        }
        else
        {
            edit = await Task.Run(() => editor.Add(hosted, folder, hostingContent, [path!], running: false));
            if (edit.Replacement is { } replace)
            {
                if (!await AskAsync(replace.Title, replace.Message, "Replace")) return;
                edit = await Task.Run(() => editor.Replace(hosted, folder, hostingContent, replace, running: false));
            }
        }
        hostingContent = edit.Content;
        if (edit.Problem is { } problem) Notice($"{problem.Title}  {problem.Message}");
        else if (edit.Notice is { } notice) Notice(notice);
        else if (!LinuxHostingProfiles.Matches(edit.Server, hosted))
        {
            EditHosted(edit.Server);
            hosted = await profiles.UpdateAsync(hosted);
            hostingDirty = false;
        }
    }

    nint HostingExport(HostedServer source)
    {
        var body = new List<nint>
        {
            Text("Export for another computer", "heading"),
            Text(hostingDraft
                ? "Use the settings in this form. This won’t save a profile or start a server."
                : $"Use the saved settings for {QuakeColors.Plain(source.Name)}."),
            Text($"The folder includes {HostingConfig.ConfigName}, Linux and Windows start commands and a readme. Game files, maps and mods stay here."),
            Text("Leave passwords out to put CHANGE_ME in their place.", "muted")
        };
        if (source.Rules == HostedRules.Zpam)
            body.Add(Toggle("Include zPAM match settings", hostingMatchExport, value =>
            {
                hostingMatchExport = value;
                return Task.CompletedTask;
            }));
        body.Add(Row(Button("Export Without Passwords…", () => ExportHostedAsync(source, false), "primary"),
            Button("Include Passwords…", () => ExportHostedAsync(source, true))));
        return Card([.. body]);
    }

    async Task ExportHostedAsync(HostedServer source, bool passwords)
    {
        // A new server can be exported without saving. Text entries may have
        // changed since the panel opened, including the separately edited port.
        if (hostingDraft)
        {
            if (ReadHostingForm() is not { } draft) return;
            source = draft;
        }
        if (passwords && !await AskAsync("Include passwords?", "The exported configuration will contain the server passwords in plain text. Anyone with the file can read them.", "Include Passwords")) return;
        if (await dialogs.PickFolderAsync("Choose where to export the server") is not { } parent) return;
        hostingExportFailed = true;
        hostingExportPath = null;
        await using var lease = await HostingLeaseAsync();
        await ReadHostedContentAsync();
        if (hostingContentFailed) return;
        var service = launcher.Hosting;
        string? version = source.Rules == HostedRules.Zpam && hostingMatchExport
            ? service.Files.InstalledVersion(source.ZpamLine) : null;
        var template = await service.Files.ReadTemplateAsync(version, default);
        hostingExportPath = await service.Session.ExportAsync(source, parent, template, null,
            passwords, hostingMatchExport, content: hostingContent);
        hostingExportFailed = hostingExport = false;
    }
}
