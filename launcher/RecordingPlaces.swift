import Foundation

// Where everyone was in a recording, for the map from above. The program demofacts answers with places four times
// a second (--places); here they are unpacked and checked, and here is what the page may say about a moment, a stretch
// of time and a heat map. All of it counts in whole numbers, so every launcher comes to the same;
// tests/launcher/fixtures/core-parity holds them to it.

struct RecordingPlaces: Equatable, Sendable {
    struct Point: Equatable, Sendable { var x: Int, y: Int, z: Int }
    enum Side: String, Sendable { case allies, axis, none }

    /// One player's places, or one grenade's, in the order of time. The arrays go together.
    struct Path: Equatable, Sendable {
        var times: [Int] = [], points: [Point] = []
        /// Where the player looks: 256 steps, 0 is east, 64 is north.
        var looks: [Int] = []
        /// The side at each place.
        var sides: [Side] = []
    }
    /// From when to when a player was in the match on one side.
    struct Stay: Equatable, Sendable { var player: Int, side: Side, start: Int, end: Int }
    struct Mark: Equatable, Sendable {
        enum Kind: String, Sendable { case siteA, siteB, bomb, mark }
        var start: Int, end: Int, what: Kind, at: Point
    }
    /// A kill of the recording's own list, with what is known of the two places.
    struct Kill: Equatable, Sendable { var time: Int, victim: Int, attacker: Int?, victimAt: Point?, attackerAt: Point? }
    struct Span: Equatable, Sendable {
        var start: Int, end: Int
        func contains(_ time: Int) -> Bool { start <= time && time < end }
    }

    var start: Int, end: Int
    /// Who made the recording.
    var recorder: Int?
    /// From the start of each round until the next one begins. Empty in a mode without rounds.
    var rounds: [Span] = []
    var players: [Int: Path] = [:]
    var stays: [Stay] = []
    var flights: [Path] = []
    var kills: [Kill] = []
    var marks: [Mark] = []
    var planted: [Int] = []
    var killCams: [Span] = []

    /// Two places belong together when they are at most `gap` apart in time, and no farther than a player or a grenade goes.
    static let gap = 750, held = 500, trailLength = 5000, killLine = 2000, feed = 5000, step = 500, cell = 32, complete = 99
}

// MARK: - The answer

extension RecordingPlaces {
    private struct Unexpected: Error {}
    private struct Answer: Decodable {
        struct Track: Decodable { var player: Int, team: String?, places: String }
        struct Stay: Decodable { var player: Int, team: String?, start: Int, end: Int }
        struct Kill: Decodable { var victim: [Int]?, attacker: [Int]? }
        struct Objective: Decodable { var start: Int, end: Int, what: String, at: [Int] }
        struct Part: Decodable {
            var start: Int, tracks: [Track], stays: [Stay], flights: [String], kills: [Kill], objectives: [Objective], planted: [Int], killCams: [[Int]]
        }
        var format: Int, readable: Bool, stopped: String, parts: [Part]
    }

    /// The places of every map of the recording, in the order of its list. nil when there is no answer that fits.
    static func read(_ answer: RecordingProgram.Answer?, parts: [RecordingFacts.Part]) -> [RecordingPlaces]? {
        guard let answer, answer.status == 0, let found = try? JSONDecoder().decode(Answer.self, from: answer.output),
              found.format == 1, found.readable, found.parts.count == parts.count else { return nil }
        return try? zip(found.parts, parts).map { try places($0, beside: $1) }
    }

