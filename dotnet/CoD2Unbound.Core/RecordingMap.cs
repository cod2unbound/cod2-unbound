using System.Collections.Immutable;
using System.Globalization;

namespace CoD2Unbound.Core;

// The map of a recording in words, and its time line. RecordingPlaces.cs knows who was where. The other launchers say
// the same; tests/launcher/fixtures/core-parity holds them to it.

/// <summary>What a map's words are about: who recorded, and how much of the time each side is there.</summary>
public sealed class RecordingMapWords
{
    public const string Reading = "Reading where everyone was…";
    public const string NoPicture = "This map isn’t on this computer, so there is no picture of it. Players, paths and kills are still shown.";
    public const string NoPlaces = "Where everyone was couldn’t be read from this recording. Its rounds, kills and players are all here.";

    private readonly string who;
    private readonly int players;

    /// <param name="names">The cleaned name of every player.</param>
    public RecordingMapWords(RecordingMoment moment, IReadOnlyDictionary<int, string> names)
    {
        Recorder = moment.Places.Recorder is { } recorder ? RecordingText.Isolated(RecordingText.Plain(names.GetValueOrDefault(recorder, "Player"))) : null;
        who = Recorder ?? "the player who recorded";
        Shares = [.. moment.Places.Stays.Select(stay => stay.Side).Distinct().Select(side => (side, moment.Share(side)))];
        players = moment.Everyone.Length;
    }

    /// <summary>The name of the player who recorded, as it is shown.</summary>
    public string? Recorder { get; }
    public ImmutableArray<(PlaceSide Side, PlaceShare Share)> Shares { get; }

    public static string? SideName(PlaceSide side) => side switch { PlaceSide.Allies => "Allies", PlaceSide.Axis => "Axis", _ => null };

    /// <summary>“0:09 ago”, “Dead”. Empty for somebody who is on the map.</summary>
    public static string PresenceWord(PlayerMark mark) => mark.Presence switch
    {
        Presence.Lost => RecordingText.Time(mark.Since) + " ago",
        Presence.Unseen => "Not seen yet",
        Presence.Dead => "Dead",
        _ => ""
    };

    /// <summary>The same in the list of players, as Narrator reads it.</summary>
    public static string SpokenPresence(string name, PlayerMark mark, bool upstairs)
    {
        string here = mark.Presence switch
        {
            Presence.Seen => "on the map",
            Presence.Lost => $"last seen {RecordingText.SpokenTime(mark.Since)} ago",
            Presence.Unseen => "not seen yet",
            _ => "dead"
        };
        return $"{name}, {here}{(upstairs && mark.Presence != Presence.Dead ? ", upstairs" : "")}";
    }

    /// <summary>“4 alive”: those who can be seen and those who can't.</summary>
    public static string Alive(IEnumerable<PlayerMark> marks) =>
        string.Create(CultureInfo.InvariantCulture, $"{marks.Count(mark => mark.Presence != Presence.Dead)} alive");

    /// <summary>Under a side's name. Empty when nearly nothing of it is missing.</summary>
    public static string ShareWord(PlaceShare share) => share.IsComplete ? "" : string.Create(CultureInfo.InvariantCulture, $"On the map {share.Percent}% of the time");

    public PlaceShare Share(PlaceSide side) => Shares.FirstOrDefault(entry => entry.Side == side).Share;

    /// <summary>Those of whom something is missing: one side, or “the others”.</summary>
    private string? Missing
    {
        get
        {
            PlaceSide[] sides = [.. Shares.Where(entry => !entry.Share.IsComplete).Select(entry => entry.Side)];
            return sides.Length == 0 ? null : (sides.Length == 1 ? SideName(sides[0]) : null) ?? "the others";
        }
    }

    /// <summary>Under the list of players.</summary>
    public string Foot(bool narrow) =>
        players == 1 ? $"Only {who} is in this recording."
        : Missing is not { } missing ? "Every living player is in this recording all the time."
        : narrow ? $"Hollow: last known place. The server sent {missing} only near {who} or in sight."
        : $"The server sent {missing} only when they were near {who} or in sight. A hollow dot is the last known place; a path breaks off where nothing was sent.";

