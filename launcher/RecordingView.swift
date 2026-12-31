import AppKit
import SwiftUI
import UniformTypeIdentifiers

// The page of one recording in Library › Demos (Recording and RecordingStates boards): its rounds, kills and
// players, each of them a place to watch from. The words and figures come ready from RecordingPage.

/// A name out of a recording in the game's colours, one line, never able to turn the words beside it round.
struct RecordingName: View {
    var name: String
    /// The colour of what has no colour code.
    var plain: Color
    @Environment(\.palette) private var palette
    var body: some View { Text(Self.attributed(name, palette: palette, plain: plain)).lineLimit(1).truncationMode(.tail) }
    static func attributed(_ name: String, palette: Palette, plain: Color) -> AttributedString {
        var result = AttributedString("\u{2068}")
        for run in RecordingText.runs(name) {
            var part = AttributedString(run.text)
            part.foregroundColor = run.code == 7 ? plain : palette.quake(run.code)
            result.append(part)
        }
        result.append(AttributedString("\u{2069}"))
        return result
    }
}

/// The words of a demo row under its file name: map, mode and server from the file, or what its name tells.
struct RecordingRowFacts: View {
    var header: RecordingHeader?
    var mapHint: String?
    @Environment(\.palette) private var palette
    var body: some View {
        Text(words).font(.system(size: 12)).foregroundStyle(palette.secondary).lineLimit(1).truncationMode(.tail)
    }
    private var words: AttributedString {
        guard let header else { return AttributedString(Self.spoken(nil, mapHint: mapHint)) }
        var result = AttributedString(RecordingText.place(map: header.map, mode: header.mode))
        if !RecordingText.runs(header.server).isEmpty {
            result.append(AttributedString(" · "))
            result.append(RecordingName.attributed(header.server, palette: palette, plain: palette.secondary))
        }
        return result
    }
    static func spoken(_ header: RecordingHeader?, mapHint: String?) -> String {
        guard let header else { return [mapHint.map(MapCatalog.displayName), "Recorded match"].compactMap { $0 }.joined(separator: " · ") }
        return [RecordingText.place(map: header.map, mode: header.mode), RecordingText.plain(header.server)].filter { !$0.isEmpty }.joined(separator: " · ")
    }
}

struct RecordingPageView: View {
    @ObservedObject var model: LauncherModel
    @ObservedObject var recordings: RecordingsModel
    var origin: CGPoint
    @ObservedObject private var artwork: MapArtworkStore
    @Environment(\.palette) private var palette
    @FocusState private var focus: RecordingList?
    @State private var anchor = PullDownAnchorBox()
    init(model: LauncherModel, recordings: RecordingsModel, origin: CGPoint) {
        self.model = model; self.recordings = recordings; self.origin = origin; artwork = model.artwork
    }

    var body: some View {
        GeometryReader { geometry in
            let lead = max(24, 264 - origin.x)
            let width = geometry.size.width - lead - 24
            // The map needs the height of a small window more than the page's picture does.
            let short = recordings.page?.side == .map && width < 900
            if let page = recordings.page {
                VStack(alignment: .leading, spacing: 16) {
                    VStack(alignment: .leading, spacing: 10) {
                        back
                        if short { shortHeader(page) } else { header(page) }
                    }
                    LibraryBanner(model: model)
                    banner(page)
                    if let content = page.content {
                        lists(page, content, width: width)
                    } else if page.reading == .loading {
                        HStack(spacing: 10) {
                            ProgressView().controlSize(.small)
                            Text("Reading the recording…").font(.system(size: 13)).foregroundStyle(palette.secondary)
                        }
                        .accessibilityElement(children: .combine)
                        .frame(maxWidth: .infinity).padding(.top, 170)
                    }
                    Spacer(minLength: 0)
                }
                .padding(.leading, lead).padding(.trailing, 24).padding(.top, 80).padding(.bottom, 20)
                .frame(maxWidth: .infinity, maxHeight: .infinity, alignment: .topLeading)
            }
        }
        .background { shortcuts }
        .sheet(isPresented: $recordings.savesStatistics) { RecordingSaveSheet(model: model, recordings: recordings).sheetShapeAudit() }
        .onAppear(perform: focusFirstList)
        .onChange(of: hasList) { _, _ in focusFirstList() }
        .onChange(of: recordings.page?.side) { old, new in if old == .map || new == .map { focusFirstList() } }
        // Not when only its window went: the page is left when the launcher shows something else.
        .onDisappear { if model.page != .library || model.libraryTab != .demos || model.onboard { recordings.close() } }
    }

    private var hasList: Bool { recordings.page?.content.map { page in page.hasRounds || page.parts.contains { !$0.kills.isEmpty } } ?? false }
    private func focusFirstList() {
        if recordings.page?.side == .map { focus = .map; return }
        focus = !hasList ? .page : recordings.page?.content?.hasRounds == true && recordings.page?.keysInKills != true ? .rounds : .kills
    }
    private func watch(_ url: URL, at time: Int? = nil, in list: RecordingList? = nil) {
        recordings.page?.keysInKills = (list ?? focus) == .kills
        model.watch(url, at: time)
    }

    // MARK: Header

