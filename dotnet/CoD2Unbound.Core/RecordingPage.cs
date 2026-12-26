using System.Collections.Immutable;
using System.Globalization;
using System.Text.Json;

namespace CoD2Unbound.Core;

/// <summary>The game's own English names, by weapon file (launcher/Resources/WeaponNames.json, both launchers).</summary>
public static class WeaponNames
{
    private static readonly Lazy<Dictionary<string, string>> Names = new(() =>
    {
        using var file = typeof(WeaponNames).Assembly.GetManifestResourceStream("WeaponNames.json")!;
        using var document = JsonDocument.Parse(file);
        return document.RootElement.EnumerateObject().ToDictionary(entry => entry.Name, entry => entry.Value.GetString()!, StringComparer.Ordinal);
    });

    /// <summary>A weapon the list doesn't know (a mod's) shows its file name without _mp.</summary>
    public static string Shown(string file)
    {
        if (Names.Value.TryGetValue(file.ToLowerInvariant(), out string? name))
            return name;
        string plain = RecordingText.Plain(file);
        return plain.Length > 3 && plain.EndsWith("_mp", StringComparison.OrdinalIgnoreCase) ? plain[..^3] : plain;
    }
}

/// <summary>One recording as its page shows it: rounds, kills and players, in words. Views only lay it out.</summary>
public sealed partial record RecordingPage
{
    /// <summary>The place among the file's maps and the number in that part.</summary>
    public readonly record struct RoundId(int Part, int Number);
    /// <param name="Start">Where watching it begins.</param>
    /// <param name="Why">Why it ended, in the list: “Bomb exploded”. Empty when it isn't known.</param>
    /// <param name="Ended">The same in words: “Axis won · bomb exploded”.</param>
    public sealed record Round(RoundId Id, string Score, string Length, string Spoken, long Start, string Why = "", string Ended = "");
    /// <param name="Player">Null: the world, shown as an en dash.</param>
    /// <param name="WeaponMissing">The kill itself is known but not what it was made with.</param>
    /// <param name="Start">Two seconds before it.</param>
    public sealed record Kill(int Part, int? Round, string Time, string? Player, string Weapon, bool WeaponMissing, string? Killed, string Spoken, long Start);
    /// <param name="Team">“Allies” or “Axis”; null without teams.</param>
    /// <param name="Score">From the last scoreboard.</param>
    public sealed record Player(int Id, string Name, bool MadeRecording, string? Team, int? Score, RecordingStatistics Statistics);
    public sealed record Team(string? Name, ImmutableArray<Player> Players);
    public sealed record Part(int Id, string MapName, ImmutableArray<Round> Rounds, ImmutableArray<Kill> Kills, ImmutableArray<Team> Teams, bool HasScoreboard,
        bool HasKillCams, string? Recorder);

    private const int KillLead = 2000;
    private const string Unnamed = "Player";
    public const string NotRecorded = "Weapon not recorded";
    public const string KillCamNote = "Kills during this player’s kill cams may be missing.";
    public const string NobodyKilled = "Nobody was killed in this recording.";
    public const string NoScoreboardNote = "This recording has no scoreboard: the server sends one only when someone looks at it.";
    public const string CannotBeRead = "This recording couldn’t be read, so there is nothing to show about it. It may be damaged. " +
        "You can still try to watch it; the game goes back to its menu if it can’t.";
    public static string StopsEarly(string length) => $"This recording stops early, at {length}. Everything before that is here and can be watched.";
    public static string TooLong(string length) => $"This recording is too long to list in full. The list ends at {length}; you can watch all of it.";
    public static string OtherVersion(string version) =>
        $"This recording was made with version {version} of the game. CoD2 Unbound plays recordings made with 1.3 and with CoD2x.";

    /// <summary>The first map, for its picture.</summary>
    public string Map { get; }
    public string Title { get; }
    /// <summary>With its colour codes; empty when the server gave none.</summary>
    public string Server { get; }
    /// <summary>“Original 1.3 · 10 players · 21:30”, with “2 maps” before the players when there are. Without the length
    /// when the list ends before the recording does.</summary>
    public string Facts { get; }
    /// <summary>Where the list ends.</summary>
    public string Length { get; }
    public ImmutableArray<Part> Parts { get; }
    public bool HasKillCams { get; }

