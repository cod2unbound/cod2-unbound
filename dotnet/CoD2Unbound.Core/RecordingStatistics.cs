using System.Collections.Immutable;
using System.Globalization;
using System.Text;

namespace CoD2Unbound.Core;

// The numbers for each player of a recording, counted from its kills and shots, and the file Save Statistics writes.
// The rules are the Mac launcher's (RecordingStatistics.swift); the shared cases in core-parity hold them together.

/// <summary>What one player did on one map. An unknown number is null, never 0.</summary>
public sealed record RecordingStatistics
{
    /// <summary>All of it for the player who recorded; of the others a recording has what the server sent to that player,
    /// so it is the least.</summary>
    public sealed record Count(long Value, bool AtLeast)
    {
        public string Shown => (AtLeast ? "At least " : "") + Text(Value);
    }
    public sealed record Weapon(string Name, int Kills);
    /// <param name="Died">Null when the recording doesn't show how the round ended for this player.</param>
    public sealed record Round(int Number, int Kills, int GrenadeKills, bool? Died)
    {
        public string Word => Died is { } died ? died ? "Died" : "Lived" : "";
        public string Spoken
        {
            get
            {
                string[] words = ["Round " + Text(Number), Counted(Kills, "kill"), GrenadeKills > 0 ? Text(GrenadeKills) + " with a grenade" : "", Word.ToLowerInvariant()];
                return string.Join(", ", words.Where(word => word.Length > 0));
            }
        }
    }

    /// <summary>Of the other team; a team kill is not among them.</summary>
    public int Kills { get; private set; }
    public int Deaths { get; private set; }
    public int HeadShots { get; private set; }
    public int MeleeKills { get; private set; }
    public int GrenadeKills { get; private set; }
    /// <summary>Null in a mode without rounds.</summary>
    public int? FirstKills { get; private set; }
    /// <summary>Rounds with three or more kills. Null in a mode without rounds.</summary>
    public int? BigRounds { get; private set; }
    /// <summary>Null in a mode without teams.</summary>
    public int? TeamKills { get; private set; }
    public Count? Shots { get; private set; }
    public Count? Grenades { get; private set; }
    /// <summary>The most used first.</summary>
    public ImmutableArray<Weapon> Weapons { get; private set; } = [];
    /// <summary>One of them is a head shot or a melee kill whose weapon the game didn't record.</summary>
    public bool WeaponMissing { get; private set; }
    public ImmutableArray<Round> Rounds { get; private set; } = [];

    private const int BigRound = 3;
    private sealed class Here { public int Kills, Grenades; public bool Died; }

    internal static string Text(long number) => number.ToString(CultureInfo.InvariantCulture);
    internal static string Counted(long value, string word) => Text(value) + " " + word + (value == 1 ? "" : "s");

