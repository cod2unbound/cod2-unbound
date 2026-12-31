import Foundation

// The numbers for each player of a recording, counted from its kills and shots, and the file Save Statistics
// writes. The other launchers count by the same rules; tests/launcher/fixtures/core-parity holds them to it.

/// What one player did on one map. An unknown number is nil, never 0.
struct RecordingStatistics: Equatable, Sendable {
    /// All of it for the player who recorded; of the others a recording has what the server sent to that player, so it is the least.
    struct Count: Equatable, Sendable {
        var value: Int, atLeast: Bool
        var shown: String { atLeast ? "At least \(value)" : "\(value)" }
    }
    struct Weapon: Equatable, Sendable { var name: String, kills: Int }
    struct Round: Equatable, Sendable {
        var number: Int, kills: Int, grenadeKills: Int
        /// nil when the recording doesn't show how the round ended for this player.
        var died: Bool?
        var word: String { died.map { $0 ? "Died" : "Lived" } ?? "" }
        var spoken: String {
            var words = ["Round \(number)", RecordingStatistics.counted(kills, "kill")]
            if grenadeKills > 0 { words.append("\(grenadeKills) with a grenade") }
            if let died { words.append(died ? "died" : "lived") }
            return words.joined(separator: ", ")
        }
    }
    /// Of the other team; a team kill is not among them.
    var kills = 0, deaths = 0, headShots = 0, meleeKills = 0, grenadeKills = 0
    /// nil in a mode without rounds.
    var firstKills: Int?, bigRounds: Int?
    /// nil in a mode without teams.
    var teamKills: Int?
    var shots: Count?, grenades: Count?
    /// The most used first.
    var weapons: [Weapon] = []
    /// One of them is a head shot or a melee kill whose weapon the game didn't record.
    var weaponMissing = false
    var rounds: [Round] = []

    static let bigRound = 3
    static func counted(_ value: Int, _ word: String) -> String { "\(value) \(word)\(value == 1 ? "" : "s")" }

    /// The numbers of every player of one map, by their number in the recording. `weapon` names what a kill was made with.
    static func count(_ part: RecordingFacts.Part, players: [Int], teams: Bool, weapon: (RecordingFacts.Kill) -> (String, missing: Bool)) -> [Int: RecordingStatistics] {
        struct Here { var kills = 0, grenades = 0, died = false }
        let hasRounds = !part.rounds.isEmpty
        var all: [Int: RecordingStatistics] = [:], rounds: [Int: [Int: Here]] = [:]
        // The first kill of a round that began before the recording isn't known.
        var open = Set(part.rounds.filter { $0.startSeen != false }.map(\.number))
        for id in players where all[id] == nil {
            all[id] = RecordingStatistics(firstKills: hasRounds ? 0 : nil, bigRounds: hasRounds ? 0 : nil, teamKills: teams ? 0 : nil)
        }
        for kill in part.kills {
            all[kill.victim]?.deaths += 1
            if let round = kill.round { rounds[kill.victim, default: [:]][round, default: Here()].died = true }
            guard !kill.withBomb, let attacker = kill.attacker, attacker != kill.victim, var player = all[attacker] else { continue }
            defer { all[attacker] = player }
            if teams, kill.teamKill == true { player.teamKills? += 1; continue }
            let (name, missing) = weapon(kill)
            let grenade = kill.weaponName?.lowercased().contains("grenade") == true
            player.kills += 1
            if kill.way == "headShot" { player.headShots += 1 }
            if kill.way == "melee" { player.meleeKills += 1 }
            if grenade { player.grenadeKills += 1 }
            if missing, kill.way == "headShot" || kill.way == "melee" { player.weaponMissing = true }
            if let known = player.weapons.firstIndex(where: { $0.name == name }) { player.weapons[known].kills += 1 }
            else { player.weapons.append(Weapon(name: name, kills: 1)) }
            guard let round = kill.round else { continue }
            if open.remove(round) != nil { player.firstKills? += 1 }
            rounds[attacker, default: [:]][round, default: Here()].kills += 1
            if grenade { rounds[attacker]?[round]?.grenades += 1 }
        }
        var fired: [Int: (shots: Int, grenades: Int)] = [:]
        for entry in part.fired ?? [] {
            fired[entry.player, default: (0, 0)].shots += entry.shots
            fired[entry.player]?.grenades += entry.grenades
        }
        return Dictionary(uniqueKeysWithValues: all.map { id, counted in
            var player = counted
            let own = id == part.recorder, here = rounds[id] ?? [:]
            func known(_ value: Int) -> Count? { part.fired == nil || (value == 0 && !own) ? nil : Count(value: value, atLeast: !own) }
            player.shots = known(fired[id]?.shots ?? 0)
            player.grenades = known(fired[id]?.grenades ?? 0)
            // Those with as many kills stay in the order of their first one.
            player.weapons = counted.weapons.enumerated().sorted { ($1.element.kills, $0.offset) < ($0.element.kills, $1.offset) }.map(\.element)
            player.rounds = part.rounds.map { round in
                let mine = here[round.number]
                return Round(number: round.number, kills: mine?.kills ?? 0, grenadeKills: mine?.grenades ?? 0,
                             died: mine?.died == true ? true : round.played?.contains(id) == true ? false : nil)
            }
            if hasRounds { player.bigRounds = here.values.filter { $0.kills >= bigRound }.count }
            return (id, player)
        })
    }
}