    public bool HasRounds => Parts.Any(part => !part.Rounds.IsEmpty);
    public int KillCount => Parts.Sum(part => part.Kills.Length);

    /// <summary>The parts a choice covers, with that round's kills only; null is all rounds.</summary>
    public IEnumerable<(Part Part, IEnumerable<Kill> Kills)> KillsIn(RoundId? round) => round is not { } id
        ? Parts.Where(part => !part.Kills.IsEmpty).Select(part => (part, part.Kills.AsEnumerable()))
        : Parts.Where(part => part.Id == id.Part).Select(part => (part, part.Kills.Where(kill => kill.Round == id.Number)));

    public IEnumerable<Part> PlayersIn(RoundId? round) => Parts.Where(part => round is not { } id || part.Id == id.Part);

    /// <summary>“Round 7 · 8 kills”; without rounds “13 kills”, or “Kills” when there are none.</summary>
    public string KillsTitle(RoundId? round)
    {
        int count = KillsIn(round).Sum(part => part.Kills.Count());
        string kills = Text(count) + (count == 1 ? " kill" : " kills");
        return round is { } id ? $"Round {Text(id.Number)} · {kills}" : count == 0 ? "Kills" : HasRounds ? "All rounds · " + kills : kills;
    }

    /// <param name="whole">False when the recording goes on after the end of the list.</param>
    public RecordingPage(RecordingFacts facts, bool whole = true)
    {
        var names = new Dictionary<int, RecordingFacts.Player>();
        foreach (var player in facts.Players)
            names.TryAdd(player.Id, player);
        string? Shown(int id) => !names.TryGetValue(id, out var player) ? null
            : RecordingText.Runs(player.Name).IsEmpty ? Unnamed : RecordingText.Clean(player.Name);

        // A map change as the recording stops leaves a part with nothing in it.
        var all = facts.Parts.Select((part, index) => (Index: index, Part: part)).ToArray();
        var shown = all.Where(item => item.Part.End > item.Part.Start || item.Part.Kills.Length > 0 || item.Part.Rounds.Length > 0).ToArray();
        if (shown.Length == 0)
            shown = all[..1];
        var first = shown[0].Part;
        var playing = new HashSet<int>();
        var parts = ImmutableArray.CreateBuilder<Part>();
        foreach (var (index, part) in shown)
        {
            var (teams, ids) = Teams(part, facts.Players, shown.Length == 1, Shown);
            playing.UnionWith(ids);
            parts.Add(new(index, MapCatalog.DisplayName(part.Map), [.. part.Rounds.Select((round, place) =>
                    ShownRound(round, part, index, listEnds: !whole && index == facts.Parts.Length - 1 && place == part.Rounds.Length - 1))],
                [.. part.Kills.Select(kill => ShownKill(kill, part, index, Shown))], teams, part.Scoreboard?.Rows.Length > 0,
                part.KillCams.Length > 0, part.Recorder is { } recorder ? Shown(recorder) : null));
        }
        Parts = parts.ToImmutable();
        Map = first.Map;
        Title = RecordingText.Place(first.Map, first.Mode);
        Server = RecordingText.Runs(first.Server).IsEmpty ? "" : RecordingText.Clean(first.Server);
        Length = RecordingText.Time(facts.Length);
        string version = RecordingText.Clean(facts.Version, 16);
        string edition = facts.Edition == "cod2x" ? "CoD2x" : version.Length == 0 ? "Original" : "Original " + version;
        string maps = Parts.Length > 1 ? $" · {Text(Parts.Length)} maps" : "";
        Facts = $"{edition}{maps} · {Text(playing.Count)} player{(playing.Count == 1 ? "" : "s")}{(whole ? " · " + Length : "")}";
        HasKillCams = facts.Parts.Any(part => part.KillCams.Length > 0);
    }