    private var back: some View {
        Button { recordings.leave() } label: { Label("Demos", systemImage: "chevron.left").font(.system(size: 13, weight: .semibold)) }
            .buttonStyle(.plain).foregroundStyle(palette.link).frame(height: 28).padding(.leading, 16)
            .keyboardShortcut("[", modifiers: .command)
            .help("Back to Demos (⌘[)")
            .accessibilityLabel("Back to Demos")
    }
    /// Keys that work wherever the focus is: Escape goes back, ⌘⌫ asks about the Trash as in the list.
    private var shortcuts: some View {
        ZStack {
            // From one player to all of them first.
            Button("Back to Demos") { if recordings.page?.player != nil { recordings.page?.player = nil } else { recordings.leave() } }.keyboardShortcut(.cancelAction)
            Button("Move to Trash") { if let entry { model.requestTrash(entry) } }.keyboardShortcut(KeyEquivalent("\u{7f}"), modifiers: .command)
            // While there is no list the page itself has the keyboard, not the way back with a ring round it.
            if !hasList { Color.clear.focusable().focusEffectDisabled().focused($focus, equals: .page) }
        }
        .opacity(0).frame(width: 0, height: 0).allowsHitTesting(false).accessibilityHidden(true)
    }

    private var entry: MediaEntry? {
        recordings.page.flatMap { page in model.media.first { $0.url.path == page.file.url.path } }
    }
    private func shortHeader(_ page: RecordingsModel.Page) -> some View {
        HStack(spacing: 20) {
            Text(page.content?.title ?? "").font(.system(size: 22, weight: .bold)).foregroundStyle(palette.heading).lineLimit(1).accessibilityAddTraits(.isHeader)
                .frame(maxWidth: .infinity, alignment: .leading)
            more
            watch(page)
        }
        .padding(.leading, 14).padding(.trailing, 4)
    }
    private func header(_ page: RecordingsModel.Page) -> some View {
        let file = page.file.key.name
        let known = recordings.headers[file], hint = MediaFacts.mapHint(file)
        let map = page.content?.map ?? known?.map ?? hint.map { "mp_" + $0 }
        let shownFile = RecordingText.isolated(RecordingText.clean(file, limit: 200))
        // A recording nobody can read has only its file name.
        let title = page.content?.title ?? (page.reading == .cannotBeRead ? nil : known.map { RecordingText.place(map: $0.map, mode: $0.mode) } ?? hint.map(MapCatalog.displayName))
        let facts = MediaFacts(name: file, date: Date(timeIntervalSince1970: page.file.key.modified), bytes: page.file.key.bytes)
        return HStack(spacing: 20) {
            MapArtFrame(map: map ?? file, image: map.flatMap { artwork.image(for: $0) }, size: .fill, radius: 14).frame(width: 120, height: 90)
            VStack(alignment: .leading, spacing: 6) {
                Text(title ?? shownFile).font(.system(size: 30, weight: .bold)).tracking(-0.3).foregroundStyle(palette.heading)
                    .lineLimit(1).truncationMode(title == nil ? .middle : .tail).accessibilityAddTraits(.isHeader)
                    .accessibilityLabel(title ?? RecordingText.clean(file, limit: 200))
                if let line = factsLine(page) { Text(line).foregroundStyle(palette.secondary).font(.system(size: 14)).lineLimit(1).truncationMode(.tail) }
                Text(fileLine(title == nil ? "" : shownFile, facts)).foregroundStyle(palette.secondary).lineLimit(1).truncationMode(.middle)
            }
            .frame(maxWidth: .infinity, alignment: .leading)
            more
            watch(page)
        }
        .frame(height: 90)
        .padding(.leading, 14).padding(.trailing, 4)
    }
    // Lines with a stranger's words are attributed strings, never text that could be read as markup.
    /// “toujane_sd_1110_2114.dm_1 · 9.2 MB · file date 10 Nov 21:14”
    private func fileLine(_ file: String, _ facts: MediaFacts) -> AttributedString {
        var name = AttributedString(file), rest = AttributedString((file.isEmpty ? "" : " · ") + "\(facts.size) · file date \(facts.stamp.capitalized)")
        name.font = .typewriter(13); rest.font = .system(size: 13)
        return name + rest
    }
    /// “Northern Lights | Public · Original 1.3 · 10 players · 21:30”
    private func factsLine(_ page: RecordingsModel.Page) -> AttributedString? {
        if case .otherVersion(let version) = page.reading { return AttributedString("version \(version)") }
        guard let content = page.content else { return nil }
        guard !content.server.isEmpty else { return AttributedString(content.facts) }
        return RecordingName.attributed(content.server, palette: palette, plain: palette.text) + AttributedString(" · " + content.facts)
    }
    private var more: some View {
        Button {
            if let view = anchor.view, let entry { PullDownMenu.show(menu(entry), below: view) }
        } label: { Image(systemName: "ellipsis.circle").font(.system(size: 17)).frame(width: 16, height: 16) }
            .glassAction(circle: true).actionControlSize()
            .background(PullDownAnchor(box: anchor))
            .accessibilityLabel("More actions").help("More actions")
    }
    private func menu(_ entry: MediaEntry) -> [PullDownMenu.Entry] {
        var entries: [PullDownMenu.Entry] = []
        if canWatch { entries.append(.item("Watch") { watch(entry.url) }) }
        entries.append(.item("Show in Finder") { model.revealMedia(entry) })
        if recordings.page?.content != nil { entries.append(.item("Save Statistics…") { recordings.statisticsKind = .table; recordings.savesStatistics = true }) }
        return entries + [.separator,
                          .item("Rename…") { model.renamingMedia = entry },
                          .item("Copy") { model.copyDemo(entry) },
                          .separator,
                          .item("Move to Trash", key: "\u{8}", modifiers: .command) { model.requestTrash(entry) }]
    }
    private var canWatch: Bool { if case .otherVersion = recordings.page?.reading { false } else { true } }
    @ViewBuilder private func watch(_ page: RecordingsModel.Page) -> some View {
        let play = { watch(page.file.url) }
        switch page.reading {
        case .otherVersion: EmptyView()
        case .cannotBeRead: Button(action: play) { label("Try to Watch") }.glassAction().actionControlSize()
        default: Button(action: play) { label("Watch") }.prominentAction().actionControlSize()
        }
    }
    private func label(_ title: String) -> some View {
        Label { Text(title) } icon: { Image(systemName: "play.fill").font(.system(size: 11)) }
    }

