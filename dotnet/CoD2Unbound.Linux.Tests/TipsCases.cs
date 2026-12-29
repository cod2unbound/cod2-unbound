using CoD2Unbound.Core;

namespace CoD2Unbound.Linux.Tests;

internal static class TipsCases
{
    internal static Task RunAsync()
    {
        const string installed = "0.7.0";
        var home = new LinuxHome(installed);
        LinuxHomeState Read(LauncherLibrary library) =>
            home.Read(new GameSettings(), [], new(null, [], null), library, SetupDataState.Found, false);

        Check(LinuxTips.News(Read(new()), false) is
            [{ Stamp: "NOW", Action: "Open Updates", BrowserLink: null } first] &&
            first.Spoken.StartsWith("This version: ", StringComparison.Ordinal), "offline first run");
        Check(LinuxTips.Notes(new(), new()).IsEmpty, "no synthetic release notes");

        var today = new DateTimeOffset(2026, 8, 10, 0, 0, 0, TimeSpan.Zero);
        var feed = NewsFeed.Parse("""
            { "items": [
                { "date": "2026-08-09", "title": "Loadouts", "open": "configs", "link": "https://github.com/" },
                { "date": "2026-08-08", "title": "Favorites", "open": "servers" },
                { "date": "2026-08-07", "title": "Project", "link": "https://github.com/cod2unbound/cod2-unbound" },
                { "date": "2026-08-06", "title": "Unknown", "open": "other", "link": "https://example.invalid/" }
              ], "next": { "title": "Recordings", "open": "library" } }
            """u8.ToArray(), today, TimeZoneInfo.Utc);
        var library = new LauncherLibrary
        {
            News = feed.Items, NewsNext = feed.Next,
            Dispatches = [new("10 AUG", "Release", "A summary", "https://github.com/", today, installed)]
        };
        var page = Read(library);
        Check(LinuxTips.News(page, false) is [{ Title: "Release" }, { Title: "Loadouts" }, { Stamp: "NEXT" }] &&
            LinuxTips.News(page, false, 2) is [{ Title: "Release" }, { Title: "Loadouts" }] &&
            LinuxTips.News(page, false, 0).IsEmpty, "short cards drop the preview first");
        Check(LinuxTips.News(page, true, 1) is [
            { Action: "Open Updates", BrowserLink: null },
            { Action: "Open Configs", BrowserLink: null },
            { Action: "Open Servers" },
            { Action: "Read More", BrowserLink.Host: "github.com" },
            { Action: null, BrowserLink: null },
            { Action: "Open Library", Stamp: "NEXT" }], "expanded routes and safe browser links");

        var update = new LauncherUpdateState(AvailableVersion: "0.7.1", Notes: [new("New", "Offer", "")]);
        Check(LinuxTips.ReleaseVersion(installed, new()) == installed &&
            LinuxTips.ReleaseVersion(installed, update) == "0.7.1", "release notes target");
        library = library with
        {
            Dispatches = [.. library.Dispatches, library.Dispatches[0],
                new("", "Older", "Brief", null, null, "0.6.0"), new("", "Unknown", "", null, null, null)],
            Releases = [new("0.6.0", "unused", [new("Fixed", "Complete", "")]), new(installed, null, [])]
        };
        Check(LinuxTips.Notes(update, library) is [
            { Version: "0.7.1", Notes: [{ Title: "Offer" }] },
            { Version: "0.6.0", Notes: [{ Title: "Complete" }], Link: null },
            { Version: installed, Notes: [{ Tag: "Changed", Detail: "A summary" }], Link: null }],
            "saved notes precede matching summaries with no duplicate versions or links");

        Check(LinuxTips.Tip?.Link == TipPage.Link, "one gate for Home, About and Privacy");
        if (LinuxTips.Tip is { } tip)
            Check(tip.BeforeLink + tip.LinkText + tip.AfterLink == TipPage.Body && tip.Action == TipPage.Action &&
                tip.ContactText == TipPage.ContactText, "shared tip wording");
        Console.WriteLine("PASS: Linux offline news, compact cards, local release summaries and optional tip");
        return Task.CompletedTask;
    }

    private static void Check(bool success, string scenario)
    {
        if (!success) throw new InvalidOperationException($"Linux news failed for {scenario}");
    }
}