// MARK: - Words

extension RecordingPage {
    /// Under the table of the players.
    static func playersNote(_ part: Part) -> String {
        if part.teams.reduce(0, { $0 + $1.players.count }) == 1 { return aloneNote }
        let counted = part.hasScoreboard ? "Score is the last scoreboard the server sent. The rest is counted from the recording" : noScoreboardNote + " The numbers are counted from the recording"
        return counted + (part.hasKillCams ? "; kills during this player’s kill cams may be missing." : ".")
    }
    static let aloneNote = "Nobody else is in this recording."
    static let roundsNote = "A square is a kill, a ring a kill with a grenade. The word below says how the round ended for this player."
    static let weaponMissingNote = "The game doesn’t record which weapon made a head shot or a melee kill."

    /// The table's heads and one player's numbers under them; nil for what this map can't have.
    static func columns(_ part: Part) -> [(title: String, short: String, value: (Player) -> Int?)] {
        var columns: [(String, String, (Player) -> Int?)] = part.hasScoreboard ? [("Score", "Score", { $0.score })] : []
        columns += [("Kills", "Kills", { $0.statistics.kills }), ("Deaths", "Deaths", { $0.statistics.deaths }), ("Head shots", "Head", { $0.statistics.headShots })]
        if !part.rounds.isEmpty { columns += [("First kills", "First", { $0.statistics.firstKills }), ("3+ kills", "3+", { $0.statistics.bigRounds })] }
        return columns
    }
    /// The large numbers of one player.
    static func figures(_ player: Player) -> [(title: String, value: String)] {
        let numbers = player.statistics
        var figures = [("Kills", "\(numbers.kills)"), ("Deaths", "\(numbers.deaths)"), ("Head shots", "\(numbers.headShots)")]
        if let first = numbers.firstKills { figures.append(("First kills", "\(first)")) }
        if let big = numbers.bigRounds { figures.append(("3+ rounds", "\(big)")) }
        if let team = numbers.teamKills { figures.append(("Team kills", "\(team)")) }
        return figures + [("Shots", numbers.shots?.shown ?? "–")]
    }
    /// “Allies · made this recording”
    static func about(_ player: Player) -> String { [player.team ?? "", player.madeRecording ? "made this recording" : ""].filter { !$0.isEmpty }.joined(separator: " · ") }
    /// Under the kills by weapon.
    static func weaponsNote(_ player: Player) -> String {
        var words = player.statistics.weapons.isEmpty ? ["No kills."] : []
        if let grenades = player.statistics.grenades, !grenades.atLeast {
            words.append(grenades.value == 0 ? "No grenades thrown." : RecordingStatistics.counted(grenades.value, "grenade") + " thrown.")
        }
        if player.statistics.weaponMissing { words.append(weaponMissingNote) }
        return words.joined(separator: " ")
    }
    static func shotsTitle(_ player: Player) -> String { player.madeRecording ? "Own shots" : "Shots" }
    /// What the number of shots is, and what the recording can't know about it.
    static func shotsNote(_ player: Player, in part: Part) -> String {
        guard let shots = player.statistics.shots else {
            return part.recorder.map { "The server sent \(RecordingText.isolated(RecordingText.plain($0))), who made this recording, no shots of this player, so how many there were isn’t known." }
                ?? "This recording has no shots of this player, so how many there were isn’t known."
        }
        if !shots.atLeast { return "\(RecordingStatistics.counted(shots.value, "shot")), counted from the magazine. How many of them hit isn’t shown." }
        return part.recorder.map { "Of other players a recording has only the shots the server sent to the player who made it, here \(RecordingText.isolated(RecordingText.plain($0))), so there may have been more." }
            ?? "Of other players a recording has only the shots the server sent to the player who made it, so there may have been more."
    }
    /// A row of the table as VoiceOver reads it.
    static func spoken(_ player: Player, in part: Part) -> String {
        let numbers = player.statistics
        var words = [RecordingText.plain(player.name)]
        if player.madeRecording { words.append("made this recording") }
        if let score = player.score { words.append("score \(score)") }
        words += [RecordingStatistics.counted(numbers.kills, "kill"), RecordingStatistics.counted(numbers.deaths, "death"), RecordingStatistics.counted(numbers.headShots, "head shot")]
        if let first = numbers.firstKills { words.append(RecordingStatistics.counted(first, "first kill")) }
        if let big = numbers.bigRounds { words.append("\(RecordingStatistics.counted(big, "round")) with 3 or more kills") }
        return words.joined(separator: ", ")
    }