    @ViewBuilder private func banner(_ page: RecordingsModel.Page) -> some View {
        switch page.reading {
        case .stopsEarly: Banner(.neutral, message: RecordingPage.stopsEarly(at: page.content?.length ?? ""))
        case .tooLong: Banner(.neutral, message: RecordingPage.tooLong(at: page.content?.length ?? ""))
        case .cannotBeRead: Banner(.neutral, symbol: "exclamationmark.triangle", message: RecordingPage.cannotBeRead)
        case .otherVersion(let version): Banner(.neutral, message: RecordingPage.otherVersion(version))
        case .loading, .facts: EmptyView()
        }
    }

    // MARK: Lists

    /// Kills, Players or Map.
    private func chooser(_ page: RecordingsModel.Page) -> some View {
        ScopeSwitch("Show", selection: Binding { page.side } set: { side in
            if side == .map { recordings.showMap() } else { recordings.page?.map?.clock.pause(); recordings.page?.side = side }
        }, options: [(.kills, "Kills"), (.players, "Players"), (.map, "Map")])
    }
    @ViewBuilder private func lists(_ page: RecordingsModel.Page, _ content: RecordingPage, width: CGFloat) -> some View {
        if page.side == .map, let map = page.map {
            RecordingMapView(map: map, clock: map.clock, compact: width < 900, focus: $focus, chooser: AnyView(chooser(page))) { recordings.loadMap() } watch: { watch(page.file.url, at: $0, in: .map) }
        } else { tables(page, content, width: width) }
    }
    private func tables(_ page: RecordingsModel.Page, _ content: RecordingPage, width: CGFloat) -> some View {
        let compact = width < 900
        let roundsWidth: CGFloat = content.hasRounds ? (compact ? 270 : 330) : 0
        return HStack(alignment: .top, spacing: 16) {
            if content.hasRounds {
                RoundsPanel(content: content, chosen: page.round, compact: compact, focus: $focus, recordings: recordings) { watch(page.file.url, at: $0, in: .rounds) }
                    .frame(width: roundsWidth)
            }
            VStack(alignment: .leading, spacing: 0) {
                HStack(alignment: .firstTextBaseline, spacing: 10) {
                    Text(page.side == .players ? "Players" : content.killsTitle(page.round))
                        .font(.system(size: 17, weight: .semibold)).foregroundStyle(palette.heading).lineLimit(1).accessibilityAddTraits(.isHeader)
                    if page.side == .kills, let ended = content.round(page.round)?.ended, !ended.isEmpty {
                        Text(ended).font(.system(size: 13)).foregroundStyle(palette.secondary).lineLimit(1)
                    }
                    Spacer(minLength: 12)
                    chooser(page)
                }
                .padding(.leading, 10).padding(.trailing, 6).padding(.bottom, 12)
                if page.side == .players {
                    let inner = width - (content.hasRounds ? roundsWidth + 16 : 0) - 40, severalMaps = content.parts.count > 1
                    if let choice = page.player, let open = content.player((choice.part, choice.id)) {
                        OnePlayer(part: open.part, player: open.player, mapName: severalMaps ? open.part.mapName : nil, width: inner, compact: compact) { recordings.page?.player = nil } showOnMap: { recordings.showMap(following: choice) }
                    } else {
                        PlayersList(parts: content.players(in: page.round), severalMaps: severalMaps, compact: compact) { recordings.page?.player = $0 }
                    }
                } else {
                    KillsList(content: content, round: page.round, chosen: page.kill, focus: $focus, recordings: recordings,
                              columns: KillColumns(panel: width - (content.hasRounds ? roundsWidth + 16 : 0), compact: compact, content: content)) { watch(page.file.url, at: $0, in: .kills) }
                }
            }
            .padding(.top, 12).padding(.horizontal, 10)
            .recordingPanel("kills and players")
        }
        .frame(maxHeight: .infinity)
    }
}

/// The page's lists, for the keyboard: Left and Right go from one to the other. The map has keys of its own.
enum RecordingList: Hashable { case rounds, kills, page, map }

