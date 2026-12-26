using System.Collections.Immutable;

namespace CoD2Unbound.Core;

// Where everyone was in a recording, for the map from above. The program demofacts answers with places four times a
// second (--places); here they are unpacked and checked, and here is what the page may say about a moment, a stretch of
// time and a heat map. All of it counts in whole numbers, so every launcher comes to the same;
// tests/launcher/fixtures/core-parity holds them to it.

public readonly record struct MapPoint(int X, int Y, int Z);

public enum PlaceSide { None, Allies, Axis }

public enum PlaceMarkKind { SiteA, SiteB, Bomb, Mark }

/// <summary>A stretch of time; its end is not in it.</summary>
public readonly record struct RecordedSpan(long Start, long End)
{
    public bool Contains(long time) => Start <= time && time < End;
}

/// <summary>One player's places, or one grenade's, in the order of time. The arrays go together.</summary>
/// <param name="Looks">Where the player looks: 256 steps, 0 is east, 64 is north.</param>
/// <param name="Sides">The side at each place.</param>
public sealed record PlacePath(long[] Times, MapPoint[] Points, byte[] Looks, PlaceSide[] Sides)
{
    /// <summary>The last place whose time is not after <paramref name="time"/>, or -1.</summary>
    public int Last(long time)
    {
        int low = 0, high = Times.Length;
        while (low < high)
        {
            int middle = (low + high) / 2;
            if (Times[middle] <= time)
                low = middle + 1;
            else
                high = middle;
        }
        return low - 1;
    }

    /// <summary>Whether a player or a grenade went from one place to the next, and nothing is missing between them.</summary>
    public bool Linked(int index)
    {
        if (index < 0 || index + 1 >= Times.Length)
            return false;
        long apart = Times[index + 1] - Times[index], x = Points[index + 1].X - Points[index].X, y = Points[index + 1].Y - Points[index].Y;
        return apart <= RecordingPlaces.Gap && (x * x) + (y * y) <= 4 * apart * apart;
    }

    internal (MapPoint At, int Look) Between(int index, long time)
    {
        var at = Points[index];
        int look = Looks[index] * 16;
        if (!Linked(index) || Times[index + 1] <= Times[index])
            return (at, look);
        var next = Points[index + 1];
        long passed = time - Times[index], whole = Times[index + 1] - Times[index];
        int Part(int one, int other) => (int)(one + ((other - one) * passed / whole));
        // The short way around.
        int turn = ((Looks[index + 1] * 16) - look + 6144) % 4096 - 2048;
        return (new(Part(at.X, next.X), Part(at.Y, next.Y), Part(at.Z, next.Z)), (int)((look + (turn * passed / whole) + 4096) % 4096));
    }

    internal ImmutableArray<ImmutableArray<Trailed>> Trail(long time, long from, MapPoint now)
    {
        var pieces = ImmutableArray.CreateBuilder<ImmutableArray<Trailed>>();
        var piece = ImmutableArray.CreateBuilder<Trailed>();
        void End()
        {
            if (piece.Count > 1)
                pieces.Add(piece.ToImmutable());
            piece.Clear();
        }
        int last = Last(time);
        for (int index = Last(from - 1) + 1; index <= last; index++)
        {
            piece.Add(new(Points[index], time - Times[index]));
            if (index < last && !Linked(index))
                End();
        }
        piece.Add(new(now, 0));
        End();
        return pieces.ToImmutable();
    }
}

/// <param name="Ago">How long ago.</param>
public readonly record struct Trailed(MapPoint At, long Ago);

/// <summary>From when to when a player was in the match on one side.</summary>
public sealed record PlaceStay(int Player, PlaceSide Side, long Start, long End);
public sealed record PlaceMark(long Start, long End, PlaceMarkKind What, MapPoint At);
/// <summary>A kill of the recording's own list, with what is known of the two places.</summary>
public sealed record PlacedKill(long Time, int Victim, int? Attacker, MapPoint? VictimAt, MapPoint? AttackerAt);

/// <summary>The places on one map of a recording.</summary>
public sealed record RecordingPlaces
{
    /// <summary>Two places belong together when they are at most this far apart in time, and no farther than a player or a
    /// grenade goes.</summary>
    public const int Gap = 750;
    public const int Held = 500, TrailLength = 5000, KillLine = 2000, Feed = 5000, Step = 500, Cell = 32, Complete = 99;
    /// <summary>As far as a map can go from its middle.</summary>
    private const int Reach = 32000;

