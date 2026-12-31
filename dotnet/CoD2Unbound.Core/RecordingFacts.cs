using System.Collections.Immutable;
using System.Globalization;
using System.Text;
using System.Text.Json;
using System.Text.Json.Serialization;

namespace CoD2Unbound.Core;

// What happened in one recording. The file can come from a stranger, so the launcher never reads it: the program
// demofacts does and answers in JSON (format 1). Here: checking its answer. RecordingPage.cs has the words.
// Names out of a recording are text only. Never log them, send them or use them in a path.

/// <summary>Text out of a recording, made fit to stand beside the launcher's own words.</summary>
public static class RecordingText
{
    /// <summary>The longest name shown anywhere, in characters after the colour codes.</summary>
    private const int NameLimit = 128;

    /// <summary>A name without anything that could move or hide other text: no control, formatting or direction
    /// characters, no line breaks, and at most two marks on a letter. The game's colour codes stay.</summary>
    public static string Clean(string text, int limit = NameLimit * 3)
    {
        var result = new StringBuilder();
        int marks = 0, count = 0;
        foreach (var rune in text.EnumerateRunes())
        {
            switch (Rune.GetUnicodeCategory(rune))
            {
                case UnicodeCategory.Control or UnicodeCategory.Format or UnicodeCategory.LineSeparator or UnicodeCategory.ParagraphSeparator
                    or UnicodeCategory.Surrogate or UnicodeCategory.PrivateUse or UnicodeCategory.OtherNotAssigned:
                    continue;
                case UnicodeCategory.NonSpacingMark or UnicodeCategory.EnclosingMark or UnicodeCategory.SpacingCombiningMark:
                    if (++marks > 2)
                        continue;
                    break;
                default:
                    marks = 0;
                    break;
            }
            result.Append(rune);
            if (++count >= limit)
                break;
        }
        return result.ToString().Trim();
    }

    /// <summary>A name in runs of one colour, cut to the limit. Empty when nothing of it can be shown.</summary>
    public static ImmutableArray<ColorRun> Runs(string text)
    {
        var all = QuakeColors.Runs(Clean(text));
        bool cut = all.Sum(run => Length(run.Text)) > NameLimit;
        // A name that is cut says so.
        int left = cut ? NameLimit - 1 : NameLimit;
        var runs = ImmutableArray.CreateBuilder<ColorRun>();
        foreach (var run in all)
        {
            if (left <= 0)
                break;
            string part = LauncherText.Prefix(run.Text, left);
            left -= Length(part);
            if (cut && left == 0)
                part += "…";
            if (part.Length > 0)
                runs.Add(new(part, run.Code));
        }
        return runs.All(run => string.IsNullOrWhiteSpace(run.Text)) ? [] : runs.ToImmutable();
    }

    public static string Plain(string text) => string.Concat(Runs(text).Select(run => run.Text));

    /// <summary>Keeps a name's own direction inside it, so a name written from right to left can't turn the words beside
    /// it round (Unicode's first strong isolate).</summary>
    public static string Isolated(string text) => "\u2068" + text + "\u2069";

    /// <summary>12:20, or 1:02:30 from an hour on.</summary>
    public static string Time(long milliseconds)
    {
        long seconds = Math.Max(0, milliseconds) / 1000;
        return seconds < 3600 ? FormattableString.Invariant($"{seconds / 60}:{seconds % 60:00}")
            : FormattableString.Invariant($"{seconds / 3600}:{seconds / 60 % 60:00}:{seconds % 60:00}");
    }

    /// <summary>The same time as Narrator reads it.</summary>
    public static string SpokenTime(long milliseconds)
    {
        long seconds = Math.Max(0, milliseconds) / 1000;
        (long Value, string Unit)[] parts = [(seconds / 3600, "hour"), (seconds / 60 % 60, "minute"), (seconds % 60, "second")];
        return string.Join(' ', parts.Where(part => part.Value > 0 || (part.Unit == "second" && seconds == 0))
            .Select(part => FormattableString.Invariant($"{part.Value} {part.Unit}{(part.Value == 1 ? "" : "s")}")));
    }