extension View {
    /// The boards' `.panel` with its own list in it: the rows scroll under its edge.
    func recordingPanel(_ name: String) -> some View { modifier(RecordingPanel(name: name)) }
    /// A row of the page's lists: 36 points, the launcher's selection, thicker while the list has the focus.
    func recordingRow(selected: Bool, focused: Bool, height: CGFloat = 36) -> some View { modifier(RecordingRow(selected: selected, focused: focused, height: height)) }
}
private struct RecordingPanel: ViewModifier {
    var name: String
    @Environment(\.palette) private var palette
    func body(content: Content) -> some View {
        let shape = RoundedRectangle(cornerRadius: 20, style: .continuous)
        content.frame(maxWidth: .infinity, maxHeight: .infinity, alignment: .topLeading)
            .background(palette.panel, in: shape).clipShape(shape)
            .overlay(shape.stroke(palette.panelStroke, lineWidth: 1))
            .shapeAudit(.container, .rounded(20), name)
            .accessibilityElement(children: .contain)
    }
}
private struct RecordingRow: ViewModifier {
    var selected: Bool, focused: Bool, height: CGFloat
    @Environment(\.palette) private var palette
    @State private var hovering = false
    func body(content: Content) -> some View {
        let shape = RoundedRectangle(cornerRadius: 12, style: .continuous)
        content.padding(.horizontal, 10).frame(height: height)
            .background(selected ? palette.selection : hovering ? palette.hover : .clear, in: shape)
            .overlay(shape.strokeBorder(selected ? (focused ? palette.accent.opacity(0.75) : palette.selectionStroke) : .clear, lineWidth: selected && focused ? 2 : 1))
            .contentShape(shape)
            .onHover { hovering = $0 }
            .accessibilityElement(children: .contain)
    }
}

/// The small play symbol at the end of a row.
private struct WatchSymbol: View {
    var from: String
    var accent = false
    var action: () -> Void
    @Environment(\.palette) private var palette
    var body: some View {
        Button(action: action) {
            Image(systemName: "play.fill").font(.system(size: 10)).foregroundStyle(accent ? palette.accent : palette.tertiary)
                .frame(width: 28, height: 28).contentShape(Circle())
        }
        .buttonStyle(.plain).help("Watch From Here").accessibilityLabel("Watch from \(from)")
    }
}

private struct RoundsPanel: View {
    var content: RecordingPage
    var chosen: RecordingPage.Round.ID?
    /// A narrow list has no room for why a round ended; the title beside the open round says it.
    var compact: Bool
    var focus: FocusState<RecordingList?>.Binding
    var recordings: RecordingsModel
    var watch: (Int) -> Void
    @Environment(\.palette) private var palette
    private var scoreWidth: CGFloat { compact ? 84 : 72 }
    var body: some View {
        VStack(alignment: .leading, spacing: 0) {
            HStack(spacing: 10) {
                GroupLabel("Round", header: false).frame(maxWidth: .infinity, alignment: .leading)
                GroupLabel("Allies – Axis", header: false).frame(width: scoreWidth)
                GroupLabel("Length", header: false).frame(width: 40, alignment: .trailing)
                Color.clear.frame(width: 28, height: 1)
            }
            .padding(.horizontal, 10).padding(.bottom, 8).accessibilityHidden(true)
            ScrollViewReader { reader in
                ScrollView {
                    LazyVStack(alignment: .leading, spacing: 0) {
                        row(nil)
                        ForEach(content.parts) { part in
                            if content.parts.count > 1 { MapHeading(name: part.mapName) }
                            ForEach(part.rounds) { row($0) }
                        }
                    }
                    .padding(.bottom, 10)
                }
                .focusable(interactions: .edit).focused(focus, equals: .rounds).focusEffectDisabled()
                .onKeyPress(keys: [.upArrow, .downArrow]) { press in
                    recordings.moveRound(press.key == .upArrow ? -1 : 1)
                    reader.scrollTo(recordings.page?.round); return .handled
                }
                .onKeyPress(.rightArrow) { focus.wrappedValue = .kills; return .handled }
                .onAppear { if let chosen { reader.scrollTo(chosen, anchor: .center) } }
                .onKeyPress(.return) {
                    guard let round = content.round(chosen) else { return .ignored }
                    watch(round.start); return .handled
                }
            }
        }
        .padding(.top, 14).padding(.horizontal, 10)
        .recordingPanel("rounds")
        .accessibilityLabel("Rounds")
    }
    private func row(_ round: RecordingPage.Round?) -> some View {
        let selected = chosen == round?.id
        return HStack(spacing: 10) {
            HStack(spacing: 10) {
                HStack(spacing: 8) {
                    Text(round.map { "\($0.id.number)" } ?? "All rounds").font(.system(size: 13, weight: .semibold)).monospacedDigit().fixedSize()
                    if !compact, let why = round?.why, !why.isEmpty { Text(why).font(.system(size: 12)).foregroundStyle(palette.tertiary) }
                }
                .frame(maxWidth: .infinity, alignment: .leading)
                if let round {
                    Text(round.score).font(.system(size: 13)).monospacedDigit().frame(width: scoreWidth)
                    Text(round.length).font(.system(size: 12)).monospacedDigit().foregroundStyle(palette.secondary).fixedSize().frame(width: 40, alignment: .trailing)
                }
            }
            .foregroundStyle(palette.text).lineLimit(1)
            .accessibilityElement(children: .ignore)
            .accessibilityLabel(round?.spoken ?? "All rounds")
            .accessibilityAddTraits(selected ? [.isButton, .isSelected] : .isButton)
            .accessibilityAction { choose(round) }
            if let round { WatchSymbol(from: "round \(round.id.number)", accent: selected) { if !selected { choose(round) }; watch(round.start) } }
        }
        .recordingRow(selected: selected, focused: focus.wrappedValue == .rounds)
        .onTapGesture { choose(round) }
        .id(round?.id)
    }
    private func choose(_ round: RecordingPage.Round?) { recordings.choose(round: round?.id); focus.wrappedValue = .rounds }
}