    /// One map's places beside what the list says about it. The two answers are about the same file, so they have to agree.
    private static func places(_ found: Answer.Part, beside part: RecordingFacts.Part) throws -> RecordingPlaces {
        let limit = 0...1_209_600_000
        guard found.start == part.start, found.kills.count == part.kills.count,
              found.stays.allSatisfy({ limit.contains($0.start) && limit.contains($0.end) }), found.objectives.allSatisfy({ limit.contains($0.start) && limit.contains($0.end) }),
              found.planted.allSatisfy(limit.contains), found.killCams.allSatisfy({ $0.count == 2 }) else { throw Unexpected() }
        // The last moment of the recording belongs to its last round.
        var result = RecordingPlaces(start: part.start, end: part.end, recorder: part.recorder, rounds: part.rounds.map { Span(start: $0.start, end: $0.until == part.end ? $0.until + 1 : $0.until) })
        for entry in found.tracks {
            let path = try track(entry.places, start: part.start, end: part.end, side: side(entry.team))
            guard var before = result.players[entry.player] else { result.players[entry.player] = path; continue }
            // A player who was on both sides, one after the other.
            guard (before.times.last ?? 0) <= (path.times.first ?? 0) else { throw Unexpected() }
            before.times += path.times; before.points += path.points; before.looks += path.looks; before.sides += path.sides
            result.players[entry.player] = before
        }
        result.stays = found.stays.map { Stay(player: $0.player, side: side($0.team), start: $0.start, end: $0.end) }
        result.flights = try found.flights.map { try track($0, start: part.start, end: part.end, side: .none) }
        result.kills = try zip(found.kills, part.kills).map { places, kill in
            Kill(time: kill.time, victim: kill.victim, attacker: kill.attacker, victimAt: try places.victim.map(point), attackerAt: try places.attacker.map(point))
        }
        result.marks = try found.objectives.map { mark in
            guard let what = Mark.Kind(rawValue: mark.what) else { throw Unexpected() }
            return Mark(start: mark.start, end: mark.end, what: what, at: try point(mark.at))
        }
        result.planted = found.planted
        result.killCams = found.killCams.map { Span(start: $0[0], end: $0[1]) }
        return result
    }
    /// As far as a map can go from its middle.
    private static let reach = -32000...32000
    private static func side(_ team: String?) -> Side { team.flatMap(Side.init) ?? .none }
    private static func point(_ numbers: [Int]) throws -> Point {
        guard numbers.count == 3, numbers.allSatisfy(reach.contains) else { throw Unexpected() }
        return Point(x: numbers[0], y: numbers[1], z: numbers[2])
    }

    /// Base64 as our programs write it, without spaces or line breaks.
    fileprivate static func unpacked(_ text: String) -> [UInt8]? { Data(base64Encoded: text).map { [UInt8]($0) } }

    /// A track: from each place to the next the time and the three steps, seven bits a byte and folded, then the look.
    private static func track(_ text: String, start: Int, end: Int, side: Side) throws -> Path {
        guard let bytes = unpacked(text) else { throw Unexpected() }
        var path = Path(), at = 0, time = start, from = [0, 0, 0]
        func number() throws -> Int {
            var value = 0
            for shift in stride(from: 0, to: 35, by: 7) {
                guard at < bytes.count else { break }
                let byte = Int(bytes[at]); at += 1
                value |= (byte & 127) << shift
                if byte < 128 { return value & 1 == 1 ? ~(value >> 1) : value >> 1 }
            }
            throw Unexpected()
        }
        while at < bytes.count {
            let step = try number()
            time += step
            guard step >= 0, time <= end else { throw Unexpected() }
            for axis in 0..<3 {
                from[axis] += try number()
                guard reach.contains(from[axis]) else { throw Unexpected() }
            }
            guard at < bytes.count else { throw Unexpected() }
            path.times.append(time); path.points.append(Point(x: from[0], y: from[1], z: from[2])); path.looks.append(Int(bytes[at])); path.sides.append(side)
            at += 1
        }
        return path
    }
}

extension RecordingPlaces.Path {
    /// The last place whose time is not after `time`, or -1.
    func last(at time: Int) -> Int {
        var low = 0, high = times.count
        while low < high {
            let middle = (low + high) / 2
            if times[middle] <= time { low = middle + 1 } else { high = middle }
        }
        return low - 1
    }
    /// Whether a player or a grenade went from one place to the next, and nothing is missing between them.
    func linked(_ index: Int) -> Bool {
        guard index >= 0, index + 1 < times.count else { return false }
        let apart = times[index + 1] - times[index], x = points[index + 1].x - points[index].x, y = points[index + 1].y - points[index].y
        return apart <= RecordingPlaces.gap && x * x + y * y <= 4 * apart * apart
    }
    fileprivate func between(_ index: Int, _ time: Int) -> (at: RecordingPlaces.Point, look: Int) {
        let at = points[index], look = looks[index] * 16
        guard linked(index), times[index + 1] > times[index] else { return (at, look) }
        let next = points[index + 1], passed = time - times[index], whole = times[index + 1] - times[index]
        func part(_ one: Int, _ other: Int) -> Int { one + (other - one) * passed / whole }
        // The short way around.
        let turn = (looks[index + 1] * 16 - look + 6144) % 4096 - 2048
        return (.init(x: part(at.x, next.x), y: part(at.y, next.y), z: part(at.z, next.z)), (look + turn * passed / whole + 4096) % 4096)
    }
    fileprivate func trail(to time: Int, from: Int, now: RecordingPlaces.Point) -> [[RecordingMoment.Trailed]] {
        var pieces: [[RecordingMoment.Trailed]] = [[]]
        let last = last(at: time), first = self.last(at: from - 1) + 1
        if first <= last {
            for index in first...last {
                pieces[pieces.count - 1].append(.init(at: points[index], ago: time - times[index]))
                if index < last, !linked(index) { pieces.append([]) }
            }
        }
        pieces[pieces.count - 1].append(.init(at: now, ago: 0))
        return pieces.filter { $0.count > 1 }
    }
}

