import SwiftUI

// The match of one recording seen from above: the map with everyone on it, its time line, and the players beside it.
// Who is where and every word about it come from RecordingPlaces.swift and RecordingMap.swift, the drawing from
// RecordingMapCanvas.swift.

/// What lies on the map keeps clear of the panel's round corners (radius 20), and in line with the time line below.
private enum MapMetrics { static let inset: CGFloat = 20 }

struct RecordingMapView: View {
    @ObservedObject var map: RecordingMapModel
    /// Only the parts that follow the time look at it.
    var clock: MapClock
    var compact: Bool
    var focus: FocusState<RecordingList?>.Binding
    var chooser: AnyView
    var retry: () -> Void
    var watch: (Int) -> Void
    @Environment(\.palette) private var palette
    @Environment(\.accessibilityReduceMotion) private var reduceMotion

    var body: some View {
        HStack(alignment: .top, spacing: compact ? 12 : 16) {
            stage.recordingPanel("map").accessibilityLabel("Map")
            VStack(alignment: .leading, spacing: 0) {
                chooser.frame(maxWidth: .infinity, alignment: .trailing).padding(.trailing, 6).padding(.bottom, 10)
                if map.state == .ready {
                    if map.heat != nil { MapHeatSide(map: map) } else { MapPlayersSide(map: map, clock: clock, compact: compact) }
                }
            }
            .padding(.top, 12).padding(.horizontal, 10).padding(.bottom, 10)
            .frame(width: compact ? 236 : 300)
            .recordingPanel("players on the map").accessibilityLabel("Players on the map")
            .frame(width: compact ? 236 : 300)
        }
        .frame(maxHeight: .infinity)
        .onKeyPress(phases: [.down, .repeat], action: press)
        .onAppear(perform: retry)
    }

    @ViewBuilder private var stage: some View {
        switch map.state {
        case .reading:
            HStack(spacing: 10) {
                ProgressView().controlSize(.small)
                Text(RecordingMapWords.reading).font(.system(size: 13)).foregroundStyle(palette.text)
            }
            .padding(.horizontal, 18).padding(.vertical, 10).glassCapsule()
            .accessibilityElement(children: .combine)
            .frame(maxWidth: .infinity, maxHeight: .infinity)
        case .failed:
            Banner(.neutral, message: RecordingMapWords.noPlaces) { Button("Try Again", action: retry).glassAction() }
                .padding(.horizontal, 24).frame(maxWidth: .infinity, maxHeight: .infinity)
        case .ready:
            VStack(spacing: 0) {
                RecordingMapCanvas(map: map, dark: palette.dark, reduceMotion: reduceMotion)
                    .focusable(interactions: .edit).focused(focus, equals: .map).focusEffectDisabled()
                    // The page asks for the keyboard while the map is still read.
                    .onAppear { Task { focus.wrappedValue = .map } }
                    .overlay(alignment: .topLeading) { top.padding(MapMetrics.inset) }
                    .overlay(alignment: .bottomTrailing) { sizes.padding(MapMetrics.inset) }
                    .overlay(alignment: .bottomLeading) { if map.heat == nil { MapFeed(map: map, clock: clock).padding(.leading, MapMetrics.inset).padding(.bottom, 16) } }
                    .overlay(alignment: .bottom) { note.padding(.horizontal, 64).padding(.bottom, 14) }
                Divider().overlay(palette.separator)
                if map.heat != nil { MapLegend(map: map) } else {
                    MapControls(map: map, clock: clock, compact: compact, watch: watch).padding(.horizontal, MapMetrics.inset).padding(.vertical, 8)
                }
            }
        }
    }

    // MARK: Over the map