/// The map a stretch of a list belongs to, when a recording runs over more than one.
private struct MapHeading: View {
    var name: String
    var body: some View { GroupLabel(name).padding(.horizontal, 10).frame(height: 32, alignment: .bottomLeading).padding(.bottom, 4) }
}

/// The kill list's columns: Player, Weapon and Killed share what the others leave.
private struct KillColumns {
    let compact: Bool
    let time: CGFloat, player: CGFloat, weapon: CGFloat, killed: CGFloat, watch: CGFloat
    init(panel: CGFloat, compact: Bool, content: RecordingPage) {
        self.compact = compact
        time = content.length.count > 5 ? 54 : 44; watch = compact ? 28 : 130
        let share: CGFloat = compact ? 2.7 : 1.25
        let unit = max(40, (panel - 40 - 48 - time - watch) / (2 + share))
        player = unit; weapon = unit * share; killed = unit
    }
}

private struct KillsList: View {
    var content: RecordingPage
    var round: RecordingPage.Round.ID?
    var chosen: RecordingPage.Kill.ID?
    var focus: FocusState<RecordingList?>.Binding
    var recordings: RecordingsModel
    var columns: KillColumns
    var watch: (Int) -> Void
    @Environment(\.palette) private var palette
    var body: some View {
        let parts = content.kills(in: round)
        VStack(alignment: .leading, spacing: 0) {
            if content.killCount == 0 {
                Text(RecordingPage.nobodyKilled).font(.system(size: 13)).foregroundStyle(palette.secondary)
                    .frame(maxWidth: .infinity).padding(.top, 120)
                Spacer(minLength: 0)
            } else {
                HStack(spacing: 12) {
                    GroupLabel("Time", header: false).frame(width: columns.time, alignment: .leading)
                    GroupLabel("Player", header: false).frame(width: columns.player, alignment: .leading)
                    GroupLabel("Weapon", header: false).frame(width: columns.weapon, alignment: .leading)
                    GroupLabel("Killed", header: false).frame(width: columns.killed, alignment: .leading)
                }
                .padding(.horizontal, 10).padding(.bottom, 8).accessibilityHidden(true)
                ScrollViewReader { reader in
                    ScrollView {
                        LazyVStack(alignment: .leading, spacing: 0) {
                            ForEach(parts) { part in
                                if content.parts.count > 1, round == nil { MapHeading(name: part.mapName) }
                                ForEach(part.kills) { row($0) }
                            }
                        }
                        .padding(.bottom, 10)
                    }
                    .id(round)
                    .focusable(interactions: .edit).focused(focus, equals: .kills).focusEffectDisabled()
                    .onKeyPress(keys: [.upArrow, .downArrow]) { press in
                        recordings.moveKill(press.key == .upArrow ? -1 : 1)
                        if let kill = recordings.page?.kill { reader.scrollTo(kill) }
                        return .handled
                    }
                    .onAppear { if let chosen { reader.scrollTo(chosen, anchor: .center) } }
                    .onKeyPress(.leftArrow) {
                        guard content.hasRounds else { return .ignored }
                        focus.wrappedValue = .rounds; return .handled
                    }
                    .onKeyPress(.return) {
                        guard let kill = recordings.chosenKill else { return .ignored }
                        watch(kill.start); return .handled
                    }
                }
                .accessibilityLabel("Kills")
            }
            if content.hasKillCams {
                Text(RecordingPage.killCamNote).font(.system(size: 12)).foregroundStyle(palette.tertiary)
                    .fixedSize(horizontal: false, vertical: true).padding(.horizontal, 10).padding(.top, 8).padding(.bottom, 14)
            }
        }
    }
    private func row(_ kill: RecordingPage.Kill) -> some View {
        let selected = chosen == kill.id
        return HStack(spacing: 12) {
            HStack(spacing: 12) {
                Text(kill.time).monospacedDigit().foregroundStyle(palette.secondary).fixedSize().frame(width: columns.time, alignment: .leading)
                name(kill.player).fontWeight(.semibold).frame(width: columns.player, alignment: .leading)
                // Without a weapon the words are longer than the column: they go on in a second line of the row.
                Text(weapon(kill)).lineLimit(kill.weaponMissing ? 2 : 1).truncationMode(.tail).frame(width: columns.weapon, alignment: .leading)
                name(kill.killed).frame(width: columns.killed, alignment: .leading)
            }
            .accessibilityElement(children: .ignore)
            .accessibilityLabel(kill.spoken)
            .accessibilityAddTraits(selected ? [.isButton, .isSelected] : .isButton)
            .accessibilityAction { choose(kill) }
            Group {
                if selected, !columns.compact {
                    Button("Watch From Here") { watch(kill.start) }.glassAction().controlSize(.regular).accessibilityLabel("Watch from \(kill.time)")
                } else {
                    WatchSymbol(from: kill.time) { choose(kill); watch(kill.start) }
                }
            }
            .frame(width: columns.watch, alignment: .trailing)
        }
        .font(.system(size: 13)).foregroundStyle(palette.text)
        .recordingRow(selected: selected, focused: focus.wrappedValue == .kills)
        .onTapGesture { choose(kill) }
        .id(kill.id)
    }
    @ViewBuilder private func name(_ name: String?) -> some View {
        if let name { RecordingName(name: name, plain: palette.text) } else { Text("–") }
    }
    private func weapon(_ kill: RecordingPage.Kill) -> AttributedString {
        var missing = AttributedString(RecordingPage.notRecorded)
        missing.foregroundColor = palette.tertiary
        guard kill.weapon != RecordingPage.notRecorded else { return missing }
        guard kill.weaponMissing else { return AttributedString(RecordingText.isolated(kill.weapon)) }
        var dot = AttributedString(" · ")
        dot.foregroundColor = palette.tertiary
        return AttributedString(kill.weapon) + dot + missing
    }
    private func choose(_ kill: RecordingPage.Kill) { recordings.page?.kill = kill.id; focus.wrappedValue = .kills }
}

