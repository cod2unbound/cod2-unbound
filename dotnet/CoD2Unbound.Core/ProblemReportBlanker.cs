using System.Text;
using System.Text.Encodings.Web;
using System.Text.Json;
using System.Text.RegularExpressions;

namespace CoD2Unbound.Core;

/// <summary>Whose computer it is: what must not be read in a folder path.</summary>
public sealed record ProblemReportOwner(string Profile, string UserName, string ComputerName);

/// <summary>
/// Takes out of the report's files what must not leave the computer, line by line: the Mac launcher's
/// <c>ProblemReportBlanker</c> with Windows' folder paths. Whatever is blanked here, <see cref="CarriesKey"/> has
/// the last word on every file: one that still holds something key-shaped doesn't go in.
/// </summary>
public sealed partial class ProblemReportBlanker
{
    public const string NameMark = "[name omitted]", PasswordMark = "[password omitted]", LineMark = GameSessionLog.PrivateMark;
    private readonly ProblemReportOwner owner;
    private readonly Regex? secrets, names, account;

    public ProblemReportBlanked Counts { get; private set; } = new();

    public ProblemReportBlanker(ProblemReportOwner owner, IEnumerable<string> secrets, IEnumerable<string> names)
    {
        this.owner = owner;
        this.secrets = SecretWords(secrets);
        // Names always as whole words: “Al” must not empty every “Allies”. The game prints the PC's name as it starts.
        this.names = AnyOf(names.Append(owner.ComputerName).Select(name => CrashReporting.WithoutColors(name).Trim()), wholeWords: _ => true);
        // The Users folder is blanked whatever the name; this is for the name in another folder's path.
        if (owner.UserName.Trim() is { Length: > 0 } user)
            account = new(@"(?<=(?:[A-Z]:|\\\\)[^\r\n""'<>|]*[\\/])" + Regex.Escape(user) + @"(?=[\\/""';,\r\n]|$)", Options);
    }

    private const RegexOptions Options = RegexOptions.IgnoreCase | RegexOptions.CultureInvariant;

    /// <summary>A one- or two-letter password would take half a log with it and gives nothing away on its own; one of
    /// up to five letters counts as a whole word.</summary>
    internal static Regex? SecretWords(IEnumerable<string> secrets) => AnyOf(secrets.Where(secret => secret.Length > 2), wholeWords: secret => secret.Length < 6);

    /// <summary>Any of the words, in any case, longest first. The engine writes a letter outside ASCII as one Windows
    /// byte, which a log read as UTF-8 shows as a replacement mark, so those match too.</summary>
    private static Regex? AnyOf(IEnumerable<string> words, Func<string, bool> wholeWords)
    {
        string[] patterns = [.. words.Where(word => word.Length > 0).Distinct(StringComparer.OrdinalIgnoreCase)
            .OrderByDescending(word => word.Length).Select(Pattern)];
        return patterns.Length == 0 ? null : new(string.Join('|', patterns), Options);

        string Pattern(string word)
        {
            string body = string.Concat(word.Select(letter => char.IsAscii(letter) ? Regex.Escape(letter.ToString()) : $@"(?:{letter}|\uFFFD+)"));
            if (!wholeWords(word))
                return body;
            return (char.IsLetterOrDigit(word[0]) ? @"(?<![\p{L}\p{N}])" : "") + body + (char.IsLetterOrDigit(word[^1]) ? @"(?![\p{L}\p{N}])" : "");
        }
    }

    // What must be looked for.

    /// <summary>The passwords a config or the extra launch options set.</summary>
    public static IEnumerable<string> Passwords(string config) => Values(SetPassword(), config).Concat(Values(RconLogin(), config));

    /// <summary>The in-game names a config sets, also in a bind.</summary>
    public static IEnumerable<string> Names(string config) => Values(SetName(), config);

    private static IEnumerable<string> Values(Regex pattern, string text) =>
        pattern.Matches(text).SelectMany(match => match.Groups.Values.Skip(1)).Where(group => group.Length > 0).Select(group => group.Value);

