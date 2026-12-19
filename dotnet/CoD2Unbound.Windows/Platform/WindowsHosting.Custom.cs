using CoD2Unbound.Core;

namespace CoD2Unbound.Windows.Platform;

internal sealed partial class WindowsHosting
{
    internal async Task<HostedContent> RefreshContentAsync(string id)
    {
        await using var lease = await WindowsGameSessionHost.OpenLeaseAsync(root, ".hosting-start.lock", default);
        if ((await session.SnapshotAsync()).TryGetValue(id, out var state) && IsActive(state))
            return state.Content ?? HostedContent.None;
        return await Task.Run(() => files.ReadContent(ServerFolder(id)));
    }

    internal Task<HostedFilesEdit> AddFilesAsync(HostedServer server, IReadOnlyList<string> sources, bool draft = false) =>
        EditFilesAsync(server, draft, (editor, current, home, content, running) => editor.Add(current, home, content, sources, running));

    internal Task<HostedFilesEdit> ReplaceFileAsync(HostedServer server, HostedReplacement replacement, bool draft = false) =>
        EditFilesAsync(server, draft, (editor, current, home, content, running) => editor.Replace(current, home, content, replacement, running));

    internal Task<HostedFilesEdit> RemoveFileAsync(HostedServer server, HostedFile file, bool draft = false) =>
        EditFilesAsync(server, draft, (editor, current, home, content, running) => editor.Remove(current, home, content, file, running));

    internal string? RunningCustomLine(HostedServer server) =>
        Running.TryGetValue(server.Id, out var state) && IsActive(state) && state.Content is { } content
            ? HostingCustom.RunningLine(ActiveSettings(server), content) : null;

    internal async Task DiscardDraftFilesAsync(string id, nint owner)
    {
        await writes.WaitAsync();
        try
        {
            await using var start = await WindowsGameSessionHost.OpenLeaseAsync(root, ".hosting-start.lock", default);
            await using var settings = await WindowsGameSessionHost.OpenLeaseAsync(root, ".hosted-servers.lock", default);
            if ((await session.SnapshotAsync()).TryGetValue(id, out var state) && IsActive(state) ||
                HostedServer.FindSaved(await ReadAsync(), id) is not null)
                return;
            string home = ServerFolder(id);
            if (!Directory.Exists(home))
                return;
            using var parent = new WindowsFiles.DirectoryHandles(Path.GetDirectoryName(home)!);
            using (new WindowsFiles.DirectoryHandles(home)) { }
            WindowsRecycleBin.Recycle(home, owner);
        }
        finally { writes.Release(); }
    }

    private async Task<HostedFilesEdit> EditFilesAsync(HostedServer server, bool draft,
        Func<HostedContentEditor, HostedServer, string, HostedContent, bool, HostedFilesEdit> edit)
    {
        await writes.WaitAsync();
        try
        {
            await using var start = await WindowsGameSessionHost.OpenLeaseAsync(root, ".hosting-start.lock", default);
            await using var settings = await WindowsGameSessionHost.OpenLeaseAsync(root, ".hosted-servers.lock", default);
            var saved = await ReadAsync();
            var previous = HostedServer.FindSaved(saved, server.Id);
            var current = previous ?? (draft ? server : null);
            if (current is null)
                return new(server, HostedContent.None);
            bool active = (await session.SnapshotAsync()).TryGetValue(current.Id, out var running) && IsActive(running);
            string home = ServerFolder(current.Id);
            var result = await Task.Run(() =>
            {
                var content = active ? running!.Content ?? HostedContent.None : files.ReadContent(home);
                return edit(new(files.ContentStore), current, home, content, active);
            });
            if (previous is not null && result.Server != previous)
            {
                try { await folder.WriteAsync(ServersFile, HostedServerJson.Write(saved.Replace(previous, result.Server)), default); }
                catch (Exception error) when (error is IOException or UnauthorizedAccessException)
                {
                    return result with { Notice = $"Couldn’t save your servers. {error.Message}" };
                }
            }
            return result;
        }
        finally { writes.Release(); }
    }
}
