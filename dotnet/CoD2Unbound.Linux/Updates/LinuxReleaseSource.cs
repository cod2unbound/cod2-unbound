using System.Collections.Immutable;
using CoD2Unbound.Core;

namespace CoD2Unbound.Linux;

// The distributor supplies the instructions and exact filename rule. Without a project asset,
// updates are handled by the distributor and neither manual nor automatic checks contact a feed.
internal sealed record LinuxUpdatePolicy(string Instructions, Func<string, string>? AssetName = null)
{
    internal string FileName(string version)
    {
        if (AssetName is null || !UpdateNotification.IsVersion(version))
            return "";
        string name = AssetName(version);
        return name.Length is > 0 and <= 255 && char.IsAsciiLetterOrDigit(name[0]) &&
            name.All(c => char.IsAsciiLetterOrDigit(c) || c is '-' or '_' or '.') &&
            !name.Contains("..", StringComparison.Ordinal) && name != WindowsReleaseAssets.ChecksumsName ? name : "";
    }

    internal ReleaseOffer? Select(string version, IEnumerable<ReleaseAsset> assets)
    {
        string name = FileName(version);
        if (name.Length == 0 || ReleasePackage.Offer(version, name, assets) is not { } offer)
            return null;
        var sums = assets.Single(item => item.Name == WindowsReleaseAssets.ChecksumsName);
        if (sums.Size is < 1 or > WindowsReleaseAssets.ChecksumsLimit ||
            !Matches(offer.Archive) || !Matches(sums))
            return null;

        return offer with { ChecksumsSize = sums.Size };

        bool Matches(ReleaseAsset asset) =>
            asset.Url.OriginalString == $"{WindowsReleaseAssets.ReleasesPage}/download/v{version}/{asset.Name}" ||
            asset.Url.OriginalString == $"https://cod2unbound.com/releases/v{version}/{asset.Name}";
    }
}

internal sealed class LinuxReleaseSource(LinuxUpdatePolicy policy, ReleaseDownload? injected) : ILauncherReleaseSource
{
    private static readonly Lazy<ReleaseDownload> Project = new(() => new(ReleaseDownload.CreateClient()));
    private ReleaseDownload Download => policy.AssetName is null
        ? throw new IOException("This installation receives updates through its distributor.") : injected ?? Project.Value;

    public async ValueTask<ReleaseFeed> ReleasesAsync(TimeZoneInfo timeZone, CancellationToken cancellationToken)
    {
        var feed = await ReleaseNotes.FetchAsync(Download, timeZone, cancellationToken, policy.FileName).ConfigureAwait(false);
        return feed with
        {
            LatestUrl = feed.LatestVersion is { } version ? WindowsReleaseAssets.NotesPage(version) : null,
            LatestNotes = LinuxNotes(feed.LatestNotes),
            Details = [.. feed.Details.Select(item => item with { Notes = LinuxNotes(item.Notes) })]
        };
    }

    public ValueTask<ImmutableArray<byte>?> NewsAsync(CancellationToken cancellationToken) =>
        NewsFeed.FetchAsync(Download, cancellationToken);

    private static ImmutableArray<ReleaseNoteItem> LinuxNotes(ImmutableArray<ReleaseNoteItem> notes) =>
        [.. notes.Where(item => item.Tag is not ("On Mac" or "On Windows"))];
}
