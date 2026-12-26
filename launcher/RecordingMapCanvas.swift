import AppKit
import CoreText
import QuartzCore
import SwiftUI

// Draws the map of a recording: the ground as a picture that only moves with the view, and over it everything that moves,
// drawn again with each picture of the screen while the match plays. Lengths of marks are points of the screen, so they
// keep their size when the map grows.

/// What part of the world is shown: the place in the middle, and points of the screen for one unit of the game.
struct MapViewport: Equatable {
    var x: Double, y: Double, scale: Double

    /// All of the map, with a little room around it.
    static func whole(_ bounds: MapBounds, in size: CGSize) -> MapViewport {
        let room = 24.0
        return .init(x: (bounds.west + bounds.east) / 2, y: (bounds.south + bounds.north) / 2,
                     scale: min(max(1, size.width - room) / (bounds.east - bounds.west), max(1, size.height - room) / (bounds.north - bounds.south)))
    }
    /// Larger or smaller around a point of the screen, never smaller than the whole map.
    func zoomed(_ factor: Double, whole: MapViewport, in size: CGSize, at point: CGPoint) -> MapViewport {
        let scale = min(whole.scale * 16, max(whole.scale, self.scale * factor))
        if scale == whole.scale { return whole }
        let east = x + (point.x - size.width / 2) / self.scale, north = y - (point.y - size.height / 2) / self.scale
        return .init(x: east - (point.x - size.width / 2) / scale, y: north + (point.y - size.height / 2) / scale, scale: scale)
    }
    /// Keeps the middle on the map.
    func moved(right: Double, down: Double, within bounds: MapBounds) -> MapViewport {
        .init(x: min(bounds.east, max(bounds.west, x - right / scale)), y: min(bounds.north, max(bounds.south, y + down / scale)), scale: scale)
    }
    func place(_ x: Double, _ y: Double, in size: CGSize) -> CGPoint {
        CGPoint(x: (x - self.x) * scale + size.width / 2, y: (self.y - y) * scale + size.height / 2)
    }
}

struct MapBounds: Equatable {
    var west: Double, east: Double, south: Double, north: Double

    /// The drawing's edges, or without one those of all places that are known.
    init(_ places: RecordingPlaces, plan: MapPlan?) {
        if let plan {
            west = Double(plan.left); east = Double(plan.left + plan.width * plan.unit)
            south = Double(plan.top - plan.height * plan.unit); north = Double(plan.top)
            return
        }
        let points = (Array(places.players.values) + places.flights).flatMap(\.points) + places.marks.map(\.at)
        guard let first = points.first else { (west, east, south, north) = (-1024, 1024, -1024, 1024); return }
        var low = (x: first.x, y: first.y), high = low
        for point in points { low = (min(low.x, point.x), min(low.y, point.y)); high = (max(high.x, point.x), max(high.y, point.y)) }
        let edge = 256
        (west, east, south, north) = (Double(low.x - edge), Double(high.x + edge), Double(low.y - edge), Double(high.y + edge))
    }
}

extension MapPlan {
    /// One pixel a cell. With `upper` its upper floors stand over a fainter ground.
    func picture(dark: Bool, upper: Bool) -> CGImage? {
        let outside = dark ? MapTones.dark.outside : MapTones.light.outside
        func bytes(_ tone: Int, _ cover: Double = 1) -> UInt32 {
            func channel(_ shift: Int) -> UInt32 { UInt32((Double(tone >> shift & 255) * cover + Double(outside >> shift & 255) * (1 - cover)).rounded()) }
            return channel(16) | channel(8) << 8 | channel(0) << 16 | 0xff00_0000
        }
        let tones = (0...255).map { MapTones.ground(UInt8($0), dark: dark) }, above = upper ? upstairs : nil
        let plain = tones.map { bytes($0) }, below = above == nil ? plain : tones.map { bytes($0, 0.45) }
        var pixels = [UInt32](repeating: 0, count: width * height)
        for cell in pixels.indices {
            let floor = above?[cell] ?? 0
            pixels[cell] = floor > 0 ? plain[Int(floor)] : below[Int(ground[cell])]
        }
        let data = pixels.withUnsafeBytes { Data($0) }
        guard let provider = CGDataProvider(data: data as CFData), let space = CGColorSpace(name: CGColorSpace.sRGB) else { return nil }
        return CGImage(width: width, height: height, bitsPerComponent: 8, bitsPerPixel: 32, bytesPerRow: width * 4, space: space,
                       bitmapInfo: CGBitmapInfo(rawValue: CGImageAlphaInfo.noneSkipLast.rawValue), provider: provider, decode: nil, shouldInterpolate: false, intent: .defaultIntent)
    }
}