    public required long Start { get; init; }
    public required long End { get; init; }
    /// <summary>Who made the recording.</summary>
    public int? Recorder { get; init; }
    /// <summary>From the start of each round until the next one begins. Empty in a mode without rounds.</summary>
    public required ImmutableArray<RecordedSpan> Rounds { get; init; }
    public required ImmutableDictionary<int, PlacePath> Players { get; init; }
    public required ImmutableArray<PlaceStay> Stays { get; init; }
    public required ImmutableArray<PlacePath> Flights { get; init; }
    public required ImmutableArray<PlacedKill> Kills { get; init; }
    public required ImmutableArray<PlaceMark> Marks { get; init; }
    public required ImmutableArray<long> Planted { get; init; }
    public required ImmutableArray<RecordedSpan> KillCams { get; init; }

    /// <summary>The side a player was on, or none when that isn't known.</summary>
    public PlaceSide SideOf(int player, long time) => Stays.LastOrDefault(stay => stay.Player == player && stay.Start <= time)?.Side ?? PlaceSide.None;

    /// <summary>The places of every map of the recording, in the order of its list. Null when there is no answer that fits.</summary>
    public static ImmutableArray<RecordingPlaces>? Read(RecordingAnswer? answer, IReadOnlyList<RecordingFacts.Part> parts)
    {
        if (answer is not { Status: 0 } || RecordingReading.Decode(answer.Output, RecordingMapJson.Default.PlacesAnswer) is not { Format: 1, Readable: true } found ||
            found.Parts.Length != parts.Count)
            return null;
        try { return [.. found.Parts.Zip(parts, From)]; }
        catch (FormatException) { return null; }
    }

    /// <summary>One map's places beside what the list says about it. The two answers are about the same file, so they have to
    /// agree.</summary>
    private static RecordingPlaces From(PlacesAnswer.Part? found, RecordingFacts.Part part)
    {
        static bool Fits(long time) => time is >= 0 and <= 1_209_600_000;
        static bool Whole<T>(T?[] list) where T : class => Array.TrueForAll(list, item => item is not null);
        if (found is null || found.Start != part.Start || found.Kills.Length != part.Kills.Length || !Whole(found.Tracks) || !Whole(found.Stays) || !Whole(found.Flights) ||
            !Whole(found.Kills) || !Whole(found.Objectives) || !Array.TrueForAll(found.Stays, stay => Fits(stay.Start) && Fits(stay.End)) ||
            !Array.TrueForAll(found.Objectives, mark => Fits(mark.Start) && Fits(mark.End)) || !Array.TrueForAll(found.Planted, Fits) ||
            !Array.TrueForAll(found.KillCams, cam => cam is { Length: 2 }))
            throw new FormatException();
        var players = ImmutableDictionary.CreateBuilder<int, PlacePath>();
        foreach (var entry in found.Tracks)
        {
            var path = Track(entry.Places, part.Start, part.End, Side(entry.Team));
            if (players.TryGetValue(entry.Player, out var before))
            {
                // A player who was on both sides, one after the other.
                if (before.Times.LastOrDefault() > path.Times.FirstOrDefault())
                    throw new FormatException();
                path = new([.. before.Times, .. path.Times], [.. before.Points, .. path.Points], [.. before.Looks, .. path.Looks], [.. before.Sides, .. path.Sides]);
            }
            players[entry.Player] = path;
        }
        return new()
        {
            Start = part.Start, End = part.End, Recorder = part.Recorder,
            // The last moment of the recording belongs to its last round.
            Rounds = [.. part.Rounds.Select(round => new RecordedSpan(round.Start, round.Until == part.End ? round.Until + 1 : round.Until))],
            Players = players.ToImmutable(),
            Stays = [.. found.Stays.Select(stay => new PlaceStay(stay.Player, Side(stay.Team), stay.Start, stay.End))],
            Flights = [.. found.Flights.Select(text => Track(text, part.Start, part.End, PlaceSide.None))],
            Kills = [.. found.Kills.Zip(part.Kills, (places, kill) => new PlacedKill(kill.Time, kill.Victim, kill.Attacker, Point(places.Victim), Point(places.Attacker)))],
            Marks = [.. found.Objectives.Select(mark => new PlaceMark(mark.Start, mark.End, mark.What switch
            {
                "siteA" => PlaceMarkKind.SiteA,
                "siteB" => PlaceMarkKind.SiteB,
                "bomb" => PlaceMarkKind.Bomb,
                "mark" => PlaceMarkKind.Mark,
                _ => throw new FormatException()
            }, Point(mark.At) ?? throw new FormatException()))],
            Planted = [.. found.Planted],
            KillCams = [.. found.KillCams.Select(cam => new RecordedSpan(cam[0], cam[1]))]
        };
    }

