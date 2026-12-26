using System.Collections.Immutable;
using System.Globalization;
using System.Text;
using System.Text.Json;
using System.Text.RegularExpressions;

namespace CoD2Unbound.Core;

public enum ReportPlace { Setup, Servers, Joining, Game, Library, Configs, Hosting, Other }
public enum ReportOften { Always, Sometimes, Once }
/// <summary>The details that go with a report, in the order they are listed. The service knows these names only; Browser is the page's own.</summary>
public enum ReportFact { App, Games, Browser, System, Graphics, Window }
public enum ReportWords { What, Before, Expected }

public sealed record PublicIssue(string Title, string Intro, ImmutableArray<(string Title, string Text)> Parts);

/// <summary>What a player sends from Report a Problem, and the public issue it becomes. The Mac launcher's PlayerReport
/// has the same rules, and both follow the browser's page and the service on cod2unbound.com:
/// tests/browser/player_report_cases.json holds all of them to the same results. What is typed is cleaned here before
/// anything leaves the PC; the service cleans it again and posts exactly that.</summary>
public sealed partial record PlayerReport
{
    /// <summary>Nobody fills in the form faster; the service takes nothing sooner after it was opened.</summary>
    public static TimeSpan Shortest { get; } = TimeSpan.FromSeconds(5);
    public const string PrivacyNote = "CD keys, passwords and addresses are blanked before anything leaves this PC.";

    public string What { get; init; } = "";
    public string Before { get; init; } = "";
    public string Expected { get; init; } = "";
    public ReportPlace? Place { get; init; }
    public ReportOften? Often { get; init; }
    public ImmutableDictionary<ReportFact, string> Facts { get; init; } = ImmutableDictionary<ReportFact, string>.Empty;

    public bool IsEmpty => What.Length + Before.Length + Expected.Length == 0 && Place is null && Often is null;

    public string this[ReportWords words] => words switch { ReportWords.What => What, ReportWords.Before => Before, _ => Expected };

    public PlayerReport With(ReportWords words, string text) => words switch
    {
        ReportWords.What => this with { What = text },
        ReportWords.Before => this with { Before = text },
        _ => this with { Expected = text }
    };

    public static int Limit(ReportWords words) => words == ReportWords.Expected ? 1000 : 2000;

    public static string Title(ReportWords words) => words switch
    {
        ReportWords.What => "What happened?", ReportWords.Before => "What did you do just before?", _ => "What did you expect?"
    };

    /// <summary>How long the text may be shows when the end is near.</summary>
    public static string Note(ReportWords words, string text)
    {
        int limit = Limit(words);
        return text.Length > limit * 0.8 ? string.Create(CultureInfo.InvariantCulture, $"{text.Length:N0} of {limit:N0} letters") :
            words == ReportWords.What ? "" : "Optional";
    }

    public static string Title(ReportPlace place) => place switch
    {
        ReportPlace.Setup => "Setup", ReportPlace.Servers => "Servers", ReportPlace.Joining => "Joining a server", ReportPlace.Game => "In the game",
        ReportPlace.Library => "Library", ReportPlace.Configs => "Configs", ReportPlace.Hosting => "Hosting", _ => "Something else"
    };

    public static string Title(ReportFact fact) => fact switch
    {
        ReportFact.App => "CoD2 Unbound", ReportFact.Games => "Game versions", ReportFact.Browser => "Browser",
        ReportFact.System => "System", ReportFact.Graphics => "Graphics", _ => "Picture"
    };

    /// <summary>The report as it is sent and shown as public, and what is wrong with each of the texts.</summary>
    public (PlayerReport Report, ImmutableDictionary<ReportWords, string> Problems) Cleaned()
    {
        var report = this;
        var problems = ImmutableDictionary.CreateBuilder<ReportWords, string>();
        foreach (var words in Enum.GetValues<ReportWords>())
        {
            string text = Clean(this[words]);
            report = report.With(words, text);
            // Blanking makes a text longer; it still has to fit.
            if (this[words].Length > Limit(words) || text.Length > Limit(words))
                problems[words] = "That’s too long. Shorten it a little.";
        }
        if (!problems.ContainsKey(ReportWords.What) && report.What.EnumerateRunes().Count(IsLetterOrNumber) < 3)
            problems[ReportWords.What] = "Say in a few words what went wrong.";
        var facts = Facts.Select(row => (row.Key, Text: Fact(row.Value))).Where(row => row.Text is not null)
            .ToImmutableDictionary(row => row.Key, row => row.Text!);
        return (report with { Facts = facts }, problems.ToImmutable());
    }

