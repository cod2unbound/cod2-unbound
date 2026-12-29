using System.Globalization;
using System.Runtime.InteropServices;
using System.Text;
using CoD2Unbound.Core;
using Microsoft.Win32.SafeHandles;

namespace CoD2Unbound.Linux;

// Only form 1 of src/PC/qcommon/last_minute.c. No directory scan, general log
// reader or free text. Reject the entire file when a single field is unfamiliar.
internal static class LinuxLastMinute
{
    private const int Events = 256, Width = 160, Limit = (Events + 6) * Width;

    internal static List<(string Name, string Text)> Read(string? home, CancellationToken token)
    {
        List<(string, string)> result = [];
        if (string.IsNullOrEmpty(home)) return result;
        for (int slot = 1; slot <= 5; slot++)
        {
            token.ThrowIfCancellationRequested();
            string name = FormattableString.Invariant($"last-minute-{slot}.log");
            try
            {
                using var input = LinuxGameFiles.Open(home, "logs/" + name);
                if (!Inspect(input, out var before)) continue;
                byte[] data = new byte[(int)before.Size];
                input.ReadExactly(data);
                if (input.ReadByte() != -1 || !Inspect(input, out var after) ||
                    before.Size != after.Size || before.Changed != after.Changed || before.Nanos != after.Nanos ||
                    data.Any(b => b != '\n' && (b is < 32 or > 126))) continue;
                string text = Encoding.ASCII.GetString(data);
                if (MatchesForm(text) && !ProblemReportBlanker.CarriesKey(text))
                    result.Add(("logs/last-minute/" + name, text));
            }
            catch (Exception error) when (error is IOException or UnauthorizedAccessException)
            {
                // Missing, unreadable or still being written. The rest of the report can be saved.
            }
        }
        return result;
    }

    private static bool Inspect(FileStream file, out Statx value)
    {
        // LinuxGameFiles already pins a regular file and refuses links at each
        // directory. Also exclude hard links, other owners and oversized files.
        const int emptyPath = 0x1000;
        const uint fields = 4 | 8 | 0x80 | 0x200;
        return StatxAt(file.SafeFileHandle, "", emptyPath, fields, out value) == 0 &&
            (value.Mask & fields) == fields && value.Links == 1 && value.Uid == EffectiveUser() &&
            value.Size is > 0 and <= Limit;
    }

    [StructLayout(LayoutKind.Explicit, Size = 256)]
    private struct Statx
    {
        [FieldOffset(0)] internal uint Mask;
        [FieldOffset(16)] internal uint Links;
        [FieldOffset(20)] internal uint Uid;
        [FieldOffset(40)] internal long Size;
        [FieldOffset(96)] internal long Changed;
        [FieldOffset(104)] internal uint Nanos;
    }

    [DllImport("libc", EntryPoint = "statx")]
    private static extern int StatxAt(SafeFileHandle file, string name, int flags, uint mask, out Statx entry);

    [DllImport("libc", EntryPoint = "geteuid")]
    private static extern uint EffectiveUser();

    internal static bool MatchesForm(string text)
    {
        if (text.Length > Limit || !text.EndsWith('\n')) return false;
        string[] lines = text[..^1].Split('\n');
        if (lines.Length < 4 || lines.Length > Events + 6 || lines.Any(line => line.Length >= Width) ||
            lines[0] != "The last minute of the game, form 1" || lines[1] is not ("edition cod2x" or "edition original") ||
            !DateTime.TryParseExact(lines[2], "'started 'yyyy-MM-dd HH:mm:ss' UTC'", CultureInfo.InvariantCulture,
                DateTimeStyles.None, out _)) return false;

        // A crash or freeze can interrupt either of the two summary lines.
        int first = 3;
        if (lines[first].Split(' ') is ["state", var state, "since", var since] && State(state) && Seconds(since)) first++;
        if (first < lines.Length && lines[first].Split(' ') is ["last", "frame", var frame] && Seconds(frame)) first++;
        int end = lines.Length;
        if (lines[^1] is "crash" or "freeze") end--;
        else if (first >= end || lines[^1].Split(' ') is not [_, "error", _, _]) return false;
        if (end - first > Events) return false;
        for (int i = first; i < end; i++)
        {
            int space = lines[i].IndexOf(' ');
            if (space <= 0 || !Seconds(lines[i][..space]) || !Event(lines[i][(space + 1)..].Split(' '))) return false;
        }
        return true;
    }

    private static bool State(string value) => value is "disconnected" or "cinematic" or "logo" or "connecting" or
        "challenging" or "connected" or "loading" or "primed" or "active" or "playing-recording" or "unknown";

    private static bool Number(string value) =>
        int.TryParse(value, NumberStyles.AllowLeadingSign, CultureInfo.InvariantCulture, out int number) &&
        value == number.ToString(CultureInfo.InvariantCulture);

    private static bool Field(string text, string field) =>
        text.StartsWith(field, StringComparison.Ordinal) && Number(text[field.Length..]);

    private static bool Seconds(string value) => value.Length is >= 5 and <= 11 && value[^4] == '.' &&
        value[^3..].All(char.IsAsciiDigit) && value[0] != '-' && Number(value[..^4]) &&
        (value.Length < 11 || string.CompareOrdinal(value, "2147483.647") <= 0);

    private static bool Rate(string value) => value.StartsWith("rate=", StringComparison.Ordinal) &&
        value.Length >= 8 && value[^2] == '.' && char.IsAsciiDigit(value[^1]) && Number(value[5..^2]);

    private static bool Event(string[] words) => words switch
    {
        ["state", var state] => State(state),
        ["state", "active", var load] => Field(load, "load="),
        ["map", "load"] or ["download", "web" or "game"] => true,
        ["download", "end", var bytes, var total] => Field(bytes, "bytes=") && Field(total, "of="),
        ["slow-frames", var count, var longest, .. var window] => Field(count, "count=") &&
            Field(longest, "longest=") && window is [] or ["window=shown" or "window=hidden"],
        ["players", var joined, var left, var now] => Field(joined, "joined=") && Field(left, "left=") && Field(now, "now="),
        ["connection", var seconds, var snapshots, var rate, var late, var dropped, var clock, .. var tail] =>
            seconds.StartsWith("seconds=", StringComparison.Ordinal) && Seconds(seconds[8..]) &&
            Field(snapshots, "snapshots=") && Rate(rate) && Field(late, "late=") && Field(dropped, "dropped=") &&
            Field(clock, "clock=") && (tail.Length == 1 || tail.Length == 2 && Field(tail[0], "ping=")) && Field(tail[^1], "players="),
        ["error", "fatal" or "drop" or "server" or "disconnect" or "script" or "text" or "unknown", var reason] =>
            reason is "reason=other" or "reason=server-closed" or "reason=left" or "reason=server-silent" or
                "reason=timed-out-at-server" or "reason=kicked" or "reason=server-full" or "reason=bad-challenge" or
                "reason=client-commands" or "reason=server-commands" or "reason=server-message" or "reason=lost-commands" or
                "reason=changed-files" or "reason=missing-archive" or "reason=missing-file" or "reason=key" or
                "reason=map-version" or "reason=script-runtime" or "reason=script-compile" or "reason=download" or
                "reason=disk-full" or "reason=bad-message",
        _ => false
    };
}