    private var top: some View {
        HStack(spacing: 8) {
            ScopeSwitch("What the map shows", selection: Binding { map.heat != nil } set: { map.showHeat($0) }, options: [(false, "Match"), (true, "Heat Map")])
                .padding(3).glassCapsule()
            if map.heat != nil { MapHeatRounds(map: map) } else { MapNow(map: map, clock: clock) }
            Spacer(minLength: 0)
            if map.plan?.upstairs != nil {
                ScopeSwitch("Floor", selection: $map.upper, options: [(false, "Ground"), (true, "Upstairs")]).padding(3).glassCapsule()
            }
        }
    }
    private var sizes: some View {
        VStack(spacing: 0) {
            size("Larger", "plus") { map.resize(.larger) }
            size("Smaller", "minus") { map.resize(.smaller) }
            size("Whole Map", "arrow.up.left.and.arrow.down.right") { map.resize(.whole) }
        }
        .padding(2).glassSurface(Capsule())
        .accessibilityElement(children: .contain).accessibilityLabel("Size of the map")
    }
    private func size(_ name: String, _ symbol: String, action: @escaping () -> Void) -> some View {
        Button(action: action) { Image(systemName: symbol).font(.system(size: 13, weight: .medium)).foregroundStyle(palette.chipIcon).frame(width: 34, height: 32).contentShape(Rectangle()) }
            .buttonStyle(.plain).help(name).accessibilityLabel(name)
    }
    @ViewBuilder private var note: some View {
        if let text = map.hasNoPicture ? RecordingMapWords.noPicture : map.heat.flatMap({ map.word?.heatNote($0.kind, player: map.heatPlayer, side: map.heatSide) }) {
            HStack(spacing: 10) {
                Image(systemName: "info.circle").font(.system(size: 16)).foregroundStyle(palette.accent).accessibilityHidden(true)
                Text(text).font(.system(size: 13)).foregroundStyle(palette.text).fixedSize(horizontal: false, vertical: true)
            }
            .padding(.horizontal, 16).padding(.vertical, 10)
            .glassSurface(RoundedRectangle(cornerRadius: 20, style: .continuous))
            .frame(maxWidth: 430).allowsHitTesting(false)
            .accessibilityElement(children: .combine)
        }
    }

    // MARK: Keys

    /// They work wherever the focus is in this view. A heat map has no time, so only the whole map is left.
    private func press(_ press: KeyPress) -> KeyPress.Result {
        guard map.state == .ready, press.modifiers.isDisjoint(with: [.command, .option, .control]) else { return .ignored }
        if press.characters == "0" { map.resize(.whole); return .handled }
        guard map.heat == nil else { return .ignored }
        let shift = press.modifiers.contains(.shift)
        switch press.key {
        case .leftArrow: if shift { map.previousRound() } else { map.jump(-5000) }
        case .rightArrow: if shift { map.nextRound() } else { map.jump(5000) }
        case .upArrow: map.follow(-1)
        case .downArrow: map.follow(1)
        case .space: if press.phase == .down { clock.toggle() }
        case .return: if press.phase == .down { watch(clock.time) }
        default:
            switch press.characters {
            case "-": clock.change(speed: -1)
            case "+", "=": clock.change(speed: 1)
            default: return .ignored
            }
        }
        return .handled
    }
}

/// “Round 7  Allies 4 – 2 Axis”
private struct MapNow: View {
    @ObservedObject var map: RecordingMapModel
    @ObservedObject var clock: MapClock
    @Environment(\.palette) private var palette
    var body: some View {
        let score = map.round.map { map.facts.scoreBefore(part: map.part, round: $0) } ?? "", round = map.round.map { "Round \($0)" } ?? ""
        let place = map.content.parts.count > 1 ? map.content.parts.first { $0.id == map.part }?.mapName ?? "" : ""
        let short = String(score.filter { $0.isNumber || "– ".contains($0) }).trimmingCharacters(in: .whitespaces)
        if !(round + place).isEmpty {
            // What there is no room for gives way before the switches do.
            ViewThatFits(in: .horizontal) {
                plate(place, round, score)
                plate(place, round, short)
                plate("", round.isEmpty ? place : round, "")
                Color.clear.frame(width: 0, height: 0)
            }
        }
    }
    private func plate(_ place: String, _ round: String, _ score: String) -> some View {
        let first = place.isEmpty ? round : place, rest = [place.isEmpty ? "" : round, score].filter { !$0.isEmpty }.joined(separator: " · ")
        return HStack(spacing: 8) {
            Text(first).fontWeight(.semibold).foregroundStyle(palette.text)
            if !rest.isEmpty { Text(rest).foregroundStyle(palette.secondary) }
        }
        .font(.system(size: 13)).monospacedDigit().fixedSize().padding(.horizontal, 14).frame(height: 30).glassCapsule()
        .accessibilityElement(children: .combine)
    }
}