// MARK: - A moment

/// What can be said about one map at any moment.
struct RecordingMoment: Sendable {
    /// seen: the server was sending this player. lost: it wasn't; the last place is known. unseen: not seen in this round yet.
    enum Presence: String, Sendable { case seen, lost, unseen, dead }
    struct Player: Equatable, Sendable {
        var player: Int, side: RecordingPlaces.Side, presence: Presence
        /// nil when no place is known.
        var at: RecordingPlaces.Point?
        /// 4,096 steps around, 0 is east and 1,024 north.
        var look = 0
        /// Milliseconds since the last place, or since the death.
        var since = 0
    }
    struct Trailed: Equatable, Sendable {
        var at: RecordingPlaces.Point
        /// How long ago.
        var ago: Int
    }
    struct Flight: Equatable, Sendable { var at: RecordingPlaces.Point, way: [[Trailed]] }
    struct Share: Equatable, Sendable {
        var seen = 0, all = 0
        /// In whole hundredths, never more than there is. nil when nobody was there to be seen.
        var percent: Int? { all == 0 ? nil : seen * 100 / all }
        var isComplete: Bool { (percent ?? 100) >= RecordingPlaces.complete }
    }

    let places: RecordingPlaces
    /// The players of the list, by number.
    let everyone: [Int]
    private let deaths: [Int: [RecordingPlaces.Kill]]
    private let stays: [Int: [RecordingPlaces.Stay]]

    init(_ places: RecordingPlaces) {
        self.places = places
        deaths = Dictionary(grouping: places.kills, by: \.victim)
        stays = Dictionary(grouping: places.stays, by: \.player)
        everyone = stays.keys.sorted()
    }

    /// The place of the round a moment lies in.
    func round(at time: Int) -> Int? { places.rounds.lastIndex { $0.contains(time) } }
    /// What happened before this moment's round, or before its warm-up, says nothing about it.
    private func begun(_ time: Int) -> Int {
        round(at: time).map { places.rounds[$0].start } ?? places.rounds.reduce(places.start) { $1.end <= time ? max($0, $1.end) : $0 }
    }

    /// nil while the player isn't in the match.
    func player(_ player: Int, at time: Int) -> Player? { self.player(player, at: time, begun: begun(time)) }
    private func player(_ player: Int, at time: Int, begun: Int) -> Player? {
        guard let stay = stays[player]?.last(where: { $0.start <= time }), time <= stay.end else { return nil }
        let path = places.players[player]
        var index = path?.last(at: time) ?? -1
        if let path, index >= 0, path.times[index] < begun { index = -1 }
        let seen = index >= 0 ? path?.times[index] ?? 0 : -1
        if let death = deaths[player]?.last(where: { $0.time <= time && $0.time >= begun }), seen <= death.time {
            return Player(player: player, side: stay.side, presence: .dead, at: death.victimAt, since: time - death.time)
        }
        guard let path, index >= 0 else { return Player(player: player, side: stay.side, presence: .unseen) }
        let (at, look) = path.between(index, time), here = path.linked(index) || time - seen <= RecordingPlaces.held
        return Player(player: player, side: stay.side, presence: here ? .seen : .lost, at: at, look: look, since: here ? 0 : time - seen)
    }
    func players(at time: Int) -> [Player] {
        let begun = begun(time)
        return everyone.compactMap { player($0, at: time, begun: begun) }
    }

    /// The way of the last seconds, up to where the player is now, in pieces: a new one after a place that is missing.
    func trail(_ player: Int, at time: Int) -> [[Trailed]] {
        guard let path = places.players[player], let now = self.player(player, at: time), now.presence == .seen, let at = now.at else { return [] }
        return path.trail(to: time, from: max(begun(time), time - RecordingPlaces.trailLength), now: at)
    }