    /// <summary>One detail as the service takes it: a name and a version, nothing that would have to be blanked.</summary>
    public static string? Fact(string text)
    {
        string tidy = Spaces().Replace(Only(text, rune => IsLetterOrNumber(rune) || (rune.IsBmp && " .,()×·+/-".Contains((char)rune.Value))), " ").Trim(' ');
        string single = Start(tidy, 80).Trim(' ');
        return single.Length is 0 or > 80 || Clean(single) != single ? null : single;
    }

    /// <summary>The whole issue. What the dialog shows as public is this.</summary>
    public PublicIssue Issue()
    {
        var details = new List<string>();
        if (Place is { } place)
            details.Add($"Where: {Title(place)}");
        if (Often is { } often)
            details.Add($"How often: {often}");
        foreach (var fact in Enum.GetValues<ReportFact>())
            if (Facts.TryGetValue(fact, out string? text))
                details.Add($"{Title(fact)}: {text}");
        string from = Place is null or ReportPlace.Other ? "" : $", {char.ToLowerInvariant(Title(Place.Value)[0])}{Title(Place.Value)[1..]}";
        var parts = new (string Title, string Text)[]
        {
            ("What happened", What), ("Just before", Before), ("What the player expected", Expected), ("Details", string.Join('\n', details))
        };
        return new($"From a player{from}: {ShortTitle(What)}",
            "Sent by a player with the form in CoD2 Unbound, without a GitHub account. The blocks hold the player’s own words, with keys, passwords and addresses blanked.",
            [.. parts.Where(part => part.Text.Length > 0)]);
    }

    /// <summary>The first words, without the signs that mean something on GitHub.</summary>
    private static string ShortTitle(string what)
    {
        string line = Only(what.Replace('[', '(').Replace(']', ')'), rune => IsLetterOrNumber(rune) || IsMark(rune) ||
            (rune.IsBmp && " .,'’!?:;%+()-".Contains((char)rune.Value)));
        line = Spaces().Replace(line, " ").Trim();
        string start = Start(line, 70);
        return start == line ? line : LastWord().Replace(start, "").TrimEnd(' ', '.', ',', ':', ';', '(', '-') + "…";
    }

    private static string Only(string text, Func<Rune, bool> keep)
    {
        var result = new StringBuilder(text.Length);
        foreach (var rune in text.EnumerateRunes())
            result.Append(keep(rune) ? rune.ToString() : " ");
        return result.ToString();
    }

    /// <summary>The first characters as people count them, none of them cut in two.</summary>
    private static string Start(string text, int count)
    {
        int length = 0;
        for (; count > 0 && length < text.Length; count--)
            length += StringInfo.GetNextTextElementLength(text, length);
        return text[..length];
    }

    private static bool IsLetterOrNumber(Rune rune) => Rune.GetUnicodeCategory(rune) is UnicodeCategory.UppercaseLetter or UnicodeCategory.LowercaseLetter or
        UnicodeCategory.TitlecaseLetter or UnicodeCategory.ModifierLetter or UnicodeCategory.OtherLetter or
        UnicodeCategory.DecimalDigitNumber or UnicodeCategory.LetterNumber or UnicodeCategory.OtherNumber;
    private static bool IsMark(Rune rune) => Rune.GetUnicodeCategory(rune) is UnicodeCategory.NonSpacingMark or UnicodeCategory.SpacingCombiningMark or UnicodeCategory.EnclosingMark;

    // MARK: cleaning

    private const string KeyMark = "[CD key omitted]", PasswordMark = "[password omitted]", IdMark = "[ID omitted]", EmailMark = "[e-mail address omitted]";
    private const string KeySeparators = "-‐‑‒–—_.";