private struct MapHeatRounds: View {
    @ObservedObject var map: RecordingMapModel
    private struct Choice: Hashable { var part: Int; var round: Int? = nil }
    var body: some View {
        let several = map.content.parts.count > 1
        let options = map.content.parts.flatMap { part -> [(value: Choice, title: String)] in
            let rounds = map.facts.parts.indices.contains(part.id) ? map.facts.parts[part.id].rounds : []
            return [(Choice(part: part.id), several ? part.mapName : "All rounds")]
                + rounds.enumerated().map { (Choice(part: part.id, round: $0.offset), (several ? part.mapName + " · " : "") + "Round \($0.element.number)") }
        }
        if options.count > 1 {
            PopUpButton("Rounds", selection: Binding { Choice(part: map.part, round: map.heat?.round) } set: { choice in
                if choice.part != map.part {
                    map.clock.seek(map.facts.parts[choice.part].start)
                    map.heat?.of = .everyone
                }
                map.heat?.round = choice.round
            }, options: options)
                .padding(3).glassCapsule()
        }
    }
}

/// The last three kills of the moment.
private struct MapFeed: View {
    @ObservedObject var map: RecordingMapModel
    @ObservedObject var clock: MapClock
    @Environment(\.palette) private var palette
    var body: some View {
        let part = map.part, words = map.content.parts.first { $0.id == part }?.kills ?? []
        if let moment = map.moment {
            let recent = moment.recent(at: clock.time, within: RecordingPlaces.feed).suffix(3)
            let rows = recent.compactMap { kill in moment.places.kills.firstIndex(of: kill).flatMap { words.indices.contains($0) ? (kill: kill, words: words[$0]) : nil } }
            VStack(alignment: .leading, spacing: 3) {
                ForEach(rows, id: \.words.id) { row in
                    HStack(spacing: 7) {
                        if let attacker = row.kill.attacker { TeamMark(team: moment.places.side(of: attacker, at: row.kill.time).name) }
                        if let name = row.words.player { RecordingName(name: name, plain: palette.text).fontWeight(.semibold) }
                        Text(row.words.weapon).foregroundStyle(palette.secondary)
                        TeamMark(team: moment.places.side(of: row.kill.victim, at: row.kill.time).name)
                        if let name = row.words.killed { RecordingName(name: name, plain: palette.text) }
                    }
                    .opacity(clock.time - row.kill.time > RecordingPlaces.killLine ? 0.55 : 1)
                    .accessibilityElement(children: .ignore).accessibilityLabel(row.words.spoken)
                    .accessibilityAddTraits(.isStaticText)
                }
            }
            .font(.system(size: 12)).foregroundStyle(palette.text).fixedSize().allowsHitTesting(false)
        }
    }
}

// MARK: - Under the map