    /// <summary>“13 rounds”, “round 7”; empty in a mode without rounds.</summary>
    public static string Rounds(int count, int? chosen) =>
        chosen is { } round ? string.Create(CultureInfo.InvariantCulture, $"round {round}") : count == 0 ? "" : Counted(count, "round");

    /// <summary>Whether places may be missing from a heat map: it is drawn in dots then. The one who recorded was always there.</summary>
    public bool IsPartial(string? player, PlaceSide? side) =>
        (player is null || RecordingText.Isolated(RecordingText.Plain(player)) != Recorder) && (side is { } of ? !Share(of).IsComplete : Missing is not null);

    /// <summary>The two lines under a heat map: what it shows, and what it can't.</summary>
    /// <param name="player">The name of the one it is of.</param>
    public (string Shows, string Lacks) Heat(HeatKind kind, string? player, PlaceSide? side, string rounds, int count, int placed)
    {
        string? one = player is null ? null : RecordingText.Isolated(RecordingText.Plain(player)), team = side is { } of ? SideName(of) : null;
        string whom = one ?? team ?? "everyone", start = whom == "everyone" ? "Everyone" : whom, after = rounds.Length == 0 ? "" : ", " + rounds;
        if (kind == HeatKind.Places)
        {
            if (IsPartial(player, side))
                return ($"Where {whom} {(one is null && team is not null ? "were" : "was")} seen{after}", $"A place without dots may only mean that {who} wasn’t near.");
            bool own = (one is not null && one == Recorder) || whom == "everyone";
            return ($"Where {whom} spent their time{after}", own ? "" : $"{start} {(one is null ? "are" : "is")} in this recording all the time that {who} lived.");
        }
        string some = one ?? "a player", sign = kind == HeatKind.Kills ? $"a dot is where {some} stood" : $"a cross is where {some} fell";
        return (string.Create(CultureInfo.InvariantCulture, $"{start} · {Counted(count, kind == HeatKind.Kills ? "kill" : "death")}, {placed} with a place · {sign}"),
            count == placed ? "" : $"A kill has a place only if the server was sending that player to {who} just then.");
    }

    /// <summary>Over the heat map of a side's places when much of its time is missing.</summary>
    public string? HeatNote(HeatKind kind, string? player, PlaceSide? side) =>
        kind == HeatKind.Places && player is null && side is { } of && SideName(of) is { } name && Shares.Any(entry => entry.Side == of) && !Share(of).IsComplete
            ? string.Create(CultureInfo.InvariantCulture, $"This is {Share(of).Percent}% of {name}’{(of == PlaceSide.Axis ? "s" : "")} time. The recording doesn’t hold the rest.") : null;

    /// <summary>The moment as Narrator reads it, when it asks.</summary>
    public static string SpokenMoment(RecordingMoment moment, long time, int? round)
    {
        var marks = moment.Players(time);
        List<string> words = [RecordingText.SpokenTime(time)];
        if (round is { } number)
            words.Add(string.Create(CultureInfo.InvariantCulture, $"round {number}"));
        PlaceSide[] sides = [PlaceSide.Allies, PlaceSide.Axis, PlaceSide.None];
        words.AddRange(sides.Where(side => marks.Any(mark => mark.Side == side)).Select(side => (SideName(side) is { } name ? name + " " : "") + Alive(marks.Where(mark => mark.Side == side))));
        if (moment.Places.Marks.Any(mark => mark.What == PlaceMarkKind.Bomb && mark.Start <= time && time < mark.End))
            words.Add("bomb planted");
        return string.Join(", ", words);
    }

    /// <summary>The score before a round: “Allies 4 – 2 Axis”. Empty when the recording doesn't say.</summary>
    public static string ScoreBefore(RecordingFacts facts, int part, int round)
    {
        var rounds = part >= 0 && part < facts.Parts.Length ? facts.Parts[part].Rounds : [];
        int index = Array.FindIndex(rounds, item => item.Number == round);
        if (index <= 0)
            return index == 0 && round == 1 ? "Allies 0 – 0 Axis" : "";
        return rounds[index - 1] is { Allies: { } allies, Axis: { } axis } ? string.Create(CultureInfo.InvariantCulture, $"Allies {allies} – {axis} Axis") : "";
    }