/// Everything over the ground, for one moment.
struct MapDrawing {
    var moment: RecordingMoment, time: Int
    var names: [Int: String]
    var plan: MapPlan?
    var dark = true, upper = false
    var hidden: Set<Int> = [], followed: Int?
    /// The one under the pointer.
    var pointed: Int?
    /// A heat map stands in the place of the players.
    var heat: RecordingHeat?, heatKind = RecordingHeat.Kind.places
    /// Places of which some are missing are drawn in dots.
    var dotted = false

    private var tones: MapTones { dark ? .dark : .light }
    private static let longestName = 18

    /// Where the players are on the screen, and which names stood above (true) or below their marks.
    struct Result { var spots: [(player: Int, at: CGPoint)] = [], names: [Int: Bool] = [:] }

    @MainActor func draw(_ context: CGContext, view: MapViewport, size: CGSize, before: [Int: Bool]) -> Result {
        let pen = MapPen(context: context, view: view, size: size, tones: tones)
        context.setLineJoin(.round)
        if plan == nil { grid(pen) }
        if let heat { draw(heat, pen); return .init() }
        sites(pen)

        let shown = moment.players(at: time).filter { !hidden.contains($0.player) }
        func side(_ player: Int) -> RecordingPlaces.Side { shown.first { $0.player == player }?.side ?? .none }
        for player in shown where player.presence == .dead {
            if let at = player.at { pen.cross(pen.place(at), 5, tones.side(player.side), 2.4, 0.55) }
        }
        let here = shown.filter { $0.presence != .dead }.compactMap { player in player.at.map { (player, $0, plan?.isUpstairs($0) ?? false) } }
        for (player, _, above) in here { pen.trail(moment.trail(player.player, at: time), tones.side(player.side), upper && !above ? 0.5 : 1) }

        var wishes: [(wish: MapNameWish, name: MapLine, word: MapLine?, tone: Int, cover: Double)] = []
        for kill in moment.recent(at: time, within: RecordingPlaces.killLine) where !hidden.contains(kill.victim) {
            guard let victimAt = kill.victimAt else { continue }
            let fallen = pen.place(victimAt)
            if let from = kill.attackerAt, let attacker = kill.attacker, attacker != kill.victim, !hidden.contains(attacker) {
                pen.line([pen.place(from), fallen], tones.halo, 4, 0.6)
                pen.line([pen.place(from), fallen], tones.side(side(attacker)), 1.8)
            }
            pen.dot(fallen, 11, tones.halo, 0.75)
            pen.cross(fallen, 5, tones.side(side(kill.victim)), 2.4)
            let name = MapLine.of(cut(names[kill.victim] ?? "Player"), 12, .regular)
            wishes.append((.init(player: kill.victim, x: fallen.x, y: fallen.y, half: name.width / 2, rank: 4), name, nil, tones.dim, 1))
        }
        for flight in moment.flights(at: time) {
            for piece in flight.way { pen.line(piece.map { pen.place($0.at) }, tones.text, 1.5, 0.8, [1, 5]) }
            pen.dot(pen.place(flight.at), 4, tones.text, edge: 1.5)
        }
        for mark in moment.marks(at: time) where mark.what == .bomb { pen.shape(pen.place(mark.at), 8, diamond: true, fill: tones.bomb, edge: tones.halo, width: 1.5) }

        var result = Result()
        for (player, at, above) in here {
            let spot = pen.place(at), cover = upper && !above ? 0.5 : 1, seen = player.presence == .seen
            let first = player.player == followed || player.player == pointed, recorder = player.player == moment.places.recorder
            result.spots.append((player.player, spot))
            pen.player(player, spot, followed: player.player == followed, recorder: recorder, cover)
            let floor = upper == above ? "" : above ? " ↑" : " ↓"
            let name = MapLine.of(cut(names[player.player] ?? "Player") + floor, 12, player.player == followed || recorder ? .bold : .semibold)
            let word = seen ? nil : MapLine.of(player.word, 11, .regular)
            wishes.append((.init(player: player.player, x: spot.x, y: spot.y, half: max(name.width, word?.width ?? 0) / 2, lines: seen ? 1 : 2, rank: first ? 0 : recorder ? 1 : seen ? 2 : 3),
                           name, word, seen ? tones.text : tones.dim, cover))
        }
        // Names over all marks.
        result.names = MapNameWish.place(wishes.map(\.wish), before: before)
        for entry in wishes {
            guard let above = result.names[entry.wish.player] else { continue }
            let line = above ? entry.wish.y - 17 - 14 * Double(entry.wish.lines - 1) : entry.wish.y + 25
            pen.write(entry.name, CGPoint(x: entry.wish.x, y: line), entry.tone, entry.cover)
            if let word = entry.word { pen.write(word, CGPoint(x: entry.wish.x, y: line + 14), tones.dim, entry.cover) }
        }
        return result
    }

