import Foundation

// What happened in one recording. The file can come from a stranger, so the launcher never reads it:
// the program demofacts does, with the least rights the system offers, and answers in JSON (format 1).
// Here: starting that program within limits, checking its answer, and the words the page and the rows show.
// Names out of a recording are text only. Never log them, send them or use them in a path.

// MARK: - Text out of a recording

enum RecordingText {
    /// The longest name shown anywhere, in characters after the colour codes.
    static let nameLimit = 128
    /// A name without anything that could move or hide other text: no control, formatting or direction
    /// characters, no line breaks, and at most two marks on a letter. The game's colour codes stay.
    static func clean(_ text: String, limit: Int = nameLimit * 3) -> String {
        var result = String.UnicodeScalarView(), marks = 0, count = 0
        for scalar in text.unicodeScalars {
            switch scalar.properties.generalCategory {
            case .control, .format, .lineSeparator, .paragraphSeparator, .surrogate, .privateUse, .unassigned: continue
            case .nonspacingMark, .enclosingMark, .spacingMark:
                marks += 1
                if marks > 2 { continue }
            default: marks = 0
            }
            result.append(scalar); count += 1
            if count >= limit { break }
        }
        return String(result).trimmingCharacters(in: .whitespaces)
    }
    /// A name in runs of one colour, cut to the limit. Empty when nothing of it can be shown.
    static func runs(_ text: String) -> [ColorRun] {
        let all = QuakeColors.runs(clean(text)), cut = all.reduce(0) { $0 + $1.text.count } > nameLimit
        // A name that is cut says so.
        var left = cut ? nameLimit - 1 : nameLimit
        let runs = all.compactMap { run -> ColorRun? in
            guard left > 0 else { return nil }
            var part = String(run.text.prefix(left)); left -= part.count
            if cut, left == 0 { part += "…" }
            return part.isEmpty ? nil : ColorRun(text: part, code: run.code)
        }
        return runs.allSatisfy { $0.text.allSatisfy(\.isWhitespace) } ? [] : runs
    }
    static func plain(_ text: String) -> String { runs(text).map(\.text).joined() }
    /// Keeps a name's own direction inside it, so a name written from right to left can't turn the words
    /// beside it round (Unicode's first strong isolate).
    static func isolated(_ text: String) -> String { "\u{2068}" + text + "\u{2069}" }
    /// `12:20`, or `1:02:30` from an hour on.
    static func time(_ milliseconds: Int) -> String {
        let seconds = max(0, milliseconds) / 1000
        let tail = String(format: "%02d", seconds % 60)
        return seconds < 3600 ? "\(seconds / 60):\(tail)" : "\(seconds / 3600):" + String(format: "%02d", seconds / 60 % 60) + ":\(tail)"
    }
    /// The same time as VoiceOver reads it.
    static func spokenTime(_ milliseconds: Int) -> String {
        let seconds = max(0, milliseconds) / 1000
        return [(seconds / 3600, "hour"), (seconds / 60 % 60, "minute"), (seconds % 60, "second")]
            .filter { $0.0 > 0 || ($0.1 == "second" && seconds == 0) }
            .map { "\($0.0) \($0.1)\($0.0 == 1 ? "" : "s")" }.joined(separator: " ")
    }
    /// “Toujane · Search & Destroy”, from the names the server gave them.
    static func place(map: String, mode: String) -> String {
        [MapCatalog.displayName(map), modeName(mode)].compactMap { $0 }.joined(separator: " · ")
    }
    static func modeName(_ mode: String) -> String? {
        let name = GameModes.long(clean(mode, limit: 32))
        return name == "—" ? nil : name
    }
}

// MARK: - The answer (format 1)