    private static PlaceSide Side(string? team) => team switch { "allies" => PlaceSide.Allies, "axis" => PlaceSide.Axis, _ => PlaceSide.None };

    private static MapPoint? Point(int[]? numbers) => numbers is null ? null
        : numbers.Length == 3 && Array.TrueForAll(numbers, number => number is >= -Reach and <= Reach) ? new(numbers[0], numbers[1], numbers[2]) : throw new FormatException();

    /// <summary>A track: from each place to the next the time and the three steps, seven bits a byte and folded, then the
    /// look.</summary>
    private static PlacePath Track(string text, long start, long end, PlaceSide side)
    {
        byte[] bytes = Convert.FromBase64String(text);
        List<long> times = [];
        List<MapPoint> points = [];
        List<byte> looks = [];
        int at = 0;
        long time = start;
        long Number()
        {
            long value = 0;
            for (int shift = 0; shift < 35 && at < bytes.Length; shift += 7)
            {
                byte next = bytes[at++];
                value |= (long)(next & 127) << shift;
                if (next < 128)
                    return (value & 1) == 1 ? ~(value >> 1) : value >> 1;
            }
            throw new FormatException();
        }
        long x = 0, y = 0, z = 0;
        while (at < bytes.Length)
        {
            long step = Number();
            time += step;
            if (step < 0 || time > end)
                throw new FormatException();
            x += Number();
            y += Number();
            z += Number();
            if (x is < -Reach or > Reach || y is < -Reach or > Reach || z is < -Reach or > Reach || at == bytes.Length)
                throw new FormatException();
            times.Add(time);
            points.Add(new((int)x, (int)y, (int)z));
            looks.Add(bytes[at++]);
        }
        var sides = new PlaceSide[times.Count];
        Array.Fill(sides, side);
        return new([.. times], [.. points], [.. looks], sides);
    }
}

internal sealed record PlacesAnswer
{
    internal sealed record Track { public required int Player { get; init; } public string? Team { get; init; } public required string Places { get; init; } }
    internal sealed record Stay { public required int Player { get; init; } public string? Team { get; init; } public required long Start { get; init; } public required long End { get; init; } }
    internal sealed record Kill { public int[]? Victim { get; init; } public int[]? Attacker { get; init; } }
    internal sealed record Objective { public required long Start { get; init; } public required long End { get; init; } public required string What { get; init; } public required int[] At { get; init; } }
    internal sealed record Part
    {
        public required long Start { get; init; }
        public required Track[] Tracks { get; init; }
        public required Stay[] Stays { get; init; }
        public required string[] Flights { get; init; }
        public required Kill[] Kills { get; init; }
        public required Objective[] Objectives { get; init; }
        public required long[] Planted { get; init; }
        public required long[][] KillCams { get; init; }
    }
    public required int Format { get; init; }
    public required bool Readable { get; init; }
    public required string Stopped { get; init; }
    public required Part[] Parts { get; init; }
}

/// <summary>Seen: the server was sending this player. Lost: it wasn't; the last place is known. Unseen: not seen in this
/// round yet.</summary>
public enum Presence { Seen, Lost, Unseen, Dead }

/// <param name="At">Null when no place is known.</param>
/// <param name="Look">4,096 steps around, 0 is east and 1,024 north.</param>
/// <param name="Since">Milliseconds since the last place, or since the death.</param>
public sealed record PlayerMark(int Player, PlaceSide Side, Presence Presence, MapPoint? At = null, int Look = 0, long Since = 0);
public sealed record FlightMark(MapPoint At, ImmutableArray<ImmutableArray<Trailed>> Way);
public readonly record struct PlaceShare(long Seen, long All)
{
    /// <summary>In whole hundredths, never more than there is. Null when nobody was there to be seen.</summary>
    public int? Percent => All == 0 ? null : (int)(Seen * 100 / All);
    public bool IsComplete => (Percent ?? 100) >= RecordingPlaces.Complete;
}

/// <summary>What can be said about one map at any moment.</summary>
public sealed class RecordingMoment
{
    private readonly ILookup<int, PlacedKill> deaths;
    private readonly ILookup<int, PlaceStay> stays;