    /// <summary>A player's words as everybody may read them.</summary>
    public static string Clean(string text)
    {
        string clean = Plain(text);
        // What is blanked can uncover the edge of something else, so it is done until nothing changes.
        for (int pass = 0; pass < 8; pass++)
        {
            string next = Plain(string.Join('\n', clean.Split('\n').Select(Blanked)));
            if (next == clean)
                break;
            clean = next;
        }
        return clean;
    }

    /// <summary>Nothing that turns text around, hides in it or can't be seen, and no fence that a reader could take for
    /// the end of the block it stands in.</summary>
    private static string Plain(string text)
    {
        text = Lines().Replace(text, "\n");
        var seen = new StringBuilder(text.Length);
        for (int index = 0; index < text.Length;)
        {
            // Half of a character, left by a cut, stands for nothing.
            if (!Rune.TryGetRuneAt(text, index, out var rune))
            {
                index++;
                continue;
            }
            index += rune.Utf16SequenceLength;
            if (rune.Value == '\n')
                seen.Append('\n');
            else if (rune.Value == '\t' || Rune.GetUnicodeCategory(rune) == UnicodeCategory.SpaceSeparator)
                seen.Append(' ');
            else if (Rune.GetUnicodeCategory(rune) is not (UnicodeCategory.Control or UnicodeCategory.Format or UnicodeCategory.PrivateUse) && !IsInvisible(rune.Value))
                seen.Append(rune.ToString());
        }
        string plain = MarkPile().Replace(seen.ToString().Normalize(NormalizationForm.FormC), "$1");
        plain = Tildes().Replace(Backticks().Replace(plain, "''"), "--");
        return BlankLines().Replace(LineEndSpaces().Replace(plain, ""), "\n\n").Trim();
    }

    /// <summary>Unicode's Default_Ignorable_Code_Point, which .NET has no name for, without the format characters.</summary>
    private static bool IsInvisible(int value) => value is 0x34F or 0x115F or 0x1160 or 0x17B4 or 0x17B5 or (>= 0x180B and <= 0x180F) or 0x2065 or 0x3164 or
        (>= 0xFE00 and <= 0xFE0F) or 0xFFA0 or (>= 0xFFF0 and <= 0xFFF8) or (>= 0xE0000 and <= 0xE0FFF);

    private static string Blanked(string line)
    {
        string text = Homes().Replace(CrashReporting.HideHomes(line, ""), "~");
        text = GluedLongAddress().Replace(GluedAddress().Replace(GameSessionLog.HideAddresses(text), GameSessionLog.AddressMark), GameSessionLog.AddressMark);
        text = Passwords().Replace(WithoutKeys(text), BlankPassword);
        text = Email().Replace(Numbered().Replace(Digest().Replace(text, IdMark), "$1$2" + IdMark), EmailMark);
        // The log's rule has the last word on keys: it also sees one with colour codes in it.
        return CrashReporting.ContainsKey(text) || CrashReporting.ContainsKey(CrashReporting.WithoutColors(text)) ? KeyMark : text;
    }

    /// <summary>A key with a typing mistake is still nearly a key, so its shape is enough unless it reads as five words.</summary>
    private static bool IsKey(string text) =>
        CdKey.IsValid(string.Concat(text.Where(ch => ch != ' ' && !KeySeparators.Contains(ch)))) || text.Count(KeySeparators.Contains) >= 4 ||
        (text == text.ToUpperInvariant() && text.Any(char.IsAsciiDigit) && text.Any(char.IsAsciiLetterUpper));

    private static string WithoutKeys(string line)
    {
        var result = new StringBuilder();
        int end = 0;
        // Looked for from every place, so that a word in front can't hide a key.
        foreach (Match match in KeyShaped().Matches(line))
        {
            var key = match.Groups[1];
            if (match.Index < end || !IsKey(key.Value))
                continue;
            result.Append(line, end, match.Index - end).Append(KeyMark);
            end = match.Index + key.Length;
        }
        return result.Append(line, end, line.Length - end).ToString();
    }

    private static readonly HashSet<string> Ordinary = [.. ("a again already always and asked at but by correct different empty enabled for from gone good if in incorrect invalid it kept missing " +
        "needed never no not off on ok or remembered required right saved set short shown still that the there this to too unknown visible when with wrong").Split(' ')];