/// Only the fields the launcher shows; others are skipped, as the format asks.
struct RecordingFacts: Decodable, Equatable, Sendable {
    struct Player: Decodable, Equatable, Sendable { var id: Int, name: String, team: String? }
    struct Round: Decodable, Equatable, Sendable {
        var number: Int, start: Int, end: Int?, until: Int
        var allies: Int?, axis: Int?
        var winner: String?, how: String?
        /// false: the recording began inside the round.
        var startSeen: Bool?
        /// Who was on a side from its start until it was decided.
        var played: [Int]?
    }
    struct Kill: Decodable, Equatable, Sendable {
        var time: Int, round: Int?
        var victim: Int, victimTeam: String?, attacker: Int?, attackerTeam: String?
        var weaponName: String?, way: String?, withBomb: Bool
        var teamKill: Bool?
    }
    /// What a player fired and threw in one round, or outside of one.
    struct Fired: Decodable, Equatable, Sendable { var player: Int, shots: Int, grenades: Int }
    struct Scoreboard: Decodable, Equatable, Sendable {
        struct Row: Decodable, Equatable, Sendable { var player: Int, team: String?, score: Int, deaths: Int }
        var rows: [Row]
    }
    struct Part: Decodable, Equatable, Sendable {
        var map: String, mode: String, server: String
        var start: Int, end: Int, recorder: Int?
        var rounds: [Round], kills: [Kill], killCams: [[Int]], scoreboard: Scoreboard?
        var fired: [Fired]?
    }
    var edition: String, version: String
    var length: Int
    struct Chat: Decodable, Equatable, Sendable {
        var time: Int, team: Bool, text: String
    }
    var chat: [Chat]?
    var players: [Player], parts: [Part]

    /// Times a page can work with: whole, in order, and small enough to add up (two weeks at most).
    fileprivate var plausible: Bool {
        let limit = 0...1_209_600_000
        return limit.contains(length) && (chat ?? []).allSatisfy { limit.contains($0.time) } && !parts.isEmpty && parts.allSatisfy { part in
            limit.contains(part.start) && limit.contains(part.end) && part.start <= part.end
                && part.rounds.allSatisfy { limit.contains($0.start) && limit.contains($0.until) && limit.contains($0.end ?? $0.start) }
                && part.kills.allSatisfy { limit.contains($0.time) }
                && (part.fired ?? []).allSatisfy { limit.contains($0.shots) && limit.contains($0.grenades) }
        }
    }
}

/// What the page of one recording shows.
enum RecordingReading: Equatable, Sendable {
    case loading
    case facts(RecordingFacts)
    /// The file ends early or is damaged further on; everything before that is there.
    case stopsEarly(RecordingFacts)
    /// More than the program lists; the game still plays all of it.
    case tooLong(RecordingFacts)
    case cannotBeRead
    /// Made by a version of the game that can't be played here.
    case otherVersion(String)

    var facts: RecordingFacts? {
        switch self { case .facts(let facts), .stopsEarly(let facts), .tooLong(let facts): facts; default: nil }
    }

    private struct Envelope: Decodable { var format: Int, readable: Bool, stopped: String, version: String? }
    /// The page's state for one run of the program. nil is a run without a usable end: it crashed, was
    /// stopped, took too long or said too much.
    init(_ answer: RecordingProgram.Answer?) {
        self = .cannotBeRead
        guard let answer, answer.status == 0 || answer.status == 1,
              let envelope = try? JSONDecoder().decode(Envelope.self, from: answer.output),
              envelope.format == 1, envelope.readable == (answer.status == 0) else { return }
        if envelope.stopped == "otherVersion", !envelope.readable {
            let version = RecordingText.clean(envelope.version ?? "", limit: 16)
            if !version.isEmpty { self = .otherVersion(version) }
            return
        }
        guard envelope.readable, envelope.stopped != "header",
              let facts = try? JSONDecoder().decode(RecordingFacts.self, from: answer.output), facts.plausible else { return }
        self = switch envelope.stopped {
        case "cut", "damaged": .stopsEarly(facts)
        case "limit": .tooLong(facts)
        default: .facts(facts)
        }
    }
}

/// The first message of a recording: what its row in the list says.
struct RecordingHeader: Codable, Equatable, Sendable {
    var map: String, mode: String, server: String

    private struct Envelope: Decodable { var format: Int, readable: Bool, stopped: String, map: String?, mode: String?, server: String? }
    init?(_ answer: RecordingProgram.Answer?) {
        guard let answer, answer.status == 0, let envelope = try? JSONDecoder().decode(Envelope.self, from: answer.output),
              envelope.format == 1, envelope.readable, let map = envelope.map, MapCatalog.key(map) != nil else { return nil }
        self.init(map: map, mode: envelope.mode ?? "", server: envelope.server ?? "")
    }
    init(map: String, mode: String, server: String) {
        self.map = map; self.mode = RecordingText.clean(mode, limit: 32); self.server = RecordingText.clean(server)
    }
}

// MARK: - Running the program

enum RecordingProgram {
    struct Answer: Equatable, Sendable { var output: Data, status: Int32 }
    struct Limits: Sendable {
        /// The program gives up by itself after 20 seconds and prints what it has.
        var seconds = 25.0
        var bytes = 8 << 20
    }

