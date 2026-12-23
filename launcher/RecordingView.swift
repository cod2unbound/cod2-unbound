import AppKit
import SwiftUI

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
            if let page = recordings.page {
                VStack(alignment: .leading, spacing: 16) {
                    VStack(alignment: .leading, spacing: 10) {
                        back
                        header(page)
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
        .onAppear(perform: focusFirstList)
        .onChange(of: hasList) { _, _ in focusFirstList() }
        // Not when only its window went: the page is left when the launcher shows something else.
        .onDisappear { if model.page != .library || model.libraryTab != .demos || model.onboard { recordings.close() } }
    }

    private var hasList: Bool { recordings.page?.content.map { page in page.hasRounds || page.parts.contains { !$0.kills.isEmpty } } ?? false }
    private func focusFirstList() {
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
            Button("Back to Demos") { recordings.leave() }.keyboardShortcut(.cancelAction)
            Button("Move to Trash") { if let entry { model.requestTrash(entry) } }.keyboardShortcut(KeyEquivalent("\u{7f}"), modifiers: .command)
            // While there is no list the page itself has the keyboard, not the way back with a ring round it.
            if !hasList { Color.clear.focusable().focusEffectDisabled().focused($focus, equals: .page) }
        }
        .opacity(0).frame(width: 0, height: 0).allowsHitTesting(false).accessibilityHidden(true)
    }

    private var entry: MediaEntry? {
        recordings.page.flatMap { page in model.media.first { $0.url.path == page.file.url.path } }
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
        return entries + [.item("Show in Finder") { model.revealMedia(entry) },
                          .separator,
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

    private func lists(_ page: RecordingsModel.Page, _ content: RecordingPage, width: CGFloat) -> some View {
        let compact = width < 900
        let roundsWidth: CGFloat = content.hasRounds ? (compact ? 270 : 330) : 0
        return HStack(alignment: .top, spacing: 16) {
            if content.hasRounds {
                RoundsPanel(content: content, chosen: page.round, focus: $focus, recordings: recordings) { watch(page.file.url, at: $0, in: .rounds) }
                    .frame(width: roundsWidth)
            }
            VStack(alignment: .leading, spacing: 0) {
                HStack {
                    Text(page.side == .players ? "Players" : content.killsTitle(page.round))
                        .font(.system(size: 17, weight: .semibold)).foregroundStyle(palette.heading).lineLimit(1).accessibilityAddTraits(.isHeader)
                    Spacer(minLength: 12)
                    ScopeSwitch("Show", selection: Binding { page.side } set: { recordings.page?.side = $0 }, options: [(.kills, "Kills"), (.players, "Players")])
                }
                .padding(.leading, 10).padding(.trailing, 6).padding(.bottom, 12)
                if page.side == .players {
                    PlayersList(parts: content.players(in: page.round), severalMaps: content.parts.count > 1)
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

/// The page's lists, for the keyboard: Left and Right go from one to the other.
private enum RecordingList: Hashable { case rounds, kills, page }

private extension View {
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
    var focus: FocusState<RecordingList?>.Binding
    var recordings: RecordingsModel
    var watch: (Int) -> Void
    @Environment(\.palette) private var palette
    var body: some View {
        VStack(alignment: .leading, spacing: 0) {
            HStack(spacing: 10) {
                GroupLabel("Round", header: false).frame(maxWidth: .infinity, alignment: .leading)
                GroupLabel("Allies – Axis", header: false).frame(width: 84)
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
                Text(round.map { "\($0.id.number)" } ?? "All rounds").font(.system(size: 13, weight: .semibold)).monospacedDigit().frame(maxWidth: .infinity, alignment: .leading)
                if let round {
                    Text(round.score).font(.system(size: 13)).monospacedDigit().frame(width: 84)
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
                Text(weapon(kill)).lineLimit(1).truncationMode(.tail).frame(width: columns.weapon, alignment: .leading)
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

private struct PlayersList: View {
    var parts: [RecordingPage.Part]
    var severalMaps: Bool
    @Environment(\.palette) private var palette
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
                    ForEach(Array(part.teams.enumerated()), id: \.offset) { _, team in
                        HStack(spacing: 12) {
                            Text(team.name ?? "").font(.system(size: 13, weight: .semibold)).foregroundStyle(palette.secondary)
                                .frame(maxWidth: .infinity, alignment: .leading).accessibilityAddTraits(.isHeader).accessibilityHidden(team.name == nil)
                            if part.hasScoreboard {
                                GroupLabel("Score", header: false).frame(width: 70, alignment: .trailing).accessibilityHidden(true)
                                GroupLabel("Deaths", header: false).frame(width: 70, alignment: .trailing).accessibilityHidden(true)
                            }
                        }
                        .padding(.horizontal, 10).padding(.bottom, 6)
                        ForEach(team.players) { row($0, scores: part.hasScoreboard) }
                        Color.clear.frame(height: 14)
                    }
                    Text(part.hasScoreboard ? RecordingPage.scoreboardNote : RecordingPage.noScoreboardNote)
                        .font(.system(size: 12)).foregroundStyle(palette.tertiary).fixedSize(horizontal: false, vertical: true)
                        .padding(.horizontal, 10).padding(.bottom, 14)
                }
            }
        }
        .accessibilityLabel("Players")
    }
    private func row(_ player: RecordingPage.Player, scores: Bool) -> some View {
        HStack(spacing: 12) {
            HStack(spacing: 6) {
                RecordingName(name: player.name, plain: palette.text).fontWeight(.semibold)
                if player.madeRecording { Text("made this recording").foregroundStyle(palette.tertiary).fixedSize() }
            }
            .frame(maxWidth: .infinity, alignment: .leading)
            if scores {
                Text(player.score.map(String.init) ?? "–").monospacedDigit().frame(width: 70, alignment: .trailing)
                Text(player.deaths.map(String.init) ?? "–").monospacedDigit().foregroundStyle(palette.secondary).frame(width: 70, alignment: .trailing)
            }
        }
        .font(.system(size: 13)).foregroundStyle(palette.text)
        .recordingRow(selected: false, focused: false, height: 34)
        .accessibilityElement(children: .ignore)
        .accessibilityLabel(spoken(player, scores: scores))
        .accessibilityAddTraits(.isStaticText)
    }
    private func spoken(_ player: RecordingPage.Player, scores: Bool) -> String {
        var words = [RecordingText.plain(player.name)]
        if player.madeRecording { words.append("made this recording") }
        if scores, let score = player.score, let deaths = player.deaths { words += ["score \(score)", "\(deaths) death\(deaths == 1 ? "" : "s")"] }
        return words.joined(separator: ", ")
    }
}