    private func cut(_ name: String) -> String {
        name.count > Self.longestName ? name.prefix(Self.longestName - 1).trimmingCharacters(in: .whitespaces) + "…" : name
    }
    @MainActor private func sites(_ pen: MapPen) {
        for mark in moment.marks(at: heat == nil ? time : moment.places.end) where mark.what != .bomb {
            let spot = pen.place(mark.at)
            pen.ring(spot, 15, tones.site, 1.5, 0.5, [4, 3])
            if mark.what != .mark { pen.write(.of(mark.what == .siteA ? "A" : "B", 13, .bold), CGPoint(x: spot.x, y: spot.y + 4.5), tones.site, 0.6, halo: false) }
        }
    }
    /// Without a picture a plain grid says how far things are apart.
    @MainActor private func grid(_ pen: MapPen) {
        let step = 256.0, size = pen.size, view = pen.view, tone = dark ? 0xffffff : 0x504628, cover = dark ? 0.05 : 0.1
        var east = ((view.x - size.width / 2 / view.scale) / step).rounded(.up) * step
        while case let x = view.place(east, 0, in: size).x, x < size.width { pen.line([CGPoint(x: x, y: 0), CGPoint(x: x, y: size.height)], tone, 1, cover); east += step }
        var north = ((view.y + size.height / 2 / view.scale) / step).rounded(.down) * step
        while case let y = view.place(0, north, in: size).y, y < size.height { pen.line([CGPoint(x: 0, y: y), CGPoint(x: size.width, y: y)], tone, 1, cover); north -= step }
    }

    @MainActor private func draw(_ heat: RecordingHeat, _ pen: MapPen) {
        let unit = Double(RecordingPlaces.cell), cell = unit * pen.view.scale, context = pen.context
        let edge = CGRect(origin: .zero, size: pen.size)
        // On whole points, so that no seams show between the cells.
        context.setShouldAntialias(dotted)
        for (index, strength) in heat.strengths.enumerated() where strength > 0 {
            let column = index % heat.columns, row = index / heat.columns
            if dotted, (column + row) % 2 == 1 { continue }
            let corner = pen.view.place(Double(heat.left) + Double(column) * unit, Double(heat.top) - Double(row) * unit, in: pen.size)
            guard edge.intersects(CGRect(x: corner.x, y: corner.y, width: cell, height: cell)) else { continue }
            let (tone, cover) = tones.heat(strength)
            context.setFillColor(pen.color(tone, Double(cover) / 255))
            if dotted {
                let radius = cell * (0.25 + Double(strength) / 255 * 0.4)
                context.fillEllipse(in: CGRect(x: corner.x + cell / 2 - radius, y: corner.y + cell / 2 - radius, width: radius * 2, height: radius * 2))
            } else {
                let left = corner.x.rounded(), top = corner.y.rounded()
                context.fill(CGRect(x: left, y: top, width: (corner.x + cell).rounded() - left, height: (corner.y + cell).rounded() - top))
            }
        }
        context.setShouldAntialias(true)
        sites(pen)
        guard heatKind != .places else { return }
        for point in heat.points {
            let spot = pen.place(point)
            if heatKind == .kills { pen.dot(spot, 3.5, tones.text, edge: 1.5) } else { pen.cross(spot, 4, tones.halo, 5); pen.cross(spot, 4, tones.text, 2) }
        }
    }
}