    /// Why a round ended: in the list, and in words beside the open round. Empty when the recording doesn't say.
    static func ending(_ round: RecordingFacts.Round) -> (list: String, words: String) {
        let how = switch round.how { case "eliminated": "Eliminated"; case "exploded": "Bomb exploded"; case "defused": "Bomb defused"; case "time": "Time ran out"; default: "" }
        switch round.winner {
        case "allies", "axis":
            return (how, [round.winner == "allies" ? "Allies won" : "Axis won", how.lowercased()].filter { !$0.isEmpty }.joined(separator: " · "))
        // Both teams were gone at once.
        case "draw": return round.how == "time" ? (how, "Draw · time ran out") : ("Draw", "Draw")
        default: return ("", "")
        }
    }
}

// MARK: - Save Statistics…

enum RecordingExport: String, CaseIterable, Sendable {
    case table, json
    var fileExtension: String { self == .table ? "csv" : "json" }
    static let sheetTitle = "Save the statistics"
    static func sheetMessage(_ title: String) -> String { "Of \(title), for teams that keep their own." }
    var detail: String {
        self == .table ? "One row for each player, for Numbers, Excel or another spreadsheet." : "Everything the page shows: rounds, kills and players, for a program to read."
    }
    static let note = "Missing values stay blank. The file includes player names. You can include recorded chat in JSON."
    /// “toujane_sd_1110_2114.csv”
    func fileName(_ recording: String) -> String { (recording as NSString).deletingPathExtension + "." + fileExtension }

    func text(_ reading: RecordingReading, page: RecordingPage, recording: String, includeChat: Bool = false) -> String {
        self == .table ? Self.table(page) : Self.json(reading, page: page, recording: recording, includeChat: includeChat)
    }

    /// Text for a spreadsheet's cell. A name can come from a stranger: one that begins like a formula, or goes on like
    /// one after something a spreadsheet may split at, gets an apostrophe before that place, which makes it text.
    static func cell(_ text: String) -> String {
        var result = "", start = true
        for character in text.unicodeScalars {
            if start, "=+-@＝＋－＠".unicodeScalars.contains(character) { result += "'" }
            if character != " " { start = ",;|\t".unicodeScalars.contains(character) }
            result += character == "\"" ? "\"\"" : String(character)
        }
        return "\"" + result + "\""
    }
    private static func table(_ page: RecordingPage) -> String {
        let heads = ["Map", "Player", "Team", "Made the recording", "Score", "Kills", "Deaths", "Head shots", "Melee kills", "Grenade kills", "First kills",
                     "Rounds with 3 or more kills", "Team kills", "Shots", "Shots at least", "Grenades thrown", "Grenades thrown at least"]
        var lines = [heads.map(cell)]
        for part in page.parts {
            for team in part.teams {
                for player in team.players {
                    let numbers = player.statistics
                    func number(_ value: Int?) -> String { value.map(String.init) ?? "" }
                    func pair(_ count: RecordingStatistics.Count?) -> [String] { count.map { $0.atLeast ? ["", "\($0.value)"] : ["\($0.value)", ""] } ?? ["", ""] }
                    lines.append([cell(RecordingText.plain(part.mapName)), cell(RecordingText.plain(player.name)), cell(player.team ?? ""), cell(player.madeRecording ? "Yes" : ""),
                                  number(player.score), number(numbers.kills), number(numbers.deaths), number(numbers.headShots), number(numbers.meleeKills), number(numbers.grenadeKills),
                                  number(numbers.firstKills), number(numbers.bigRounds), number(numbers.teamKills)] + pair(numbers.shots) + pair(numbers.grenades))
                }
            }
        }
        // The mark at the start tells a spreadsheet how the letters are written.
        return "\u{feff}" + lines.map { $0.joined(separator: ",") + "\r\n" }.joined()
    }