    /// <summary>The numbers of every player of one map, by their number in the recording. <paramref name="weapon"/> names what
    /// a kill was made with.</summary>
    internal static Dictionary<int, RecordingStatistics> CountAll(RecordingFacts.Part part, IEnumerable<int> players, bool teams,
        Func<RecordingFacts.Kill, (string Name, bool Missing)> weapon)
    {
        bool hasRounds = part.Rounds.Length > 0;
        var all = players.Distinct().ToDictionary(id => id, _ => new RecordingStatistics
        {
            FirstKills = hasRounds ? 0 : null, BigRounds = hasRounds ? 0 : null, TeamKills = teams ? 0 : null
        });
        var rounds = all.Keys.ToDictionary(id => id, _ => new Dictionary<int, Here>());
        var weapons = all.Keys.ToDictionary(id => id, _ => new List<Weapon>());
        // The first kill of a round that began before the recording isn't known.
        var open = part.Rounds.Where(round => round.StartSeen != false).Select(round => round.Number).ToHashSet();
        Here In(int id, int round) => rounds[id].TryGetValue(round, out var here) ? here : rounds[id][round] = new();
        foreach (var kill in part.Kills)
        {
            if (all.TryGetValue(kill.Victim, out var victim))
            {
                victim.Deaths++;
                if (kill.Round is { } died)
                    In(kill.Victim, died).Died = true;
            }
            if (kill.WithBomb || kill.Attacker is not { } attacker || attacker == kill.Victim || !all.TryGetValue(attacker, out var player))
                continue;
            if (teams && kill.TeamKill == true)
            {
                player.TeamKills++;
                continue;
            }
            var (name, missing) = weapon(kill);
            bool grenade = kill.WeaponName?.Contains("grenade", StringComparison.OrdinalIgnoreCase) == true;
            player.Kills++;
            player.HeadShots += kill.Way == "headShot" ? 1 : 0;
            player.MeleeKills += kill.Way == "melee" ? 1 : 0;
            player.GrenadeKills += grenade ? 1 : 0;
            player.WeaponMissing |= missing && kill.Way is "headShot" or "melee";
            var used = weapons[attacker];
            int known = used.FindIndex(item => item.Name == name);
            if (known < 0)
                used.Add(new(name, 1));
            else
                used[known] = used[known] with { Kills = used[known].Kills + 1 };
            if (kill.Round is not { } round)
                continue;
            if (open.Remove(round))
                player.FirstKills++;
            var here = In(attacker, round);
            here.Kills++;
            here.Grenades += grenade ? 1 : 0;
        }
        var fired = (part.Fired ?? []).ToLookup(entry => entry.Player);
        foreach (var (id, player) in all)
        {
            bool own = id == part.Recorder;
            Count? Known(long value) => part.Fired is null || (value == 0 && !own) ? null : new(value, !own);
            player.Shots = Known(fired[id].Sum(entry => entry.Shots));
            player.Grenades = Known(fired[id].Sum(entry => entry.Grenades));
            // Those with as many kills stay in the order of their first one.
            player.Weapons = [.. weapons[id].OrderByDescending(item => item.Kills)];
            player.Rounds = [.. part.Rounds.Select(round =>
            {
                var here = rounds[id].GetValueOrDefault(round.Number);
                return new Round(round.Number, here?.Kills ?? 0, here?.Grenades ?? 0, here is { Died: true } ? true : round.Played?.Contains(id) == true ? false : null);
            })];
            if (hasRounds)
                player.BigRounds = rounds[id].Values.Count(here => here.Kills >= BigRound);
        }
        return all;
    }
}

public sealed partial record RecordingPage
{
    public const string AloneNote = "Nobody else is in this recording.";
    public const string RoundsNote = "A square is a kill, a ring a kill with a grenade. The word below says how the round ended for this player.";
    private const string WeaponMissingNote = "The game doesn’t record which weapon made a head shot or a melee kill.";

    /// <summary>Under the table of the players.</summary>
    public static string PlayersNote(Part part)
    {
        if (part.Teams.Sum(team => team.Players.Length) == 1)
            return AloneNote;
        return (part.HasScoreboard ? "Score is the last scoreboard the server sent. The rest is counted from the recording"
            : NoScoreboardNote + " The numbers are counted from the recording") + (part.HasKillCams ? "; kills during this player’s kill cams may be missing." : ".");
    }

    /// <summary>The table's heads, whole and short, and one player's numbers under them.</summary>
    public static ImmutableArray<(string Title, string Short, Func<Player, int?> Value)> Columns(Part part)
    {
        var columns = ImmutableArray.CreateBuilder<(string, string, Func<Player, int?>)>();
        if (part.HasScoreboard)
            columns.Add(("Score", "Score", player => player.Score));
        columns.Add(("Kills", "Kills", player => player.Statistics.Kills));
        columns.Add(("Deaths", "Deaths", player => player.Statistics.Deaths));
        columns.Add(("Head shots", "Head", player => player.Statistics.HeadShots));
        if (!part.Rounds.IsEmpty)
        {
            columns.Add(("First kills", "First", player => player.Statistics.FirstKills));
            columns.Add(("3+ kills", "3+", player => player.Statistics.BigRounds));
        }
        return columns.ToImmutable();
    }