    /// Where the program lies in the game app, beside the shader generator.
    static func tool(in gameBundle: URL) -> URL { gameBundle.appendingPathComponent("Contents/Helpers/demofacts") }

    /// Runs the program on one recording. Cancelling the task ends it at once. nil when it did not end by
    /// itself within the limits.
    static func read(_ recording: URL, header: Bool, tool: URL, limits: Limits = Limits()) async -> Answer? {
        await ask(tool, (header ? ["--header"] : []) + [recording.path], limits: limits, quiet: header)
    }
    /// Where everyone was.
    static func places(_ recording: URL, tool: URL, limits: Limits = Limits()) async -> Answer? {
        await ask(tool, ["--places", recording.path], limits: limits)
    }

    /// Runs one of the launcher's small programs: this one, or the one that draws a map from above (MapPlans.swift).
    static func ask(_ tool: URL, _ words: [String], limits: Limits = Limits(), quiet: Bool = false) async -> Answer? {
        let stop = StopFlag()
        return await withTaskCancellationHandler {
            await withCheckedContinuation { continuation in
                DispatchQueue.global(qos: quiet ? .utility : .userInitiated).async {
                    continuation.resume(returning: run(tool, words, limits: limits, stop: stop))
                }
            }
        } onCancel: { stop.set() }
    }

    private final class StopFlag: @unchecked Sendable {
        private let lock = NSLock()
        private var stopped = false
        func set() { lock.withLock { stopped = true } }
        var isSet: Bool { lock.withLock { stopped } }
    }

    private static func run(_ tool: URL, _ arguments: [String], limits: Limits, stop: StopFlag) -> Answer? {
        guard !stop.isSet else { return nil }
        let process = Process(), pipe = Pipe(), ended = DispatchSemaphore(value: 0)
        process.executableURL = tool; process.arguments = arguments
        process.currentDirectoryURL = URL(fileURLWithPath: "/")
        process.environment = [:]
        process.standardInput = FileHandle.nullDevice; process.standardError = FileHandle.nullDevice
        process.standardOutput = pipe
        process.terminationHandler = { _ in ended.signal() }
        let deadline = DispatchTime.now() + limits.seconds
        do { try process.run() } catch { return nil }
        try? pipe.fileHandleForWriting.close()
        let input = pipe.fileHandleForReading.fileDescriptor
        var output = Data(), chunk = [UInt8](repeating: 0, count: 1 << 16), whole = false
        // The answer can be larger than a pipe holds, so it is read while the program runs.
        while !stop.isSet, DispatchTime.now() < deadline {
            var ready = pollfd(fd: input, events: Int16(POLLIN), revents: 0)
            let waiting = poll(&ready, 1, 50)
            if waiting < 0 && errno != EINTR { break }
            guard waiting > 0 else { continue }
            let count = Darwin.read(input, &chunk, chunk.count)
            if count < 0 { if errno == EINTR { continue }; break }
            if count == 0 { whole = true; break }
            output.append(contentsOf: chunk[0..<count])
            if output.count > limits.bytes { break }
        }
        // It can close its output and still not end.
        while whole, !stop.isSet, DispatchTime.now() < deadline {
            if ended.wait(timeout: .now() + 0.05) == .success {
                guard process.terminationReason == .exit else { return nil }
                return Answer(output: output, status: process.terminationStatus)
            }
        }
        // It holds nothing that needs tidying, and a program that hangs may not listen to a polite request.
        if process.isRunning { kill(process.processIdentifier, SIGKILL) }
        ended.wait()
        return nil
    }
}

// MARK: - The rows' memory

/// What the first message of each recording said, by file name, size and date, so each file is read once.
/// Kept in the launcher's own folder; a file that has gone is forgotten.
struct RecordingHeaderCache: Codable, Equatable, Sendable {
    struct Key: Codable, Hashable, Sendable { var name: String, bytes: Int, modified: Double }
    private struct Entry: Codable, Equatable, Sendable { var key: Key, header: RecordingHeader? }
    private var format = 1
    /// By file name.
    private var entries: [String: Entry] = [:]

    static let sizeLimit = 8 << 20
    static func load(_ url: URL) -> RecordingHeaderCache {
        guard let values = try? url.resourceValues(forKeys: [.fileSizeKey, .isRegularFileKey, .isSymbolicLinkKey]),
              values.isRegularFile == true, values.isSymbolicLink != true, (values.fileSize ?? .max) <= sizeLimit,
              let data = try? Data(contentsOf: url), let cache = try? JSONDecoder().decode(Self.self, from: data), cache.format == 1 else { return Self() }
        return cache
    }
    func save(_ url: URL) throws { try PrivateFile.write(JSONEncoder().encode(self), to: url) }

