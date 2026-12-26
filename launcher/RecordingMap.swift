import Foundation

// The map of a recording in words, and its time line. RecordingPlaces.swift knows who was where. The other launchers
// say the same; tests/launcher/fixtures/core-parity holds them to it.

extension RecordingPlaces.Side {
    var name: String? { switch self { case .allies: "Allies"; case .axis: "Axis"; case .none: nil } }
}

extension RecordingMoment.Player {
    /// “0:09 ago”, “Dead”. Empty for somebody who is on the map.
    var word: String {
        switch presence {
        case .seen: ""
        case .lost: RecordingText.time(since) + " ago"
        case .unseen: "Not seen yet"
        case .dead: "Dead"
        }
    }
    /// The same in the list of players, as VoiceOver reads it.
    func spoken(_ name: String, upstairs: Bool) -> String {
        let here = switch presence { case .seen: "on the map"; case .lost: "last seen \(RecordingText.spokenTime(since)) ago"; default: word.lowercased() }
        return ([name, here] + (upstairs && presence != .dead ? ["upstairs"] : [])).joined(separator: ", ")
    }
}

extension RecordingMoment.Share {
    /// Under a side's name. Empty when nearly nothing of it is missing.
    var word: String { isComplete ? "" : "On the map \(percent ?? 0)% of the time" }
}

/// What a map's words are about: who recorded, and how much of the time each side is there.
struct RecordingMapWords: Equatable, Sendable {
    /// The name of the player who recorded, as it is shown.
    var recorder: String?
    var shares: [(side: RecordingPlaces.Side, share: RecordingMoment.Share)]
    var players: Int

    static func == (left: Self, right: Self) -> Bool {
        left.recorder == right.recorder && left.players == right.players && left.shares.map(\.side) == right.shares.map(\.side) && left.shares.map(\.share) == right.shares.map(\.share)
    }

    /// `names` has the cleaned name of every player.
    init(_ moment: RecordingMoment, names: [Int: String]) {
        recorder = moment.places.recorder.map { RecordingText.isolated(RecordingText.plain(names[$0] ?? "Player")) }
        var sides: [RecordingPlaces.Side] = []
        for stay in moment.places.stays where !sides.contains(stay.side) { sides.append(stay.side) }
        shares = sides.map { ($0, moment.share($0)) }
        players = moment.everyone.count
    }

    static let reading = "Reading where everyone was…"
    static let noPicture = "This map isn’t on this computer, so there is no picture of it. Players, paths and kills are still shown."
    static let noPlaces = "Where everyone was couldn’t be read from this recording. Its rounds, kills and players are all here."

    /// “4 alive”: those who can be seen and those who can't.
    static func alive(_ players: [RecordingMoment.Player]) -> String { "\(players.filter { $0.presence != .dead }.count) alive" }

    func share(_ side: RecordingPlaces.Side) -> RecordingMoment.Share { shares.first { $0.side == side }?.share ?? .init() }
    private var who: String { recorder ?? "the player who recorded" }
    /// Those of whom something is missing: one side, or “the others”.
    private var missing: String? {
        let sides = shares.filter { !$0.share.isComplete }.map(\.side)
        return sides.isEmpty ? nil : (sides.count == 1 ? sides[0].name : nil) ?? "the others"
    }

    /// Under the list of players.
    func foot(narrow: Bool) -> String {
        if players == 1 { return "Only \(who) is in this recording." }
        guard let missing else { return "Every living player is in this recording all the time." }
        return narrow
            ? "Hollow: last known place. The server sent \(missing) only near \(who) or in sight."
            : "The server sent \(missing) only when they were near \(who) or in sight. A hollow dot is the last known place; a path breaks off where nothing was sent."
    }

    /// “13 rounds”, “round 7”; empty in a mode without rounds.
    static func rounds(_ count: Int, chosen: Int?) -> String {
        if let chosen { return "round \(chosen)" }
        return count == 0 ? "" : RecordingStatistics.counted(count, "round")
    }