    /// <summary>What follows the word is a password when it is written like one: after a sign, in quotes, after the game's
    /// own setting, or with a digit or a sign in it. “The password isn’t kept” stays as it is.</summary>
    private static string BlankPassword(Match match)
    {
        string name = match.Groups[1].Value, between = match.Groups[2].Value, value = match.Groups[3].Value;
        string word = Edges().Replace(value, "");
        bool password = between.AsSpan().ContainsAny(":=\\") || value[0] is '"' or '“' || GameSetting().IsMatch(name) || NotInWords().IsMatch(word) ||
            (IsOrWas().IsMatch(between) && word.Length > 0 && !Ordinary.Contains(word.ToLowerInvariant()));
        return password ? name + between + PasswordMark : match.Value;
    }

    private static readonly HashSet<string> Common = [.. ("about after again also been before could does doesn from game have into just like more only page says server something than that " +
        "their them then there they this very want what when where which while will with would your").Split(' ')];

    /// <summary>The words an open issue about the same thing could have in its title, for GitHub's search.</summary>
    public ImmutableArray<string> SearchWords() => [.. SearchWord().Matches(Marked().Replace(Clean(What), " ").ToLowerInvariant())
        .Select(match => match.Value).Distinct().Where(word => !Common.Contains(word)).Take(5)];

    // MARK: GitHub's own form

    /// <summary>GitHub answers nothing for an address much longer than this.</summary>
    private const int LongestAddress = 6000;

    /// <summary>The project's bug form with what the player wrote. Whole is false when that is too long for an address and
    /// was left out. The person decides whether to post it.</summary>
    public (string Address, bool Whole) GitHubForm()
    {
        string graphics = string.Join('\n', new[] { ReportFact.Graphics, ReportFact.Window }.Where(Facts.ContainsKey).Select(fact => Facts[fact]));
        string expected = What + (Expected.Length == 0 ? "" : $"\n\nExpected: {Expected}");
        string written = Form(Before, expected.Trim());
        return written.Length <= LongestAddress ? (written, true) : (Form("", ""), false);

        string Form(string steps, string said) => "https://github.com/cod2unbound/cod2-unbound/issues/new?template=windows_bug_report.yml" +
            string.Concat(new[]
            {
                ("version", Facts.GetValueOrDefault(ReportFact.App, "")), ("game_versions", Facts.GetValueOrDefault(ReportFact.Games, "")),
                ("windows", Facts.GetValueOrDefault(ReportFact.System, "")), ("graphics_display", graphics), ("steps", steps), ("expected", said)
            }.Where(field => field.Item2.Length > 0).Select(field => $"&{field.Item1}={Uri.EscapeDataString(field.Item2)}"));
    }

    /// <summary>What the player wrote, to copy when GitHub's form can't take it.</summary>
    public string Written() => string.Join("\n\n", new[] { What, Before, Expected }.Where(text => text.Length > 0));

