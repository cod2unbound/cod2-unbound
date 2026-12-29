using System.Collections.Immutable;
using System.Globalization;
using System.Net;
using System.Text.Json;
using System.Text.Json.Serialization;
using System.Text.RegularExpressions;

namespace CoD2Unbound.Core;

public sealed record ReleaseDispatch(string Stamp, string Title, string Summary, string? Link, DateTimeOffset? Date, string? Version);
public sealed record ReleaseAsset(string Name, long Size, Uri Url);
public sealed record ReleaseNoteItem(string Tag, string Title, string Detail);
public sealed record ReleaseDetails(string Version, string? Link, ImmutableArray<ReleaseNoteItem> Notes);
public sealed record ReleaseFeed(ImmutableArray<ReleaseDispatch> Dispatches, string? LatestVersion,
    ImmutableArray<ReleaseAsset> LatestAssets, ImmutableArray<ReleaseNoteItem> LatestNotes, Uri? LatestUrl = null,
    bool ListedByGitHub = true)
{
    public ImmutableArray<ReleaseDetails> Details { get; init; } = [];
}

public static partial class ReleaseNotes
{
    public const int FeedLimit = 1_000_000;
    internal static readonly Uri MirrorUrl = new("https://cod2unbound.com/update/releases.json");
    private static readonly string[] ReleaseDates = ["yyyy-MM-dd'T'HH:mm:ss'Z'", "yyyy-MM-dd'T'HH:mm:sszzz"];
    private static readonly string[] Months = ["JAN", "FEB", "MAR", "APR", "MAY", "JUN", "JUL", "AUG", "SEP", "OCT", "NOV", "DEC"];

    public static async ValueTask<ReleaseFeed> FetchAsync(ReleaseDownload download, TimeZoneInfo timeZone,
        CancellationToken cancellationToken, Func<string, string>? fileName = null)
    {
        if (download.LoopbackOrigin is { } origin)
            return await ReadAsync(new Uri(origin, "releases"), listedByGitHub: false).ConfigureAwait(false);
        try { return await ReadAsync(WindowsReleaseAssets.Feed, listedByGitHub: true).ConfigureAwait(false); }
        catch (Exception error) when (error is JsonException or LauncherUpdateException ||
            ReleaseDownload.IsTransportFailure(error, cancellationToken))
        {
            cancellationToken.ThrowIfCancellationRequested();
            return await ReadAsync(MirrorUrl, listedByGitHub: false).ConfigureAwait(false);
        }

        async Task<ReleaseFeed> ReadAsync(Uri url, bool listedByGitHub)
        {
            var (status, bytes) = await download.ReadFeedAsync(url, FeedLimit, cancellationToken).ConfigureAwait(false);
            if (status != HttpStatusCode.OK)
                throw ReleaseDownload.Unavailable();
            return Parse(bytes.AsSpan(), timeZone: timeZone, fileName: fileName) with { ListedByGitHub = listedByGitHub };
        }
    }

