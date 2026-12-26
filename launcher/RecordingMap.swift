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

    static let speeds: [(value: Double, title: String)] = [(0.5, "½×"), (1, "1×"), (2, "2×"), (4, "4×"), (8, "8×")]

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

    /// Whether places may be missing from a heat map: it is drawn in dots then. The one who recorded was always there.
    func isPartial(player: String?, side: RecordingPlaces.Side?) -> Bool {
        if let player, RecordingText.isolated(RecordingText.plain(player)) == recorder { return false }
        return side.map { !share($0).isComplete } ?? (missing != nil)
    }

    /// The two lines under a heat map: what it shows, and what it can't. `player` is the name of the one it is of.
    func heat(_ kind: RecordingHeat.Kind, player: String?, side: RecordingPlaces.Side?, rounds: String, count: Int, placed: Int) -> (String, String) {
        let one = player.map { RecordingText.isolated(RecordingText.plain($0)) }, whom = one ?? side?.name ?? "everyone"
        let Whom = whom == "everyone" ? "Everyone" : whom, after = rounds.isEmpty ? "" : ", " + rounds
        if kind == .places {
            if isPartial(player: player, side: side) {
                return ("Where \(whom) \(one == nil && side?.name != nil ? "were" : "was") seen\(after)", "A place without dots may only mean that \(who) wasn’t near.")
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

// MARK: - Its names

/// A name that wants to stand at a mark. Lengths are points of the screen.
struct MapNameWish: Equatable, Sendable {
    var player: Int
    /// The middle of the mark, and half of the text's width.
    var x: Double, y: Double, half: Double
    /// Two for a player who was seen last: “0:09 ago” stands under the name.
    var lines = 1
    /// 0 is somebody the player follows or points at, 1 who recorded, 2 the living, 3 the last seen, 4 the dead.
    var rank: Int

    private typealias Box = (left: Double, top: Double, right: Double, bottom: Double)
    private func box(above: Bool) -> Box {
        let height = 14 * Double(lines), top = above ? y - 14 - height : y + 14
        return (x - half, top, x + half, top + height)
    }

    /// Which names are written, and whether each stands above its mark instead of below. A name that would cover another
    /// one or a mark is left out; the list beside the map has them all. One that was there keeps its place while it fits.
    static func place(_ wishes: [MapNameWish], before: [Int: Bool]) -> [Int: Bool] {
        // How far a mark reaches from its middle, and what a name needs more before it comes back, so that none flickers.
        let reach = 9.0, spare = 4.0
        var placed: [Int: Bool] = [:], boxes: [Box] = []
        for wish in wishes.sorted(by: { ($0.rank, $0.player) < ($1.rank, $1.player) }) {
            let last = before[wish.player]
            func fits(_ above: Bool) -> Bool {
                let box = wish.box(above: above), room = last == above ? 0 : spare
                return boxes.allSatisfy { box.left - room >= $0.right || box.right + room <= $0.left || box.top >= $0.bottom || box.bottom <= $0.top }
                    && wishes.allSatisfy { $0.player == wish.player || box.left - room >= $0.x + reach || box.right + room <= $0.x - reach || box.top - room >= $0.y + reach || box.bottom + room <= $0.y - reach }
            }
            let first = last ?? false
            guard let above = fits(first) ? first : fits(!first) ? !first : wish.rank == 0 ? first : nil else { continue }
            placed[wish.player] = above
            boxes.append(wish.box(above: above))
        }
        return placed
    }
}

// MARK: - Its colours

/// 0xRRGGBB. The floors have the most light a dark screen needs to tell them from walls and holes; the players stand out from
/// all of it.
struct MapTones: Equatable, Sendable {
    var outside: Int, wall: Int
    /// In the order of MapPlan.Ground.
    var ground: [Int]
    /// `halo` is around marks and names, `none` for players in a mode without teams, `heat` from little to much.
    var text: Int, dim: Int, halo: Int, site: Int, allies: Int, axis: Int, none: Int, bomb: Int
    var heat: [Int]

    static let dark = MapTones(outside: 0x14170f, wall: 0x1d2017, ground: [0x504c3d, 0x465336, 0x5b4634, 0x5a574c, 0x615840, 0x666b6d, 0x4c5356, 0x2a4649],
                               text: 0xf3ecdc, dim: 0xa9a28f, halo: 0x14170f, site: 0xf3ecdc, allies: 0x5b9bf0, axis: 0xe0803a, none: 0xcfc6b1, bomb: 0xe8c478,
                               heat: [0x6b5327, 0xa37c37, 0xe2bd72, 0xfff1cf])
    static let light = MapTones(outside: 0xddd3bd, wall: 0xb5aa8c, ground: [0xf4eddc, 0xe2e5c8, 0xeed9bd, 0xe6e2d6, 0xf3e6c2, 0xffffff, 0xdfe3e2, 0xc9dde0],
                               text: 0x1f1e17, dim: 0x615e51, halo: 0xfbf7ec, site: 0x26251d, allies: 0x2a5db0, axis: 0xb4481a, none: 0x55523f, bomb: 0x8a5a12,
                               heat: [0xc9b98a, 0xa3873f, 0x6b4a12, 0x33230a])

    func side(_ side: RecordingPlaces.Side) -> Int { switch side { case .allies: allies; case .axis: axis; case .none: none } }

    /// What a cell of the plan looks like: its kind of ground, the higher the lighter.
    static func ground(_ value: UInt8, dark: Bool) -> Int {
        let tones = dark ? Self.dark : light
        guard let (kind, level) = MapPlan.ground(value) else { return value == 1 ? tones.wall : tones.outside }
        let base = tones.ground[MapPlan.Ground.allCases.firstIndex(of: kind)!], shine = dark ? 2400 + 45 * level : 2790 + 11 * level
        return [16, 8, 0].reduce(0) { $0 | min(255, (base >> $1 & 255) * shine / 3000) << $1 }
    }

    /// The colour of a strength in a heat map, from 1 to 255, and how much it covers, in 255ths.
    func heat(_ strength: UInt8) -> (tone: Int, cover: Int) {
        let strength = Int(strength), step = min(2, strength * 3 / 255), rest = strength * 3 - step * 255
        let tone = [16, 8, 0].reduce(0) { mixed, shift in
            let one = heat[step] >> shift & 255, other = heat[step + 1] >> shift & 255
            return mixed | (one + (other - one) * rest / 255) << shift
        }
        return (tone, 64 + strength * 153 / 255)
    }
}
