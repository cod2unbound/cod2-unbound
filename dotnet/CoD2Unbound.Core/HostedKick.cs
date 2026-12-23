using System.Collections.Immutable;
using System.Text.RegularExpressions;

namespace CoD2Unbound.Core;

public enum HostedKickOutcome { Kicked, Gone, Alike, Changed, NoAnswer }

/// <summary>Kick on a running server. A player goes by number: a name can hold anything, <c>all</c> and a
/// made-up row included. <c>tempBanClient</c> is the engine's <c>kick</c> with a number: the player is out, and stays
/// out for <c>sv_kickBanTime</c>, 5 minutes, when the server knows who comes back. A CoD2x server always does, by the
/// number each player's machine sends. An Original 1.3 server knows players by their CD key, which nobody checks on the
/// local network. The Mac launcher's HostedKick has the same rules.</summary>
public static partial class HostedKick
{
    internal const string ListEnd = "\n\n";
    private const string Ruler = "--- ----- ---- ------ --------------- ------- --------------------- ----- -----\n";
    private const string RowEndPattern = @"\^7 *-?[0-9]+ +[^ \n]+ +-?[0-9]+ +-?[0-9]+\n";

    /// <summary>When a kicked player can join again, as the end of a sentence.</summary>
    public static string JoinAgain(HostedServer server) =>
        "can join again" + (server.Engine == GameEdition.Cod2x || server.Reach == HostedReach.Listed ? " after 5 minutes" : "");

    /// <summary>What the host is told; nothing when the player was kicked.</summary>
    public static string? Notice(HostedKickOutcome outcome) => outcome switch
    {
        HostedKickOutcome.Gone => "That player left or changed their name. Nobody was kicked.",
        HostedKickOutcome.Alike => "Players with the same name can’t be told apart right now. Nobody was kicked.",
        HostedKickOutcome.Changed => "The players on the server just changed. Nobody was kicked. Try again.",
        HostedKickOutcome.NoAnswer => "The server didn’t answer. Nobody was kicked.",
        _ => null
    };

    /// <summary>Asks for the numbers, compares with who is there right before the kick, and starts over once when
    /// someone came or left in between. <paramref name="command"/> runs on the admin channel and keeps its pace;
    /// <paramref name="status"/> is the open <c>getstatus</c>.</summary>
    internal static async Task<HostedKickOutcome> RunAsync(HostedStatusPlayer player, ImmutableArray<HostedStatusPlayer> shown,
        Func<string, Task<string?>> command, Func<Task<string?>> status)
    {
        var outcome = HostedKickOutcome.NoAnswer;
        for (int attempt = 0; attempt < 2; attempt++)
        {
            if (await command("status").ConfigureAwait(false) is not { } console || await status().ConfigureAwait(false) is not { } now)
            {
                outcome = HostedKickOutcome.NoAnswer;
                continue;
            }
            var (match, number) = Match(player, shown, now, console);
            if (match == HostedKickOutcome.Kicked)
                return await command(FormattableString.Invariant($"tempBanClient {number}")).ConfigureAwait(false) is null
                    ? HostedKickOutcome.NoAnswer : HostedKickOutcome.Kicked;
            if (match != HostedKickOutcome.Changed)
                return match;
            outcome = match;
        }
        return outcome;
    }