    public RecordingMoment(RecordingPlaces places)
    {
        Places = places;
        deaths = places.Kills.ToLookup(kill => kill.Victim);
        stays = places.Stays.ToLookup(stay => stay.Player);
        Everyone = [.. stays.Select(group => group.Key).Order()];
    }

    public RecordingPlaces Places { get; }
    /// <summary>The players of the list, by number.</summary>
    public ImmutableArray<int> Everyone { get; }

    /// <summary>The place of the round a moment lies in, or -1.</summary>
    public int RoundAt(long time)
    {
        for (int index = Places.Rounds.Length - 1; index >= 0; index--)
            if (Places.Rounds[index].Contains(time))
                return index;
        return -1;
    }

    /// <summary>What happened before this moment's round, or before its warm-up, says nothing about it.</summary>
    private long Begun(long time) => RoundAt(time) is >= 0 and var round ? Places.Rounds[round].Start
        : Places.Rounds.Aggregate(Places.Start, (begun, round) => round.End <= time ? Math.Max(begun, round.End) : begun);

    /// <summary>Null while the player isn't in the match.</summary>
    public PlayerMark? Player(int player, long time) => Player(player, time, Begun(time));

    private PlayerMark? Player(int player, long time, long begun)
    {
        if (stays[player].LastOrDefault(stay => stay.Start <= time) is not { } stay || time > stay.End)
            return null;
        var path = Places.Players.GetValueOrDefault(player);
        int index = path?.Last(time) ?? -1;
        if (index >= 0 && path!.Times[index] < begun)
            index = -1;
        long seen = index >= 0 ? path!.Times[index] : -1;
        if (deaths[player].LastOrDefault(kill => kill.Time <= time && kill.Time >= begun) is { } death && seen <= death.Time)
            return new(player, stay.Side, Presence.Dead, death.VictimAt, 0, time - death.Time);
        if (path is null || index < 0)
            return new(player, stay.Side, Presence.Unseen);
        var (at, look) = path.Between(index, time);
        bool here = path.Linked(index) || time - seen <= RecordingPlaces.Held;
        return new(player, stay.Side, here ? Presence.Seen : Presence.Lost, at, look, here ? 0 : time - seen);
    }

    public ImmutableArray<PlayerMark> Players(long time)
    {
        long begun = Begun(time);
        return [.. Everyone.Select(player => Player(player, time, begun)).OfType<PlayerMark>()];
    }

    /// <summary>The way of the last seconds, up to where the player is now, in pieces: a new one after a place that is
    /// missing.</summary>
    public ImmutableArray<ImmutableArray<Trailed>> Trail(int player, long time) =>
        Places.Players.GetValueOrDefault(player) is { } path && Player(player, time) is { Presence: Presence.Seen, At: { } at }
            ? path.Trail(time, Math.Max(Begun(time), time - RecordingPlaces.TrailLength), at) : [];

    /// <summary>The grenades in the air, each with its way so far.</summary>
    public ImmutableArray<FlightMark> Flights(long time)
    {
        var flights = ImmutableArray.CreateBuilder<FlightMark>();
        foreach (var path in Places.Flights)
        {
            int index = path.Last(time);
            if (index < 0 || (time - path.Times[index] > RecordingPlaces.Gap && index + 1 == path.Times.Length))
                continue;
            var at = path.Between(index, time).At;
            flights.Add(new(at, path.Trail(time, path.Times[0], at)));
        }
        return flights.ToImmutable();
    }

    /// <summary>Bomb sites and the bomb. The last ones stay until the end of the recording.</summary>
    public ImmutableArray<PlaceMark> Marks(long time) =>
        [.. Places.Marks.Where(mark => mark.Start <= time && (time < mark.End || (mark.End == Places.End && time <= mark.End)))];

    /// <summary>The kills whose line is drawn, and those named in the corner, the newest last.</summary>
    public ImmutableArray<PlacedKill> Recent(long time, long within)
    {
        long begun = Begun(time);
        return [.. Places.Kills.Where(kill => kill.Time <= time && time - kill.Time <= within && kill.Time >= begun)];
    }

