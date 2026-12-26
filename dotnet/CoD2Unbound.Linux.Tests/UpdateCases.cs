using System.Net;
using CoD2Unbound.Core;

namespace CoD2Unbound.Linux.Tests;

internal static class UpdateCases
{
    // Fictional versions and asset names. The handler never opens a socket or returns package bytes.
    private const string Listing = """
        [
          {"tag_name":"v91.5.0","assets":[{"name":"unrelated.setup"}]},
          {"tag_name":"v91.4.0","draft":true,"assets":[{"name":"fixture-91.4.0.pkg"}]},
          {"tag_name":"v91.3.0","prerelease":true,"assets":[{"name":"fixture-91.3.0.pkg"}]},
          {"tag_name":"v91.2.0","name":"Fixture","published_at":"2026-03-04T11:00:00Z",
            "body":"## For players\n### On Windows\n- Windows only.\n### On Linux\n- Linux change. More details.",
            "assets":[
              {"name":"fixture-91.2.0.pkg","size":512,"browser_download_url":"https://github.com/cod2unbound/cod2-unbound/releases/download/v91.2.0/fixture-91.2.0.pkg"},
              {"name":"SHA256SUMS","size":100,"browser_download_url":"https://github.com/cod2unbound/cod2-unbound/releases/download/v91.2.0/SHA256SUMS"}
            ]}
        ]
        """;

    internal static void Run()
    {
        var temp = Directory.CreateTempSubdirectory("linux-update-");
        try { CheckAsync(new LinuxSettingsFolder(temp.FullName)).GetAwaiter().GetResult(); }
        finally { temp.Delete(recursive: true); }
        Console.WriteLine("PASS: Linux update policy, offline feeds, notices, cancellation and library merge");
    }

    private static async Task CheckAsync(ISettingsFolder folder)
    {
        var browser = await LinuxServerBrowser.LoadAsync(folder, new NoUdp());
        var handler = new Feeds();
        using var client = new HttpClient(handler);
        var download = new ReleaseDownload(client);
        var clock = new Clock();
        var idle = new LauncherActivity(false, false);
        var enabled = new GameSettings { CheckUpdatesAutomatically = true };
        var policy = new LinuxUpdatePolicy("Use the fixture release page.", version => $"fixture-{version}.pkg");
        LinuxLauncherUpdates Updates(LinuxUpdatePolicy channel) =>
            new("91.1.0", channel, browser, download, clock, TimeZoneInfo.Utc);
        var managed = Updates(new("Use your software manager."));
        await managed.CheckAsync(false, enabled, idle);
        Check(!managed.CanCheck && managed.Status == managed.Instructions && handler.Requests == 0, "Managed distribution");
        var updates = Updates(policy);
        await updates.LoadNoticeAsync(folder);
        Check(updates.InstalledNotice is null, "First install has no notice");
        await folder.WriteAsync(UpdateInstalledRecord.FileName, [.. new UpdateInstalledRecord("91.0.0", "91.1.0", ["practice"]).Serialize()], default);
        await updates.LoadNoticeAsync(folder);
        Check(updates.HomeNotice([new("practice", "^1Drill", null), new("other", "Other", null)])?.StoppedServerNames
            .SequenceEqual(["Drill"]) == true, "Only relevant stopped servers");
        updates.DismissNotice();
        Check(updates.HomeNotice([]) is null && updates.InstalledNotice?.PreviousVersion == "91.0.0", "Dismiss on Home only");
        var reopened = Updates(policy);
        await reopened.LoadNoticeAsync(folder);
        Check(reopened.InstalledNotice is null, "Receipt consumed once");

        await updates.CheckAsync(true, enabled with { CheckUpdatesAutomatically = false }, idle);
        Check(handler.Requests == 0, "Disabled automatic checks");
        await updates.CheckAsync(true, enabled, new(true, false));
        Check(handler.Requests == 0, "Automatic checks wait for the game to close");
        handler.BeforeListing = () => browser.AddFavoriteAsync("127.0.0.1:28960");
        var phases = new List<UpdatePhase>();
        updates.Changed += state => phases.Add(state.Phase);
        string? candidate = await updates.CheckAsync(true, enabled, idle);
        Check(candidate == "91.2.0" && phases.SequenceEqual([UpdatePhase.Checking, UpdatePhase.Offered]), "Stable project asset");
        Check(updates.State.Offer is { ListedByGitHub: true, ChecksumsSize: 100 } &&
            updates.State.Notes.Single().Title == "Linux change", "Offer details and Linux notes");
        Check(browser.Library.Favorites.Count == 1 && browser.Library.News.Single().Title == "Fixture news" &&
            browser.Library.Releases.Single().Version == candidate, "Merge into current library");
        await updates.CheckAsync(true, enabled, idle);
        Check(handler.Requests == 2, "Daily cooldown");
        Check(!await updates.NotifyAsync(candidate, true, idle, _ => true) &&
            !await updates.NotifyAsync(candidate, false, new(false, true), _ => true) &&
            !await updates.NotifyAsync(candidate, false, idle, _ => false), "Foreground, hosting and delivery failures");
        Check(await updates.NotifyAsync(candidate, false, idle, _ => true) &&
            !await updates.NotifyAsync(candidate, false, idle, _ => true) &&
            (await LauncherLibrary.LoadAsync(folder)).NotifiedUpdates.Single() == candidate, "Notify once after success");

        handler.FailPrimary = true;
        handler.News = "{";
        Check(await updates.CheckAsync(false, enabled, idle) is null &&
            updates.State.Offer is { ListedByGitHub: false } && browser.Library.News.Length == 1,
            "Manual mirror fallback retains prior news without a prompt");
        handler.List = Listing.Replace("v91.2.0/SHA256SUMS", "v91.0.0/SHA256SUMS", StringComparison.Ordinal);
        await updates.CheckAsync(false, enabled, idle);
        Check(updates.State.Issue == UpdateIssue.Refused && updates.State.Offer is null, "Checksum for another version refused");
        handler.List = "[]";
        await updates.CheckAsync(false, enabled, idle);
        Check(updates.State.Phase == UpdatePhase.Idle && updates.State.AvailableVersion is null, "Nothing listed");
        handler.List = new string('x', ReleaseNotes.FeedLimit + 1);
        await updates.CheckAsync(false, enabled, idle);
        Check(updates.State.Issue == UpdateIssue.CheckUnavailable, "Oversized feed");
        var prior = updates.State;
        using var cancel = new CancellationTokenSource();
        handler.BeforeListing = () => { cancel.Cancel(); return Task.CompletedTask; };
        await updates.CheckAsync(false, enabled, idle, cancel.Token);
        Check(updates.State == prior, "Cancelled check restores state");

        handler.BeforeListing = null;
        handler.List = "not json";
        clock.Now = clock.Now.AddHours(25);
        int before = handler.Requests;
        await updates.CheckAsync(true, enabled, idle);
        await updates.CheckAsync(true, enabled, idle);
        Check(updates.State == prior && handler.Requests == before + 2, "Automatic failure keeps state and backs off");
    }

