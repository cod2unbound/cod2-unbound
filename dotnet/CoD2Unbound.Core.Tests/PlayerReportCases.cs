using System.Collections.Immutable;
using System.Globalization;
using System.Net;
using System.Net.Sockets;
using System.Text;
using System.Text.Json;
using System.Text.Json.Nodes;
using System.Text.RegularExpressions;

namespace CoD2Unbound.Core.Tests;

internal static partial class Program
{
    private static readonly PlayerReport TypedReport = new()
    {
        What = "The map stops loading.", Before = "I joined 203.0.113.9 from Favorites.", Place = ReportPlace.Joining, Often = ReportOften.Sometimes,
        Facts = new Dictionary<ReportFact, string>
        {
            [ReportFact.App] = "0.6.1 (513) for Windows", [ReportFact.Games] = "CoD2x 1.4.6.8 · Original 1.3", [ReportFact.System] = "Windows 11 24H2 (26100) · x64",
            [ReportFact.Graphics] = "Direct3D 9 · Sample GPU", [ReportFact.Window] = "1920 × 1080 Full screen"
        }.ToImmutableDictionary()
    };

    // The cases are the browser's own: tests/browser/player_report_cases.json.
    private static void PlayerReportCases()
    {
        // One case holds half of a character, which JSON can carry and .NET's reader refuses; without it the case says the same.
        string text = Regex.Replace(File.ReadAllText(Path.Combine(AppContext.BaseDirectory, "Fixtures/shared/player_report_cases.json")),
            @"\\ud[89ab][0-9a-f]{2}(?!\\ud[c-f])|(?<!\\ud[89ab][0-9a-f]{2})\\ud[c-f][0-9a-f]{2}", "", RegexOptions.IgnoreCase);
        using var fixture = JsonDocument.Parse(text);
        foreach (var row in fixture.RootElement.GetProperty("cleaned").EnumerateArray())
            Check($"Report cleaning: {row[0].GetString()}", () =>
            {
                Equal(row[2].GetString(), PlayerReport.Clean(row[1].GetString()!));
                Equal(row[2].GetString(), PlayerReport.Clean(row[2].GetString()!));
            });
        foreach (var (row, index) in fixture.RootElement.GetProperty("random").EnumerateArray().Select((row, index) => (row, index)))
            Check($"Random report {index} becomes the issue the service posts", () =>
            {
                var sent = row.GetProperty("sent");
                var facts = sent.GetProperty("facts");
                var (report, problems) = new PlayerReport
                {
                    What = sent.String("what")!, Before = sent.String("before")!, Expected = sent.String("expected")!,
                    Place = sent.String("place") is { } place ? Enum.Parse<ReportPlace>(place, ignoreCase: true) : null,
                    Often = sent.String("often") is { } often ? Enum.Parse<ReportOften>(often, ignoreCase: true) : null,
                    Facts = Enum.GetValues<ReportFact>().Where(fact => facts.String(LowerFirst(fact.ToString())) is not null)
                        .ToImmutableDictionary(fact => fact, fact => facts.String(LowerFirst(fact.ToString()))!)
                }.Cleaned();
                Equal(0, problems.Count);
                var issue = report.Issue();
                Equal(row.String("title"), issue.Title);
                // As the service writes it for GitHub.
                Equal(row.String("body"), string.Join("\n\n", issue.Parts.Select(part => $"### {part.Title}\n\n```text\n{part.Text}\n```").Prepend(issue.Intro)) + "\n");
            });

        Check("A report says what went wrong and fits", () =>
        {
            Equal(0, TypedReport.Cleaned().Problems.Count);
            Equal(0, (TypedReport with { What = new('x', 2000) }).Cleaned().Problems.Count);
            Equal("Say in a few words what went wrong.", (TypedReport with { What = " \u200b\n." }).Cleaned().Problems[ReportWords.What]);
            Equal("That’s too long. Shorten it a little.", (TypedReport with { What = new('x', 2001) }).Cleaned().Problems[ReportWords.What]);
            Equal(true, (TypedReport with { Expected = new('x', 1001) }).Cleaned().Problems.ContainsKey(ReportWords.Expected));
            // Blanking makes a text longer, and it still has to fit.
            Equal(true, (TypedReport with { What = string.Concat(Enumerable.Repeat("a@b.co ", 250)) }).Cleaned().Problems.ContainsKey(ReportWords.What));
            // Half of a character doesn't stop a report.
            Equal("broken text", PlayerReport.Clean("broken\ud83d text"));
            Equal("1,601 of 2,000 letters", PlayerReport.Note(ReportWords.What, new('x', 1601)));
        });
        Check("The details of a report are one plain line each, or left out", () =>
        {
            var report = TypedReport.Cleaned().Report;
            Equal(5, report.Facts.Count);
            foreach (var (fact, value) in TypedReport.Facts)
                Equal(value, report.Facts[fact]);
            Equal("a b x (y)", PlayerReport.Fact("a\nb [x](y)"));
            Equal(null, PlayerReport.Fact("203.0.113.9"));
            Equal(null, PlayerReport.Fact(""));
            Equal(80, PlayerReport.Fact(new('x', 90))!.Length);
            Equal("From a player, joining a server: The map stops loading.", report.Issue().Title);
            Equal("I joined [address omitted] from Favorites.", report.Issue().Parts[1].Text);
            Sequence(["loading", "stops", "join", "password", "always"],
                new PlayerReport { What = "The loading stops when I join 203.0.113.9 with password hunter22, always black screen forever" }.SearchWords());
        });
        Check("GitHub's own form gets what was written, or says that it doesn't", () =>
        {
            var (address, whole) = TypedReport.Cleaned().Report.GitHubForm();
            Equal(true, whole);
            var fields = new Uri(address).Query[1..].Split('&').Select(field => field.Split('=')).ToDictionary(field => field[0], field => Uri.UnescapeDataString(field[1]));
            Sequence(["expected", "game_versions", "graphics_display", "steps", "template", "version", "windows"], fields.Keys.Order(StringComparer.Ordinal));
            Equal("The map stops loading.", fields["expected"]);
            Equal("I joined [address omitted] from Favorites.", fields["steps"]);
            Equal("Direct3D 9 · Sample GPU\n1920 × 1080 Full screen", fields["graphics_display"]);
            var (shorter, all) = (TypedReport with { What = new('я', 2000) }).GitHubForm();
            Equal(false, all);
            Equal(false, shorter.Contains("expected=", StringComparison.Ordinal));
        });
        Check("The report service's answers, over loopback", () => ReportLoopback().GetAwaiter().GetResult());
    }

