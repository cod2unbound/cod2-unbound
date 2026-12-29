using CoD2Unbound.Core;

namespace CoD2Unbound.Linux;

internal sealed record LinuxGameFilesStatus(string? Status, string Detail, string? Warning = null,
    string? Repair = null, double? Fraction = null, string? Attention = null)
{
    // Full verifies the contents of the archives present. Also apply the launcher's
    // missing-file rules to that same snapshot, without reopening files on the UI thread.
    private sealed class Snapshot(GameFilesResult result) : IGameFiles
    {
        public bool IsRegularFile(string root, string relativePath) => root == result.Folder &&
            result.Files.Any(file => file.Name.Equals(relativePath, StringComparison.OrdinalIgnoreCase));
    }

    internal static LinuxGameFilesStatus Read(GameFilesChecker check)
    {
        if (check.IsChecking)
        {
            double fraction = check.Progress is { Total: > 0 } step
                ? Math.Clamp((double)step.Done / step.Total, 0, 1) : 0;
            string detail = check.Progress is not null ? $"{(int)(fraction * 100)}%  ·  {check.Detail}" :
                check.GameRuns ? "Waits while the game runs." : "Reading game archives…";
            return new(null, detail, Fraction: fraction);
        }
        if (check.Stopped is not null) return new("Check stopped", check.Detail);
        if (check.Result is not { } result) return new(null, check.Detail);
        var files = new Snapshot(result);
        var missing = GameArchives.Gone(files, result.Folder);
        // Gone considers all sixteen absent to be a disconnected drive.
        if (missing.IsEmpty && !files.IsRegularFile(result.Folder, GameArchives.Required[0]))
            missing = GameArchives.Required;
        if (!missing.IsEmpty)
            return new($"{missing.Length} missing", GameFilesWords.Problem(new(missing, [], result.Files))!,
                result.Damaged.IsEmpty ? null : GameFilesWords.BannerTitle(result.Damaged),
                result.Damaged.IsEmpty ? null : GameFilesWords.BannerText(result.Damaged),
                Attention: "Game files are missing");
        return result.Damaged.IsEmpty
            ? new(GameFilesWords.Status(0), check.Detail)
            : new(GameFilesWords.Status(check.Damaged), check.Detail,
                GameFilesWords.BannerTitle(result.Damaged), GameFilesWords.BannerText(result.Damaged));
    }
}