    /// <summary>The large numbers of one player.</summary>
    public static ImmutableArray<(string Title, string Value)> Figures(Player player)
    {
        var numbers = player.Statistics;
        var figures = ImmutableArray.CreateBuilder<(string, string)>();
        void Add(string title, int? value)
        {
            if (value is { } known)
                figures.Add((title, Text(known)));
        }
        Add("Kills", numbers.Kills);
        Add("Deaths", numbers.Deaths);
        Add("Head shots", numbers.HeadShots);
        Add("First kills", numbers.FirstKills);
        Add("3+ rounds", numbers.BigRounds);
        Add("Team kills", numbers.TeamKills);
        figures.Add(("Shots", numbers.Shots?.Shown ?? "–"));
        return figures.ToImmutable();
    }

    /// <summary>“Allies · made this recording”</summary>
    public static string About(Player player) => string.Join(" · ", new[] { player.Team ?? "", player.MadeRecording ? "made this recording" : "" }.Where(words => words.Length > 0));

    /// <summary>Under the kills by weapon.</summary>
    public static string WeaponsNote(Player player)
    {
        var numbers = player.Statistics;
        string thrown = numbers.Grenades is not { AtLeast: false } grenades ? ""
            : grenades.Value == 0 ? "No grenades thrown." : RecordingStatistics.Counted(grenades.Value, "grenade") + " thrown.";
        return string.Join(' ', new[] { numbers.Weapons.IsEmpty ? "No kills." : "", thrown, numbers.WeaponMissing ? WeaponMissingNote : "" }.Where(words => words.Length > 0));
    }

    public static string ShotsTitle(Player player) => player.MadeRecording ? "Own shots" : "Shots";

    /// <summary>What the number of shots is, and what the recording can't know about it.</summary>
    public static string ShotsNote(Player player, Part part)
    {
        string? recorder = part.Recorder is { } name ? RecordingText.Isolated(RecordingText.Plain(name)) : null;
        return player.Statistics.Shots switch
        {
            null => recorder is null ? "This recording has no shots of this player, so how many there were isn’t known."
                : $"The server sent {recorder}, who made this recording, no shots of this player, so how many there were isn’t known.",
            { AtLeast: false } shots => RecordingStatistics.Counted(shots.Value, "shot") + ", counted from the magazine. How many of them hit isn’t shown.",
            _ => "Of other players a recording has only the shots the server sent to the player who made it, " + (recorder is null ? "" : $"here {recorder}, ") + "so there may have been more."
        };
    }

    /// <summary>A row of the table as Narrator reads it.</summary>
    public static string Spoken(Player player)
    {
        var numbers = player.Statistics;
        var words = new List<string> { RecordingText.Plain(player.Name) };
        if (player.MadeRecording)
            words.Add("made this recording");
        if (player.Score is { } score)
            words.Add("score " + Text(score));
        words.AddRange([RecordingStatistics.Counted(numbers.Kills, "kill"), RecordingStatistics.Counted(numbers.Deaths, "death"), RecordingStatistics.Counted(numbers.HeadShots, "head shot")]);
        if (numbers.FirstKills is { } first)
            words.Add(RecordingStatistics.Counted(first, "first kill"));
        if (numbers.BigRounds is { } big)
            words.Add(RecordingStatistics.Counted(big, "round") + " with 3 or more kills");
        return string.Join(", ", words);
    }

    /// <summary>Why a round ended: in the list, and in words beside the open round. Empty when the recording doesn't say.</summary>
    internal static (string List, string Words) Ending(RecordingFacts.Round round)
    {
        string how = round.How switch { "eliminated" => "Eliminated", "exploded" => "Bomb exploded", "defused" => "Bomb defused", "time" => "Time ran out", _ => "" };
        return round.Winner switch
        {
            "allies" or "axis" => (how, (round.Winner == "allies" ? "Allies won" : "Axis won") + (how.Length > 0 ? " · " + how.ToLowerInvariant() : "")),
            // Both teams were gone at once.
            "draw" => round.How == "time" ? (how, "Draw · time ran out") : ("Draw", "Draw"),
            _ => ("", "")
        };
    }
}

