import Foundation

// The match of one recording seen from above, as its page shows it: the moment, who is followed or hidden, what a heat map
// adds up, and the maps' drawings. Who is where comes from RecordingPlaces.swift, the words from RecordingMap.swift.

/// The time of the match. While it plays, the map asks for a step with every picture of the screen, and the lists beside it
/// follow a few times a second. While it stands still, nothing runs.
@MainActor final class MapClock: ObservableObject {
    let start: Int, end: Int
    /// For the lists and the time line.
    @Published private(set) var time: Int
    @Published private(set) var playing = false
    @Published private(set) var speed = 1.0
    /// To the millisecond, for the map.
    private(set) var exact: Double
    /// The map draws itself again, and starts or stops asking for steps.
    var moved: () -> Void = {}
    private var last: Double?, told = 0.0

    init(start: Int, end: Int, time: Int? = nil) {
        self.start = start; self.end = max(start, end)
        let first = min(max(start, end), max(start, time ?? start))
        exact = Double(first); self.time = first
    }
    func play() {
        guard !playing else { return }
        if exact >= Double(end) { exact = Double(start) }
        last = nil; playing = true
        tell()
    }
    func pause() {
        guard playing else { return }
        playing = false
        tell()
    }
    func toggle() { if playing { pause() } else { play() } }
    func seek(_ time: Int) { exact = Double(min(end, max(start, time))); tell() }
    func set(speed: Double) { self.speed = speed }
    func change(speed step: Int) {
        guard let index = RecordingMapWords.speeds.firstIndex(where: { $0.value == speed }), RecordingMapWords.speeds.indices.contains(index + step) else { return }
        speed = RecordingMapWords.speeds[index + step].value
    }
    /// One picture of the screen, `now` in seconds. After a pause of the system's own, as behind another window, the match
    /// goes on where it was.
    func step(_ now: Double) {
        guard playing else { return }
        let passed = min(250, (now - (last ?? now)) * 1000)
        last = now
        exact = min(Double(end), exact + passed * speed)
        if exact >= Double(end) { playing = false; tell(); return }
        if now - told >= 0.25 { told = now; tell() } else { moved() }
    }
    private func tell() {
        if time != Int(exact) { time = Int(exact) }
        moved()
    }
}

@MainActor final class RecordingMapModel: ObservableObject, Equatable {
    nonisolated static func == (one: RecordingMapModel, other: RecordingMapModel) -> Bool { one === other }

    enum State { case reading, failed, ready }
    struct Heat: Equatable {
        var kind = RecordingHeat.Kind.places, of = RecordingHeat.Of.everyone
        /// The place of a round on the map that is shown; nil is all of them.
        var round: Int?
    }
    enum Size { case larger, smaller, whole }

    let facts: RecordingFacts, content: RecordingPage, segments: [RecordingSegment], clock: MapClock
    /// With their colour codes, and without.
    let names: [Int: String], plain: [Int: String]
    @Published private(set) var state = State.reading
    /// One for each map of the recording.
    private(set) var moments: [RecordingMoment] = [], words: [RecordingMapWords] = []
    /// By map. One that isn't here is still being drawn, nil has no picture.
    @Published private(set) var plans: [Int: MapPlan?] = [:]
    @Published var followed: Int? { didSet { if let followed { hidden.remove(followed) } } }
    @Published var hidden: Set<Int> = []
    @Published var upper = false
    @Published var heat: Heat?
    /// The buttons for the size of the map.
    var resize: (Size) -> Void = { _ in }

    init(_ reading: RecordingReading, facts: RecordingFacts, content: RecordingPage) {
        self.facts = facts; self.content = content
        var cut = false
        if case .stopsEarly = reading { cut = true }
        segments = RecordingSegment.all(facts, shown: content.parts.map(\.id), stopsEarly: cut)
        clock = MapClock(start: facts.parts.first?.start ?? 0, end: facts.parts.last?.end ?? 0, time: facts.parts.first { !$0.rounds.isEmpty }?.rounds.first?.start)
        names = Dictionary(facts.players.map { ($0.id, RecordingText.runs($0.name).isEmpty ? "Player" : RecordingText.clean($0.name)) }) { first, _ in first }
        plain = names.mapValues { RecordingText.plain($0) }
    }

    // MARK: Reading