    /// <summary>How much of the time of this side's living players is on the map, counted while the player who recorded
    /// lived; that player isn't counted. A server sends the rest of it only to those who watch somebody else.</summary>
    public PlaceShare Share(PlaceSide side, RecordedSpan? span = null)
    {
        var (start, end) = span ?? new(Places.Start, Places.End);
        int[] playing = [.. Everyone.Where(player => player != Places.Recorder)];
        long seen = 0, all = 0;
        for (long time = (start + RecordingPlaces.Step - 1) / RecordingPlaces.Step * RecordingPlaces.Step; time < end; time += RecordingPlaces.Step)
        {
            if ((Places.Rounds.Length > 0 && RoundAt(time) < 0) || Places.KillCams.Any(cam => cam.Contains(time)))
                continue;
            long begun = Begun(time);
            if (Places.Recorder is { } recorder && Player(recorder, time, begun) is not { Presence: Presence.Seen })
                continue;
            foreach (int player in playing)
            {
                if (Player(player, time, begun) is not { } mark || mark.Side != side || mark.Presence == Presence.Dead)
                    continue;
                all++;
                if (mark.Presence == Presence.Seen)
                    seen++;
            }
        }
        return new(seen, all);
    }
}

public enum HeatKind { Places, Kills, Deaths }

/// <summary>One player, one side, or with neither everyone.</summary>
public readonly record struct HeatOf(int? Player = null, PlaceSide? Side = null)
{
    internal bool Wants(int player, PlaceSide side) => Player is { } one ? player == one : Side is not { } wanted || side == wanted;
}

/// <summary>Cells of 32 units from the north-west corner, going east, then south.</summary>
/// <param name="Strengths">0 for a cell that isn't drawn, up to 255 for the busiest ones.</param>
/// <param name="Points">Where the kills or deaths happened that have a place.</param>
/// <param name="Count">All of them. For places, how many there are.</param>
public sealed record RecordingHeat(int Left, int Top, int Columns, int Rows, byte[] Strengths, ImmutableArray<MapPoint> Points, int Count)
{
    /// <summary>Each place is spread over the cells beside its own; the busiest two hundredths count as one strength.</summary>
    public static RecordingHeat Of(RecordingPlaces places, HeatKind kind, HeatOf of, RecordedSpan? span = null)
    {
        var (start, end) = span ?? new(places.Start, places.End);
        List<MapPoint> points = [];
        int count = 0;
        if (kind == HeatKind.Places)
        {
            foreach (var (player, path) in places.Players)
                for (int index = path.Last(start - 1) + 1; index < path.Times.Length && path.Times[index] < end; index++)
                    if (of.Wants(player, path.Sides[index]))
                        points.Add(path.Points[index]);
            count = points.Count;
        }
        else
        {
            foreach (var kill in places.Kills)
            {
                if (kill.Time < start || kill.Time >= end || (kind == HeatKind.Kills ? kill.Attacker : kill.Victim) is not { } player ||
                    (kind == HeatKind.Kills && player == kill.Victim) || !of.Wants(player, places.SideOf(player, kill.Time)))
                    continue;
                count++;
                if ((kind == HeatKind.Kills ? kill.AttackerAt : kill.VictimAt) is { } at)
                    points.Add(at);
            }
        }
        if (points.Count == 0)
            return new(0, 0, 0, 0, [], [], count);
        static int CellOf(int value) => (int)Math.Floor((double)value / RecordingPlaces.Cell);
        // Two cells more on each side, for what spreads there.
        int west = points.Min(point => CellOf(point.X)) - 2, north = points.Max(point => CellOf(point.Y)) + 2;
        int columns = points.Max(point => CellOf(point.X)) - west + 3, rows = north - points.Min(point => CellOf(point.Y)) + 3;
        long[] counts = new long[columns * rows];
        foreach (var point in points)
            counts[((north - CellOf(point.Y)) * columns) + CellOf(point.X) - west]++;
        long[] values = Spread(Spread(counts, 1), columns), sorted = [.. values.Where(value => value > 0).Order()];
        long most = sorted[(sorted.Length - 1) * 98L / 100];
        // Less than an eighth of that is left out: it would only be a haze.
        byte[] strengths = Array.ConvertAll(values, value => value * 8 < most ? (byte)0 : (byte)Math.Min(255, value * 255 / most));
        return new(west * RecordingPlaces.Cell, (north + 1) * RecordingPlaces.Cell, columns, rows, strengths, kind == HeatKind.Places ? [] : [.. points], count);
    }