/// A player's team by shape as well as colour; nothing in a mode without teams.
struct TeamMark: View {
    var team: String?
    /// For somebody who can't be seen just now.
    var hollow = false
    @Environment(\.palette) private var palette
    var body: some View {
        if team == "Allies" { mark(Circle(), palette.allies, 10) }
        else if team != nil { mark(RoundedRectangle(cornerRadius: 2), palette.axis, 8.6).rotationEffect(.degrees(45)) }
    }
    private func mark<S: InsettableShape>(_ shape: S, _ tone: Color, _ size: CGFloat) -> some View {
        Group { if hollow { shape.strokeBorder(tone, lineWidth: 2) } else { shape.fill(tone) } }
            .frame(width: size, height: size).frame(width: 10, height: 10).accessibilityHidden(true)
    }
}

private struct PlayersList: View {
    var parts: [RecordingPage.Part]
    var severalMaps: Bool
    var compact: Bool
    var open: (RecordingsModel.PlayerChoice) -> Void
    @Environment(\.palette) private var palette
    private var columnWidth: CGFloat { compact ? 40 : 66 }
    private var spacing: CGFloat { compact ? 8 : 12 }
    var body: some View {
        ScrollView {
            // Not lazy: a match has a few dozen players, and a lazy stack left the lines under them undrawn.
            VStack(alignment: .leading, spacing: 0) {
                ForEach(parts) { part in
                    if severalMaps {
                        // Above the names of the sides, so it is larger than they are.
                        Text(part.mapName).font(.system(size: 15, weight: .semibold)).foregroundStyle(palette.text).lineLimit(1).accessibilityAddTraits(.isHeader)
                            .padding(.horizontal, 10).padding(.top, 10).padding(.bottom, 10)
                    }
                    HStack(spacing: spacing) {
                        GroupLabel("Player", header: false).frame(maxWidth: .infinity, alignment: .leading)
                        ForEach(RecordingPage.columns(part), id: \.title) { column in
                            GroupLabel(compact ? column.short : column.title, header: false).fixedSize().frame(width: columnWidth, alignment: .trailing)
                        }
                        Color.clear.frame(width: 14, height: 1)
                    }
                    .padding(.horizontal, 10).padding(.bottom, 6).accessibilityHidden(true)
                    ForEach(Array(part.teams.enumerated()), id: \.offset) { _, team in
                        if let name = team.name {
                            Text(name).font(.system(size: 13, weight: .semibold)).foregroundStyle(palette.secondary).accessibilityAddTraits(.isHeader)
                                .padding(.horizontal, 10).padding(.top, 8).padding(.bottom, 4)
                        }
                        ForEach(team.players) { row($0, part) }
                    }
                    Text(RecordingPage.playersNote(part))
                        .font(.system(size: 12)).foregroundStyle(palette.tertiary).fixedSize(horizontal: false, vertical: true)
                        .padding(.horizontal, 10).padding(.top, 8).padding(.bottom, 14)
                }
            }
        }
        .accessibilityLabel("Players")
    }
    private func row(_ player: RecordingPage.Player, _ part: RecordingPage.Part) -> some View {
        Button { open(.init(part: part.id, id: player.id)) } label: {
            HStack(spacing: spacing) {
                HStack(spacing: 12) {
                    TeamMark(team: player.team)
                    // The words give way before the name does.
                    ViewThatFits(in: .horizontal) {
                        HStack(spacing: 6) { name(player); if player.madeRecording { Text("made this recording").foregroundStyle(palette.tertiary) } }
                        name(player)
                    }
                }
                .frame(maxWidth: .infinity, alignment: .leading)
                ForEach(RecordingPage.columns(part), id: \.title) { column in
                    let value = column.value(player)
                    Text(value.map(String.init) ?? "–").monospacedDigit().foregroundStyle((value ?? 0) == 0 ? palette.tertiary : palette.text).frame(width: columnWidth, alignment: .trailing)
                }
                Image(systemName: "chevron.right").font(.system(size: 11, weight: .medium)).foregroundStyle(palette.tertiary).frame(width: 14, alignment: .trailing)
            }
            .font(.system(size: 13)).foregroundStyle(palette.text)
            .recordingRow(selected: false, focused: false, height: 34)
        }
        .buttonStyle(.plain)
        .accessibilityElement(children: .ignore)
        .accessibilityLabel(RecordingPage.spoken(player, in: part))
        .accessibilityHint("Shows this player’s rounds, weapons and shots")
        .accessibilityAddTraits(.isButton)
        .accessibilityAction { open(.init(part: part.id, id: player.id)) }
    }
    private func name(_ player: RecordingPage.Player) -> some View { RecordingName(name: player.name, plain: palette.text).fontWeight(.semibold) }
}