    func knows(_ key: Key) -> Bool { entries[key.name]?.key == key }
    /// nil for a file that isn't known, and for one whose first message can't be read.
    func header(_ key: Key) -> RecordingHeader? { entries[key.name].flatMap { $0.key == key ? $0.header : nil } }
    mutating func remember(_ header: RecordingHeader?, for key: Key) { entries[key.name] = Entry(key: key, header: header) }
    /// Forgets files that are gone or have changed. True when there were any.
    mutating func keep(_ keys: Set<Key>) -> Bool {
        let before = entries.count
        entries = entries.filter { keys.contains($0.value.key) }
        return entries.count != before
    }
}

// MARK: - Weapon names

/// The game's own English names, by weapon file (launcher/Resources/WeaponNames.json, both launchers).
struct WeaponNames: Sendable {
    let names: [String: String]
    init(_ names: [String: String]) { self.names = names }
    init(data: Data) throws { names = try JSONDecoder().decode([String: String].self, from: data) }
    static let bundled: WeaponNames = {
        guard let url = Bundle.main.url(forResource: "WeaponNames", withExtension: "json"),
              let names = try? WeaponNames(data: Data(contentsOf: url)) else { return WeaponNames([:]) }
        return names
    }()
    /// A weapon the list doesn't know (a mod's) shows its file name without `_mp`.
    func shown(_ file: String) -> String {
        if let name = names[file.lowercased()] { return name }
        let plain = RecordingText.plain(file)
        return plain.count > 3 && plain.lowercased().hasSuffix("_mp") ? String(plain.dropLast(3)) : plain
    }
}

// MARK: - The page's content

/// One recording as its page shows it: rounds, kills and players, in words. Views only lay it out.
struct RecordingPage: Equatable, Sendable {
    struct Round: Equatable, Sendable, Identifiable {
        /// The place in `parts` and the number in that part.
        struct ID: Hashable, Sendable { var part: Int, number: Int }
        var id: ID
        var score: String, length: String, spoken: String
        /// Why it ended, in the list and in words: “Bomb exploded”, “Axis won · bomb exploded”. Empty when it isn't known.
        var why = "", ended = ""
        /// Where watching it begins.
        var start: Int
    }
    struct Kill: Equatable, Sendable, Identifiable {
        var id: Int
        var part: Int, round: Int?
        var time: String
        /// nil: the world, shown as an en dash.
        var player: String?
        var weapon: String
        /// The kill itself is known but not what it was made with.
        var weaponMissing: Bool
        var killed: String?
        var spoken: String
        /// Two seconds before it.
        var start: Int
    }
    struct Player: Equatable, Sendable, Identifiable {
        var id: Int
        var name: String
        var madeRecording: Bool
        /// “Allies” or “Axis”; nil without teams.
        var team: String?
        /// From the last scoreboard.
        var score: Int?
        var statistics = RecordingStatistics()
    }
    struct Team: Equatable, Sendable { var name: String?; var players: [Player] }
    struct Part: Equatable, Sendable, Identifiable {
        var id: Int
        var mapName: String
        var rounds: [Round], kills: [Kill], teams: [Team]
        var hasScoreboard: Bool, hasKillCams = false
        /// The name of the player who made the recording.
        var recorder: String?
    }
    /// The first map, for its picture.
    var map: String
    var title: String
    /// With its colour codes; empty when the server gave none.
    var server: String
    /// “Original 1.3 · 10 players · 21:30”, with “2 maps” before the players when there are.
    var facts: String
    var length: String
    var parts: [Part]
    var hasKillCams: Bool

    static let killLead = 2000
    static let notRecorded = "Weapon not recorded"
    static let killCamNote = "Kills during this player’s kill cams may be missing."
    static let nobodyKilled = "Nobody was killed in this recording."
    static let noScoreboardNote = "This recording has no scoreboard: the server sends one only when someone looks at it."
    static func stopsEarly(at length: String) -> String { "This recording stops early, at \(length). Everything before that is here and can be watched." }
    static func tooLong(at length: String) -> String { "This recording is too long to list in full. The list ends at \(length); you can watch all of it." }
    static let cannotBeRead = "This recording couldn’t be read, so there is nothing to show about it. It may be damaged. You can still try to watch it; the game goes back to its menu if it can’t."
    static func otherVersion(_ version: String) -> String { "This recording was made with version \(version) of the game. CoD2 Unbound plays recordings made with 1.3 and with CoD2x." }