    public static bool CarriesKey(string text) =>
        CrashReporting.ContainsKey(text) || CrashReporting.ContainsKey(CrashReporting.WithoutColors(text));

    private bool HasSecret(string line) =>
        secrets is not null && (secrets.IsMatch(line) || secrets.IsMatch(CrashReporting.WithoutColors(line)));

    // Files.

    /// <summary>A game, server, crash or update log: the launcher's own log filter again (older logs were written before
    /// it covered addresses), then the passwords and names it didn't know.</summary>
    public string Log(string text, CancellationToken cancellationToken = default)
    {
        int number = 0;
        return Lines(text, line =>
        {
            if (++number % 1000 == 0)
                cancellationToken.ThrowIfCancellationRequested();
            return LogLine(line);
        });
    }

    private string LogLine(string line)
    {
        if (line.Length == 0 || line == LineMark)
            return line;
        string filtered = HasSecret(line) ? LineMark : GameSessionLog.Filter(line, [], owner.Profile);
        // The filter empties a line that holds the game's command line.
        if (filtered.Length == 0 || filtered == LineMark)
            return LeftOut(LineMark);
        if (Marks(filtered) > Marks(line))
            Counts = Counts with { Addresses = Counts.Addresses + 1 };
        return Name(Account(filtered, counted: filtered != line && HasAccount(line)));

        static int Marks(string text) => text.Split(GameSessionLog.AddressMark).Length;
    }

    /// <summary>Text that isn't a log: folder paths, the names, and what a web address carries besides its place.</summary>
    public string Text(string text) => Lines(text, Scrub);

    /// <summary>A loadout's config: a line about a password, remote control or a key goes; so does the name's value.</summary>
    public string Config(string text) => Lines(text, line => IsPrivate(line) ? LeftOut("// " + LineMark) : Scrub(line));

    /// <summary>The config the launcher writes for a hosted server: the value of each password goes, and the setting stays.</summary>
    public string ServerConfig(string text) => Lines(text, line =>
    {
        string blanked = ServerPassword().Replace(line, $"$1\"{PasswordMark}\"");
        if (blanked != line)
            Counts = Counts with { Passwords = Counts.Passwords + 1 };
        // The launcher's comments name the passwords; what isn't a comment and still does is dropped.
        string command = BlankedSetting().Replace(blanked, "").Split("//")[0];
        return CarriesKey(blanked) || CrashReporting.HasPrivateWord(command) || HasSecret(blanked) ? LeftOut("// " + LineMark) : Scrub(blanked);
    });

    /// <summary>The launcher's own JSON, blanked value by value, so it stays JSON.</summary>
    public string Json(byte[] data)
    {
        using var document = JsonDocument.Parse(data);
        using var output = new MemoryStream();
        using (var writer = new Utf8JsonWriter(output, new() { Indented = true, Encoder = JavaScriptEncoder.UnsafeRelaxedJsonEscaping }))
            Write(writer, document.RootElement, "");
        return Encoding.UTF8.GetString(output.ToArray()) + "\n";
    }

    private void Write(Utf8JsonWriter writer, JsonElement element, string key)
    {
        switch (element.ValueKind)
        {
            case JsonValueKind.Object:
                writer.WriteStartObject();
                foreach (var property in element.EnumerateObject())
                {
                    writer.WritePropertyName(property.Name);
                    Write(writer, property.Value, property.Name);
                }
                writer.WriteEndObject();
                break;
            case JsonValueKind.Array:
                writer.WriteStartArray();
                foreach (var item in element.EnumerateArray())
                    Write(writer, item, key);
                writer.WriteEndArray();
                break;
            case JsonValueKind.String when element.GetString() is { Length: > 0 } text:
                writer.WriteStringValue(JsonText(text, key));
                break;
            default:
                element.WriteTo(writer);
                break;
        }
    }