/// One player on one map: the numbers, every round, the kills by weapon and what is known of the shots.
private struct OnePlayer: View {
    var part: RecordingPage.Part
    var player: RecordingPage.Player
    /// Said when the recording runs over more than one.
    var mapName: String?
    /// What the panel leaves inside its edges.
    var width: CGFloat
    var compact: Bool
    var back: () -> Void
    var showOnMap: () -> Void
    @Environment(\.palette) private var palette
    var body: some View {
        ScrollView {
            VStack(alignment: .leading, spacing: compact ? 10 : 16) {
                HStack(spacing: 10) {
                    Button(action: back) { Label("Players", systemImage: "chevron.left") }.glassAction().controlSize(.large).help("Back to all players (Esc)").accessibilityLabel("Back to all players")
                    TeamMark(team: player.team).padding(.leading, 6)
                    RecordingName(name: player.name, plain: palette.heading).font(.system(size: 17, weight: .semibold)).accessibilityAddTraits(.isHeader)
                    Text([RecordingPage.about(player), mapName ?? ""].filter { !$0.isEmpty }.joined(separator: " · ")).font(.system(size: 13)).foregroundStyle(palette.secondary).fixedSize()
                    Spacer(minLength: 0)
                    Button("Show on the Map", action: showOnMap).glassAction().controlSize(.large).fixedSize()
                }
                HStack(alignment: .top, spacing: 6) {
                    ForEach(RecordingPage.figures(player), id: \.title) { figure in
                        VStack(alignment: .leading, spacing: 4) {
                            Text(figure.title).font(.system(size: 12)).foregroundStyle(palette.tertiary)
                            Text(figure.value).font(.system(size: compact ? 16 : 21, weight: .bold)).monospacedDigit().foregroundStyle(palette.numeral)
                        }
                        .fixedSize().frame(maxWidth: .infinity, alignment: .leading)
                        .accessibilityElement(children: .combine)
                    }
                }
                if !player.statistics.rounds.isEmpty { rounds }
                HStack(alignment: .top, spacing: 28) {
                    weapons.frame(width: (width - 28) / 3)
                    VStack(alignment: .leading, spacing: 8) {
                        title(RecordingPage.shotsTitle(player))
                        help(RecordingPage.shotsNote(player, in: part)).frame(maxWidth: 460, alignment: .leading)
                    }
                    .frame(maxWidth: .infinity, alignment: .leading)
                }
            }
            .padding(.horizontal, 10).padding(.top, 2).padding(.bottom, 14)
        }
        .accessibilityLabel(RecordingText.plain(player.name))
    }
    private func title(_ words: String) -> some View {
        Text(words).font(.system(size: 13, weight: .semibold)).foregroundStyle(palette.secondary).accessibilityAddTraits(.isHeader)
    }
    private func help(_ words: String) -> some View {
        Text(words).font(.system(size: 12)).foregroundStyle(palette.tertiary).fixedSize(horizontal: false, vertical: true)
    }