    /// <summary>“Toujane · Search &amp; Destroy”, from the names the server gave them.</summary>
    public static string Place(string map, string mode) =>
        GameModes.Long(Clean(mode, 32)) is not "—" and var name ? $"{MapCatalog.DisplayName(map)} · {name}" : MapCatalog.DisplayName(map);

    private static int Length(string text) => StringInfo.ParseCombiningCharacters(text).Length;
}

/// <summary>Only the fields the launcher shows; others are skipped, as the format asks.</summary>
public sealed record RecordingFacts
{
    public sealed record Player { public required int Id { get; init; } public required string Name { get; init; } public string? Team { get; init; } }
    public sealed record Round
    {
        public required int Number { get; init; }
        public required long Start { get; init; }
        public long? End { get; init; }
        public required long Until { get; init; }
        public int? Allies { get; init; }
        public int? Axis { get; init; }
        public string? Winner { get; init; }
        public string? How { get; init; }
        /// <summary>False: the recording began inside the round.</summary>
        public bool? StartSeen { get; init; }
        /// <summary>Who was on a side from its start until it was decided.</summary>
        public int[]? Played { get; init; }
    }
    public sealed record Kill
    {
        public required long Time { get; init; }
        public int? Round { get; init; }
        public required int Victim { get; init; }
        public string? VictimTeam { get; init; }
        public int? Attacker { get; init; }
        public string? AttackerTeam { get; init; }
        public string? WeaponName { get; init; }
        public string? Way { get; init; }
        public required bool WithBomb { get; init; }
        public bool? TeamKill { get; init; }
    }
    /// <summary>What a player fired and threw in one round, or outside of one.</summary>
    public sealed record FiredRow { public required int Player { get; init; } public required long Shots { get; init; } public required long Grenades { get; init; } }
    public sealed record ScoreRow { public required int Player { get; init; } public string? Team { get; init; } public required int Score { get; init; } public required int Deaths { get; init; } }
    public sealed record LastScoreboard { public required ScoreRow[] Rows { get; init; } }
    public sealed record Part
    {
        public required string Map { get; init; }
        public required string Mode { get; init; }
        public required string Server { get; init; }
        public required long Start { get; init; }
        public required long End { get; init; }
        public int? Recorder { get; init; }
        public required Round[] Rounds { get; init; }
        public required Kill[] Kills { get; init; }
        public required long[][] KillCams { get; init; }
        public LastScoreboard? Scoreboard { get; init; }
        public FiredRow[]? Fired { get; init; }
    }

    public required string Edition { get; init; }
    public required string Version { get; init; }
    public required long Length { get; init; }
    public required Player[] Players { get; init; }
    public sealed record ChatLine(long Time, bool Team, string Text);
    public ChatLine[]? Chat { get; init; }
    public required Part[] Parts { get; init; }

    /// <summary>Nothing missing inside the lists, and times a page can work with: whole, in order, and small enough to
    /// add up (two weeks at most).</summary>
    internal bool Plausible => Fits(Length) &&
        (Chat is null || (Whole(Chat) && Chat.All(line => Fits(line.Time) && line.Text is not null))) && Whole(Players) && Parts.Length > 0 && Whole(Parts) && Parts.All(part =>
        Fits(part.Start) && Fits(part.End) && part.Start <= part.End && Whole(part.Rounds) && Whole(part.Kills) &&
        (part.Scoreboard is null || Whole(part.Scoreboard.Rows)) &&
        part.Rounds.All(round => Fits(round.Start) && Fits(round.Until) && Fits(round.End ?? round.Start)) && part.Kills.All(kill => Fits(kill.Time)) &&
        (part.Fired is null || (Whole(part.Fired) && part.Fired.All(entry => Fits(entry.Shots) && Fits(entry.Grenades)))));

    private static bool Fits(long time) => time is >= 0 and <= 1_209_600_000;
    private static bool Whole<T>(T?[] list) where T : class => Array.TrueForAll(list, item => item is not null);
}

/// <summary>What the program printed and how it ended.</summary>
public sealed record RecordingAnswer(byte[] Output, int Status)
{
    /// <summary>The program gives up by itself after 20 seconds and prints what it has.</summary>
    public static readonly TimeSpan TimeLimit = TimeSpan.FromSeconds(25);
    public const int SizeLimit = 8 << 20;
}