/// One line of text on the map, measured once.
@MainActor final class MapLine {
    let line: CTLine, width: Double
    private static var known: [String: MapLine] = [:]
    static func of(_ text: String, _ size: CGFloat, _ weight: NSFont.Weight) -> MapLine {
        let key = "\(size) \(weight.rawValue) \(text)"
        if let line = known[key] { return line }
        // A recording has a few dozen names; the words with a time in them come and go.
        if known.count > 500 { known.removeAll() }
        let line = MapLine(text, .systemFont(ofSize: size, weight: weight))
        known[key] = line
        return line
    }
    private init(_ text: String, _ font: NSFont) {
        line = CTLineCreateWithAttributedString(NSAttributedString(string: text, attributes: [.font: font, NSAttributedString.Key(kCTForegroundColorFromContextAttributeName as String): true]))
        width = CTLineGetTypographicBounds(line, nil, nil, nil)
    }
}

/// The marks, on a canvas whose first line is the top one.
@MainActor struct MapPen {
    let context: CGContext, view: MapViewport, size: CGSize, tones: MapTones

    func color(_ tone: Int, _ cover: Double = 1) -> CGColor {
        CGColor(srgbRed: CGFloat(tone >> 16 & 255) / 255, green: CGFloat(tone >> 8 & 255) / 255, blue: CGFloat(tone & 255) / 255, alpha: cover)
    }
    func place(_ point: RecordingPlaces.Point) -> CGPoint { view.place(Double(point.x), Double(point.y), in: size) }
    func line(_ points: [CGPoint], _ tone: Int, _ width: CGFloat, _ cover: Double = 1, _ dash: [CGFloat] = []) {
        guard points.count > 1 else { return }
        context.setStrokeColor(color(tone, cover)); context.setLineWidth(width); context.setLineCap(.round); context.setLineDash(phase: 0, lengths: dash)
        context.addLines(between: points); context.strokePath()
        context.setLineDash(phase: 0, lengths: [])
    }
    func cross(_ at: CGPoint, _ arm: CGFloat, _ tone: Int, _ width: CGFloat, _ cover: Double = 1) {
        line([CGPoint(x: at.x - arm, y: at.y - arm), CGPoint(x: at.x + arm, y: at.y + arm)], tone, width, cover)
        line([CGPoint(x: at.x - arm, y: at.y + arm), CGPoint(x: at.x + arm, y: at.y - arm)], tone, width, cover)
    }
    private func circle(_ at: CGPoint, _ radius: CGFloat) -> CGRect { CGRect(x: at.x - radius, y: at.y - radius, width: radius * 2, height: radius * 2) }
    func dot(_ at: CGPoint, _ radius: CGFloat, _ tone: Int, _ cover: Double = 1, edge: CGFloat = 0) {
        if edge > 0 { context.setFillColor(color(tones.halo)); context.fillEllipse(in: circle(at, radius + edge)) }
        context.setFillColor(color(tone, cover)); context.fillEllipse(in: circle(at, radius))
    }
    func ring(_ at: CGPoint, _ radius: CGFloat, _ tone: Int, _ width: CGFloat, _ cover: Double = 1, _ dash: [CGFloat] = []) {
        context.setStrokeColor(color(tone, cover)); context.setLineWidth(width); context.setLineCap(.butt); context.setLineDash(phase: 0, lengths: dash)
        context.strokeEllipse(in: circle(at, radius)); context.setLineDash(phase: 0, lengths: [])
    }
    /// A circle or a diamond with an edge around it.
    func shape(_ at: CGPoint, _ radius: CGFloat, diamond: Bool, fill: Int, edge: Int, width: CGFloat, cover: Double = 1, fillCover: Double = 1, dash: [CGFloat] = []) {
        let path = CGMutablePath()
        if diamond {
            path.addLines(between: [CGPoint(x: at.x, y: at.y - radius), CGPoint(x: at.x + radius, y: at.y), CGPoint(x: at.x, y: at.y + radius), CGPoint(x: at.x - radius, y: at.y)])
            path.closeSubpath()
        } else { path.addEllipse(in: circle(at, radius)) }
        context.addPath(path); context.setFillColor(color(fill, cover * fillCover)); context.fillPath()
        context.addPath(path); context.setStrokeColor(color(edge, cover)); context.setLineWidth(width); context.setLineCap(.butt); context.setLineDash(phase: 0, lengths: dash)
        context.strokePath(); context.setLineDash(phase: 0, lengths: [])
    }
    /// The older a step, the fainter.
    func trail(_ pieces: [[RecordingMoment.Trailed]], _ tone: Int, _ cover: Double) {
        for piece in pieces {
            for (from, to) in zip(piece, piece.dropFirst()) {
                line([place(from.at), place(to.at)], tone, 3, cover * (0.12 + 0.6 * (1 - min(1, Double(to.ago) / Double(RecordingPlaces.trailLength)))))
            }
        }
    }
    /// A side by its shape as well as by its colour.
    func player(_ player: RecordingMoment.Player, _ at: CGPoint, followed: Bool, recorder: Bool, _ cover: Double) {
        let tone = tones.side(player.side), lost = player.presence == .lost, diamond = player.side == .axis, radius: CGFloat = diamond ? 9.6 : 8
        if followed { ring(at, 16, tones.bomb, 2, cover) }
        if lost {
            shape(at, radius, diamond: diamond, fill: tones.halo, edge: tone, width: 2, cover: cover, fillCover: 0.55, dash: [3.5, 2.5])
            return
        }
        context.saveGState()
        context.translateBy(x: at.x, y: at.y); context.rotate(by: -CGFloat(player.look) * 2 * .pi / 4096)
        let arrow = CGMutablePath()
        arrow.addLines(between: [CGPoint(x: 18, y: 0), CGPoint(x: 7, y: -7), CGPoint(x: 7, y: 7)]); arrow.closeSubpath()
        context.addPath(arrow); context.setStrokeColor(color(tones.halo, cover)); context.setLineWidth(4); context.strokePath()
        context.addPath(arrow); context.setFillColor(color(tone, cover)); context.fillPath()
        context.restoreGState()
        shape(at, radius, diamond: diamond, fill: tone, edge: tones.halo, width: 2, cover: cover)
        if recorder { dot(at, 2.6, tones.halo, cover) }
    }
    func write(_ line: MapLine, _ at: CGPoint, _ tone: Int, _ cover: Double, halo: Bool = true) {
        context.textMatrix = CGAffineTransform(scaleX: 1, y: -1)
        let start = CGPoint(x: at.x - line.width / 2, y: at.y)
        if halo {
            context.setTextDrawingMode(.stroke); context.setStrokeColor(color(tones.halo, cover)); context.setLineWidth(3)
            context.textPosition = start; CTLineDraw(line.line, context)
        }
        context.setTextDrawingMode(.fill); context.setFillColor(color(tone, cover))
        context.textPosition = start; CTLineDraw(line.line, context)
    }
}

