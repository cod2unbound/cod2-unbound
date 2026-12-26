using CoD2Unbound.Core;

namespace CoD2Unbound.Linux;

internal sealed partial class Window
{
    LinuxServerDownloads? downloads;
    ServerDownloadsReview? downloadReview;
    int downloadPage;
    bool showTrash;

    async Task ReadDownloadsAsync()
    {
        downloads ??= new LinuxServerDownloads(app);
        downloadReview = await downloads.ReviewAsync();
    }

    async Task MoveDownloadsAsync(ServerDownloadsReview review, ServerDownloadItem? file)
    {
        if (!review.CanRemove || launcher.Game.Running) return;
        var chosen = file == null ? review.Items : [file];
        string title = file == null ? $"Move all {chosen.Length} listed files to Trash?" : $"Move {file.Id} to Trash?";
        string size = HostingCustom.Size(chosen.Sum(item => item.Bytes));
        if (!await AskAsync(title, $"{size}. You can restore these files from Server Downloads. A server may download them again if it needs them.", "Move to Trash")) return;
        var result = await downloads!.RemoveAsync(review, chosen);
        downloadReview = result.Review;
        if (result.Notice != null) Notice(result.Notice);
    }

    nint DownloadPanel(ServerDownloadsReview review)
    {
        var bin = downloads!.Trash;
        var items = showTrash ? bin : review.Items;
        const int pageSize = 10;
        int pages = Math.Max(1, (items.Length + pageSize - 1) / pageSize);
        downloadPage = Math.Clamp(downloadPage, 0, pages - 1);
        bool busy = launcher.Game.Running || review.GameRunning;
        Task Switch(bool trash) { showTrash = trash; downloadPage = 0; return ReadDownloadsAsync(); }
        var body = new List<nint>
        {
            Row(Text("Server downloads", "heading"), Space(),
                Button("Refresh", ReadDownloadsAsync),
                Button("Done", () => { downloadReview = null; return Task.CompletedTask; }, "primary")),
            Row(Button("Downloads", () => Switch(false), !showTrash ? "selected" : "quiet"),
                Button("Trash", () => Switch(true), showTrash ? "selected" : "quiet"), Space(),
                Text($"{HostingCustom.FileCount(items.Length)}  ·  {HostingCustom.Size(items.Sum(item => item.Bytes))}", "muted"))
        };
        if (busy) body.Add(Text("Close the game and refresh to move or restore files.", "warning"));
        if (items.IsEmpty) body.Add(Card(Text(showTrash ? "Trash is empty." : review.Summary, "muted")));
        foreach (var file in items.Skip(downloadPage * pageSize).Take(pageSize))
        {
            var action = showTrash ? Button("Restore", async () =>
            {
                try { await downloads.RestoreAsync(file); }
                catch (IOException) { Notice("Couldn’t restore this file. Check the original folder and refresh."); }
                await ReadDownloadsAsync();
            }, enabled: !busy) : Button("Move to Trash", () => MoveDownloadsAsync(review, file), enabled: !busy);
            body.Add(Card(Row(Text(file.Id, "code"), Space(), Text(file.Size), Text(file.Downloaded, "muted"), action)));
        }
        if (pages > 1)
            body.Add(Row(Button("Previous", () => { --downloadPage; return Task.CompletedTask; }, enabled: downloadPage > 0),
                Space(), Text($"Page {downloadPage + 1} of {pages}"), Space(),
                Button("Next", () => { ++downloadPage; return Task.CompletedTask; }, enabled: downloadPage + 1 < pages)));
        if (!showTrash && !items.IsEmpty)
            body.Add(Row(Text("Only files recorded as server downloads are listed.", "muted"), Space(),
                Button("Move All to Trash", () => MoveDownloadsAsync(review, null), "danger", !busy)));
        return Stack([.. body]);
    }
}