    private static async Task ReportLoopback()
    {
        using var deadline = new CancellationTokenSource(TimeSpan.FromSeconds(60));
        using var server = new TcpListener(IPAddress.Loopback, 0);
        server.Start();
        var asked = new List<(string Start, Dictionary<string, string> Headers, string Body)>();
        var opened = new Dictionary<string, int>();
        string address = $"http://127.0.0.1:{((IPEndPoint)server.LocalEndpoint).Port}";
        var serving = ServeAsync();
        var report = TypedReport.Cleaned().Report;
        PlayerReportSender Sender(string how) => new(new($"{address}/{how}"), new($"{address}/search"));

        var cases = new (string How, int? Issue, PlayerReportRefusal Why)[]
        {
            ("sent", 1234, default), ("hour", null, PlayerReportRefusal.Hour), ("network", null, PlayerReportRefusal.Network), ("day", null, PlayerReportRefusal.Day),
            ("switched", null, PlayerReportRefusal.Off), ("busy", null, PlayerReportRefusal.Busy), ("broken", null, PlayerReportRefusal.Busy), ("invalid", null, PlayerReportRefusal.Refused),
            ("odd", null, PlayerReportRefusal.Refused), ("late", 7, default), ("never", null, PlayerReportRefusal.Refused), ("closed", null, PlayerReportRefusal.Off), ("moved", null, PlayerReportRefusal.Busy)
        };
        long start = Environment.TickCount64;
        await Task.WhenAll(cases.Select(async item =>
        {
            using var sender = Sender(item.How);
            var (issue, why) = await sender.SendAsync(report, deadline.Token);
            Equal($"{item.How} {(item.Issue is { } number ? PlayerReportSender.IssueLink(number) : null)} {item.Why}", $"{item.How} {issue} {why}");
        }));
        // Nothing is sent sooner than the service takes it.
        Equal(true, Environment.TickCount64 - start >= 5200);

        using (var closed = Sender("closed"))
            Equal(PlayerReportRefusal.Off, await closed.OpenAsync(deadline.Token));
        using (var open = Sender("sent"))
        {
            Equal(null, await open.OpenAsync(deadline.Token));
            var found = await open.SimilarIssuesAsync(report, deadline.Token);
            Sequence([5, 6, 7], found!.Value.Select(issue => int.Parse(issue.Address.Segments[^1], CultureInfo.InvariantCulture)));
        }
        server.Stop();
        await serving;
        using (var silent = new PlayerReportSender(new(address)))
            Equal(PlayerReportRefusal.Offline, (await silent.SendAsync(report, deadline.Token)).Why);

        foreach (var request in asked)
            Equal(false, request.Headers.Keys.Any(name => name.ToLowerInvariant() is "origin" or "cookie" or "referer") || request.Body.Contains("203.0.113.9", StringComparison.Ordinal));
        var body = JsonNode.Parse(asked.Single(request => request.Start.StartsWith("POST /sent ", StringComparison.Ordinal)).Body);
        Equal(true, JsonNode.DeepEquals(body, new JsonObject
        {
            ["v"] = 1, ["ticket"] = "t.1", ["subject"] = "", ["what"] = "The map stops loading.", ["before"] = "I joined [address omitted] from Favorites.", ["expected"] = "",
            ["place"] = "joining", ["often"] = "sometimes",
            ["facts"] = new JsonObject
            {
                ["app"] = "0.6.1 (513) for Windows", ["games"] = "CoD2x 1.4.6.8 · Original 1.3", ["browser"] = null, ["system"] = "Windows 11 24H2 (26100) · x64",
                ["graphics"] = "Direct3D 9 · Sample GPU", ["window"] = "1920 × 1080 Full screen"
            }
        }));

        async Task ServeAsync()
        {
            while (true)
            {
                TcpClient socket;
                try { socket = await server.AcceptTcpClientAsync(deadline.Token); }
                catch (Exception error) when (error is SocketException or ObjectDisposedException or OperationCanceledException) { return; }
                _ = AnswerAsync(socket);
            }
        }

        async Task AnswerAsync(TcpClient socket)
        {
            using (socket)
            {
                using var input = new StreamReader(socket.GetStream(), Encoding.ASCII, leaveOpen: true);
                if (await input.ReadLineAsync(deadline.Token) is not { } line)
                    return;
                var headers = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
                while (await input.ReadLineAsync(deadline.Token) is { Length: > 0 } header)
                    headers[header[..header.IndexOf(':')]] = header[(header.IndexOf(':') + 1)..].Trim();
                var bytes = new char[headers.TryGetValue("Content-Length", out string? length) ? int.Parse(length, CultureInfo.InvariantCulture) : 0];
                // Asked for nothing, the reader still waits for the next byte.
                if (bytes.Length > 0)
                    await input.ReadBlockAsync(bytes, deadline.Token);
                string how = line.Split(' ')[1].TrimStart('/').Split('?')[0];
                bool post = line.StartsWith("POST", StringComparison.Ordinal);
                int turn;
                lock (asked)
                {
                    asked.Add((line, headers, new(bytes)));
                    turn = post ? opened.GetValueOrDefault(how) : opened[how] = opened.GetValueOrDefault(how) + 1;
                }
                var (status, reply) = (post, how) switch
                {
                    (false, "search") => (200, """{"items":[{"number":5,"title":"a"},{"number":6,"title":"b"},{"number":7,"title":"c"},{"number":8,"title":"d"}]}"""),
                    (false, "closed") => (503, """{"error":"off"}"""),
                    (false, "moved") => (302, ""),
                    (false, _) => (200, $$"""{"open":true,"ticket":"t.{{turn}}"}"""),
                    (_, "sent") => (201, """{"number":1234,"url":"https://other.example/"}"""),
                    (_, "hour" or "network" or "day") => (429, $$"""{"error":"limit","scope":"{{how}}"}"""),
                    (_, "switched") => (503, """{"error":"off"}"""),
                    (_, "busy") => (503, """{"error":"unavailable"}"""),
                    (_, "broken") => (502, "<html>"),
                    (_, "odd") => (201, """{"number":"x"}"""),
                    (_, "late") when turn > 1 => (201, """{"number":7}"""),
                    (_, "late" or "never") => (400, """{"error":"ticket"}"""),
                    _ => (400, """{"error":"invalid"}""")
                };
                await socket.GetStream().WriteAsync(Encoding.UTF8.GetBytes($"HTTP/1.1 {status} Fixture\r\nContent-Length: {reply.Length}\r\nLocation: {address}/sent\r\n" +
                    $"Set-Cookie: seen=1\r\nConnection: close\r\n\r\n{reply}"), deadline.Token);
            }
        }
    }
}