private struct MapControls: View {
    @ObservedObject var map: RecordingMapModel
    @ObservedObject var clock: MapClock
    var compact: Bool
    var watch: (Int) -> Void
    @Environment(\.palette) private var palette
    @State private var showsKeys = false
    var body: some View {
        VStack(spacing: 4) {
            MapTimeLine(map: map, clock: clock)
            HStack(spacing: 0) {
                HStack(spacing: 0) {
                    Text(RecordingText.time(clock.time)).fontWeight(.semibold).foregroundStyle(palette.text)
                    if !compact { Text(" / " + RecordingText.time(clock.end)).foregroundStyle(palette.tertiary) }
                }
                .font(.system(size: 13)).monospacedDigit().lineLimit(1).fixedSize()
                .accessibilityElement(children: .ignore)
                .accessibilityLabel("\(RecordingText.spokenTime(clock.time)) of \(RecordingText.spokenTime(clock.end))")
                .accessibilityAddTraits(.isStaticText)
                .frame(maxWidth: .infinity, alignment: .leading)
                HStack(spacing: compact ? 0 : 2) {
                    if map.hasRounds { step("Previous Round", "backward.end.fill") { map.previousRound() } }
                    step("5 seconds back", "backward.fill", "5 s", leading: true) { map.jump(-5000) }
                    Button { clock.toggle() } label: { Image(systemName: clock.playing ? "pause.fill" : "play.fill").font(.system(size: 14)).frame(width: 16, height: 16) }
                        .glassAction(circle: true).actionControlSize().help(clock.playing ? "Pause" : "Play").accessibilityLabel(clock.playing ? "Pause" : "Play")
                    step("5 seconds forward", "forward.fill", "5 s", leading: false) { map.jump(5000) }
                    if map.hasRounds {
                        step("Next Round", "forward.end.fill") { map.nextRound() }.disabled(RecordingSegment.next(map.segments, from: clock.time) == nil)
                    }
                }
                .fixedSize().accessibilityElement(children: .contain).accessibilityLabel("Playing")
                HStack(spacing: 8) {
                    PopUpButton("Speed", selection: Binding { clock.speed } set: { clock.set(speed: $0) }, options: RecordingMapWords.speeds.map { (value: $0.value, title: $0.title) })
                    if !compact { keys }
                    Button("Watch From Here") { watch(clock.time) }.glassAction().controlSize(.large).fixedSize()
                }
                .frame(maxWidth: .infinity, alignment: .trailing)
            }
            .frame(height: 38)
        }
    }
    private func step(_ name: String, _ symbol: String, _ words: String? = nil, leading: Bool = true, action: @escaping () -> Void) -> some View {
        Button(action: action) {
            HStack(spacing: 4) {
                if leading { Image(systemName: symbol).font(.system(size: 11)) }
                if let words { Text(words).font(.system(size: 13)).monospacedDigit() }
                if !leading { Image(systemName: symbol).font(.system(size: 11)) }
            }
            .foregroundStyle(palette.text).padding(.horizontal, compact ? 6 : 8).frame(minWidth: 30).frame(height: 32).contentShape(Capsule())
        }
        .buttonStyle(.plain).help(name).accessibilityLabel(name)
    }
    private var keys: some View {
        Button { showsKeys.toggle() } label: { Image(systemName: "keyboard").font(.system(size: 14)).foregroundStyle(palette.chipIcon).frame(width: 30, height: 30).contentShape(Circle()) }
            .buttonStyle(.plain).help("Keys").accessibilityLabel("Keys")
            .popover(isPresented: $showsKeys, arrowEdge: .top) { MapKeys().studioPopover() }
    }
}

private struct MapKeys: View {
    @Environment(\.palette) private var palette
    private static let all = [("Space", "Play and pause"), ("Left, Right Arrow", "5 seconds back, forward"), ("Shift + the same", "Previous, next round"), ("Minus, Plus", "Slower, faster"),
                              ("Up, Down Arrow", "Follow the previous, next player"), ("0", "Whole map"), ("Return", "Watch From Here")]
    var body: some View {
        VStack(alignment: .leading, spacing: 10) {
            Text("Keys").font(.system(size: 13, weight: .semibold)).foregroundStyle(palette.heading).accessibilityAddTraits(.isHeader)
            Grid(alignment: .leading, horizontalSpacing: 14, verticalSpacing: 5) {
                ForEach(Self.all, id: \.0) { key, what in
                    GridRow {
                        Text(key).fontWeight(.semibold).foregroundStyle(palette.accent)
                        Text(what).foregroundStyle(palette.text)
                    }
                    .accessibilityElement(children: .combine)
                }
            }
            .font(.system(size: 12))
        }
        .padding(16).fixedSize()
    }
}