    var hasRounds: Bool { parts.contains { !$0.rounds.isEmpty } }
    var killCount: Int { parts.reduce(0) { $0 + $1.kills.count } }
    func round(_ id: Round.ID?) -> Round? { id.flatMap { id in parts.first { $0.id == id.part }?.rounds.first { $0.id == id } } }
    /// The parts a choice covers, with that round's kills only; nil is all rounds.
    func kills(in round: Round.ID?) -> [Part] {
        guard let round else { return parts.filter { !$0.kills.isEmpty } }
        return parts.filter { $0.id == round.part }.map { part in
            var part = part; part.kills = part.kills.filter { $0.round == round.number }; return part
        }
    }
    func player(_ choice: (part: Int, id: Int)?) -> (part: Part, player: Player)? {
        guard let choice, let part = parts.first(where: { $0.id == choice.part }) else { return nil }
        return part.teams.flatMap(\.players).first { $0.id == choice.id }.map { (part, $0) }
    }
    func players(in round: Round.ID?) -> [Part] { parts.filter { round == nil || $0.id == round?.part } }
    /// “Round 7 · 8 kills”; without rounds “13 kills”, or “Kills” when there are none.
    func killsTitle(_ round: Round.ID?) -> String {
        let count = kills(in: round).reduce(0) { $0 + $1.kills.count }
        let kills = "\(count) kill\(count == 1 ? "" : "s")"
        if let round { return "Round \(round.number) · \(kills)" }
        if count == 0 { return "Kills" }
        return hasRounds ? "All rounds · \(kills)" : kills
    }

    /// Nil when there is nothing to list.
    init?(_ reading: RecordingReading, weapons: WeaponNames) {
        guard let facts = reading.facts else { return nil }
        // The list of a recording that is too long ends before the recording does: that time isn't its length,
        // and the round the list ends in wasn't cut off.
        let listEndsEarly = if case .tooLong = reading { true } else { false }
        let names = Dictionary(facts.players.map { ($0.id, $0) }) { first, _ in first }
        func shown(_ id: Int) -> String? {
            guard let player = names[id] else { return nil }
            return RecordingText.runs(player.name).isEmpty ? PlayerProfile.unnamed : RecordingText.clean(player.name)
        }
        // A map change as the recording stops leaves a part with nothing in it.
        let filled = facts.parts.enumerated().filter { $0.element.end > $0.element.start || !$0.element.kills.isEmpty || !$0.element.rounds.isEmpty }
        let shownParts = filled.isEmpty ? Array(facts.parts.enumerated().prefix(1)) : filled
        let first = shownParts[0].element
        var nextKill = 0, playing = Set<Int>()
        parts = shownParts.map { index, part in
            let rounds = part.rounds.map { round -> Round in
                if listEndsEarly, index == facts.parts.count - 1, round.end == nil, round == part.rounds.last {
                    return Round(id: .init(part: index, number: round.number), score: "–", length: "–", spoken: "Round \(round.number), not listed in full", start: round.start)
                }
                let length = max(0, (round.end ?? min(round.until, part.end)) - round.start)
                let score: String, spokenScore: String
                if round.end == nil { score = "Cut off"; spokenScore = "cut off" }
                else if let allies = round.allies, let axis = round.axis { score = "\(allies) – \(axis)"; spokenScore = "Allies \(allies), Axis \(axis)" }
                else { score = "–"; spokenScore = "" }
                let ending = Self.ending(round)
                let spoken = ["Round \(round.number)", spokenScore, ending.list.lowercased(), RecordingText.spokenTime(length)].filter { !$0.isEmpty }.joined(separator: ", ")
                return Round(id: .init(part: index, number: round.number), score: score, length: RecordingText.time(length), spoken: spoken, why: ending.list, ended: ending.words, start: round.start)
            }
            let kills = part.kills.map { kill -> Kill in
                defer { nextKill += 1 }
                let (weapon, missing) = Self.weapon(kill, weapons)
                let player = kill.withBomb ? nil : kill.attacker.flatMap(shown), killed = shown(kill.victim)
                let who = [player, killed].map { $0.map(RecordingText.plain) }
                let deed = switch (who[0], who[1]) {
                case (let player?, let killed?): kill.attacker == kill.victim ? "\(killed) died" : "\(player) killed \(killed)"
                case (nil, let killed?): "\(killed) died"
                default: "a kill"
                }
                let how = missing && weapon != Self.notRecorded ? "\(weapon), weapon not recorded" : weapon
                return Kill(id: nextKill, part: index, round: kill.round, time: RecordingText.time(kill.time), player: player, weapon: weapon, weaponMissing: missing,
                            killed: killed, spoken: "\(RecordingText.spokenTime(kill.time)), \(deed), \(how)", start: max(part.start, kill.time - Self.killLead))
            }
            let (teams, players) = Self.teams(part, players: facts.players, only: shownParts.count == 1, shown: shown, weapon: { Self.weapon($0, weapons) })
            playing.formUnion(players)
            return Part(id: index, mapName: MapCatalog.displayName(part.map), rounds: rounds, kills: kills, teams: teams, hasScoreboard: part.scoreboard?.rows.isEmpty == false, hasKillCams: !part.killCams.isEmpty, recorder: part.recorder.flatMap(shown))
        }
        map = first.map
        title = RecordingText.place(map: first.map, mode: first.mode)
        server = RecordingText.runs(first.server).isEmpty ? "" : RecordingText.clean(first.server)
        length = RecordingText.time(facts.length)
        let version = RecordingText.clean(facts.version, limit: 16)
        let edition = facts.edition == "cod2x" ? "CoD2x" : version.isEmpty ? "Original" : "Original \(version)"
        let maps = parts.count > 1 ? " · \(parts.count) maps" : ""
        self.facts = "\(edition)\(maps) · \(playing.count) player\(playing.count == 1 ? "" : "s")" + (listEndsEarly ? "" : " · \(length)")
        hasKillCams = facts.parts.contains { !$0.killCams.isEmpty }
    }