    [GeneratedRegex(" {2,}")] private static partial Regex Spaces();
    [GeneratedRegex(" [^ ]*$")] private static partial Regex LastWord();
    [GeneratedRegex(@"\r\n?|[\u0085\u2028\u2029]")] private static partial Regex Lines();
    [GeneratedRegex(@"(\p{M}{4})\p{M}+")] private static partial Regex MarkPile();
    [GeneratedRegex("`{3,}")] private static partial Regex Backticks();
    [GeneratedRegex("~{3,}")] private static partial Regex Tildes();
    [GeneratedRegex(" +$", RegexOptions.Multiline)] private static partial Regex LineEndSpaces();
    [GeneratedRegex(@"\n{3,}")] private static partial Regex BlankLines();
    [GeneratedRegex("(?<![A-Za-z0-9])(?=((?:[A-Za-z0-9]{4}[-‐‑‒–—_. ]?){4}[A-Za-z0-9]{4})(?![A-Za-z0-9]))")] private static partial Regex KeyShaped();
    [GeneratedRegex(@"[_\\]|privatePassword|rconPassword|\s+login", RegexOptions.IgnoreCase | RegexOptions.CultureInvariant)] private static partial Regex GameSetting();
    [GeneratedRegex(@"(?<![\p{L}\p{N}])(g_password|sv_privatePassword|rcon[_ ]?password|rcon\s+login|rcon|password|passwd|passcode|pw)" +
        """("?\s*[:=]\s*|"?\\|\s+(?:is|was)\s+|"?\s+)(?!\[[^\]\n]* omitted\])("[^"\n]*"|“[^”\n]*”|'[^'\n]+'(?!\p{L})|[^\s]+)""",
        RegexOptions.IgnoreCase | RegexOptions.CultureInvariant)] private static partial Regex Passwords();
    [GeneratedRegex(@"^[\p{P}\p{S}]+|[\p{P}\p{S}]+$")] private static partial Regex Edges();
    [GeneratedRegex(@"[^\p{L}\p{M}'’-]")] private static partial Regex NotInWords();
    [GeneratedRegex(@"\s(?:is|was)\s", RegexOptions.IgnoreCase | RegexOptions.CultureInvariant)] private static partial Regex IsOrWas();
    // The log's rules leave an address alone that touches a letter. In a player's own words it may: “IP203.0.113.9”.
    [GeneratedRegex(@"(?<![0-9.])(?![0-9]\.[0-9]\.[0-9]\.[0-9](?!\.?[0-9]))[0-9]{1,3}(?:\.[0-9]{1,3}){3}(?::[0-9]{1,5})?(?!\.?[0-9])")] private static partial Regex GluedAddress();
    [GeneratedRegex("(?:[0-9A-Fa-f]{1,4}:){7}[0-9A-Fa-f]{1,4}|(?=[0-9A-Fa-f:]*[0-9])(?:[0-9A-Fa-f]{1,4}:){1,7}:(?:[0-9A-Fa-f]{1,4}(?::[0-9A-Fa-f]{1,4}){0,6})?")]
    private static partial Regex GluedLongAddress();
    [GeneratedRegex("""/(?:Users|home)/[^/\s"'<>:]+""", RegexOptions.IgnoreCase | RegexOptions.CultureInvariant)] private static partial Regex Homes();
    [GeneratedRegex("(?<![0-9A-Za-z])(?:0x)?[0-9A-Fa-f]{32,}(?![0-9A-Za-z])")] private static partial Regex Digest();
    [GeneratedRegex("""(?<![0-9A-Za-z_])(hwid[0-9]*|guid|serial(?: number)?)("?(?:\s+is\s+|\s*[:=#]\s*|\s+)"?)(?=[^\s";,]*[0-9])[^\s";,\[\]]{4,}""",
        RegexOptions.IgnoreCase | RegexOptions.CultureInvariant)] private static partial Regex Numbered();
    [GeneratedRegex("""[^\s@<>()\[\]{}"',;:]{1,64}@[^\s@<>()\[\]{}"',;:]{1,190}\.\p{L}{2,24}""")] private static partial Regex Email();
    [GeneratedRegex(@"\[[^\]\n]* omitted\]")] private static partial Regex Marked();
    [GeneratedRegex(@"\p{L}{4,24}")] private static partial Regex SearchWord();
}

/// <summary>Why a report wasn't posted. Hour, Network and Day are the service's limits: three an hour and ten a day from
/// one connection, and what the project takes from everybody in a day.</summary>
public enum PlayerReportRefusal { Offline, Busy, Hour, Network, Day, Off, Refused }

public static class PlayerReportWords
{
    public static string Title(PlayerReportRefusal why) => why switch
    {
        PlayerReportRefusal.Offline => "cod2unbound.com didn’t answer, so your report may not have arrived.",
        PlayerReportRefusal.Busy => "cod2unbound.com couldn’t pass your report on to GitHub.",
        PlayerReportRefusal.Hour => "Three reports came from your connection in the last hour, so this one wasn’t sent.",
        PlayerReportRefusal.Network => "Ten reports came from your connection today, so this one wasn’t sent.",
        PlayerReportRefusal.Day => "The project has had as many reports as it takes in a day, so this one wasn’t sent.",
        PlayerReportRefusal.Off => "The form is switched off at the moment, so your report wasn’t sent.",
        _ => "cod2unbound.com didn’t take this report, so nothing was sent."
    };