/// <summary>Save Statistics…: a table with one row for each player, or JSON with everything the page shows.</summary>
public static class RecordingExport
{
    public const string SheetTitle = "Save the statistics";
    public const string TableDetail = "One row for each player, for Excel or another spreadsheet.";
    public const string JsonDetail = "Everything the page shows: rounds, kills and players, for a program to read.";
    public const string Note = "Missing values stay blank. The file includes player names. You can include recorded chat in JSON.";
    public static string SheetMessage(string title) => $"Of {title}, for teams that keep their own.";
    /// <summary>“toujane_sd_1110_2114.csv”</summary>
    public static string FileName(string recording, bool json) => Path.GetFileNameWithoutExtension(recording) + (json ? ".json" : ".csv");

    /// <summary>Text for a spreadsheet's cell. A name can come from a stranger: one that begins like a formula, or goes on like
    /// one after something a spreadsheet may split at, gets an apostrophe before that place, which makes it text.</summary>
    public static string Cell(string text)
    {
        var result = new StringBuilder("\"");
        bool start = true;
        foreach (char character in text)
        {
            if (start && "=+-@＝＋－＠".Contains(character))
                result.Append('\'');
            if (character != ' ')
                start = ",;|\t".Contains(character);
            result.Append(character == '"' ? "\"\"" : character.ToString());
        }
        return result.Append('"').ToString();
    }

    public static string Table(RecordingPage page)
    {
        string[] heads = ["Map", "Player", "Team", "Made the recording", "Score", "Kills", "Deaths", "Head shots", "Melee kills", "Grenade kills", "First kills",
            "Rounds with 3 or more kills", "Team kills", "Shots", "Shots at least", "Grenades thrown", "Grenades thrown at least"];
        // The mark at the start tells a spreadsheet how the letters are written.
        var result = new StringBuilder("\uFEFF").Append(string.Join(',', heads.Select(Cell))).Append("\r\n");
        static string Number(long? value) => value is { } known ? RecordingStatistics.Text(known) : "";
        foreach (var part in page.Parts)
            foreach (var player in part.Teams.SelectMany(team => team.Players))
            {
                var numbers = player.Statistics;
                string[] row = [Cell(RecordingText.Plain(part.MapName)), Cell(RecordingText.Plain(player.Name)), Cell(player.Team ?? ""), Cell(player.MadeRecording ? "Yes" : ""),
                    Number(player.Score), Number(numbers.Kills), Number(numbers.Deaths), Number(numbers.HeadShots), Number(numbers.MeleeKills), Number(numbers.GrenadeKills),
                    Number(numbers.FirstKills), Number(numbers.BigRounds), Number(numbers.TeamKills), Number(Whole(numbers.Shots)), Number(Least(numbers.Shots)),
                    Number(Whole(numbers.Grenades)), Number(Least(numbers.Grenades))];
                result.Append(string.Join(',', row)).Append("\r\n");
            }
        return result.ToString();
    }

    private static long? Whole(RecordingStatistics.Count? count) => count is { AtLeast: false } ? count.Value : null;
    private static long? Least(RecordingStatistics.Count? count) => count is { AtLeast: true } ? count.Value : null;