/// The whole recording as a line: its rounds, its kills in the colours of the sides, its bombs, and the moment.
private struct MapTimeLine: View {
    @ObservedObject var map: RecordingMapModel
    @ObservedObject var clock: MapClock
    @Environment(\.palette) private var palette
    var body: some View {
        GeometryReader { space in
            Canvas { context, size in draw(context, size.width) }
                .contentShape(Rectangle())
                .gesture(DragGesture(minimumDistance: 0).onChanged { clock.seek(clock.start + Int(Double(length) * min(1, max(0, $0.location.x / max(1, space.size.width))))) })
        }
        .frame(height: 40)
        .accessibilityRepresentation {
            Slider(value: Binding { Double(clock.time) } set: { clock.seek(Int($0)) }, in: Double(clock.start)...Double(clock.start + length), step: 5000) { Text("Time") }
                .accessibilityValue(map.moment?.spoken(at: clock.time, round: map.round) ?? "")
        }
    }
    private var length: Int { max(1, clock.end - clock.start) }
    private func draw(_ context: GraphicsContext, _ width: Double) {
        let time = clock.time, whole = Double(length)
        func x(_ moment: Int) -> Double { Double(moment - clock.start) / whole * width }
        func middle(_ piece: RecordingSegment) -> Double { (x(piece.start) + x(piece.end)) / 2 }
        // A number needs a fiftieth of the line. The one of this moment is always there, and its neighbours make room.
        let now = map.segments.first { $0.start <= time && time < $0.end }
        for piece in map.segments {
            let left = x(piece.start), right = x(piece.end), between = map.hasRounds && piece.round == nil
            if !piece.label.isEmpty, piece == now || ((right - left) / width > 0.02 && (now.map { $0.label.isEmpty || abs(middle($0) - middle(piece)) / width > 0.025 } ?? true)) {
                let label = Text(piece.label).font(.system(size: 11, weight: .semibold)).monospacedDigit().foregroundStyle(piece == now ? palette.accent : palette.tertiary)
                context.draw(label, at: CGPoint(x: middle(piece), y: 6))
            }
            let start = left + (map.hasRounds ? 2 : 0)
            guard right > start else { continue }
            if between || piece.cut {
                var line = Path()
                line.move(to: CGPoint(x: start, y: 26)); line.addLine(to: CGPoint(x: right, y: 26))
                context.stroke(line, with: .color(palette.track), style: StrokeStyle(lineWidth: 6, dash: between ? [2, 6] : [5, 3]))
            } else { context.fill(Path(roundedRect: CGRect(x: start, y: 23, width: right - start, height: 6), cornerRadius: 2), with: .color(palette.track)) }
            if !between, time > piece.start {
                let done = min(right, x(time))
                if done > start { context.fill(Path(roundedRect: CGRect(x: start, y: 23, width: done - start, height: 6), cornerRadius: 2), with: .color(palette.control)) }
            }
        }
        for moment in map.moments {
            for kill in moment.places.kills {
                let side = kill.attacker.map { moment.places.side(of: $0, at: kill.time) } ?? .none, tone = side == .allies ? palette.allies : side == .axis ? palette.axis : palette.tertiary
                context.fill(Path(roundedRect: CGRect(x: x(kill.time) - 1, y: 14, width: 2, height: 7), cornerRadius: 1), with: .color(tone.opacity(kill.time > time ? 0.55 : 1)))
            }
            for planted in moment.places.planted {
                let at = x(planted)
                context.fill(Path { path in path.addLines([CGPoint(x: at, y: 31.5), CGPoint(x: at + 3.5, y: 35), CGPoint(x: at, y: 38.5), CGPoint(x: at - 3.5, y: 35)]); path.closeSubpath() }, with: .color(palette.accent))
            }
        }
        let knob = Path(ellipseIn: CGRect(x: x(time) - 7, y: 19, width: 14, height: 14))
        context.fill(knob, with: .color(.white))
        context.stroke(knob, with: .color(.black.opacity(0.25)), lineWidth: 1)
    }
}