// MARK: - The view

/// The map in the page. The pointer moves it, a wheel or two fingers make it larger, a click follows a player.
struct RecordingMapCanvas: NSViewRepresentable {
    @ObservedObject var map: RecordingMapModel
    var dark: Bool
    var reduceMotion: Bool
    func makeNSView(context: Context) -> RecordingMapSurface { RecordingMapSurface(map) }
    func updateNSView(_ view: RecordingMapSurface, context: Context) { view.show(dark: dark, reduceMotion: reduceMotion) }
    static func dismantleNSView(_ view: RecordingMapSurface, coordinator: ()) { view.leave() }
}

final class RecordingMapSurface: NSView {
    private let map: RecordingMapModel
    private let ground = CALayer(), marks = MapMarksView()
    private var viewport: MapViewport?, whole: MapViewport?, bounds2D: MapBounds?
    private var dark = true, reduceMotion = false
    /// What the ground's picture was made for.
    private var pictured: (part: Int, dark: Bool, upper: Bool, plan: Bool)?
    private var heat: (choice: RecordingMapModel.Heat, part: Int, map: RecordingHeat)?
    private var link: CADisplayLink?
    private var drawn = MapDrawing.Result()
    private var pointed: Int?, dragged: CGPoint?, dragging = false
    /// Follows at this many times the size of the whole map.
    private static let followZoom = 1.75

    override var isFlipped: Bool { true }
    override var isOpaque: Bool { true }
    override func isAccessibilityElement() -> Bool { true }
    override func accessibilityRole() -> NSAccessibility.Role? { .image }
    override func accessibilityLabel() -> String? {
        map.heat == nil ? "The map from above with the players of this moment" : "The map from above with a heat map"
    }