    /// The grenades in the air, each with its way so far.
    func flights(at time: Int) -> [Flight] {
        places.flights.compactMap { path in
            let index = path.last(at: time)
            guard index >= 0, time - path.times[index] <= RecordingPlaces.gap || index + 1 < path.times.count else { return nil }
            let at = path.between(index, time).at
            return Flight(at: at, way: path.trail(to: time, from: path.times[0], now: at))
        }
    }

    /// Bomb sites and the bomb. The last ones stay until the end of the recording.
    func marks(at time: Int) -> [RecordingPlaces.Mark] {
        places.marks.filter { $0.start <= time && (time < $0.end || $0.end == places.end && time <= $0.end) }
    }

    /// The kills whose line is drawn, and those named in the corner, the newest last.
    func recent(at time: Int, within: Int) -> [RecordingPlaces.Kill] {
        let begun = begun(time)
        return places.kills.filter { $0.time <= time && time - $0.time <= within && $0.time >= begun }
    }

    /// How much of the time of this side's living players is on the map, counted while the player who recorded lived; that
    /// player isn't counted. A server sends the rest of it only to those who watch somebody else.
    func share(_ side: RecordingPlaces.Side, in span: RecordingPlaces.Span? = nil) -> Share {
        let span = span ?? RecordingPlaces.Span(start: places.start, end: places.end), step = RecordingPlaces.step
        let playing = everyone.filter { $0 != places.recorder }
        var share = Share()
        for time in stride(from: (span.start + step - 1) / step * step, to: span.end, by: step) {
            if !places.rounds.isEmpty, round(at: time) == nil { continue }
            if places.killCams.contains(where: { $0.contains(time) }) { continue }
            let begun = begun(time)
            if let recorder = places.recorder, player(recorder, at: time, begun: begun)?.presence != .seen { continue }
            for player in playing {
                guard let mark = self.player(player, at: time, begun: begun), mark.side == side, mark.presence != .dead else { continue }
                share.all += 1
                if mark.presence == .seen { share.seen += 1 }
            }
        }
        return share
    }
}

// MARK: - A heat map

struct RecordingHeat: Equatable, Sendable {
    enum Kind: String, CaseIterable, Sendable { case places, kills, deaths }
    enum Of: Hashable, Sendable { case everyone, side(RecordingPlaces.Side), player(Int) }

    /// The west and the north edge of the first cell. Cells go east, then south.
    var left = 0, top = 0, columns = 0, rows = 0
    /// 0 for a cell that isn't drawn, up to 255 for the busiest ones.
    var strengths: [UInt8] = []
    /// Where the kills or deaths happened that have a place.
    var points: [RecordingPlaces.Point] = []
    /// All of them. For places, how many there are.
    var count = 0

    /// Counted in cells of 32 units, each spread over its neighbours; the busiest two hundredths count as one strength.
    init(_ places: RecordingPlaces, _ kind: Kind, of: Of, in span: RecordingPlaces.Span? = nil) {
        let span = span ?? .init(start: places.start, end: places.end)
        func wanted(_ player: Int, _ side: RecordingPlaces.Side) -> Bool {
            switch of { case .everyone: true; case .side(let wanted): side == wanted; case .player(let wanted): player == wanted }
        }
        var points: [RecordingPlaces.Point] = []
        if kind == .places {
            for (player, path) in places.players {
                for index in path.times.indices.dropFirst(path.last(at: span.start - 1) + 1).prefix(while: { path.times[$0] < span.end }) where wanted(player, path.sides[index]) {
                    points.append(path.points[index])
                }
            }
            count = points.count
        } else {
            for kill in places.kills where span.contains(kill.time) {
                guard let player = kind == .kills ? kill.attacker : kill.victim, kind == .deaths || player != kill.victim,
                      wanted(player, places.side(of: player, at: kill.time)) else { continue }
                count += 1
                if let at = kind == .kills ? kill.attackerAt : kill.victimAt { points.append(at) }
            }
            self.points = points
        }
        guard !points.isEmpty else { return }
        let cell = RecordingPlaces.cell
        func cellOf(_ value: Int) -> Int { value >= 0 ? value / cell : -((cell - 1 - value) / cell) }
        // Two cells more on each side, for what spreads there.
        let west = points.map { cellOf($0.x) }.min()! - 2, north = points.map { cellOf($0.y) }.max()! + 2
        columns = points.map { cellOf($0.x) }.max()! - west + 3
        rows = north - points.map { cellOf($0.y) }.min()! + 3
        var counts = [Int](repeating: 0, count: columns * rows)
        for point in points { counts[(north - cellOf(point.y)) * columns + cellOf(point.x) - west] += 1 }
        let values = Self.spread(Self.spread(counts, 1), columns), sorted = values.filter { $0 > 0 }.sorted(), most = sorted[(sorted.count - 1) * 98 / 100]
        // Less than an eighth of that is left out: it would only be a haze.
        strengths = values.map { $0 * 8 < most ? 0 : UInt8(min(255, $0 * 255 / most)) }
        left = west * cell; top = (north + 1) * cell
    }
    private static func spread(_ values: [Int], _ step: Int) -> [Int] {
        var result = [Int](repeating: 0, count: values.count)
        // The two empty cells at each edge keep this inside.
        for (index, value) in values.enumerated() where value > 0 {
            for (place, weight) in [1, 4, 6, 4, 1].enumerated() { result[index + (place - 2) * step] += value * weight }
        }
        return result
    }
}