/// What the colours of a heat map say, and what they can't.
private struct MapLegend: View {
    @ObservedObject var map: RecordingMapModel
    @Environment(\.palette) private var palette
    var body: some View {
        if let heat = map.heat, let moment = map.moment, let word = map.word {
            let added = RecordingHeat(moment.places, heat.kind, of: heat.of, in: map.heatSpan)
            let (shows, lacks) = word.heat(heat.kind, player: map.heatPlayer, side: map.heatSide, rounds: map.heatRounds, count: added.count, placed: added.points.count)
            VStack(alignment: .leading, spacing: 6) {
                HStack(spacing: 10) {
                    Text("Less").foregroundStyle(palette.secondary)
                    LinearGradient(colors: (palette.dark ? MapTones.dark : .light).heat.map { Palette.hex(UInt32($0)) }, startPoint: .leading, endPoint: .trailing)
                        .frame(width: 120, height: 10).clipShape(Capsule()).accessibilityHidden(true)
                    Text("More").foregroundStyle(palette.secondary)
                    Text(shows).foregroundStyle(palette.text).lineLimit(1).padding(.leading, 10)
                }
                .font(.system(size: 13))
                Text(lacks).font(.system(size: 12)).foregroundStyle(palette.tertiary).lineLimit(1)
            }
            .padding(.horizontal, MapMetrics.inset).frame(maxWidth: .infinity, alignment: .leading).frame(height: 76)
            .accessibilityElement(children: .combine)
        }
    }
}

// MARK: - Beside the map

private let mapSides = [RecordingPlaces.Side.allies, .axis, .none]

private struct MapPlayersSide: View {
    @ObservedObject var map: RecordingMapModel
    @ObservedObject var clock: MapClock
    var compact: Bool
    @Environment(\.palette) private var palette
    var body: some View {
        let marks = map.moment?.players(at: clock.time) ?? []
        ScrollView {
            VStack(alignment: .leading, spacing: 0) {
                ForEach(mapSides, id: \.self) { side in
                    let mine = marks.filter { $0.side == side }
                    if !mine.isEmpty {
                        HStack(alignment: .firstTextBaseline) {
                            Text(side.name ?? "Players").font(.system(size: 13, weight: .semibold)).foregroundStyle(palette.secondary).accessibilityAddTraits(.isHeader)
                            Spacer(minLength: 8)
                            Text(RecordingMapWords.alive(mine)).font(.groupLabel).monospacedDigit().foregroundStyle(palette.tertiary)
                        }
                        .padding(.horizontal, 10).padding(.vertical, 4)
                        MapShare(word: map.word?.share(side).word ?? "")
                        ForEach(mine, id: \.player) { row($0) }
                        Color.clear.frame(height: 8)
                    }
                }
            }
        }
        if let word = map.word {
            Text(word.foot(narrow: compact)).font(.system(size: 12)).foregroundStyle(palette.tertiary).fixedSize(horizontal: false, vertical: true)
                .padding(.horizontal, 10).padding(.top, 8).padding(.bottom, 4)
        }
    }
    private func row(_ mark: RecordingMoment.Player) -> some View {
        let id = mark.player, name = map.names[id] ?? "Player", plain = map.plain[id] ?? "Player", hidden = map.hidden.contains(id), followed = map.followed == id
        let faint = mark.presence == .dead || hidden, above = mark.at.map { map.plan?.isUpstairs($0) ?? false } ?? false
        return HStack(spacing: 4) {
            Button { map.followed = followed ? nil : id } label: {
                HStack(spacing: 8) {
                    TeamMark(team: mark.side.name, hollow: mark.presence == .lost || mark.presence == .unseen).opacity(mark.presence == .dead ? 0.45 : 1)
                    RecordingName(name: name, plain: faint ? palette.tertiary : palette.text).fontWeight(.semibold).frame(maxWidth: .infinity, alignment: .leading)
                    Text(followed && mark.word.isEmpty ? "Following" : mark.word).font(.system(size: 12)).monospacedDigit().foregroundStyle(palette.tertiary).fixedSize()
                }
                .frame(maxHeight: .infinity).contentShape(Rectangle())
            }
            .buttonStyle(.plain).help(followed ? "Stop Following" : "Follow")
            .accessibilityLabel(mark.spoken(plain, upstairs: above)).accessibilityAddTraits(followed ? .isSelected : [])
            Button { map.toggle(hidden: id) } label: {
                Image(systemName: hidden ? "eye.slash" : "eye").font(.system(size: 12)).foregroundStyle(palette.tertiary).frame(width: 24, height: 24).contentShape(Circle())
            }
            .buttonStyle(.plain).help(hidden ? "Show" : "Hide").accessibilityLabel("\(hidden ? "Show" : "Hide") \(plain)")
        }
        .font(.system(size: 13))
        .recordingRow(selected: followed, focused: false, height: 30)
    }
}