    private static long[] Spread(long[] values, int step)
    {
        ReadOnlySpan<int> weights = [1, 4, 6, 4, 1];
        long[] result = new long[values.Length];
        // The two empty cells at each edge keep this inside.
        for (int index = 0; index < values.Length; index++)
            for (int place = 0; values[index] > 0 && place < weights.Length; place++)
                result[index + ((place - 2) * step)] += values[index] * weights[place];
        return result;
    }
}

public enum GroundKind { Earth, Grass, Wood, Stone, Sand, Snow, Metal, Water }

/// <summary>The map from above: cells from the north-west corner, row by row.</summary>
/// <param name="Unit">One cell, in units of the game.</param>
/// <param name="Ground">0 is outside, 1 a wall; the others name a kind and one of 31 heights.</param>
/// <param name="Upstairs">The floors above another.</param>
public sealed record MapPlan(int Left, int Top, int Unit, int Width, int Height, int Low, int High, byte[] Ground, byte[]? Upstairs)
{
    public const int Levels = 31;
    /// <summary>The largest plan the program draws is this many cells wide and high.</summary>
    private const int MostSide = 4096;
    private static readonly string[] Kinds = ["earth", "grass", "wood", "stone", "sand", "snow", "metal", "water"];

    /// <summary>From the program that draws it (tools/mapplan). Null when there is none.</summary>
    public static MapPlan? From(RecordingAnswer? answer)
    {
        static bool Near(int value) => value is >= -1_000_000 and <= 1_000_000;
        if (answer is not { Status: 0 } || RecordingReading.Decode(answer.Output, RecordingMapJson.Default.PlanAnswer) is not { Format: 1, Levels: Levels } plan ||
            !plan.Kinds.SequenceEqual(Kinds) || plan.Width is < 1 or > MostSide || plan.Height is < 1 or > MostSide || plan.Unit is < 1 or > 1024 || plan.Low >= plan.High ||
            !Near(plan.Left) || !Near(plan.Top) || !Near(plan.Low) || !Near(plan.High))
            return null;
        int count = plan.Width * plan.Height;
        if (Cells(plan.Ground, count) is not { } ground)
            return null;
        byte[]? upstairs = plan.Upstairs is { } text ? Cells(text, count) : null;
        return plan.Upstairs is not null && upstairs is null ? null
            : new(plan.Left, plan.Top, plan.Unit, plan.Width, plan.Height, plan.Low, plan.High, ground, upstairs);
    }

    private static byte[]? Cells(string text, int count)
    {
        byte[] pairs;
        try { pairs = Convert.FromBase64String(text); }
        catch (FormatException) { return null; }
        byte[] result = new byte[count];
        int at = 0;
        for (int index = 0; index + 1 < pairs.Length; index += 2)
        {
            int length = pairs[index] + 1;
            if (at + length > count || pairs[index + 1] >= 2 + (Kinds.Length * Levels))
                return null;
            Array.Fill(result, pairs[index + 1], at, length);
            at += length;
        }
        return at == count && pairs.Length % 2 == 0 ? result : null;
    }

    /// <summary>Which kind of ground a cell is and how high, from 0 to 30; null for a wall and what is outside.</summary>
    public static (GroundKind Kind, int Level)? GroundOf(byte value) =>
        value >= 2 && value < 2 + (Kinds.Length * Levels) ? ((GroundKind)((value - 2) / Levels), (value - 2) % Levels) : null;

    /// <summary>Whether somebody at this place is on an upper floor: nearer to it than to the ground below.</summary>
    public bool IsUpstairs(MapPoint point)
    {
        if (Upstairs is null || point.X < Left || point.Y > Top)
            return false;
        int column = (point.X - Left) / Unit, row = (Top - point.Y) / Unit;
        if (column >= Width || row >= Height || GroundOf(Upstairs[(row * Width) + column]) is not { } above)
            return false;
        if (GroundOf(Ground[(row * Width) + column]) is not { } below)
            return true;
        // Both sides times twice the number of steps, to stay with whole numbers.
        return (point.Z - Low) * 2L * (Levels - 1) > (above.Level + below.Level) * (long)(High - Low);
    }
}

internal sealed record PlanAnswer
{
    public required int Format { get; init; }
    public required int Left { get; init; }
    public required int Top { get; init; }
    public required int Unit { get; init; }
    public required int Width { get; init; }
    public required int Height { get; init; }
    public required int Low { get; init; }
    public required int High { get; init; }
    public required int Levels { get; init; }
    public required string[] Kinds { get; init; }
    public required string Ground { get; init; }
    public string? Upstairs { get; init; }
}