    /// <param name="recording">The name of the recording's file.</param>
    public static string Json(RecordingReading reading, RecordingPage page, string recording, bool includeChat = false)
    {
        if (reading.Facts is not { } facts)
            return "";
        static object? Clean(string? text) => text is null ? null : RecordingText.Clean(text);
        var maps = page.Parts.Select(shown =>
        {
            var part = facts.Parts[shown.Id];
            return Fields(("map", Clean(part.Map)), ("mapName", RecordingText.Plain(shown.MapName)), ("mode", Clean(part.Mode)), ("server", RecordingText.Plain(part.Server)),
                ("start", part.Start), ("end", part.End),
                ("rounds", part.Rounds.Select(round => Fields(("number", round.Number), ("start", round.Start), ("end", round.End), ("winner", Clean(round.Winner)), ("how", Clean(round.How)),
                    ("allies", round.Allies), ("axis", round.Axis))).ToArray()),
                ("kills", part.Kills.Zip(shown.Kills).Select(pair => Fields(("time", pair.First.Time), ("round", pair.First.Round),
                    ("player", pair.First.WithBomb ? null : pair.First.Attacker), ("killed", pair.First.Victim),
                    ("weapon", pair.Second.Weapon == RecordingPage.NotRecorded ? null : pair.Second.Weapon), ("weaponFile", Clean(pair.First.WeaponName)), ("way", Clean(pair.First.Way)),
                    ("teamKill", pair.First.TeamKill == true))).ToArray()),
                ("players", shown.Teams.SelectMany(team => team.Players).Select(Player).ToArray()));
        });
        var result = new StringBuilder();
        var fields = Fields(("format", "CoD2 Unbound recording statistics"), ("version", 1), ("recording", Clean(recording)), ("edition", Clean(facts.Edition)),
            ("gameVersion", Clean(facts.Version)), ("length", facts.Length), ("complete", reading.State == RecordingState.Facts), ("killsMayBeMissing", page.HasKillCams),
            ("maps", maps.ToArray()));
        if (includeChat)
            fields = [.. fields, ("chat", (facts.Chat ?? []).Select(line => Fields(("time", line.Time),
                ("team", line.Team), ("text", RecordingText.Clean(line.Text, 1024)))).ToArray())];
        Write(result, fields, "");
        return result.Append('\n').ToString();
    }

    private static (string, object?)[] Player(RecordingPage.Player player)
    {
        var numbers = player.Statistics;
        return Fields(("id", player.Id), ("name", RecordingText.Plain(player.Name)), ("team", player.Team?.ToLowerInvariant()), ("madeRecording", player.MadeRecording), ("score", player.Score),
            ("kills", numbers.Kills), ("deaths", numbers.Deaths), ("headShots", numbers.HeadShots), ("meleeKills", numbers.MeleeKills), ("grenadeKills", numbers.GrenadeKills),
            ("firstKills", numbers.FirstKills), ("roundsWith3Kills", numbers.BigRounds), ("teamKills", numbers.TeamKills), ("shots", Whole(numbers.Shots)), ("shotsAtLeast", Least(numbers.Shots)),
            ("grenadesThrown", Whole(numbers.Grenades)), ("grenadesThrownAtLeast", Least(numbers.Grenades)),
            ("weapons", numbers.Weapons.Select(weapon => Fields(("name", weapon.Name), ("kills", weapon.Kills))).ToArray()),
            ("rounds", numbers.Rounds.Select(round => Fields(("number", round.Number), ("kills", round.Kills), ("grenadeKills", round.GrenadeKills),
                ("result", round.Died is { } died ? died ? "died" : "lived" : null))).ToArray()));
    }

    private static (string, object?)[] Fields(params (string, object?)[] fields) => fields;

    // JSON as every launcher writes it, letter for letter: two spaces for each step, the fields in this order.
    private static void Write(StringBuilder result, object? value, string indent)
    {
        string inner = indent + "  ";
        switch (value)
        {
            case null: result.Append("null"); break;
            case bool flag: result.Append(flag ? "true" : "false"); break;
            case string text: Quote(result, text); break;
            case (string Name, object? Value)[] fields:
                for (int i = 0; i < fields.Length; i++)
                {
                    Quote(result.Append(i == 0 ? "{\n" : ",\n").Append(inner), fields[i].Name);
                    Write(result.Append(": "), fields[i].Value, inner);
                }
                result.Append('\n').Append(indent).Append('}');
                break;
            case (string, object?)[][] { Length: 0 }: result.Append("[]"); break;
            case (string, object?)[][] items:
                for (int i = 0; i < items.Length; i++)
                    Write(result.Append(i == 0 ? "[\n" : ",\n").Append(inner), items[i], inner);
                result.Append('\n').Append(indent).Append(']');
                break;
            default: result.Append(CultureInfo.InvariantCulture, $"{value}"); break;
        }
    }

    // The names are cleaned, so no letter in them needs more than this.
    private static void Quote(StringBuilder result, string text) =>
        result.Append('"').Append(text.Replace("\\", "\\\\", StringComparison.Ordinal).Replace("\"", "\\\"", StringComparison.Ordinal)).Append('"');
}