    /// The two lines under a heat map: what it shows, and what it can't. `player` is the name of the one it is of.
    func heat(_ kind: RecordingHeat.Kind, player: String?, side: RecordingPlaces.Side?, rounds: String, count: Int, placed: Int) -> (String, String) {
        let one = player.map { RecordingText.isolated(RecordingText.plain($0)) }, whom = one ?? side?.name ?? "everyone"
        let Whom = whom == "everyone" ? "Everyone" : whom, after = rounds.isEmpty ? "" : ", " + rounds
        if kind == .places {
            guard side.map({ share($0).isComplete }) ?? (missing == nil) else {
                return ("Where \(whom) \(one == nil && side?.name != nil ? "were" : "was") seen\(after)", "A place without color may only mean that \(who) wasn’t near.")
            }
            let own = one != nil && one == recorder || whom == "everyone"
            return ("Where \(whom) spent their time\(after)", own ? "" : "\(Whom) \(one == nil ? "are" : "is") in this recording all the time that \(who) lived.")
        }
        let some = one ?? "a player", sign = kind == .kills ? "a dot is where \(some) stood" : "a cross is where \(some) fell"
        return ("\(Whom) · \(RecordingStatistics.counted(count, kind == .kills ? "kill" : "death")), \(placed) with a place · \(sign)",
                count == placed ? "" : "A kill has a place only if the server was sending that player to \(who) just then.")
    }

    /// Over the heat map of a side's places when much of its time is missing.
    func heatNote(_ kind: RecordingHeat.Kind, player: String?, side: RecordingPlaces.Side?) -> String? {
        guard kind == .places, player == nil, let side, let name = side.name, shares.contains(where: { $0.side == side }), !share(side).isComplete else { return nil }
        return "This is \(share(side).percent ?? 0)% of \(name)’\(side == .axis ? "s" : "") time. The recording doesn’t hold the rest."
    }
}

// MARK: - The time line

/// The whole recording, one piece after the other: rounds, and what lies between them.
struct RecordingSegment: Equatable, Sendable {
    var part: Int, start: Int, end: Int
    /// “7”, “Toujane · 1”, “9, cut off”; empty between rounds and in a mode without them.
    var label = ""
    /// nil for what lies between rounds.
    var round: Int?
    var cut = false

    static func all(_ facts: RecordingFacts, shown: [Int], stopsEarly: Bool) -> [RecordingSegment] {
        shown.filter(facts.parts.indices.contains).flatMap { id -> [RecordingSegment] in
            let part = facts.parts[id], name = shown.count > 1 ? MapCatalog.displayName(part.map) : ""
            guard !part.rounds.isEmpty else { return [RecordingSegment(part: id, start: part.start, end: part.end, label: name)] }
            var result: [RecordingSegment] = [], at = part.start
            for (index, round) in part.rounds.enumerated() {
                if round.start > at { result.append(RecordingSegment(part: id, start: at, end: round.start)) }
                let cut = stopsEarly && id == shown.last && index == part.rounds.count - 1 && round.end == nil
                result.append(RecordingSegment(part: id, start: round.start, end: round.until, label: (!name.isEmpty && index == 0 ? name + " · " : "") + "\(round.number)" + (cut ? ", cut off" : ""),
                                               round: round.number, cut: cut))
                at = round.until
            }
            if at < part.end { result.append(RecordingSegment(part: id, start: at, end: part.end)) }
            return result
        }
    }

    /// Where Previous Round goes: to the start of this one, or, when that was just now, to the one before.
    static func previous(_ all: [RecordingSegment], from time: Int) -> Int {
        all.last { $0.round != nil && $0.start < time - 2000 }?.start ?? all.first?.start ?? 0
    }
    /// nil after the last one.
    static func next(_ all: [RecordingSegment], from time: Int) -> Int? { all.first { $0.round != nil && $0.start > time }?.start }
}

extension RecordingFacts {
    /// The score before a round: “Allies 4 – 2 Axis”. Empty when the recording doesn't say.
    func scoreBefore(part: Int, round: Int) -> String {
        guard parts.indices.contains(part), let index = parts[part].rounds.firstIndex(where: { $0.number == round }) else { return "" }
        guard index > 0 else { return round == 1 ? "Allies 0 – 0 Axis" : "" }
        let before = parts[part].rounds[index - 1]
        guard let allies = before.allies, let axis = before.axis else { return "" }
        return "Allies \(allies) – \(axis) Axis"
    }
}

extension RecordingMoment {
    /// The moment as VoiceOver reads it, when it asks.
    func spoken(at time: Int, round: Int?) -> String {
        let players = players(at: time)
        let sides = [RecordingPlaces.Side.allies, .axis, .none].filter { side in players.contains { $0.side == side } }
        let alive = sides.map { side in [side.name, RecordingMapWords.alive(players.filter { $0.side == side })].compactMap { $0 }.joined(separator: " ") }
        let planted = places.marks.contains { $0.what == .bomb && $0.start <= time && time < $0.end }
        return ([RecordingText.spokenTime(time)] + (round.map { ["round \($0)"] } ?? []) + alive + (planted ? ["bomb planted"] : [])).joined(separator: ", ")
    }
}