    init(_ map: RecordingMapModel) {
        self.map = map
        super.init(frame: .zero)
        wantsLayer = true
        layer?.masksToBounds = true
        ground.anchorPoint = .zero
        // Nothing here fades or glides by itself.
        ground.actions = ["contents": NSNull(), "bounds": NSNull(), "position": NSNull(), "hidden": NSNull()]
        layer?.addSublayer(ground)
        marks.surface = self
        addSubview(marks)
        map.clock.moved = { [weak self] in self?.follow() }
        map.resize = { [weak self] in self?.resize($0) }
    }
    @available(*, unavailable) required init?(coder: NSCoder) { fatalError() }

    func leave() { link?.invalidate(); link = nil; map.clock.moved = {}; map.resize = { _ in } }

    func show(dark: Bool, reduceMotion: Bool) {
        self.dark = dark; self.reduceMotion = reduceMotion
        redraw()
    }
    /// The clock moved, started or stopped.
    private func follow() {
        let runs = map.clock.playing && window?.occlusionState.contains(.visible) == true
        if runs, link == nil {
            link = displayLink(target: self, selector: #selector(tick)); link?.add(to: .main, forMode: .common)
        } else if !runs { link?.invalidate(); link = nil }
        redraw()
    }
    @objc private func tick(_ link: CADisplayLink) { map.clock.step(link.timestamp) }

    override func viewDidMoveToWindow() {
        super.viewDidMoveToWindow()
        NotificationCenter.default.removeObserver(self, name: NSWindow.didChangeOcclusionStateNotification, object: nil)
        if let window { NotificationCenter.default.addObserver(self, selector: #selector(seen), name: NSWindow.didChangeOcclusionStateNotification, object: window) }
        follow()
    }
    @objc private func seen() { follow() }
    override func setFrameSize(_ size: NSSize) {
        let changed = size != frame.size
        super.setFrameSize(size)
        marks.frame = bounds
        if changed { viewport = nil; redraw() }
    }

    private func redraw() {
        guard let moment = map.moment, bounds.width > 0, bounds.height > 0 else { return }
        let part = map.part, plan = map.plan, upper = map.upper && plan?.upstairs != nil
        let now = (part: part, dark: dark, upper: upper, plan: plan != nil)
        if pictured.map({ $0 != now }) ?? true {
            // Another map starts with all of it again.
            if pictured.map({ $0.part != part || $0.plan != (plan != nil) }) ?? true { viewport = nil }
            pictured = now
            ground.contents = plan?.picture(dark: dark, upper: upper)
            ground.isHidden = plan == nil
            let outside = (dark ? MapTones.dark : .light).outside
            layer?.backgroundColor = CGColor(srgbRed: CGFloat(outside >> 16 & 255) / 255, green: CGFloat(outside >> 8 & 255) / 255, blue: CGFloat(outside & 255) / 255, alpha: 1)
        }
        if viewport == nil {
            let edges = MapBounds(moment.places, plan: plan)
            bounds2D = edges; whole = .whole(edges, in: bounds.size); viewport = whole
        }
        if map.heat == nil, let followed = map.followed, let at = moment.player(followed, at: map.clock.time)?.at { keep(at) }
        if let plan, let viewport {
            let corner = viewport.place(Double(plan.left), Double(plan.top), in: bounds.size), scale = Double(plan.unit) * viewport.scale
            ground.frame = CGRect(x: corner.x, y: corner.y, width: Double(plan.width) * scale, height: Double(plan.height) * scale)
            ground.magnificationFilter = scale * (window?.backingScaleFactor ?? 2) < 3 ? .linear : .nearest
            ground.minificationFilter = .trilinear
        }
        if let choice = map.heat, heat.map({ $0.choice != choice || $0.part != part }) ?? true {
            heat = (choice, part, RecordingHeat(moment.places, choice.kind, of: choice.of, in: map.heatSpan))
        }
        marks.needsDisplay = true
    }
    fileprivate func draw(_ context: CGContext) {
        guard let moment = map.moment, let viewport else { return }
        var drawing = MapDrawing(moment: moment, time: Int(map.clock.exact), names: map.plain, plan: map.plan, dark: dark, upper: map.upper && map.plan?.upstairs != nil,
                                 hidden: map.hidden, followed: map.followed, pointed: pointed)
        if let choice = map.heat, let heat {
            drawing.heat = heat.map; drawing.heatKind = choice.kind
            drawing.dotted = choice.kind == .places && map.word?.isPartial(player: map.heatPlayer, side: map.heatSide) == true
        }
        drawn = drawing.draw(context, view: viewport, size: bounds.size, before: drawn.names)
    }

    // MARK: The view

    /// Keeps a player in the middle. With less motion the view stays until the player comes near its edge.
    private func keep(_ at: RecordingPlaces.Point) {
        guard let now = viewport, let whole else { return }
        let scale = max(now.scale, whole.scale * Self.followZoom), x = Double(at.x), y = Double(at.y)
        if reduceMotion, scale == now.scale, abs(x - now.x) * scale < bounds.width * 0.35, abs(y - now.y) * scale < bounds.height * 0.35 { return }
        viewport = .init(x: x, y: y, scale: scale)
    }
    private func resize(_ size: RecordingMapModel.Size) {
        switch size {
        case .whole: map.followed = nil; viewport = whole; redraw()
        case .larger: zoom(1.5, at: CGPoint(x: bounds.midX, y: bounds.midY))
        case .smaller: zoom(1 / 1.5, at: CGPoint(x: bounds.midX, y: bounds.midY))
        }
    }
    private func zoom(_ factor: Double, at point: CGPoint) {
        guard let now = viewport, let whole else { return }
        viewport = now.zoomed(factor, whole: whole, in: bounds.size, at: point)
        redraw()
    }
    private func move(_ right: Double, _ down: Double) {
        guard let now = viewport, let bounds2D else { return }
        if map.followed != nil { map.followed = nil }
        viewport = now.moved(right: right, down: down, within: bounds2D)
        redraw()
    }

    // MARK: The pointer

    override func updateTrackingAreas() {
        super.updateTrackingAreas()
        trackingAreas.forEach(removeTrackingArea)
        addTrackingArea(NSTrackingArea(rect: .zero, options: [.mouseMoved, .mouseEnteredAndExited, .activeInKeyWindow, .inVisibleRect], owner: self))
    }
    private func player(at point: CGPoint) -> Int? {
        drawn.spots.map { ($0.player, hypot($0.at.x - point.x, $0.at.y - point.y)) }.filter { $0.1 < 18 }.min { $0.1 < $1.1 }?.0
    }
    private func point(_ player: Int?) {
        guard pointed != player else { return }
        pointed = player
        (player == nil ? NSCursor.arrow : .pointingHand).set()
        marks.needsDisplay = true
    }
    override func mouseMoved(with event: NSEvent) { point(player(at: convert(event.locationInWindow, from: nil))) }
    override func mouseExited(with event: NSEvent) { point(nil) }
    override func acceptsFirstMouse(for event: NSEvent?) -> Bool { false }
    override func mouseDown(with event: NSEvent) { dragged = convert(event.locationInWindow, from: nil); dragging = false }
    override func mouseDragged(with event: NSEvent) {
        let now = convert(event.locationInWindow, from: nil)
        guard let from = dragged, dragging || hypot(now.x - from.x, now.y - from.y) >= 4 else { return }
        dragging = true; dragged = now
        move(now.x - from.x, now.y - from.y)
    }
    override func mouseUp(with event: NSEvent) {
        defer { dragged = nil; dragging = false }
        guard !dragging, let player = player(at: convert(event.locationInWindow, from: nil)) else { return }
        map.followed = map.followed == player ? nil : player
    }
    override func scrollWheel(with event: NSEvent) {
        // Two fingers move the map as they move a page; a wheel makes it larger.
        if event.hasPreciseScrollingDeltas { move(event.scrollingDeltaX, event.scrollingDeltaY) }
        else { zoom(exp(event.scrollingDeltaY * 0.1), at: convert(event.locationInWindow, from: nil)) }
    }
    override func magnify(with event: NSEvent) { zoom(1 + event.magnification, at: convert(event.locationInWindow, from: nil)) }
}

/// Over the ground, and lets the pointer through to the surface.
private final class MapMarksView: NSView {
    weak var surface: RecordingMapSurface?
    override var isFlipped: Bool { true }
    override func hitTest(_ point: NSPoint) -> NSView? { nil }
    override func draw(_ dirty: NSRect) { if let context = NSGraphicsContext.current?.cgContext { surface?.draw(context) } }
}