    /// The original game sends either the weapon or the way, never both; nothing is guessed.
    private static func weapon(_ kill: RecordingFacts.Kill, _ weapons: WeaponNames) -> (String, missing: Bool) {
        if kill.withBomb { return ("Bomb explosion", false) }
        if let file = kill.weaponName, !RecordingText.plain(file).isEmpty { return (weapons.shown(file), false) }
        switch kill.way {
        case "headShot": return ("Head shot", true)
        case "melee": return ("Melee", true)
        case "fell": return ("Fell", false)
        case "crushed": return ("Crushed", false)
        case "suicide": return ("Suicide", false)
        default: return (notRecorded, true)
        }
    }

    /// Who played in one part, by side: the scoreboard's rows first, in its order, then others who took part.
    /// Spectators are left out, except the one who made the recording.
    private static func teams(_ part: RecordingFacts.Part, players: [RecordingFacts.Player], only: Bool, shown: (Int) -> String?,
                              weapon: (RecordingFacts.Kill) -> (String, missing: Bool)) -> ([Team], playing: [Int]) {
        var side: [Int: String] = [:], order: [Int] = [], scores: [Int: Int] = [:]
        func add(_ id: Int, _ team: String?) {
            guard let team, team != "spectator", side[id] == nil, shown(id) != nil else { return }
            side[id] = team; order.append(id)
        }
        for row in part.scoreboard?.rows ?? [] where scores[row.player] == nil { scores[row.player] = row.score; add(row.player, row.team) }
        for kill in part.kills.reversed() {
            add(kill.victim, kill.victimTeam)
            if let attacker = kill.attacker { add(attacker, kill.attackerTeam) }
        }
        if only { for player in players { add(player.id, player.team) } }
        let playing = order
        if let recorder = part.recorder, side[recorder] == nil, shown(recorder) != nil { side[recorder] = ""; order.append(recorder) }
        // Without a scoreboard the order is the file's own.
        if scores.isEmpty { order.sort() }
        let statistics = RecordingStatistics.count(part, players: order, teams: side.values.contains { $0 == "allies" || $0 == "axis" }, weapon: weapon)
        func group(_ name: String?, _ keep: (String) -> Bool) -> Team? {
            let ids = order.filter { keep(side[$0] ?? "") }
            return ids.isEmpty ? nil : Team(name: name, players: ids.map {
                Player(id: $0, name: shown($0) ?? "", madeRecording: $0 == part.recorder, team: name, score: scores[$0], statistics: statistics[$0] ?? .init())
            })
        }
        return ([group("Allies") { $0 == "allies" }, group("Axis") { $0 == "axis" }, group(nil) { $0 != "allies" && $0 != "axis" }].compactMap { $0 }, playing)
    }
}
