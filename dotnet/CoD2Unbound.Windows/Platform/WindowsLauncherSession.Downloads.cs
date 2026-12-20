using CoD2Unbound.Core;

namespace CoD2Unbound.Windows.Platform;

internal sealed partial class WindowsLauncherSession
{
    private readonly ServerDownloads serverDownloads = new(path => new WindowsFiles.DirectoryHandles(path));

    internal Task<ServerDownloadsReview> ReviewServerDownloadsAsync()
    {
        string data = Setup.DataPath;
        bool running = ClientIsRunning;
        return Task.Run(() => serverDownloads.Review(HomePath, data, running));
    }

    internal Task<ServerDownloadsRemoval> RemoveServerDownloadAsync(ServerDownloadsReview review, ServerDownloadItem item, nint owner) =>
        RemoveServerDownloadsAsync(review, [item], owner);

    internal Task<ServerDownloadsRemoval> RemoveAllServerDownloadsAsync(ServerDownloadsReview review, nint owner) =>
        RemoveServerDownloadsAsync(review, review.Items, owner);

    private async Task<ServerDownloadsRemoval> RemoveServerDownloadsAsync(ServerDownloadsReview review,
        IEnumerable<ServerDownloadItem> selected, nint owner)
    {
        await using var launch = await WindowsGameSessionHost.OpenLeaseAsync(HomePath, ".launcher-start.lock", default);
        return serverDownloads.Remove(review, selected, HomePath, Setup.DataPath, () => ClientIsRunning,
            path => WindowsRecycleBin.Recycle(path, owner, singleFile: true));
    }
}