    private string JsonText(string text, string key)
    {
        if (key.Equals("microphone", StringComparison.OrdinalIgnoreCase))
        {
            Counts = Counts with { Names = Counts.Names + 1 };
            return NameMark;
        }
        if (SecretKey().IsMatch(key))
        {
            Counts = Counts with { Passwords = Counts.Passwords + 1 };
            return PasswordMark;
        }
        // A name such as “No password” is only words; an option that sets one is not.
        return Lines(text, line => (key == "advanced" && CrashReporting.HasPrivateWord(line)) || CarriesKey(line) || HasSecret(line)
            ? LeftOut(LineMark) : Scrub(line));
    }

    /// <summary>A server's or loadout's name as one folder name in the ZIP. A name that gives something away is blanked like a line.</summary>
    public string Component(string name, string fallback)
    {
        if (IsPrivate(name))
            return fallback;
        var counts = Counts;
        string safe = new([.. Scrub(name).Select(letter => char.IsControl(letter) || "/\\:*?\"<>|".Contains(letter) ? '-' : letter)]);
        Counts = counts;
        safe = LauncherText.Prefix(safe.Trim(' ', '.'), 64).Trim(' ', '.');
        return MediaName.SafeComponent(safe) ? safe : fallback;
    }

    // The parts.

    private static string Lines(string text, Func<string, string> blank) => string.Join('\n', text.Split('\n').Select(blank));

    private string LeftOut(string mark)
    {
        Counts = Counts with { LeftOut = Counts.LeftOut + 1 };
        return mark;
    }

    private bool IsPrivate(string line) => CrashReporting.HasPrivateWord(line) || CarriesKey(line) || HasSecret(line);

    private string Scrub(string line)
    {
        if (line.Contains("://", StringComparison.Ordinal))
        {
            // The first match may be the sign-in part, with the rest of the same address after it.
            string address = LinkSecret().Replace(LinkSecret().Replace(line, "$1"), "$1");
            if (address != line)
                Counts = Counts with { Passwords = Counts.Passwords + 1 };
            line = address;
        }
        return Name(Account(CrashReporting.HideHomes(line, owner.Profile), counted: HasAccount(line)));
    }

    private bool HasAccount(string line) => CrashReporting.HideHomes(line, owner.Profile) != line;

    private string Account(string line, bool counted)
    {
        string blanked = account is not null && line.Contains(owner.UserName.Trim(), StringComparison.OrdinalIgnoreCase)
            ? account.Replace(line, NameMark) : line;
        if (counted || blanked != line)
            Counts = Counts with { Accounts = Counts.Accounts + 1 };
        return blanked;
    }

    private string Name(string line)
    {
        string plain = CrashReporting.WithoutColors(line);
        if (names is null || !names.IsMatch(plain))
            return line;
        Counts = Counts with { Names = Counts.Names + 1 };
        return names.Replace(plain, NameMark);
    }

    [GeneratedRegex("""\bset[asu]?\s+(?:g_password|rcon_password|rconPassword|sv_privatePassword|password)\s+(?:"([^"]*)"|([^\s;"]+))""", Options)]
    private static partial Regex SetPassword();
    [GeneratedRegex("""\brcon\s+login\s+"?([^\s;"]+)""", Options)]
    private static partial Regex RconLogin();
    [GeneratedRegex("""\bset[asu]?\s+name\s+(?:"([^"]*)"|([^\s;"]+))""", Options)]
    private static partial Regex SetName();
    [GeneratedRegex("""\b(set[asu]?\s+\w*(?:password|passwd|secret|token)\w*\s+)(?:"[^"]+"|[^\s;"]+)""", Options)]
    private static partial Regex ServerPassword();
    [GeneratedRegex("""\bset[asu]?\s+\w+\s+"(?:\[password omitted\])?"(?=\s|;|$)""", Options)]
    private static partial Regex BlankedSetting();
    [GeneratedRegex("""(?<=://)[^/@\s"';]+@|(?<=://)([^\s"';?#]+)[?#][^\s"';]*""", Options)]
    private static partial Regex LinkSecret();
    [GeneratedRegex("password|token|secret", Options)]
    private static partial Regex SecretKey();
}