    private static func json(_ reading: RecordingReading, page: RecordingPage, recording: String, includeChat: Bool) -> String {
        guard let facts = reading.facts else { return "" }
        func text(_ value: String?) -> Value { value.map { .text(RecordingText.clean($0)) } ?? .null }
        func number(_ value: Int?) -> Value { value.map(Value.number) ?? .null }
        func whole(_ count: RecordingStatistics.Count?) -> Value { count.flatMap { $0.atLeast ? nil : .number($0.value) } ?? .null }
        func least(_ count: RecordingStatistics.Count?) -> Value { count.flatMap { $0.atLeast ? .number($0.value) : nil } ?? .null }
        let complete = if case .facts = reading { true } else { false }
        let maps = page.parts.map { shown -> Value in
            let part = facts.parts[shown.id]
            return .object([
                ("map", text(part.map)), ("mapName", .text(RecordingText.plain(shown.mapName))), ("mode", text(part.mode)), ("server", .text(RecordingText.plain(part.server))),
                ("start", .number(part.start)), ("end", .number(part.end)),
                ("rounds", .array(part.rounds.map { round in
                    .object([("number", .number(round.number)), ("start", .number(round.start)), ("end", number(round.end)), ("winner", text(round.winner)), ("how", text(round.how)),
                             ("allies", number(round.allies)), ("axis", number(round.axis))])
                })),
                ("kills", .array(zip(part.kills, shown.kills).map { kill, words in
                    .object([("time", .number(kill.time)), ("round", number(kill.round)), ("player", number(kill.withBomb ? nil : kill.attacker)), ("killed", .number(kill.victim)),
                             ("weapon", words.weapon == RecordingPage.notRecorded ? .null : .text(words.weapon)), ("weaponFile", text(kill.weaponName)), ("way", text(kill.way)),
                             ("teamKill", .flag(kill.teamKill == true))])
                })),
                ("players", .array(shown.teams.flatMap(\.players).map { player in
                    let numbers = player.statistics
                    return .object([
                        ("id", .number(player.id)), ("name", .text(RecordingText.plain(player.name))), ("team", player.team.map { .text($0.lowercased()) } ?? .null),
                        ("madeRecording", .flag(player.madeRecording)), ("score", number(player.score)), ("kills", .number(numbers.kills)), ("deaths", .number(numbers.deaths)),
                        ("headShots", .number(numbers.headShots)), ("meleeKills", .number(numbers.meleeKills)), ("grenadeKills", .number(numbers.grenadeKills)),
                        ("firstKills", number(numbers.firstKills)), ("roundsWith3Kills", number(numbers.bigRounds)), ("teamKills", number(numbers.teamKills)),
                        ("shots", whole(numbers.shots)), ("shotsAtLeast", least(numbers.shots)), ("grenadesThrown", whole(numbers.grenades)), ("grenadesThrownAtLeast", least(numbers.grenades)),
                        ("weapons", .array(numbers.weapons.map { .object([("name", .text($0.name)), ("kills", .number($0.kills))]) })),
                        ("rounds", .array(numbers.rounds.map { round in
                            .object([("number", .number(round.number)), ("kills", .number(round.kills)), ("grenadeKills", .number(round.grenadeKills)),
                                     ("result", round.died.map { .text($0 ? "died" : "lived") } ?? .null)])
                        })),
                    ])
                })),
            ])
        }
        var fields: [(String, Value)] = [
            ("format", .text("CoD2 Unbound recording statistics")), ("version", .number(1)), ("recording", text(recording)),
            ("edition", text(facts.edition)), ("gameVersion", text(facts.version)), ("length", .number(facts.length)), ("complete", .flag(complete)),
            ("killsMayBeMissing", .flag(page.hasKillCams)), ("maps", .array(maps)),
        ]
        if includeChat {
            fields.append(("chat", .array((facts.chat ?? []).map { line in
                .object([("time", .number(line.time)), ("team", .flag(line.team)), ("text", .text(RecordingText.clean(line.text, limit: 1024)))])
            })))
        }
        return Value.object(fields).written() + "\n"
    }

    /// JSON as every launcher writes it, letter for letter: two spaces for each step, the fields in this order.
    private indirect enum Value {
        case null, flag(Bool), number(Int), text(String), array([Value]), object([(String, Value)])
        func written(_ indent: String = "") -> String {
            let inner = indent + "  "
            switch self {
            case .null: return "null"
            case .flag(let value): return value ? "true" : "false"
            case .number(let value): return "\(value)"
            case .text(let value): return Self.quoted(value)
            case .array(let items):
                return items.isEmpty ? "[]" : "[\n" + items.map { inner + $0.written(inner) }.joined(separator: ",\n") + "\n\(indent)]"
            case .object(let fields):
                return "{\n" + fields.map { "\(inner)\(Self.quoted($0.0)): \($0.1.written(inner))" }.joined(separator: ",\n") + "\n\(indent)}"
            }
        }
        /// The names are cleaned, so no letter in them needs more than this.
        private static func quoted(_ text: String) -> String {
            "\"" + text.replacingOccurrences(of: "\\", with: "\\\\").replacingOccurrences(of: "\"", with: "\\\"") + "\""
        }
    }
}