private struct MapShare: View {
    var word: String
    @Environment(\.palette) private var palette
    var body: some View {
        if !word.isEmpty { Text(word).font(.system(size: 12)).monospacedDigit().foregroundStyle(palette.caution).padding(.horizontal, 10).padding(.bottom, 4) }
    }
}

private struct MapHeatSide: View {
    @ObservedObject var map: RecordingMapModel
    @Environment(\.palette) private var palette
    var body: some View {
        VStack(alignment: .leading, spacing: 0) {
            GroupLabel("Show").padding(.bottom, 6)
            ScopeSwitch("What to add up", selection: Binding { map.heat?.kind ?? .places } set: { map.heat?.kind = $0 }, options: [(.places, "Places"), (.kills, "Kills"), (.deaths, "Deaths")])
            GroupLabel("Of").padding(.top, 12).padding(.bottom, 6)
        }
        .padding(.horizontal, 10)
        ScrollView {
            VStack(alignment: .leading, spacing: 0) {
                row(.everyone) { Text("Everyone") }
                if let moment = map.moment {
                    ForEach(mapSides, id: \.self) { side in
                        let mine = moment.everyone.filter { moment.places.side(of: $0, at: moment.places.end) == side }
                        if !mine.isEmpty {
                            Color.clear.frame(height: 6)
                            if let name = side.name { row(.side(side)) { Text(name).fontWeight(.semibold).foregroundStyle(palette.secondary) } }
                            MapShare(word: map.word?.share(side).word ?? "")
                            ForEach(mine, id: \.self) { player in
                                row(.player(player)) {
                                    TeamMark(team: side.name)
                                    RecordingName(name: map.names[player] ?? "Player", plain: palette.text).fontWeight(.semibold)
                                }
                            }
                        }
                    }
                }
            }
        }
    }
    private func row(_ of: RecordingHeat.Of, @ViewBuilder _ words: () -> some View) -> some View {
        let on = map.heat?.of == of
        return Button { map.heat?.of = of } label: {
            HStack(spacing: 8) { words() }.frame(maxWidth: .infinity, maxHeight: .infinity, alignment: .leading).contentShape(Rectangle())
        }
        .buttonStyle(.plain).accessibilityAddTraits(on ? .isSelected : [])
        .font(.system(size: 13)).foregroundStyle(palette.text)
        .recordingRow(selected: on, focused: false, height: 30)
    }
}