/// <summary>Runs the program on one recording. Cancelling ends it at once. Null when it did not end by itself within the
/// limits, or couldn't be started.</summary>
public interface IRecordingReader
{
    bool Available { get; }
    Task<RecordingAnswer?> ReadAsync(string recording, bool header, CancellationToken cancellationToken);
    /// <summary>Where everyone was.</summary>
    Task<RecordingAnswer?> ReadPlacesAsync(string recording, CancellationToken cancellationToken);
}

public enum RecordingState
{
    Loading,
    Facts,
    /// <summary>The file ends early or is damaged further on; everything before that is there.</summary>
    StopsEarly,
    /// <summary>More than the program lists; the game still plays all of it.</summary>
    TooLong,
    CannotBeRead,
    /// <summary>Made by a version of the game that can't be played here.</summary>
    OtherVersion
}

/// <summary>What the page of one recording shows.</summary>
public sealed record RecordingReading(RecordingState State, RecordingFacts? Facts = null, string Version = "")
{
    public static RecordingReading From(RecordingAnswer? answer)
    {
        var unreadable = new RecordingReading(RecordingState.CannotBeRead);
        if (answer is not { Status: 0 or 1 } || Decode(answer.Output, RecordingJson.Default.RecordingEnvelope) is not { Format: 1 } envelope ||
            envelope.Readable != (answer.Status == 0))
            return unreadable;
        if (envelope is { Stopped: "otherVersion", Readable: false })
            return RecordingText.Clean(envelope.Version ?? "", 16) is { Length: > 0 } version ? new(RecordingState.OtherVersion, Version: version) : unreadable;
        if (!envelope.Readable || envelope.Stopped == "header" ||
            Decode(answer.Output, RecordingJson.Default.RecordingFacts) is not { Plausible: true } facts)
            return unreadable;
        return new(envelope.Stopped switch
        {
            "cut" or "damaged" => RecordingState.StopsEarly,
            "limit" => RecordingState.TooLong,
            _ => RecordingState.Facts
        }, facts);
    }

    internal static T? Decode<T>(byte[] json, System.Text.Json.Serialization.Metadata.JsonTypeInfo<T> type) where T : class
    {
        try { return JsonSerializer.Deserialize(json, type); }
        catch (Exception error) when (error is JsonException or InvalidOperationException) { return null; }
    }
}

/// <summary>The first message of a recording: what its row in the list says.</summary>
public sealed record RecordingHeader(string Map, string Mode, string Server)
{
    public static RecordingHeader? From(RecordingAnswer? answer) =>
        answer is { Status: 0 } && RecordingReading.Decode(answer.Output, RecordingJson.Default.RecordingEnvelope) is { Format: 1, Readable: true, Map: { } map } envelope &&
        MapCatalog.Key(map) is not null ? new(map, RecordingText.Clean(envelope.Mode ?? "", 32), RecordingText.Clean(envelope.Server ?? "")) : null;
}

internal sealed record RecordingEnvelope
{
    public required int Format { get; init; }
    public required bool Readable { get; init; }
    public required string Stopped { get; init; }
    public string? Version { get; init; }
    public string? Map { get; init; }
    public string? Mode { get; init; }
    public string? Server { get; init; }
}

[JsonSourceGenerationOptions(PropertyNamingPolicy = JsonKnownNamingPolicy.CamelCase, RespectNullableAnnotations = true)]
[JsonSerializable(typeof(RecordingFacts))]
[JsonSerializable(typeof(RecordingEnvelope))]
[JsonSerializable(typeof(RecordingHeaderRecord))]
internal sealed partial class RecordingJson : JsonSerializerContext;

// Apart from the one above: both answers have parts and kills of their own.
[JsonSourceGenerationOptions(PropertyNamingPolicy = JsonKnownNamingPolicy.CamelCase, RespectNullableAnnotations = true)]
[JsonSerializable(typeof(PlacesAnswer))]
[JsonSerializable(typeof(PlanAnswer))]
internal sealed partial class RecordingMapJson : JsonSerializerContext;
