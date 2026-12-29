using System.Collections.Immutable;
using CoD2Unbound.Core;

namespace CoD2Unbound.Linux;

internal sealed record LinuxNewsRow(string Stamp, string Title, string Summary, string Spoken,
    NewsDestination Destination, string? Action, Uri? BrowserLink);

internal sealed record LinuxTip(Uri Link, string Title, string BeforeLink, string LinkText, string AfterLink,
    string Detail, string Action, string ContactName, string ContactText);

/// <summary>What’s New and the optional tip shared with About and Privacy. Reading
/// the saved feed does not start an update check or open any of its links.</summary>
internal static class LinuxTips
{
    // The address comes only from the build. Never take a tip link from a news item.
    internal static LinuxTip? Tip { get; } = TipPage.Link is { } link
        ? new(link, TipPage.Title, TipPage.BeforeLink, TipPage.LinkText, TipPage.AfterLink,
            $"{TipPage.Body} {TipPage.Opens}", TipPage.Action, TipPage.ContactName, TipPage.ContactText)
        : null;

    internal static ImmutableArray<LinuxNewsRow> News(LinuxHomeState home, bool expanded, int capacity = 3)
    {
        // A short card drops the preview before older news. See All uses the full
        // feed that LinuxHome already ordered, including the preview at the end.
        var items = expanded ? home.AllNews : home.News;
        if (!expanded && capacity < 3)
            items = [.. items.Where(item => item.Stamp != "NEXT").Take(capacity)];
        return [.. items.Select(Row)];
    }

    private static LinuxNewsRow Row(NewsDispatch item)
    {
        var destination = item.Destination;
        string? action = destination switch
        {
            NewsDestination.Configs => "Open Configs",
            NewsDestination.Servers => "Open Servers",
            NewsDestination.Library => "Open Library",
            NewsDestination.Updates => "Open Updates",
            NewsDestination.Browser => "Read More",
            _ => null
        };
        string stamp = item.Stamp == "NOW" ? "This version" : item.Stamp;
        string spoken = $"{stamp}: {item.Title}. {item.Summary}".TrimEnd(' ', '.') + ".";
        return new(item.Stamp, item.Title, item.Summary, spoken, destination, action,
            destination == NewsDestination.Browser ? item.BrowserLink : null);
    }

    internal static string ReleaseVersion(string installed, LauncherUpdateState updates) =>
        string.IsNullOrWhiteSpace(updates.AvailableVersion) ? installed : updates.AvailableVersion;

    // Only the latest and current releases normally retain their full notes.
    // Like Windows, use the saved release dispatch if its notes are missing.
    internal static ImmutableArray<ReleaseDetails> Notes(LauncherUpdateState updates, LauncherLibrary library)
    {
        var saved = LinuxCredits.Notes(updates, library).ToBuilder();
        foreach (var dispatch in library.Dispatches)
        {
            string? version = dispatch.Version;
            if (string.IsNullOrWhiteSpace(version) || saved.Any(item => item.Version == version) ||
                (string.IsNullOrWhiteSpace(dispatch.Title) && string.IsNullOrWhiteSpace(dispatch.Summary)))
                continue;
            saved.Add(new(version, null, [new("Changed", dispatch.Title, dispatch.Summary)]));
        }
        return saved.ToImmutable();
    }
}