    private static Round ShownRound(RecordingFacts.Round round, RecordingFacts.Part part, int index, bool listEnds)
    {
        // The list ends in the middle of this round; the round itself goes on.
        if (round.End is null && listEnds)
            return new(new(index, round.Number), "–", "–", $"Round {Text(round.Number)}, not listed in full", round.Start);
        long length = Math.Max(0, (round.End ?? Math.Min(round.Until, part.End)) - round.Start);
        var (score, spoken) = round.End is null ? ("Cut off", "cut off")
            : round.Allies is { } allies && round.Axis is { } axis ? ($"{Text(allies)} – {Text(axis)}", $"Allies {Text(allies)}, Axis {Text(axis)}") : ("–", "");
        var (why, ended) = Ending(round);
        string[] sentence = [$"Round {Text(round.Number)}", spoken, why.ToLowerInvariant(), RecordingText.SpokenTime(length)];
        return new(new(index, round.Number), score, RecordingText.Time(length), string.Join(", ", sentence.Where(words => words.Length > 0)), round.Start, why, ended);
    }

    private static Kill ShownKill(RecordingFacts.Kill kill, RecordingFacts.Part part, int index, Func<int, string?> shown)
    {
        var (weapon, missing) = Weapon(kill);
        string? player = !kill.WithBomb && kill.Attacker is { } attacker ? shown(attacker) : null, killed = shown(kill.Victim);
        string deed = killed is null ? "a kill"
            : player is null || kill.Attacker == kill.Victim ? RecordingText.Plain(killed) + " died"
            : $"{RecordingText.Plain(player)} killed {RecordingText.Plain(killed)}";
        string how = missing && weapon != NotRecorded ? weapon + ", weapon not recorded" : weapon;
        return new(index, kill.Round, RecordingText.Time(kill.Time), player, weapon, missing, killed,
            $"{RecordingText.SpokenTime(kill.Time)}, {deed}, {how}", Math.Max(part.Start, kill.Time - KillLead));
    }

    // The original game sends either the weapon or the way, never both; nothing is guessed.
    private static (string Weapon, bool Missing) Weapon(RecordingFacts.Kill kill) =>
        kill.WithBomb ? ("Bomb explosion", false)
        : kill.WeaponName is { } file && RecordingText.Plain(file).Length > 0 ? (WeaponNames.Shown(file), false)
        : kill.Way switch
        {
            "headShot" => ("Head shot", true),
            "melee" => ("Melee", true),
            "fell" => ("Fell", false),
            "crushed" => ("Crushed", false),
            "suicide" => ("Suicide", false),
            _ => (NotRecorded, true)
        };

    /// <summary>Who played in one part, by side: the scoreboard's rows first, in its order, then others who took part.
    /// Spectators are left out, except the one who made the recording.</summary>
    private static (ImmutableArray<Team> Teams, int[] Playing) Teams(RecordingFacts.Part part, RecordingFacts.Player[] players, bool only, Func<int, string?> shown)
    {
        var side = new Dictionary<int, string>();
        var order = new List<int>();
        var scores = new Dictionary<int, int>();
        void Add(int id, string? team)
        {
            if (team is null or "spectator" || shown(id) is null || !side.TryAdd(id, team))
                return;
            order.Add(id);
        }
        foreach (var row in part.Scoreboard?.Rows ?? [])
            if (scores.TryAdd(row.Player, row.Score))
                Add(row.Player, row.Team);
        foreach (var kill in part.Kills.Reverse())
        {
            Add(kill.Victim, kill.VictimTeam);
            if (kill.Attacker is { } attacker)
                Add(attacker, kill.AttackerTeam);
        }
        if (only)
            foreach (var player in players)
                Add(player.Id, player.Team);
        int[] playing = [.. order];
        if (part.Recorder is { } recorder && shown(recorder) is not null && side.TryAdd(recorder, ""))
            order.Add(recorder);
        // Without a scoreboard the order is the file's own.
        if (scores.Count == 0)
            order.Sort();
        var statistics = RecordingStatistics.CountAll(part, order, side.Values.Any(team => team is "allies" or "axis"), Weapon);
        Team Group(string? name, Func<string, bool> keep) => new(name, [.. order.Where(id => keep(side[id])).Select(id =>
            new Player(id, shown(id)!, id == part.Recorder, name, scores.TryGetValue(id, out int score) ? score : null, statistics[id]))]);
        Team[] teams = [Group("Allies", team => team == "allies"), Group("Axis", team => team == "axis"), Group(null, team => team is not ("allies" or "axis"))];
        return ([.. teams.Where(team => !team.Players.IsEmpty)], playing);
    }

    private static string Text(int number) => number.ToString(CultureInfo.InvariantCulture);
}