    private var reading: Task<Void, Never>?
    /// Reads where everyone was, once, and draws the maps one after the other.
    func load(_ recording: URL, tool: URL, limits: RecordingProgram.Limits, planOf: @escaping (String) async -> MapPlan?) {
        guard reading == nil, state != .ready || plans.count < facts.parts.count else { return }
        let isRead = state == .ready, missing = facts.parts.indices.filter { plans[$0] == nil }
        if !isRead { state = .reading }
        reading = Task { [weak self, facts, names] in
            if !isRead {
                let answer = await RecordingProgram.places(recording, tool: tool, limits: limits)
                guard !Task.isCancelled else { return }
                // An hour of a full server takes a moment to add up.
                let read = await Task.detached(priority: .userInitiated) { () -> ([RecordingMoment], [RecordingMapWords])? in
                    guard let places = RecordingPlaces.read(answer, parts: facts.parts) else { return nil }
                    let moments = places.map(RecordingMoment.init)
                    return (moments, moments.map { RecordingMapWords($0, names: names) })
                }.value
                guard !Task.isCancelled else { return }
                self?.show(read)
                guard read != nil else { self?.reading = nil; return }
            }
            for part in missing {
                let plan = await planOf(facts.parts[part].map)
                guard !Task.isCancelled else { return }
                self?.plans[part] = .some(plan)
            }
            self?.reading = nil
        }
    }
    func finished() async { await reading?.value }
    /// What isn't read yet is read when the page opens again.
    func stop() { reading?.cancel(); reading = nil; clock.pause() }
    /// For the review harness and the tests: what the programs would have answered.
    func preview(_ places: [RecordingPlaces]?, plans: [Int: MapPlan?]) {
        self.plans = plans
        show(places.map { places in
            let moments = places.map(RecordingMoment.init)
            return (moments, moments.map { RecordingMapWords($0, names: names) })
        })
    }
    private func show(_ read: ([RecordingMoment], [RecordingMapWords])?) {
        guard let read else { state = .failed; return }
        (moments, words) = read
        // Nobody is in the first moments of a recording yet.
        if let first = moment?.places.stays.map(\.start).min(), clock.time < first { clock.seek(first) }
        state = .ready
    }

    // MARK: The moment

    /// The map of this moment, by its place among the recording's maps.
    var part: Int {
        let shown = content.parts.map(\.id)
        return shown.last { (moments.indices.contains($0) ? moments[$0].places.start : .max) <= clock.time } ?? shown.first ?? 0
    }
    var moment: RecordingMoment? { moments.indices.contains(part) ? moments[part] : nil }
    var word: RecordingMapWords? { words.indices.contains(part) ? words[part] : nil }
    var plan: MapPlan? { plans[part] ?? nil }
    var hasNoPicture: Bool { plans[part].map { $0 == nil } ?? false }
    var hasRounds: Bool { segments.contains { $0.round != nil } }
    /// The number of the round of this moment.
    var round: Int? {
        guard let index = moment?.round(at: clock.time), facts.parts.indices.contains(part), facts.parts[part].rounds.indices.contains(index) else { return nil }
        return facts.parts[part].rounds[index].number
    }

    func jump(_ milliseconds: Int) { clock.seek(Int(clock.exact) + milliseconds) }
    func previousRound() { clock.seek(RecordingSegment.previous(segments, from: clock.time)) }
    func nextRound() { if let next = RecordingSegment.next(segments, from: clock.time) { clock.seek(next) } }
    /// Up and Down go through the players in the order of the list. Past its ends nobody is followed.
    func follow(_ step: Int) {
        let marks = moment?.players(at: clock.time) ?? []
        let order = [RecordingPlaces.Side.allies, .axis, .none].flatMap { side in marks.filter { $0.side == side }.map(\.player) }
        guard !order.isEmpty else { return }
        let next = followed.flatMap(order.firstIndex(of:)).map { $0 + step } ?? (step > 0 ? 0 : order.count - 1)
        followed = order.indices.contains(next) ? order[next] : nil
    }
    func toggle(hidden player: Int) {
        if hidden.remove(player) == nil { hidden.insert(player); if followed == player { followed = nil } }
    }
    func showHeat(_ on: Bool) { clock.pause(); heat = on ? Heat() : nil }

    // MARK: A heat map

    var heatSpan: RecordingPlaces.Span? { heat?.round.flatMap { index in moment.flatMap { $0.places.rounds.indices.contains(index) ? $0.places.rounds[index] : nil } } }
    var heatPlayer: String? { if case .player(let id)? = heat?.of { plain[id] ?? "Player" } else { nil } }
    var heatSide: RecordingPlaces.Side? {
        switch heat?.of {
        case .side(let side)?: side
        case .player(let id)?: moment.map { $0.places.side(of: id, at: $0.places.end) }
        default: nil
        }
    }
    var heatRounds: String {
        let rounds = facts.parts.indices.contains(part) ? facts.parts[part].rounds : []
        return RecordingMapWords.rounds(rounds.count, chosen: heat?.round.flatMap { rounds.indices.contains($0) ? rounds[$0].number : nil })
    }
}