    public static string Text(PlayerReportRefusal why) => why switch
    {
        PlayerReportRefusal.Offline => "Check your internet connection, then try again. The same report isn’t posted twice.",
        PlayerReportRefusal.Busy => "Try again in a few minutes. What you wrote stays here.",
        PlayerReportRefusal.Hour => "Everyone who shares your connection counts. Send it later, or post it on GitHub with an account there.",
        PlayerReportRefusal.Network => "Everyone who shares your connection counts. Send it tomorrow, or post it on GitHub with an account there.",
        PlayerReportRefusal.Day => "Send it tomorrow, or post it on GitHub with an account there.",
        PlayerReportRefusal.Off => "You can post it on GitHub with an account there.",
        _ => "You can post it on GitHub with an account there. A newer version of CoD2 Unbound may be able to send it."
    };

    public static bool CanRetry(PlayerReportRefusal why) => why is PlayerReportRefusal.Offline or PlayerReportRefusal.Busy;

    public static string Found(int issues) =>
        $"{(issues switch { 0 => "No open issue has", 1 => "One open issue has", 2 => "Two open issues have", _ => "Three open issues have" })} similar words in the title." +
        (issues == 0 ? "" : " If one says the same, the project knows it already.");
}

/// <summary>Sends a report to the project's own service, which posts it as an issue on GitHub. The service is asked when
/// the form opens, whether it takes reports, and when the player presses Send Report. GitHub itself is asked only for
/// “Has this been reported?”. No request carries a cookie.</summary>
public sealed class PlayerReportSender(Uri? service = null, Uri? search = null) : IDisposable
{
    public static Uri Service { get; } = new("https://cod2unbound.com/api/reports");
    private static readonly Uri GitHubSearch = new("https://api.github.com/search/issues");
    private const int ReplyLimit = 256 * 1024;
    private readonly HttpClient client = CreateClient();
    private readonly Uri service = service ?? Service, search = search ?? GitHubSearch;
    private (string Text, long Since)? ticket;

    public sealed record SimilarIssue(string Title, Uri Address);

    public static Uri IssueLink(int number) => new(string.Create(CultureInfo.InvariantCulture, $"https://github.com/cod2unbound/cod2-unbound/issues/{number}"));

    private static HttpClient CreateClient()
    {
        var made = ReleaseDownload.CreateClient();
        made.Timeout = TimeSpan.FromSeconds(20);
        made.MaxResponseContentBufferSize = ReplyLimit;
        return made;
    }

    /// <summary>Whether the service takes reports. Without an answer the form stays, and sending says what is wrong.</summary>
    public async Task<PlayerReportRefusal?> OpenAsync(CancellationToken cancellationToken = default)
    {
        if (await AskAsync(new(HttpMethod.Get, service), cancellationToken).ConfigureAwait(false) is not { } answer)
            return PlayerReportRefusal.Offline;
        using var reply = answer.Reply;
        var value = reply?.RootElement ?? default;
        if (answer.Status != 200 || !Is(value, "open", JsonValueKind.True) || Text(value, "ticket") is not { Length: <= 100 } text)
            return Text(value, "error") == "off" ? PlayerReportRefusal.Off : PlayerReportRefusal.Busy;
        ticket = (text, Environment.TickCount64);
        return null;
    }

    /// <summary>The issue's address, or why there is none. <paramref name="report"/> is a cleaned one.</summary>
    public async Task<(Uri? Issue, PlayerReportRefusal Why)> SendAsync(PlayerReport report, CancellationToken cancellationToken = default)
    {
        for (int turn = 0; turn < 2; turn++)
        {
            if (ticket is null && await OpenAsync(cancellationToken).ConfigureAwait(false) is { } closed)
                return (null, closed);
            if (ticket is not { } open)
                return (null, PlayerReportRefusal.Busy);
            var left = PlayerReport.Shortest + TimeSpan.FromMilliseconds(250 - (Environment.TickCount64 - open.Since));
            if (left > TimeSpan.Zero)
                await Task.Delay(left, cancellationToken).ConfigureAwait(false);
            var content = new ByteArrayContent(Body(report, open.Text));
            content.Headers.ContentType = new("application/json");
            if (await AskAsync(new(HttpMethod.Post, service) { Content = content }, cancellationToken).ConfigureAwait(false) is not { } answer)
                return (null, PlayerReportRefusal.Offline);
            using var reply = answer.Reply;
            var value = reply?.RootElement ?? default;
            string? error = Text(value, "error");
            if (answer.Status == 201 && Number(value) is { } number)
                return (IssueLink(number), default);
            if (error == "ticket" && turn == 0)
            {
                // The form was open for more than a day.
                ticket = null;
                continue;
            }
            return (null, answer.Status == 429 ? Text(value, "scope") switch { "hour" => PlayerReportRefusal.Hour, "network" => PlayerReportRefusal.Network, _ => PlayerReportRefusal.Day } :
                error == "off" ? PlayerReportRefusal.Off : answer.Status >= 500 ? PlayerReportRefusal.Busy : PlayerReportRefusal.Refused);
        }
        return (null, PlayerReportRefusal.Refused);
    }

