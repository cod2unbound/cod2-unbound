using System.Collections.Immutable;
using System.Text;
using System.Text.RegularExpressions;

namespace CoD2Unbound.Core;

public sealed partial class GameSessionLog(IEnumerable<string> secrets, string home)
{
    public const int SessionLimit = 10;
    public const int FileLimit = 4 * 1024 * 1024;
    public const int TotalLimit = 20 * 1024 * 1024;
    private const int LineLimit = 16_384;
    private ImmutableHashSet<string> secrets = secrets.Where(secret => secret.Length > 0)
        .ToImmutableHashSet(StringComparer.Ordinal);
    private readonly List<byte> pending = new();
    private int written;
    private bool dropping;
    private bool finished;
    // Passwords read from lines of this log, and what finds them in the lines after. Only the drain uses them.
    private readonly HashSet<string> typed = new(StringComparer.Ordinal);
    private Regex? typedWords;

    public void Protect(string secret)
    {
        if (secret.Length != 0)
            ImmutableInterlocked.Update(ref secrets, values => values.Add(secret));
    }

    // Call from the single drain owned by the native adapter. The sink writes these bytes only
    // to the private verified file, with no second unfiltered output path.
    public ImmutableArray<byte> Append(ReadOnlySpan<byte> input, bool complete = false)
    {
        if (finished || written >= FileLimit)
            return [];
        var output = ImmutableArray.CreateBuilder<byte>();
        foreach (byte value in input)
        {
            if (value == 10)
            {
                WriteLine(output);
                if (written >= FileLimit)
                    break;
            }
            else if (!dropping && pending.Count < LineLimit)
                pending.Add(value);
            else
                dropping = true;
        }
        if (complete)
        {
            if ((dropping || pending.Count > 0) && written < FileLimit)
                WriteLine(output);
            finished = true;
        }
        return output.ToImmutable();
    }

    private void WriteLine(ImmutableArray<byte>.Builder output)
    {
        string text = dropping ? "[Long output line omitted]" : FilterTyped(Encoding.UTF8.GetString(pending.ToArray()));
        byte[] line = Encoding.UTF8.GetBytes(text + "\n");
        if (line.Length > FileLimit - 64 - written)
        {
            output.AddRange("[Session log reached its 4 MiB limit; later output omitted.]\n"u8);
            written = FileLimit;
        }
        else
        {
            output.AddRange(line);
            written += line.Length;
        }
        dropping = false;
        pending.Clear();
    }

    private string FilterTyped(string line)
    {
        // More than any player types; only a server's chat could ask for more.
        if (typed.Count < 200)
        {
            int before = typed.Count;
            typed.UnionWith(PasswordsSetIn(line));
            if (typed.Count != before)
                typedWords = ProblemReportBlanker.SecretWords(typed);
        }
        return typedWords is not null && (typedWords.IsMatch(line) || typedWords.IsMatch(CrashReporting.WithoutColors(line)))
            ? PrivateMark : Filter(line, Volatile.Read(ref secrets), home);
    }

    /// <summary>The passwords a log's lines set or show.</summary>
    internal static IEnumerable<string> PasswordsSetIn(string log) =>
        log.Split('\n').Where(line => line.Contains("password", StringComparison.OrdinalIgnoreCase) || line.Contains("login", StringComparison.OrdinalIgnoreCase))
            .SelectMany(line => new[] { SetPassword(), RconLogin(), TypedPassword(), ShownPassword() }.SelectMany(pattern => pattern.Matches(line)))
            .SelectMany(match => match.Groups.Values.Skip(1)).Select(group => group.Value.Trim()).Where(value => value.Length > 0);