    private static void Check(bool success, string scenario)
    {
        if (!success) throw new InvalidOperationException($"Linux updates failed: {scenario}");
    }

    private sealed class Clock : TimeProvider
    {
        internal DateTimeOffset Now { get; set; } = new(2026, 4, 1, 0, 0, 0, TimeSpan.Zero);
        public override DateTimeOffset GetUtcNow() => Now;
    }

    private sealed class NoUdp : IUdpTransport
    {
        public Task<UdpReplies> ExchangeAsync(UdpExchange exchange, CancellationToken cancellationToken) =>
            throw new InvalidOperationException("Updates must not query game servers.");
    }

    private sealed class Feeds : HttpMessageHandler
    {
        internal int Requests { get; private set; }
        internal bool FailPrimary { get; set; }
        internal string List { get; set; } = Listing;
        internal string News { get; set; } = """{"items":[{"date":"2026-03-04","title":"Fixture news"}]}""";
        internal Func<Task>? BeforeListing { get; set; }

        protected override async Task<HttpResponseMessage> SendAsync(HttpRequestMessage request, CancellationToken token)
        {
            Requests++;
            if (request.RequestUri == NewsFeed.Url)
                return new(HttpStatusCode.OK) { Content = new StringContent(News) };
            if (request.RequestUri == WindowsReleaseAssets.Feed)
            {
                if (BeforeListing is not null) await BeforeListing();
                token.ThrowIfCancellationRequested();
                if (FailPrimary) return new(HttpStatusCode.ServiceUnavailable);
            }
            else if (request.RequestUri?.AbsoluteUri != "https://cod2unbound.com/update/releases.json")
                throw new InvalidOperationException("Only feed requests are allowed.");
            return new(HttpStatusCode.OK) { Content = new StringContent(List) };
        }
    }
}