    /// <summary>The number of the player whose row was clicked, with <c>Kicked</c>, or why there is none.
    /// <paramref name="shown"/> is the list it was clicked in.</summary>
    internal static (HostedKickOutcome Outcome, int Number) Match(HostedStatusPlayer player, ImmutableArray<HostedStatusPlayer> shown,
        string now, string console)
    {
        int place = -1;
        for (int i = 0; i < shown.Length && place < 0; i++)
            if (shown[i].Id == player.Id && shown[i].Name == player.Name)
                place = i;
        if (place < 0)
            return (HostedKickOutcome.Gone, 0);
        if (HostedStatus.Parse(now) is not { } parsed)
            return (HostedKickOutcome.Changed, 0);

        var before = shown.Where(row => row.Name == player.Name).ToArray();
        var after = parsed.Players.Where(row => row.Name == player.Name).ToArray();
        if (after.Length == 0)
            return (HostedKickOutcome.Gone, 0);
        HostedStatusPlayer found;
        if (before.Length == 1 && after.Length == 1)
            found = after[0];
        else if (parsed.Players.Select(row => row.Name).SequenceEqual(shown.Select(row => row.Name), StringComparer.Ordinal))
            found = parsed.Players[place];
        else
        {
            // Equal names in a list that changed: the score tells them apart, or nothing does. Pings move too much.
            int score = shown[place].Score;
            var same = after.Where(row => row.Score == score).ToArray();
            if (before.Count(row => row.Score == score) != 1 || same.Length != 1)
                return (HostedKickOutcome.Alike, 0);
            found = same[0];
        }
        return Numbers(now, console) is { } numbers && numbers.TryGetValue(found.Id, out int number)
            ? (HostedKickOutcome.Kicked, number) : (HostedKickOutcome.Changed, 0);
    }

    /// <summary>The player number behind each line of <c>getstatus</c>, or null when the two answers don't fit
    /// together. Either one alone can be led astray by a name with quotes, line breaks or a whole row in it, so they
    /// are read side by side: a name ends only where it ends in both.</summary>
    internal static Dictionary<int, int>? Numbers(string now, string console)
    {
        var lines = now.Split('\n').Skip(2).ToList();
        if (lines is [.., ""])
            lines.RemoveAt(lines.Count - 1);
        int at = console.IndexOf(Ruler, StringComparison.Ordinal);
        if (at < 0)
            return null;
        at += Ruler.Length;
        var result = new Dictionary<int, int>();
        int line = 0;
        while (RowStart().Match(console, at) is { Success: true } start)
        {
            int name = start.Index + start.Length;
            if (start.Groups[2].Value == "ZMBI")
            {
                // Already leaving: getstatus doesn't list it.
                if (Leaving().Match(console, name) is not { Success: true } left)
                    return null;
                at = left.Index + left.Length;
                continue;
            }
            int next = -1, last = line;
            for (; last < lines.Count; last++)
            {
                string joined = string.Join('\n', lines.Skip(line).Take(last - line + 1));
                if (StatusStart().Match(joined) is not { Success: true } open)
                    return null;
                if (joined.Length <= open.Length || joined[^1] != '"')
                    continue;
                string candidate = joined[open.Length..^1];
                if (string.CompareOrdinal(console, name, candidate, 0, candidate.Length) == 0 && name + candidate.Length <= console.Length &&
                    RowEnd().Match(console, name + candidate.Length) is { Success: true } end)
                {
                    next = end.Index + end.Length;
                    break;
                }
            }
            if (next < 0)
                return null;
            int number = int.Parse(start.Groups[1].ValueSpan, System.Globalization.CultureInfo.InvariantCulture);
            for (; line <= last; line++)
                result[line] = number;
            at = next;
        }
        return line == lines.Count && console.AsSpan(at).SequenceEqual("\n") ? result : null;
    }

    // The engine's own columns (SV_Status_f): number, score, ping or state, guid and one space, then the name.
    [GeneratedRegex(@"\G {0,2}([0-9]{1,3}) +-?[0-9]+ +(CNCT|ZMBI|-?[0-9]+) +-?[0-9]+ ", RegexOptions.CultureInvariant)]
    private static partial Regex RowStart();
    [GeneratedRegex(@"\G" + RowEndPattern, RegexOptions.CultureInvariant)]
    private static partial Regex RowEnd();
    [GeneratedRegex(@"\G[\s\S]*?" + RowEndPattern, RegexOptions.CultureInvariant)]
    private static partial Regex Leaving();
    [GeneratedRegex(@"\A-?[0-9]+ -?[0-9]+ """, RegexOptions.CultureInvariant)]
    private static partial Regex StatusStart();
}