    private static string Counted(int value, string word) => string.Create(CultureInfo.InvariantCulture, $"{value} {word}{(value == 1 ? "" : "s")}");
}

/// <summary>The whole recording, one piece after the other: rounds, and what lies between them.</summary>
/// <param name="Label">“7”, “Toujane · 1”, “9, cut off”; empty between rounds and in a mode without them.</param>
/// <param name="Round">Null for what lies between rounds.</param>
public sealed record RecordingSegment(int Part, long Start, long End, string Label = "", int? Round = null, bool Cut = false)
{
    public static ImmutableArray<RecordingSegment> All(RecordingFacts facts, IReadOnlyList<int> shown, bool stopsEarly)
    {
        var result = ImmutableArray.CreateBuilder<RecordingSegment>();
        foreach (int id in shown.Where(id => id >= 0 && id < facts.Parts.Length))
        {
            var part = facts.Parts[id];
            string name = shown.Count > 1 ? MapCatalog.DisplayName(part.Map) : "";
            if (part.Rounds.Length == 0)
            {
                result.Add(new(id, part.Start, part.End, name));
                continue;
            }
            long at = part.Start;
            for (int index = 0; index < part.Rounds.Length; index++)
            {
                var round = part.Rounds[index];
                if (round.Start > at)
                    result.Add(new(id, at, round.Start));
                bool cut = stopsEarly && id == shown[^1] && index == part.Rounds.Length - 1 && round.End is null;
                result.Add(new(id, round.Start, round.Until,
                    string.Create(CultureInfo.InvariantCulture, $"{(name.Length > 0 && index == 0 ? name + " · " : "")}{round.Number}{(cut ? ", cut off" : "")}"), round.Number, cut));
                at = round.Until;
            }
            if (at < part.End)
                result.Add(new(id, at, part.End));
        }
        return result.ToImmutable();
    }

    /// <summary>Where Previous Round goes: to the start of this one, or, when that was just now, to the one before.</summary>
    public static long Previous(ImmutableArray<RecordingSegment> all, long time) =>
        all.LastOrDefault(piece => piece.Round is not null && piece.Start < time - 2000)?.Start ?? (all.Length > 0 ? all[0].Start : 0);

    /// <summary>Null after the last one.</summary>
    public static long? Next(ImmutableArray<RecordingSegment> all, long time) => all.FirstOrDefault(piece => piece.Round is not null && piece.Start > time)?.Start;
}

/// <summary>A name that wants to stand at a mark of the map. Lengths are pixels of the screen.</summary>
/// <param name="X">The middle of the mark.</param>
/// <param name="Half">Half of the text's width.</param>
/// <param name="Lines">Two for a player who was seen last: “0:09 ago” stands under the name.</param>
/// <param name="Rank">0 is somebody the player follows or points at, 1 who recorded, 2 the living, 3 the last seen, 4 the dead.</param>
public readonly record struct MapNameWish(int Player, double X, double Y, double Half, int Lines, int Rank)
{
    /// <summary>How far a mark reaches from its middle, and what a name needs more before it comes back, so that none flickers.</summary>
    private const double Reach = 9, Spare = 4;

    private (double Left, double Top, double Right, double Bottom) Box(bool above)
    {
        double height = 14 * Lines, top = above ? Y - 14 - height : Y + 14;
        return (X - Half, top, X + Half, top + height);
    }

    /// <summary>Which names are written, and whether each stands above its mark instead of below. A name that would cover another
    /// one or a mark is left out; the list beside the map has them all. One that was there keeps its place while it fits.</summary>
    public static Dictionary<int, bool> Place(IReadOnlyCollection<MapNameWish> wishes, IReadOnlyDictionary<int, bool> before)
    {
        var placed = new Dictionary<int, bool>();
        var boxes = new List<(double Left, double Top, double Right, double Bottom)>();
        foreach (var wish in wishes.OrderBy(wish => wish.Rank).ThenBy(wish => wish.Player))
        {
            bool known = before.TryGetValue(wish.Player, out bool last);
            bool Fits(bool above)
            {
                var (left, top, right, bottom) = wish.Box(above);
                double room = known && last == above ? 0 : Spare;
                return boxes.TrueForAll(taken => left - room >= taken.Right || right + room <= taken.Left || top >= taken.Bottom || bottom <= taken.Top)
                    && wishes.All(other => other.Player == wish.Player || left - room >= other.X + Reach || right + room <= other.X - Reach
                        || top - room >= other.Y + Reach || bottom + room <= other.Y - Reach);
            }
            if (!Fits(last))
            {
                if (Fits(!last))
                    last = !last;
                else if (wish.Rank != 0)
                    continue;
            }
            placed[wish.Player] = last;
            boxes.Add(wish.Box(last));
        }
        return placed;
    }
}