    // The Mac launcher's GameSessionLog.passwords(setIn:) has the same patterns in the same order.
    private const string PasswordName = "(?:g_password|rcon_password|rconPassword|sv_privatePassword|password)";
    private const string PasswordValue = """(?:"([^"]*)"|([^\s;"][^;"]*))""";
    [GeneratedRegex(@"\bset[asu]?\s+" + PasswordName + @"\s+" + PasswordValue, RegexOptions.IgnoreCase | RegexOptions.CultureInvariant)]
    private static partial Regex SetPassword();
    [GeneratedRegex("""\brcon\s+login\s+(?:"([^"]*)"|([^\s;"]+))""", RegexOptions.IgnoreCase | RegexOptions.CultureInvariant)]
    private static partial Regex RconLogin();
    // What the player types follows a "]"; the setting's name alone is a command.
    [GeneratedRegex("""(?:^\]|^\].*?[;"])\s*[/\\]?""" + PasswordName + @"\s+" + PasswordValue, RegexOptions.IgnoreCase | RegexOptions.CultureInvariant)]
    private static partial Regex TypedPassword();
    // What the game answers when only the name is typed.
    [GeneratedRegex("\"" + PasswordName + @""" is:\s*""(.*?)(?:\^7)?"" default:", RegexOptions.IgnoreCase | RegexOptions.CultureInvariant)]
    private static partial Regex ShownPassword();

    internal const string PrivateMark = "[Private connection or key details omitted]", AddressMark = "[address omitted]";

    public static string Filter(string line, IEnumerable<string> secrets, string home) =>
        CrashReporting.IsPrivate(line, secrets) ? PrivateMark : CrashReporting.RedactWindows(line, home) ?? "[Private details omitted]";

    /// <summary>Server, master and local addresses and links become <see cref="AddressMark"/>; the line around them stays,
    /// so a join or map change can still be followed. An address split by colour codes counts, and its line then loses them.</summary>
    internal static string HideAddresses(string line)
    {
        string plain = CrashReporting.WithoutColors(line);
        string hidden = Links().Replace(plain, AddressMark);
        hidden = ResolvedName().Replace(hidden, AddressMark);
        hidden = BracketedAddress().Replace(hidden, AddressMark);
        hidden = AddressWithPort().Replace(hidden, AddressMark);
        hidden = Address().Replace(hidden, AddressMark);
        hidden = LongAddress().Replace(hidden, AddressMark);
        return hidden == plain ? line : hidden;
    }

    // The Mac launcher's GameSessionLog.withoutAddresses has the same patterns in the same order.
    [GeneratedRegex("""[A-Za-z][A-Za-z0-9+.-]*://[^\s"'<>]+""", RegexOptions.CultureInvariant)]
    private static partial Regex Links();
    [GeneratedRegex(@"^[^\s]+(?= resolved to )", RegexOptions.CultureInvariant)]
    private static partial Regex ResolvedName();
    [GeneratedRegex(@"\[[0-9A-Fa-f:.]*:[0-9A-Fa-f:.]*(?:%[A-Za-z0-9]+)?\](?::[0-9]{1,5})?", RegexOptions.CultureInvariant)]
    private static partial Regex BracketedAddress();
    [GeneratedRegex(@"(?<![0-9A-Za-z.])[0-9]{1,3}(?:\.[0-9]{1,3}){3}:[0-9]{1,5}(?![0-9])", RegexOptions.CultureInvariant)]
    private static partial Regex AddressWithPort();
    // Four single digits (CoD2x 1.4.6.8) are a version number, not an address.
    [GeneratedRegex(@"(?<![0-9A-Za-z.])(?![0-9]\.[0-9]\.[0-9]\.[0-9](?!\.?[0-9]))[0-9]{1,3}(?:\.[0-9]{1,3}){3}(?!\.?[0-9])", RegexOptions.CultureInvariant)]
    private static partial Regex Address();
    // An IPv6 address without brackets: eight groups, or fewer around a "::" with a digit somewhere. A time of day is neither.
    [GeneratedRegex(@"(?<![\w:])(?:(?:[0-9A-Fa-f]{1,4}:){7}[0-9A-Fa-f]{1,4}|(?=[0-9A-Fa-f:]*[0-9])(?:[0-9A-Fa-f]{1,4}:){1,7}:(?:[0-9A-Fa-f]{1,4}(?::[0-9A-Fa-f]{1,4}){0,6})?)(?:%[A-Za-z0-9]+)?(?![\w:])", RegexOptions.CultureInvariant)]
    private static partial Regex LongAddress();

    public static ImmutableArray<string> Prune(string prefix, string current, IEnumerable<MediaFile> files)
    {
        var removed = ImmutableArray.CreateBuilder<string>();
        int count = 1;
        long bytes = FileLimit;
        foreach (var file in files.Where(file => file.Name != current && MediaName.SafeComponent(file.Name) &&
            file.Name.StartsWith(prefix + "-", StringComparison.Ordinal) && file.Name.EndsWith(".log", StringComparison.Ordinal))
            .OrderByDescending(file => file.Name, StringComparer.Ordinal))
        {
            long size = Math.Max(0, file.Bytes ?? 0);
            if (count >= SessionLimit || size > TotalLimit - bytes)
                removed.Add(file.Name);
            else
            {
                count++;
                bytes += size;
            }
        }
        return removed.ToImmutable();
    }
}