    /// <summary>
    /// Reads the GitHub Releases format used by both sources. A release without the file <paramref name="fileName"/> gives
    /// for its version (Windows Setup by default) is omitted from news and update checks. <see cref="ReleaseFeed.Details"/> keeps every release's notes.
    /// </summary>
    public static ReleaseFeed Parse(ReadOnlySpan<byte> data, int limit = 3, TimeZoneInfo? timeZone = null,
        Func<string, string>? fileName = null)
    {
        ArgumentOutOfRangeException.ThrowIfNegative(limit);
        fileName ??= WindowsReleaseAssets.SetupName;
        if (data.Length > FeedLimit)
            throw new InvalidDataException("The release feed is too large.");

        var parsed = JsonSerializer.Deserialize(data, ReleaseJson.Default.ImmutableArrayGitHubRelease);
        if (parsed.IsDefault || parsed.Any(release => release is null || release.Assets?.Any(asset => asset is null) == true))
            throw new JsonException("Expected release and asset records.");
        foreach (var release in parsed)
            foreach (var asset in release.Assets ?? [])
                if (asset.Size is { } size)
                {
                    try { _ = GameSettingsJson.Integer(size); }
                    catch (Exception error) when (error is FormatException or InvalidOperationException)
                    { throw new JsonException("Expected an integer release asset size.", error); }
                }

        var listed = parsed.Take(50).Where(release => release.Draft != true).ToArray();
        var releases = listed.Where(release => release.Tag is { } tag && fileName(Version(tag)) is var name &&
            release.Assets?.Any(asset => asset.Name == name) == true).ToArray();
        var dispatches = ImmutableArray.CreateBuilder<ReleaseDispatch>();
        foreach (var release in releases.Take(limit))
        {
            string tag = Prefix(release.Tag ?? "", 32);
            string title = Prefix((release.Name ?? "").Trim(), 80);
            DateTimeOffset? date = DateTimeOffset.TryParseExact(release.Published, ReleaseDates,
                CultureInfo.InvariantCulture, DateTimeStyles.AssumeUniversal, out var published) ? published : null;
            string stamp = "NEW";
            if (date is { } value)
            {
                var day = TimeZoneInfo.ConvertTime(value, timeZone ?? TimeZoneInfo.Utc);
                stamp = FormattableString.Invariant($"{day.Day:00} {Months[day.Month - 1]}");
            }
            string? link = BrowserLink(release.HtmlUrl)?.OriginalString;
            dispatches.Add(new(stamp, title.Length == 0 ? $"CoD2 Unbound {Version(tag)}" : title, Summary(release.Body ?? ""), link,
                date, tag.Length == 0 ? null : Version(tag)));
        }

        var latest = releases.FirstOrDefault(release => release.Prerelease != true);
        var assets = ImmutableArray.CreateBuilder<ReleaseAsset>();
        foreach (var asset in (latest?.Assets ?? []).Take(64))
            if (asset.Name is { } name && asset.Size is { } size && asset.Url is { } link && Uri.TryCreate(link, UriKind.RelativeOrAbsolute, out var url))
                assets.Add(new(name, GameSettingsJson.Integer(size), url));

        return new(dispatches.ToImmutable(), latest?.Tag is { } latestTag ? Version(latestTag) : null,
            assets.ToImmutable(), Items(latest?.Body ?? ""), BrowserLink(latest?.HtmlUrl))
        {
            Details = [.. listed.Where(release => !string.IsNullOrWhiteSpace(release.Tag)).Select(release =>
                new ReleaseDetails(Version(release.Tag!), BrowserLink(release.HtmlUrl)?.AbsoluteUri, Items(release.Body ?? "")))]
        };
    }

    public static Uri? BrowserLink(string? link) => link is { Length: <= 256 } && Uri.TryCreate(link, UriKind.Absolute, out var url)
        && ReleasePackage.IsProjectLink(url) ? url : null;

    public static string Version(string tag) => Prefix(TrimHorizontal(tag).TrimStart('v', 'V'), 32);

    public static bool IsNewer(string candidate, string current) =>
        OrderedVersion(candidate) is { } offered && OrderedVersion(current) is { } installed &&
        (offered.Release > installed.Release || (offered.Release == installed.Release && offered.Commits > installed.Commits));

    internal static Version? ParseReleaseVersion(string value) =>
        System.Version.TryParse(value, out var version) &&
        version is { Revision: -1, Major: <= 65535, Minor: <= 65535, Build: >= 0 and <= 65535 } &&
        version.ToString(3) == value ? version : null;

    internal static (Version Release, int Commits)? OrderedVersion(string value)
    {
        int separator = value.IndexOf('+');
        if (separator < 0)
            return ParseReleaseVersion(value) is { } release ? (release, 0) : null;
        if (ParseReleaseVersion(value[..separator]) is not { } baseRelease)
            return null;
        string suffix = value[(separator + 1)..];
        if (suffix == "unknown")
            return (baseRelease, 0);
        var match = DevelopmentSuffix().Match(suffix);
        return match.Success && int.TryParse(match.Groups[1].ValueSpan, NumberStyles.None, CultureInfo.InvariantCulture, out int commits)
            ? (baseRelease, commits) : null;
    }

    [GeneratedRegex(@"\A([1-9][0-9]*)\.g[0-9a-f]{8,40}\z", RegexOptions.CultureInvariant)]
    internal static partial Regex DevelopmentSuffix();