extension RecordingPlaces {
    /// The side a player was on, or none when that isn't known.
    func side(of player: Int, at time: Int) -> Side { stays.last { $0.player == player && $0.start <= time }?.side ?? .none }
}

// MARK: - The ground

/// The map from above: cells from the north-west corner, row by row.
struct MapPlan: Equatable, Sendable {
    enum Ground: String, CaseIterable, Sendable { case earth, grass, wood, stone, sand, snow, metal, water }
    static let levels = 31

    var left: Int, top: Int
    /// One cell, in units of the game.
    var unit: Int
    var width: Int, height: Int, low: Int, high: Int
    /// 0 is outside, 1 a wall; the others name a kind and one of 31 heights.
    var ground: [UInt8]
    /// The floors above another.
    var upstairs: [UInt8]?

    private struct Answer: Decodable {
        var format: Int, left: Int, top: Int, unit: Int, width: Int, height: Int, low: Int, high: Int, levels: Int
        var kinds: [String], ground: String, upstairs: String?
    }
    /// From the program that draws it (tools/mapplan). nil when there is none.
    init?(_ answer: RecordingProgram.Answer?) {
        guard let answer, answer.status == 0, let plan = try? JSONDecoder().decode(Answer.self, from: answer.output),
              plan.format == 1, plan.levels == Self.levels, plan.kinds == Ground.allCases.map(\.rawValue),
              (1...4096).contains(plan.width), (1...4096).contains(plan.height), (1...1024).contains(plan.unit), plan.low < plan.high,
              [plan.left, plan.top, plan.low, plan.high].allSatisfy((-1_000_000...1_000_000).contains),
              let ground = Self.cells(plan.ground, plan.width * plan.height) else { return nil }
        (left, top, unit, width, height, low, high, self.ground) = (plan.left, plan.top, plan.unit, plan.width, plan.height, plan.low, plan.high, ground)
        if let text = plan.upstairs {
            guard let cells = Self.cells(text, width * height) else { return nil }
            upstairs = cells
        }
    }
    private static func cells(_ text: String, _ count: Int) -> [UInt8]? {
        guard let pairs = RecordingPlaces.unpacked(text), pairs.count % 2 == 0 else { return nil }
        var result: [UInt8] = []
        result.reserveCapacity(count)
        for index in stride(from: 0, to: pairs.count, by: 2) {
            let length = Int(pairs[index]) + 1
            guard result.count + length <= count, Int(pairs[index + 1]) < 2 + Ground.allCases.count * levels else { return nil }
            result.append(contentsOf: repeatElement(pairs[index + 1], count: length))
        }
        return result.count == count ? result : nil
    }

    /// Which kind of ground a cell is and how high, from 0 to 30; nil for a wall and what is outside.
    static func ground(_ value: UInt8) -> (kind: Ground, level: Int)? {
        let place = Int(value) - 2
        guard place >= 0, place < Ground.allCases.count * levels else { return nil }
        return (Ground.allCases[place / levels], place % levels)
    }

    /// Whether somebody at this place is on an upper floor: nearer to it than to the ground below.
    func isUpstairs(_ point: RecordingPlaces.Point) -> Bool {
        guard let upstairs, point.x >= left, point.y <= top else { return false }
        let column = (point.x - left) / unit, row = (top - point.y) / unit
        guard column < width, row < height, let above = Self.ground(upstairs[row * width + column]) else { return false }
        guard let below = Self.ground(ground[row * width + column]) else { return true }
        // Both sides times twice the number of steps, to stay with whole numbers.
        return (point.z - low) * 2 * (Self.levels - 1) > (above.level + below.level) * (high - low)
    }
}