    private var rounds: some View {
        let all = player.statistics.rounds
        // A match can have thirty rounds, which take a second line.
        let columns = min(all.count, max(1, Int((width + 4) / 46)))
        return VStack(alignment: .leading, spacing: 6) {
            title("Round by round")
            VStack(spacing: 4) {
                ForEach(Array(stride(from: 0, to: all.count, by: columns)), id: \.self) { start in
                    HStack(spacing: 4) {
                        ForEach(start..<start + columns, id: \.self) { index in
                            if index < all.count { cell(all[index]) } else { Color.clear.frame(maxWidth: .infinity, maxHeight: 1) }
                        }
                    }
                }
            }
            help(RecordingPage.roundsNote)
        }
    }
    private func cell(_ round: RecordingStatistics.Round) -> some View {
        VStack(spacing: 6) {
            Text("\(round.number)").font(.system(size: 11, weight: .semibold)).monospacedDigit().foregroundStyle(palette.tertiary)
            kills(round).frame(height: 19, alignment: .bottom)
            Text(round.word).font(.system(size: 11, weight: .medium)).foregroundStyle(round.died == false ? palette.positive : palette.secondary).frame(height: 14)
        }
        .lineLimit(1).padding(.top, 8).padding(.bottom, 9).frame(maxWidth: .infinity)
        .background(palette.well, in: RoundedRectangle(cornerRadius: 10, style: .continuous))
        .accessibilityElement(children: .ignore)
        .accessibilityLabel(round.spoken)
        .accessibilityAddTraits(.isStaticText)
    }
    /// A square for each kill, a ring for one with a grenade; a number when there are too many to draw.
    @ViewBuilder private func kills(_ round: RecordingStatistics.Round) -> some View {
        if round.kills > 6 {
            Text("\(round.kills)").font(.system(size: 13, weight: .bold)).monospacedDigit().foregroundStyle(palette.numeral)
        } else {
            let across = round.kills > 4 ? 3 : 2
            VStack(alignment: .leading, spacing: 3) {
                ForEach(Array(stride(from: 0, to: round.kills, by: across)), id: \.self) { start in
                    HStack(spacing: 3) {
                        ForEach(start..<min(start + across, round.kills), id: \.self) { index in
                            if index < round.kills - round.grenadeKills { RoundedRectangle(cornerRadius: 2).fill(palette.control).frame(width: 8, height: 8) }
                            else { Circle().strokeBorder(palette.control, lineWidth: 2).frame(width: 8, height: 8) }
                        }
                    }
                }
            }
        }
    }

    private var weapons: some View {
        let all = player.statistics.weapons, most = CGFloat(all.first?.kills ?? 1)
        return VStack(alignment: .leading, spacing: 0) {
            title("Kills by weapon").padding(.bottom, 4)
            ForEach(all, id: \.name) { weapon in
                HStack(spacing: 12) {
                    Text(RecordingText.isolated(weapon.name)).lineLimit(1).truncationMode(.tail).frame(width: compact ? 76 : 130, alignment: .leading)
                    GeometryReader { space in
                        Capsule().fill(palette.control).frame(width: max(6, space.size.width * CGFloat(weapon.kills) / most), height: 6).frame(maxHeight: .infinity)
                    }
                    Text("\(weapon.kills)").fontWeight(.semibold).monospacedDigit().frame(width: 24, alignment: .trailing)
                }
                .font(.system(size: 13)).foregroundStyle(palette.text).frame(height: 30)
                .accessibilityElement(children: .ignore)
                .accessibilityLabel("\(weapon.name), \(RecordingStatistics.counted(weapon.kills, "kill"))")
                .accessibilityAddTraits(.isStaticText)
            }
            let note = RecordingPage.weaponsNote(player)
            if !note.isEmpty { help(note).padding(.top, 6) }
        }
        .frame(maxWidth: .infinity, alignment: .leading)
    }
}

/// Save Statistics…: which kind of file, then the system's own panel for where.
private struct RecordingSaveSheet: View {
    @ObservedObject var model: LauncherModel
    @ObservedObject var recordings: RecordingsModel
    @Environment(\.dismiss) private var dismiss
    @Environment(\.palette) private var palette
    @State private var error: String?
    @State private var includeChat = false
    private var kind: RecordingExport { recordings.statisticsKind }
    private var file: String { recordings.page?.file.key.name ?? "" }
    var body: some View {
        SheetScaffold(icon: .symbol("doc.text"), title: RecordingExport.sheetTitle, message: RecordingExport.sheetMessage(recordings.page?.content?.title ?? ""),
                      actions: [.cancel { dismiss() }, .primary("Save…") { save() }]) {
            VStack(alignment: .leading, spacing: 12) {
                FormGroup {
                    FormRow("Kind of file", detail: kind.detail) {
                        ScopeSwitch("Kind of file", selection: $recordings.statisticsKind, options: [(.table, "Table"), (.json, "JSON")])
                    }
                    if kind == .json {
                        FormRow("Include recorded chat") {
                            Toggle("Include recorded chat", isOn: $includeChat).labelsHidden().toggleStyle(.switch)
                        }
                    }
                    FormRow("Name", detail: RecordingText.isolated(RecordingText.clean(kind.fileName(file), limit: 200)), monospacedDetail: true) { EmptyView() }
                }
                Text(RecordingExport.note).font(.system(size: 12)).foregroundStyle(palette.tertiary).fixedSize(horizontal: false, vertical: true).padding(.horizontal, 4)
                if let error {
                    Label(error, systemImage: "exclamationmark.triangle").font(.system(size: 12)).foregroundStyle(palette.negative)
                        .fixedSize(horizontal: false, vertical: true).padding(.horizontal, 4)
                }
            }
        }
    }
    private func save() {
        error = nil
        guard !model.snapshot, let page = recordings.page, let content = page.content, let window = NSApp.keyWindow else { return }
        let panel = model.makeExportPanel(), kind = kind
        panel.nameFieldStringValue = kind.fileName(file)
        panel.allowedContentTypes = [kind == .table ? .commaSeparatedText : .json]
        panel.beginSheetModal(for: window) { response in
            guard response == .OK, let url = panel.url else { return }
            do {
                try Data(kind.text(page.reading, page: content, recording: page.file.key.name, includeChat: includeChat).utf8).write(to: url, options: .atomic)
                dismiss()
            } catch { self.error = "The statistics couldn’t be saved there. Choose another folder, then try again." }
        }
    }
}