    public static string Summary(string body, int length = 160)
    {
        ArgumentOutOfRangeException.ThrowIfNegative(length);
        var paragraph = new List<string>();
        foreach (string raw in Lines(body, 65_536))
        {
            string line = TrimHorizontal(raw);
            if (line.Length == 0 || line.StartsWith('#') || line.StartsWith('|') || line.StartsWith('>') || line.StartsWith('<') ||
                line.StartsWith("\x60\x60\x60", StringComparison.Ordinal))
            {
                if (paragraph.Count > 0)
                    break;
                continue;
            }
            if (line.StartsWith("- ", StringComparison.Ordinal) || line.StartsWith("* ", StringComparison.Ordinal) ||
                line.StartsWith("+ ", StringComparison.Ordinal))
                line = line[2..];
            paragraph.Add(line);
        }
        return Shorten(Plain(string.Join(' ', paragraph)), length);
    }

    // Where a release's points for players end.
    private static readonly ImmutableHashSet<string> OtherParts =
        ["known limitations", "technical", "for hosts", "for releases", "for contributors", "know before you install"];

    private static string? Kind(string heading) => heading switch
    {
        "added" or "new" => "New", "changed" or "improved" => "Changed", "fixed" => "Fixed", _ => null
    };

    /// <summary>Whether <paramref name="tag"/> is a kind of change (New, Changed, Fixed) and not the name of a group (“Custom maps and mods”).</summary>
    public static bool IsKind(string tag) => tag is "New" or "Changed" or "Fixed";

    /// <summary>The group with what only the other system gets. The Mac launcher leaves out “On Windows”.</summary>
    public const string OtherSystem = "On Mac";

    /// <summary>
    /// The points of a release's notes that are for players, each with its group as a tag, its first sentence as the
    /// title and the rest shortened to <paramref name="length"/>. They are the bullets under “For players”; its groups
    /// are the headings and the bold lines below it, and “New”, “Added”, “Changed”, “Improved” and “Fixed” become New,
    /// Changed and Fixed. Notes without that part give the bullets under those five headings, and notes with neither
    /// give everything before “Known limitations” and “Technical”. At most <paramref name="limit"/> points, shared
    /// among the groups so that a long one doesn't hide the others. Pictures and HTML are skipped.
    /// The group named exactly <paramref name="leavingOut"/> is left out, unless there is nothing else.
    /// </summary>
    public static ImmutableArray<ReleaseNoteItem> Items(string body, int limit = 12, int length = 180, string? leavingOut = OtherSystem)
    {
        ArgumentOutOfRangeException.ThrowIfNegative(limit);
        ArgumentOutOfRangeException.ThrowIfNegative(length);
        var lines = Lines(body, 200_000).Select(raw => (Raw: raw, Text: TrimHorizontal(raw)))
            .Select(line => (line.Raw, line.Text, Heading: Heading(line.Text))).ToArray();
        bool forPlayers = lines.Any(line => line.Heading?.Key == "for players");
        bool byKind = !forPlayers && lines.Any(line => line.Heading is { Bold: false, Level: >= 3 } heading && Kind(heading.Key) is not null);
        var groups = new List<List<ReleaseNoteItem>> { new() };
        // The group the next bullets belong to; null outside the points for players. Empty: they have no group.
        string? tag = forPlayers || byKind ? null : "";
        int level = 0;
        var bullet = new List<string>();

        void Flush()
        {
            if (tag is not null && bullet.Count > 0 && Plain(string.Join(' ', bullet)) is { Length: > 0 } text)
            {
                Match end = SentenceEnd().Match(text);
                string title = end.Success ? text[..end.Index] : text;
                string detail = end.Success ? TrimHorizontal(text[(end.Index + end.Length)..]) : "";
                groups[^1].Add(new(tag, Cut(title, 160), Shorten(detail, length)));
            }
            bullet.Clear();
        }

        foreach (var (raw, line, found) in lines)
        {
            if (found is { } heading)
            {
                Flush();
                string? kind = Kind(heading.Key);
                if (OtherParts.Contains(heading.Key))
                    tag = null;
                else if (forPlayers)
                {
                    if (heading.Key == "for players")
                        (tag, level) = ("", heading.Level);
                    else if (tag is not null)
                        tag = kind ?? (!heading.Bold && heading.Level <= level ? null : heading.Name);
                }
                else if (byKind)
                    tag = heading.Bold ? tag : heading.Level >= 3 ? kind : null;
                else if (tag is not null)
                    tag = heading.Level >= 3 ? heading.Name : "";
                groups.Add(new());
            }
            else if (raw.StartsWith("- ", StringComparison.Ordinal) || raw.StartsWith("* ", StringComparison.Ordinal))
            {
                Flush();
                // Swift's dropFirst tolerates the empty bullet after trailing whitespace is trimmed.
                bullet.Add(line[Math.Min(2, line.Length)..]);
            }
            else if (line.Length == 0 || line.StartsWith('<') || line.StartsWith("![", StringComparison.Ordinal))
                Flush();
            else if (bullet.Count > 0)
                bullet.Add(line);
        }
        Flush();

        var kept = groups.Where(group => group.Count > 0 && group[0].Tag != leavingOut).ToList();
        if (kept.Count > 0)
            groups = kept;
        int[] shown = new int[groups.Count];
        int left = Math.Min(limit, groups.Sum(group => group.Count));
        while (left > 0)
            for (int index = 0; index < shown.Length && left > 0; index++)
                if (shown[index] < groups[index].Count)
                {
                    shown[index]++;
                    left--;
                }
        return [.. groups.SelectMany((group, index) => group.Take(shown[index]))];
    }