    internal static byte[] Body(PlayerReport report, string ticket)
    {
        using var output = new MemoryStream();
        using (var json = new Utf8JsonWriter(output))
        {
            json.WriteStartObject();
            json.WriteNumber("v", 1);
            json.WriteString("ticket", ticket);
            json.WriteString("subject", "");
            json.WriteString("what", report.What);
            json.WriteString("before", report.Before);
            json.WriteString("expected", report.Expected);
            json.WriteString("place", report.Place?.ToString().ToLowerInvariant());
            json.WriteString("often", report.Often?.ToString().ToLowerInvariant());
            json.WriteStartObject("facts");
            foreach (var fact in Enum.GetValues<ReportFact>())
                json.WriteString(fact.ToString().ToLowerInvariant(), report.Facts.GetValueOrDefault(fact));
            json.WriteEndObject();
            json.WriteEndObject();
        }
        return output.ToArray();
    }

    /// <summary>Up to three open issues with one of the report's words in the title, or null without an answer.</summary>
    public async Task<ImmutableArray<SimilarIssue>?> SimilarIssuesAsync(PlayerReport report, CancellationToken cancellationToken = default)
    {
        var words = report.SearchWords();
        if (words.IsEmpty)
            return [];
        string query = $"repo:cod2unbound/cod2-unbound is:issue is:open in:title ({string.Join(" OR ", words)})";
        var request = new HttpRequestMessage(HttpMethod.Get, $"{search.AbsoluteUri}?q={Uri.EscapeDataString(query)}&per_page=3");
        request.Headers.Accept.Add(new("application/vnd.github+json"));
        if (await AskAsync(request, cancellationToken).ConfigureAwait(false) is not { Status: 200, Reply: { } reply })
            return null;
        using (reply)
        {
            if (reply.RootElement.ValueKind != JsonValueKind.Object || !reply.RootElement.TryGetProperty("items", out var items) || items.ValueKind != JsonValueKind.Array)
                return null;
            return [.. items.EnumerateArray().Take(3).Select(item => (Title: Text(item, "title"), Number: Number(item)))
                .Where(item => item is { Title: not null, Number: not null }).Select(item => new SimilarIssue(item.Title!, IssueLink(item.Number!.Value)))];
        }
    }

    private async Task<(int Status, JsonDocument? Reply)?> AskAsync(HttpRequestMessage request, CancellationToken cancellationToken)
    {
        using (request)
        {
            try
            {
                using var response = await client.SendAsync(request, cancellationToken).ConfigureAwait(false);
                byte[] bytes = await response.Content.ReadAsByteArrayAsync(cancellationToken).ConfigureAwait(false);
                JsonDocument? reply = null;
                try { reply = JsonDocument.Parse(bytes); }
                catch (JsonException) { }
                return ((int)response.StatusCode, reply);
            }
            catch (Exception error) when (error is HttpRequestException or IOException || (error is OperationCanceledException && !cancellationToken.IsCancellationRequested)) { return null; }
        }
    }

    private static bool Is(JsonElement value, string name, JsonValueKind kind) =>
        value.ValueKind == JsonValueKind.Object && value.TryGetProperty(name, out var found) && found.ValueKind == kind;
    private static string? Text(JsonElement value, string name) => Is(value, name, JsonValueKind.String) ? value.GetProperty(name).GetString() : null;
    private static int? Number(JsonElement value) =>
        Is(value, "number", JsonValueKind.Number) && value.GetProperty("number").TryGetInt32(out int number) && number is >= 1 and <= 9_999_999 ? number : null;

    public void Dispose() => client.Dispose();
}