/// <summary>The map's colours, 0xRRGGBB. The floors have the most light a dark screen needs to tell them from walls and holes;
/// the players stand out from all of it.</summary>
/// <param name="Ground">In the order of <see cref="GroundKind"/>.</param>
/// <param name="Halo">Around marks and names.</param>
/// <param name="None">Players in a mode without teams.</param>
/// <param name="Heat">From little to much.</param>
public sealed record MapTones(int Outside, int Wall, ImmutableArray<int> Ground, int Text, int Dim, int Halo, int Site, int Allies, int Axis, int None, int Bomb, ImmutableArray<int> Heat)
{
    public static readonly MapTones Dark = new(0x14170F, 0x1D2017, [0x504C3D, 0x465336, 0x5B4634, 0x5A574C, 0x615840, 0x666B6D, 0x4C5356, 0x2A4649],
        0xF3ECDC, 0xA9A28F, 0x14170F, 0xF3ECDC, 0x5B9BF0, 0xE0803A, 0xCFC6B1, 0xE8C478, [0x6B5327, 0xA37C37, 0xE2BD72, 0xFFF1CF]);
    public static readonly MapTones Light = new(0xDDD3BD, 0xB5AA8C, [0xF4EDDC, 0xE2E5C8, 0xEED9BD, 0xE6E2D6, 0xF3E6C2, 0xFFFFFF, 0xDFE3E2, 0xC9DDE0],
        0x1F1E17, 0x615E51, 0xFBF7EC, 0x26251D, 0x2A5DB0, 0xB4481A, 0x55523F, 0x8A5A12, [0xC9B98A, 0xA3873F, 0x6B4A12, 0x33230A]);
    private static readonly int[] Channels = [16, 8, 0];

    public int Side(PlaceSide side) => side switch { PlaceSide.Allies => Allies, PlaceSide.Axis => Axis, _ => None };

    /// <summary>What a cell of the plan looks like: its kind of ground, the higher the lighter.</summary>
    public static int GroundTone(byte value, bool dark)
    {
        var tones = dark ? Dark : Light;
        if (MapPlan.GroundOf(value) is not { } ground)
            return value == 1 ? tones.Wall : tones.Outside;
        int tone = tones.Ground[(int)ground.Kind], shine = dark ? 2400 + (45 * ground.Level) : 2790 + (11 * ground.Level);
        return Channels.Aggregate(0, (all, shift) => all | (Math.Min(255, (tone >> shift & 255) * shine / 3000) << shift));
    }

    /// <summary>The colour of a strength in a heat map, from 1 to 255, and how much it covers, in 255ths.</summary>
    public (int Tone, int Cover) HeatTone(byte strength)
    {
        int step = Math.Min(2, strength * 3 / 255), rest = (strength * 3) - (step * 255);
        int tone = Channels.Aggregate(0, (all, shift) =>
        {
            int one = Heat[step] >> shift & 255, other = Heat[step + 1] >> shift & 255;
            return all | ((one + ((other - one) * rest / 255)) << shift);
        });
        return (tone, 64 + (strength * 153 / 255));
    }
}