    // A Markdown heading, or a line that is bold from end to end, which counts as the lowest level.
    private static (string Name, string Key, int Level, bool Bold)? Heading(string line)
    {
        int marks = line.Length - line.TrimStart('#').Length;
        bool bold = marks == 0 && line.Length > 4 && line.StartsWith("**", StringComparison.Ordinal) &&
            line.EndsWith("**", StringComparison.Ordinal) && !line[2..^2].Contains("**", StringComparison.Ordinal);
        if (marks == 0 && !bold)
            return null;
        string name = Prefix(Plain(line[marks..]), 60);
        return (name, name.ToLowerInvariant(), bold ? 7 : marks, bold);
    }

    private static string[] Lines(string text, int maximum) => Prefix(text, maximum).Replace("\r\n", "\n", StringComparison.Ordinal).Split('\n');
    private static string Plain(string text) => TrimHorizontal(Spaces().Replace(Markers().Replace(Links().Replace(text, "$1"), ""), " "));

    private static string Shorten(string value, int length)
    {
        var elements = new StringInfo(value);
        if (elements.LengthInTextElements <= length)
            return value;
        string cut = elements.SubstringByTextElements(0, length);
        int stop = cut.LastIndexOf('.');
        if (stop >= 0 && new StringInfo(cut[..stop]).LengthInTextElements > length / 2)
            return cut[..(stop + 1)];
        return Cut(value, length);
    }

    private static string Cut(string value, int length)
    {
        string start = Prefix(value, length);
        if (start.Length == value.Length)
            return value;
        string[] words = start.Split(' ', StringSplitOptions.RemoveEmptyEntries);
        return words.Length < 2 ? start : string.Join(' ', words.SkipLast(1)) + "…";
    }

    private static string Prefix(string value, int limit)
    {
        var elements = new StringInfo(value);
        return elements.LengthInTextElements <= limit ? value : elements.SubstringByTextElements(0, limit);
    }

    private static string TrimHorizontal(string value) => GameSettings.TrimHorizontal(value);

    [GeneratedRegex(@"!?\[([^\]]*)\]\([^)]*\)", RegexOptions.CultureInvariant)]
    private static partial Regex Links();
    [GeneratedRegex(@"[*\x60]+", RegexOptions.CultureInvariant)]
    private static partial Regex Markers();
    [GeneratedRegex(@"\s+", RegexOptions.CultureInvariant)]
    private static partial Regex Spaces();
    [GeneratedRegex(@"[.:!?](\s|$)", RegexOptions.CultureInvariant)]
    private static partial Regex SentenceEnd();
}

internal sealed record GitHubRelease(
    [property: JsonPropertyName("tag_name")] string? Tag = null, string? Name = null, string? Body = null,
    [property: JsonPropertyName("published_at")] string? Published = null,
    [property: JsonPropertyName("html_url")] string? HtmlUrl = null,
    bool? Draft = null, bool? Prerelease = null, ImmutableArray<GitHubAsset>? Assets = null);
internal sealed record GitHubAsset(string? Name = null, JsonElement? Size = null,
    [property: JsonPropertyName("browser_download_url")] string? Url = null);

[JsonSourceGenerationOptions(PropertyNamingPolicy = JsonKnownNamingPolicy.CamelCase)]
[JsonSerializable(typeof(ImmutableArray<GitHubRelease>))]
internal sealed partial class ReleaseJson : JsonSerializerContext;
