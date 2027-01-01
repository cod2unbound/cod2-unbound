import SwiftUI
import AppKit

/// A gesture belongs to the session and loadout shown when it began, even if a
/// focus-loss callback or slider debounce arrives after selection has changed.
struct ConfigControlContext: Equatable, Sendable {
    let studio: ConfigStudioModel
    let session: ConfigStudioSession
    let profileID: String
    @MainActor var isCurrent: Bool {
        studio.session === session && studio.current?.profile.id.caseInsensitiveCompare(profileID) == .orderedSame
    }
    static func == (left: Self, right: Self) -> Bool {
        left.studio === right.studio && left.session === right.session && left.profileID == right.profileID
    }
}

private struct ConfigControlContextKey: EnvironmentKey {
    static var defaultValue: ConfigControlContext? { nil }
}
extension EnvironmentValues {
    var configControlContext: ConfigControlContext? {
        get { self[ConfigControlContextKey.self] }
        set { self[ConfigControlContextKey.self] = newValue }
    }
}

/// A loadout's Settings tab: Guided and Expert share the eight purpose groups and the
/// same effective values. Every control saves one transaction when its gesture ends.
struct ConfigSettingsView: View {
    @ObservedObject var studio: ConfigStudioModel
    @ObservedObject var session: ConfigStudioSession
    var openSettings: () -> Void
    var toggleText: @MainActor () -> Void
    @Environment(\.palette) private var palette
    @FocusState private var searchFocused: Bool

    var body: some View {
        GeometryReader { proxy in
            // Below 480 points for the editor, a menu replaces the group rail.
            let compact = proxy.size.width - GroupRail.width - 22 < 480
            // Expert rows set their name above the controls when the 214-point name column, a slider
            // with its field and presets, and the row's three actions don't fit side by side.
            let stacked = proxy.size.width - (compact ? 0 : GroupRail.width + 22) < ExpertRow.sideBySideWidth
            VStack(alignment: .leading, spacing: StudioMetrics.sectionGap) {
                if studio.level == .expert { ExpertTools(studio: studio, searchFocused: $searchFocused, toggleText: toggleText) }
                HStack(alignment: .top, spacing: 22) {
                    if !compact {
                        GroupRail(studio: studio, expert: studio.level == .expert).frame(width: GroupRail.width)
                    }
                    Group {
                        if studio.level == .guided {
                            GuidedEditor(studio: studio, compact: compact)
                        } else if studio.textMode {
                            TextEditorPane(studio: studio)
                        } else {
                            ExpertEditor(studio: studio, compact: compact, stacked: stacked, openSettings: openSettings)
                        }
                    }
                    .frame(maxWidth: .infinity, maxHeight: .infinity, alignment: .topLeading)
                }
            }
        }
        .background {
            // Command-F: the page search lives in Expert. Edit › Find asks through `findRequest`.
            Button("") { studio.level = .expert; searchFocused = true }.keyboardShortcut("f", modifiers: .command).opacity(0).accessibilityHidden(true)
        }
        .onChange(of: studio.findRequest) { _, _ in studio.level = .expert; searchFocused = true }
    }
}

// MARK: - Group rail

private struct GroupRail: View {
    /// Wider than StudioMetrics' 160 points (and the boards' 186): SF Pro needs 200 points for
    /// “HUD & crosshair” with Expert's counts, and names never truncate.
    static let width: CGFloat = 200
    @ObservedObject var studio: ConfigStudioModel
    var expert: Bool
    @FocusState private var focused: Bool
    var body: some View {
        // A system selection list: native highlight (active and inactive), focus ring, arrow keys
        // and selected state. While Expert searches, no row is selected.
        List(selection: selection) {
            Section {
                ForEach(ConfigPurposeGroup.allCases, id: \.self) { group in
                    StudioRailRow(title: studio.catalogTitle(group), symbol: group.symbol, count: expert ? studio.specs(in: group).count : nil)
                        .tag(group)
                }
            }
            if expert {
                Section("Filters") {
                    ForEach(ConfigExpertFilter.allCases) { filter in
                        if #available(macOS 14.0, *) {
                            filterToggle(filter).selectionDisabled()
                        } else {
                            filterToggle(filter)
                        }
                    }
                }
            }
        }
        .listStyle(.sidebar)
        .scrollContentBackground(.hidden)
        // The list's own selection shows where the focus is; no ring around the whole rail.
        .focusable()
        .focused($focused)
        .focusEffectDisabled()
        .simultaneousGesture(TapGesture().onEnded { focused = true })
        .onMoveCommand { direction in
            guard direction == .up || direction == .down else { return }
            let groups = ConfigPurposeGroup.allCases
            guard let index = groups.firstIndex(of: studio.group) else { return }
            let next = min(groups.count - 1, max(0, index + (direction == .down ? 1 : -1)))
            selection.wrappedValue = groups[next]
        }
        .accessibilityLabel("Setting groups")
    }

    private var selection: Binding<ConfigPurposeGroup?> {
        Binding(get: {
            guard expert else { return studio.group }
            return studio.search.isEmpty && studio.filter == nil ? studio.group : nil
        }, set: { group in
            guard let group else { return }
            studio.group = group; studio.filter = nil
            studio.search = ""; studio.highlighted = nil
        })
    }

    private func filterToggle(_ filter: ConfigExpertFilter) -> some View {
        Toggle(isOn: Binding(get: { studio.filter == filter }, set: { enabled in
            studio.filter = enabled ? filter : nil
            studio.search = ""; studio.highlighted = nil
        })) {
            StudioRailRow(title: filter.title, symbol: filter == .changed ? "pencil" : "lock",
                          count: filter == .changed ? studio.changedCount : studio.lockedCount)
        }
        .toggleStyle(.checkbox)
        .accessibilityLabel(filter.title)
    }
}

private struct GroupMenu: View {
    @ObservedObject var studio: ConfigStudioModel
    var body: some View {
        Picker("Setting group", selection: Binding(get: { studio.group }, set: { studio.group = $0; studio.filter = nil; studio.search = "" })) {
            ForEach(ConfigPurposeGroup.allCases, id: \.self) { Label(studio.catalogTitle($0), systemImage: $0.symbol).tag($0) }
        }
        .pickerStyle(.menu).labelsHidden().fixedSize().capsuleControls()
    }
}

extension ConfigStudioModel {
    func catalogTitle(_ group: ConfigPurposeGroup) -> String { catalog?.groups.first { $0.id == group }?.title ?? group.rawValue }
}

// MARK: - Guided

private struct GuidedEditor: View {
    @ObservedObject var studio: ConfigStudioModel
    @Environment(\.undoManager) private var undo
    var compact: Bool
    @Environment(\.palette) private var palette

    var body: some View {
        let specs = studio.guidedSpecs(in: studio.group)
        ScrollView {
            VStack(alignment: .leading, spacing: StudioMetrics.sectionGap) {
                HStack(alignment: .bottom, spacing: 16) {
                    VStack(alignment: .leading, spacing: 4) {
                        if compact { GroupMenu(studio: studio).padding(.bottom, 4) }
                        Text(studio.catalogTitle(studio.group)).font(StudioTypography.groupTitle).foregroundStyle(palette.heading).accessibilityAddTraits(.isHeader)
                        Text(studio.group.blurb).font(.system(size: 13)).foregroundStyle(palette.secondary).fixedSize(horizontal: false, vertical: true)
                    }
                    Spacer(minLength: 8)
                    Button { studio.level = .expert; studio.filter = nil; studio.search = "" } label: {
                        HStack(spacing: 6) {
                            Text("Show All \(studio.specs(in: studio.group).count) in Expert")
                            Image(systemName: "chevron.right").font(.system(size: 11, weight: .semibold)).accessibilityHidden(true)
                        }
                    }
                    .quietAction().fixedSize()
                    .accessibilityLabel("Show all \(studio.specs(in: studio.group).count) \(studio.catalogTitle(studio.group)) settings in Expert")
                }
                .padding(.horizontal, 4)
                SettingsGroup {
                    if studio.group == .gfx {
                        let effects = studio.pictureEffects
                        SettingsRow("Picture effects", detail: effects.detail) {
                            SwitchToggle("Picture effects", isOn: Binding(get: { effects.on }, set: {
                                studio.setPictureEffects($0, undo: undo)
                            })).disabled(effects.locked)
                        }
                    }
                    ForEach(specs) { spec in
                        GuidedRow(studio: studio, checkup: studio.checkup, spec: spec)
                        if spec.name.lowercased() == "sensitivity" { DPIRow(studio: studio) }
                    }
                }
                .disabled(studio.isReadOnly)
                Text("Changes save to this loadout as you make them. Undo anytime from History.")
                    .font(StudioTypography.help).foregroundStyle(palette.tertiary).padding(.horizontal, 6)
            }
            .padding(.trailing, 4).padding(.bottom, 8)
        }
        .scrollIndicators(.automatic)
    }
}

private struct GuidedRow: View {
    @ObservedObject var studio: ConfigStudioModel
    @ObservedObject var checkup: ConfigCheckupModel
    var spec: ConfigSettingSpec
    @Environment(\.undoManager) private var undo
    @Environment(\.palette) private var palette

    var body: some View {
        let state = studio.state(spec)
        // A yes/no is a switch: the signed scale reads as “Invert up and down” here, as on the board.
        let inverts = spec.name.lowercased() == "m_pitch"
        VStack(spacing: 0) {
            SettingsRow(inverts ? "Invert up and down" : spec.title, detail: inverts ? "Moving the mouse forward looks down." : spec.setting.summary) {
                if spec.name.lowercased() == "com_maxfps" {
                    FrameCapSegments(studio: studio, spec: spec, state: state, theirs: nil)
                } else {
                    GuidedControl(studio: studio, spec: spec, state: state)
                }
            }
            .accessibilityHint(spec.setting.summary)
            if let tip = checkup.tip(spec) { RuleTip(studio: studio, checkup: checkup, spec: spec, text: tip.text, fix: tip.fix) }
        }
    }
}

/// A rule this setting breaks under the chosen rules, with A1's fix when it has one.
private struct RuleTip: View {
    @ObservedObject var studio: ConfigStudioModel
    @ObservedObject var checkup: ConfigCheckupModel
    var spec: ConfigSettingSpec
    var text: String
    var fix: ConfigCheckupSuggestion?
    @Environment(\.undoManager) private var undo
    @Environment(\.palette) private var palette
    var body: some View {
        Banner(.tip, symbol: "lightbulb", message: "\(checkup.selectionTitle): \(text)") {
            if let fix, let change = fix.changes.first(where: { $0.setting.caseInsensitiveCompare(spec.name) == .orderedSame }) {
                Button("Use \(ConfigValues.display(spec, change.newValue))") { checkup.apply(fix.id, undo: undo) }
                    .glassAction().controlSize(.large).fixedSize().disabled(studio.isReadOnly)
                    .help(fix.title)
            }
        }
        .padding(.horizontal, SettingsMetrics.radius).padding(.bottom, 14)
    }
}

/// Plain controls: switches, menus, sliders with a readout, or a field when the range is too wide to slide.
private struct GuidedControl: View {
    @ObservedObject var studio: ConfigStudioModel
    var spec: ConfigSettingSpec
    var state: ConfigSettingState
    @Environment(\.undoManager) private var undo
    @Environment(\.palette) private var palette

    var body: some View {
        switch spec.type {
        case .bool:
            if spec.labelsCoverRange {
                LabelChoice(spec: spec, state: state) { studio.set(spec, to: $0, undo: undo) }
            } else {
                SwitchToggle(spec.title, isOn: Binding(get: { state.flag }, set: { studio.set(spec, to: $0 ? "1" : "0", undo: undo) }))
            }
        case .enumeration:
            ChoiceMenu(spec: spec, state: state) { studio.set(spec, to: $0, undo: undo) }
        case .string:
            if spec.name.lowercased() == "name" {
                HStack(spacing: 12) {
                    if let value = state.value, !value.isEmpty { QuakeName(name: value).font(.system(size: 13, weight: .semibold)).lineLimit(1) }
                    CommitField(value: state.value ?? "", label: spec.title, width: 200) { studio.set(spec, to: $0, undo: undo) }
                }
            } else {
                CommitField(value: state.value ?? "", label: spec.title, width: 200, secure: spec.isSecret) { studio.set(spec, to: $0, undo: undo) }
            }
        case .int, .float:
            if spec.name.lowercased() == "m_pitch" {
                // A signed scale: the direction flips and the magnitude is kept. Yes/no, so a switch.
                SwitchToggle("Invert up and down", isOn: Binding(get: { (state.number ?? 0.022) < 0 }, set: { inverted in
                    let magnitude = abs(state.number ?? 0.022)
                    studio.set(spec, to: ConfigValues.format(inverted ? -magnitude : magnitude), undo: undo)
                }))
            } else if spec.name.lowercased() == "r_anisotropy", let minimum = spec.minimum, let maximum = spec.maximum {
                let levels = stride(from: 0, through: 6, by: 1).map { pow(2.0, Double($0)) }.filter { $0 >= minimum && $0 <= maximum }
                let shown = levels + ((state.number).map { levels.contains($0) ? [] : [$0] } ?? [])
                let selection = Binding(get: { state.number ?? minimum }, set: { studio.set(spec, to: ConfigValues.format($0, integer: true), undo: undo) })
                let options = shown.map { (value: $0, title: "\(ConfigValues.format($0, integer: true))×") }
                // Two to four short options are a segmented control; more are a pop-up.
                if options.count <= 4 { ScopeSwitch(spec.title, selection: selection, options: options) }
                else { PopUpButton(spec.title, selection: selection, options: options) }
            } else if spec.labelsCoverRange {
                LabelChoice(spec: spec, state: state) { studio.set(spec, to: $0, undo: undo) }
            } else if let range = spec.slideRange {
                HStack(spacing: 12) {
                    if spec.practicalRange != nil {
                        // The slider covers the catalog's practical range; the field takes any value the game accepts.
                        CommitSlider(value: state.number ?? range.lowerBound, range: range, step: spec.step, label: spec.title, readout: nil) {
                            studio.set(spec, to: ConfigValues.text(number: $0, spec: spec), undo: undo)
                        }
                        .frame(width: 240)
                        NumberEntry(spec: spec, state: state, showUnit: true) { studio.set(spec, to: $0, undo: undo) }
                    } else {
                        CommitSlider(value: state.number ?? range.lowerBound, range: range, step: spec.step, label: spec.title,
                                     readout: { ConfigValues.display(spec, ConfigValues.format($0, integer: spec.type == .int)) }) {
                            studio.set(spec, to: ConfigValues.text(number: $0, spec: spec), undo: undo)
                        }
                        .frame(width: 330)
                    }
                    if !spec.valueLabels.isEmpty { LabelPresets(spec: spec) { studio.set(spec, to: $0, undo: undo) } }
                }
                .practicalRangeHint(spec)
            } else {
                HStack(spacing: 10) {
                    NumberEntry(spec: spec, state: state) { studio.set(spec, to: $0, undo: undo) }
                    if !spec.valueLabels.isEmpty { LabelPresets(spec: spec) { studio.set(spec, to: $0, undo: undo) } }
                }
            }
        case .vec2, .vec3, .vec4, .color:
            VectorEntry(spec: spec, state: state) { studio.set(spec, to: $0, undo: undo) }
        }
    }
}

private extension View {
    /// The practical range as a tooltip and a VoiceOver hint, when the catalog gives one.
    @ViewBuilder func practicalRangeHint(_ spec: ConfigSettingSpec) -> some View {
        if let text = PracticalRangeHint.text(spec) { help(text).accessibilityHint(text) } else { self }
    }
}

enum PracticalRangeHint {
    /// “Slider range 0.01–30. You can type any value from 0.01 to 100.” The range is catalog
    /// metadata, not a measurement of what players use, so it is named for what it does.
    static func text(_ spec: ConfigSettingSpec) -> String? {
        guard let range = spec.practicalRange else { return nil }
        var text = "Slider range \(ConfigValues.format(range.lowerBound))–\(ConfigValues.format(range.upperBound))."
        if let minimum = spec.minimum, let maximum = spec.maximum {
            text += " You can type any value from \(ConfigValues.format(minimum)) to \(ConfigValues.format(maximum))."
        }
        return text
    }
}

/// Mouse DPI is loadout metadata, not a game setting: it only turns mouse speed into distance.
private struct DPIRow: View {
    @ObservedObject var studio: ConfigStudioModel
    @Environment(\.undoManager) private var undo
    @Environment(\.palette) private var palette
    var body: some View {
        let dpi = studio.metadata?.dpi
        let speed = studio.spec(named: "sensitivity").flatMap { studio.state($0).number }
        let yaw = studio.spec(named: "m_yaw").flatMap { studio.state($0).number } ?? 0.022
        let distance = dpi.flatMap { dpi in speed.flatMap { MouseMath.centimetresPer360(dpi: dpi, sensitivity: $0, yaw: yaw) } }
        SettingsRow("Your mouse’s DPI", detail: "From your mouse’s own settings. CoD2 Unbound uses it only to work out how far you turn; the game never reads it.") {
            HStack(spacing: 12) {
                CommitField(value: dpi.map { ConfigValues.format($0) } ?? "", label: "Mouse DPI", width: 80, prompt: "DPI", validate: { text in
                    let trimmed = text.trimmingCharacters(in: .whitespaces)
                    if trimmed.isEmpty { return "" }
                    guard let value = ConfigValues.number(trimmed), value > 0, value <= 100_000 else { return nil }
                    return ConfigValues.format(value)
                }) { studio.setDPI($0.isEmpty ? nil : ConfigValues.number($0), undo: undo) }
                // A value in a row: SF with tabular figures, as the readout beside a slider.
                Text("\(MouseMath.label(distance)) cm per full turn").font(.system(size: 13, weight: .semibold)).monospacedDigit()
                    .foregroundStyle(palette.text).lineLimit(1)
                .frame(minWidth: 136, alignment: .trailing)
                .accessibilityElement(children: .ignore)
                .accessibilityLabel(distance == nil ? "Enter your mouse’s DPI to see how far you turn" : "\(MouseMath.label(distance)) centimetres per full turn")
                .accessibilityAddTraits(.isStaticText)
            }
        }
    }
}

// MARK: - Expert

private struct ExpertTools: View {
    @ObservedObject var studio: ConfigStudioModel
    var searchFocused: FocusState<Bool>.Binding
    var toggleText: @MainActor () -> Void
    @Environment(\.palette) private var palette

    var body: some View {
        // One row when it fits; otherwise the tools wrap into a second row, and at the narrowest
        // the rules get a row of their own above search and Edit as Text, never squeezing labels.
        // The board's order: the rules and how this loadout reads, then Compare with, then the text editor.
        ViewThatFits(in: .horizontal) {
            HStack(spacing: 8) { ExpertRulesStatus(checkup: studio.checkup); divider; compare; Spacer(minLength: 8); search; textToggle }
            VStack(alignment: .leading, spacing: 10) {
                HStack(spacing: 8) { ExpertRulesStatus(checkup: studio.checkup); divider; compare }
                HStack(spacing: 8) { search; Spacer(minLength: 0); textToggle }
            }
            VStack(alignment: .leading, spacing: 10) {
                ExpertRulesStatus(checkup: studio.checkup)
                compare
                HStack(spacing: 8) { search; textToggle }
            }
        }
        .padding(.horizontal, 6)
    }

    private var divider: some View {
        Rectangle().fill(palette.separator).frame(width: 1, height: 20).padding(.horizontal, 8).accessibilityHidden(true)
    }

    private var compare: some View {
        HStack(spacing: 10) {
            HStack(spacing: 8) {
                Text("Compare with").font(.system(size: 13, weight: .semibold)).foregroundStyle(palette.secondary).fixedSize()
                // A player from Discover appears here only while it's the comparison.
                Picker("Compare with", selection: Binding(get: {
                    studio.player.map { CompareChoice.player($0.entryID) } ?? studio.compareID.map(CompareChoice.loadout) ?? .nobody
                }, set: { choice in
                    switch choice {
                    case .nobody: studio.stopComparing()
                    case .loadout(let id): studio.compareID = id
                    case .player: break
                    }
                })) {
                    Text("Nobody").tag(CompareChoice.nobody)
                    if let player = studio.player { Text(player.name).tag(CompareChoice.player(player.entryID)) }
                    ForEach(studio.profiles.filter { $0.id != studio.current?.profile.id }) { Text($0.displayName).tag(CompareChoice.loadout($0.id)) }
                }
                .pickerStyle(.menu).labelsHidden().fixedSize().capsuleControls().controlSize(.large)
            }
            if let name = studio.comparisonName {
                VStack(alignment: .leading, spacing: 1) {
                    Label("\(name)’s value", systemImage: "diamond.fill").font(.system(size: 12)).foregroundStyle(palette.compare).fixedSize()
                    if let provenance = studio.comparisonProvenance {
                        Text(provenance).font(.system(size: 11)).foregroundStyle(palette.secondary).fixedSize()
                    }
                }
                .accessibilityElement(children: .ignore)
                .accessibilityLabel("Compare markers show \(name)’s values" + (studio.comparisonProvenance.map { ". \($0)" } ?? ""))
                .accessibilityAddTraits(.isStaticText)
            }
        }
    }

    private var search: some View {
        SearchPill("Find a setting", text: $studio.search, focus: searchFocused, width: 210)
            .help("Find a setting by name, description or console name (⌘F)")
    }

    private var textToggle: some View {
        Button(action: toggleText) {
            if studio.textMode { Label("Show Controls", systemImage: "slider.horizontal.3") }
            else { Label("Edit as Text", systemImage: "text.alignleft") }
        }
        // As tall as the search pill beside it.
        .glassAction().actionControlSize().fixedSize()
        .help(studio.textMode ? "Back to the controls" : "Edit this loadout’s config as text")
    }
}

private struct ExpertRulesStatus: View {
    @ObservedObject var checkup: ConfigCheckupModel
    var body: some View {
        HStack(spacing: 10) {
            RulesMenu(checkup: checkup)
            if !checkup.rulesetIDs.isEmpty {
                let count = checkup.violations.count
                StudioStatusLabel(title: count == 0 ? "Follows these rules" : count == 1 ? "1 setting breaks them" : "\(count) settings break them",
                                  tone: count == 0 ? .positive : .negative)
                    .fixedSize()
            }
        }
    }
}

private struct ExpertEditor: View {
    @ObservedObject var studio: ConfigStudioModel
    var compact: Bool
    var stacked: Bool
    var openSettings: () -> Void
    @Environment(\.palette) private var palette

    var body: some View {
        let sections = studio.expertSections()
        ScrollViewReader { reader in
            ScrollView {
                LazyVStack(alignment: .leading, spacing: 0, pinnedViews: []) {
                    if compact { GroupMenu(studio: studio).padding(.bottom, 10) }
                    // One group: its title and blurb, as in Guided. Several (a search or a filter): a section title over each.
                    let single = sections.count == 1 && studio.filter == nil && studio.search.isEmpty
                    ForEach(sections) { section in
                        let changed = section.specs.filter { studio.state($0).changed && !$0.launcherOwned }.count
                        let count = (section.specs.count == 1 ? "1 setting" : "\(section.specs.count) settings") + (changed > 0 ? " · \(changed) changed" : "")
                        if single {
                            HStack(alignment: .bottom, spacing: 16) {
                                VStack(alignment: .leading, spacing: 4) {
                                    Text(studio.catalogTitle(section.group)).font(StudioTypography.groupTitle).foregroundStyle(palette.heading).accessibilityAddTraits(.isHeader)
                                    Text(section.group.blurb).font(.system(size: 13)).foregroundStyle(palette.secondary).fixedSize(horizontal: false, vertical: true)
                                }
                                Spacer(minLength: 8)
                                Text(count).font(StudioTypography.help).monospacedDigit().foregroundStyle(palette.tertiary).lineLimit(1).fixedSize()
                            }
                            .padding(.horizontal, 6).padding(.bottom, 12)
                        } else {
                            HStack(alignment: .firstTextBaseline) {
                                Text(studio.catalogTitle(section.group)).font(.system(size: 13, weight: .semibold)).foregroundStyle(palette.secondary).accessibilityAddTraits(.isHeader)
                                Spacer()
                                Text(count).font(StudioTypography.help).monospacedDigit().foregroundStyle(palette.tertiary)
                            }
                            .padding(.horizontal, 6).padding(.top, 12).padding(.bottom, 8)
                        }
                        ForEach(Array(section.specs.enumerated()), id: \.element.id) { index, spec in
                            ExpertRow(studio: studio, checkup: studio.checkup, spec: spec, stacked: stacked, openSettings: openSettings)
                                .panelSegment(first: index == 0, last: index == section.specs.count - 1, highlighted: studio.highlighted == spec.name,
                                              bad: studio.checkup.evaluation(spec)?.status == .violation)
                                .id(spec.name)
                        }
                        if studio.filter == nil && studio.search.isEmpty, studio.protectedCount(in: section.group) > 0 {
                            Text("\(studio.protectedCount(in: section.group)) more \(studio.catalogTitle(section.group)) settings are protected or read-only in the game, so they aren’t changed here.")
                                .font(StudioTypography.help).foregroundStyle(palette.tertiary).padding(.horizontal, 6).padding(.top, 8)
                        }
                    }
                    if sections.isEmpty {
                        StudioEmptyState(title: studio.search.isEmpty ? "ALL CLEAR" : "NO MATCH", message: emptyMessage).frame(maxWidth: .infinity)
                    }
                }
                .padding(.trailing, 4).padding(.bottom, 8)
                .disabled(studio.isReadOnly)
            }
            .scrollIndicators(.automatic)
            .onAppear { scroll(reader) }
            .onChange(of: studio.highlighted) { _, _ in scroll(reader) }
        }
    }
    private var emptyMessage: String {
        if !studio.search.isEmpty { return "No setting matches. Try a word like “jump”, “turn” or “sound”." }
        return studio.filter == .locked ? "Nothing is locked. Lock a setting to keep imports and Check-up away from it." : "Everything here matches the game’s defaults."
    }
    private func scroll(_ reader: ScrollViewProxy) {
        guard let name = studio.highlighted else { return }
        DispatchQueue.main.async { reader.scrollTo(name, anchor: .center) }
    }
}

private struct ExpertRow: View {
    /// The editor width below which a row's name sits above its controls: the name
    /// and console name, a slider with its field and presets, the three actions and the row's insets.
    static let sideBySideWidth: CGFloat = 640
    @ObservedObject var studio: ConfigStudioModel
    @ObservedObject var checkup: ConfigCheckupModel
    var spec: ConfigSettingSpec
    var stacked = false
    var openSettings: () -> Void
    @Environment(\.undoManager) private var undo
    @Environment(\.palette) private var palette
    @State private var editingNote = false

    var body: some View {
        let state = studio.state(spec)
        let theirs = studio.theirs(spec)
        VStack(alignment: .leading, spacing: 6) {
            // One row per setting: its name and console name, the control on the right, then the row's actions.
            if stacked {
                VStack(alignment: .leading, spacing: 8) {
                    name(state)
                    HStack(alignment: .center, spacing: 14) {
                        control(state, theirs).frame(maxWidth: .infinity, alignment: .trailing)
                        actions(state)
                    }
                }
            } else {
                HStack(alignment: .center, spacing: 14) {
                    name(state).frame(maxWidth: .infinity, alignment: .leading)
                    control(state, theirs).fixedSize(horizontal: true, vertical: false)
                    actions(state)
                }
                .frame(minHeight: 34)
            }
            let evaluation = checkup.evaluation(spec)
            let issue = evaluation.flatMap { $0.status == .violation || $0.status == .conflict ? $0 : nil }
            // A loadout made on a larger display: the game takes the nearest size this one offers.
            let unavailable = spec.name.lowercased() == "r_mode" ? studio.unavailableResolution(state.value) : nil
            if theirs != nil || state.note != nil || spec.launcherOwned || issue != nil || unavailable != nil {
                HStack(spacing: 10) {
                    if let issue { StudioStatusLabel(title: issue.reason, tone: issue.status.tone) }
                    if let unavailable {
                        Text("This display can’t show \(SettingsText.resolution(unavailable.asked)). The game will use \(SettingsText.resolution(unavailable.used)).")
                            .font(StudioTypography.help).foregroundStyle(palette.secondary).fixedSize(horizontal: false, vertical: true)
                    }
                    if let theirs, let source = studio.comparisonName {
                        let value = studio.comparisonDisplay(spec, theirs: theirs)
                        StudioCompareValue(value: value, source: source).fixedSize()
                        // The same rule guards the action: locks, the game running, the launcher and server-owned settings.
                        let blocked = studio.takeTheirsBlock(spec)
                        Button("Take Theirs") { studio.takeTheirs(spec, undo: undo) }.glassAction().controlSize(.large).fixedSize()
                            .disabled(blocked != nil)
                            .accessibilityLabel("Take \(source)’s \(spec.title), \(value)")
                            .accessibilityHint(blocked ?? "")
                        if let blocked {
                            Text(blocked).font(StudioTypography.help).foregroundStyle(palette.secondary).fixedSize(horizontal: false, vertical: true)
                        }
                    }
                    // With a comparison, Take Theirs already gives this reason.
                    if spec.launcherOwned && (theirs == nil || studio.comparisonName == nil) {
                        Text("CoD2 Unbound sets this from Settings each time the game starts.").font(StudioTypography.help).foregroundStyle(palette.secondary)
                    }
                    if let note = state.note {
                        Text("Note: \(note)").font(StudioTypography.help).italic().foregroundStyle(palette.secondary).fixedSize(horizontal: false, vertical: true)
                    }
                }
                .fixedSize(horizontal: false, vertical: true)
            }
        }
        .padding(.vertical, 9).padding(.leading, 20).padding(.trailing, 16)
        .frame(minHeight: 52)
        .accessibilityElement(children: .contain)
        .accessibilityLabel(spec.title)
        .accessibilityHint("Console name \(spec.name). \(spec.setting.summary)")
    }

    private func name(_ state: ConfigSettingState) -> some View {
        VStack(alignment: .leading, spacing: 3) {
            HStack(spacing: 8) {
                Text(spec.title).font(.system(size: 14)).foregroundStyle(palette.text)
                    .lineLimit(2).fixedSize(horizontal: false, vertical: true)
                if state.changed && !spec.launcherOwned { Circle().fill(palette.accent).frame(width: 6, height: 6).accessibilityLabel("Changed from default").accessibilityAddTraits(.isStaticText) }
                if state.locked { Image(systemName: "lock.fill").font(.system(size: 11)).foregroundStyle(palette.accent).accessibilityLabel("Locked") }
            }
            Text(spec.name).font(.typewriter(12)).foregroundStyle(palette.tertiary).lineLimit(1).textSelection(.enabled)
            if let badge = checkup.badge(spec) {
                Badge(badge.text, tone: badge.tone == .negative ? .negative : badge.tone == .caution ? .accent : .neutral)
                    .accessibilityLabel("Rules: \(badge.text)")
            }
            if spec.setting.variant(for: studio.mode)?.serverControlled == true {
                Badge("Servers can set this")
            }
        }
    }

    @ViewBuilder private func control(_ state: ConfigSettingState, _ theirs: ConfigSettingState?) -> some View {
        if spec.launcherOwned {
            HStack(spacing: 10) {
                Text(state.display).font(.system(size: 13, weight: .semibold)).foregroundStyle(palette.text)
                Button("Change in Settings", action: openSettings).quietAction().fixedSize()
            }
        } else {
            ExpertControl(studio: studio, spec: spec, state: state, theirs: theirs)
        }
    }

    private func actions(_ state: ConfigSettingState) -> some View {
        HStack(spacing: 0) {
            IconAction(symbol: "arrow.uturn.backward", label: "Reset \(spec.title) to default, \(ConfigValues.display(spec, spec.defaultText))") {
                studio.reset(spec, undo: undo)
            }
            .disabled(!state.changed || spec.launcherOwned || spec.defaultText == nil)
            IconAction(symbol: state.locked ? "lock.fill" : "lock.open", label: state.locked ? "Unlock \(spec.title)" : "Lock \(spec.title)", on: state.locked) {
                studio.setLock(spec, !state.locked, undo: undo)
            }
            .disabled(spec.launcherOwned)
            IconAction(symbol: state.note == nil ? "square.and.pencil" : "note.text", label: state.note == nil ? "Add a note to \(spec.title)" : "Edit the note on \(spec.title)", on: state.note != nil) {
                editingNote = true
            }
            .popover(isPresented: $editingNote, arrowEdge: .bottom) { NoteEditor(studio: studio, spec: spec, note: state.note ?? "").studioPopover() }
        }
    }
}

/// Typed Expert controls: switch + word, segmented frame cap (Guided uses it too), slider + field + unit, menus and fields.
private struct ExpertControl: View {
    @ObservedObject var studio: ConfigStudioModel
    var spec: ConfigSettingSpec
    var state: ConfigSettingState
    var theirs: ConfigSettingState?
    @Environment(\.undoManager) private var undo
    @Environment(\.palette) private var palette

    var body: some View {
        switch spec.type {
        case .bool:
            if spec.labelsCoverRange {
                LabelChoice(spec: spec, state: state) { studio.set(spec, to: $0, undo: undo) }
            } else {
                // A yes/no is a switch alone, never with “On” or “Off” written beside it.
                SwitchToggle(spec.title, isOn: Binding(get: { state.flag }, set: { studio.set(spec, to: $0 ? "1" : "0", undo: undo) }))
            }
        case .enumeration:
            ChoiceMenu(spec: spec, state: state) { studio.set(spec, to: $0, undo: undo) }
        case .string:
            CommitField(value: state.value ?? "", label: spec.title, width: 220, secure: spec.isSecret) { studio.set(spec, to: $0, undo: undo) }
        case .vec2, .vec3, .vec4, .color:
            VectorEntry(spec: spec, state: state) { studio.set(spec, to: $0, undo: undo) }
        case .int, .float:
            if spec.name.lowercased() == "com_maxfps" {
                FrameCapSegments(studio: studio, spec: spec, state: state, theirs: theirs)
            } else if spec.labelsCoverRange {
                LabelChoice(spec: spec, state: state) { studio.set(spec, to: $0, undo: undo) }
            } else if let range = spec.slideRange {
                HStack(spacing: 8) {
                    CommitSlider(value: state.number ?? range.lowerBound, range: range, step: spec.step, label: spec.title, readout: nil,
                                 marker: theirs?.number) { studio.set(spec, to: ConfigValues.text(number: $0, spec: spec), undo: undo) }
                        .frame(width: 150)
                    NumberEntry(spec: spec, state: state, showUnit: true) { studio.set(spec, to: $0, undo: undo) }
                    if !spec.valueLabels.isEmpty { LabelPresets(spec: spec) { studio.set(spec, to: $0, undo: undo) } }
                }
                .practicalRangeHint(spec)
            } else {
                HStack(spacing: 8) {
                    NumberEntry(spec: spec, state: state, showUnit: true) { studio.set(spec, to: $0, undo: undo) }
                    if !spec.valueLabels.isEmpty { LabelPresets(spec: spec) { studio.set(spec, to: $0, undo: undo) } }
                }
            }
        }
    }
}

private struct FrameCapSegments: View {
    @ObservedObject var studio: ConfigStudioModel
    var spec: ConfigSettingSpec
    var state: ConfigSettingState
    var theirs: ConfigSettingState?
    @Environment(\.undoManager) private var undo
    @State private var custom = false
    var body: some View {
        let value = state.number.flatMap { Int(exactly: $0) }
        let presets = FrameCap.presets.prefix(3).map(\.value)
        let isCustom = custom || (value.map { !presets.contains($0) } ?? true)
        HStack(spacing: 10) {
            Picker(spec.title, selection: Binding(get: { isCustom ? -1 : value ?? -1 }, set: { choice in
                if choice < 0 { custom = true } else { custom = false; studio.set(spec, to: String(choice), undo: undo) }
            })) {
                ForEach(presets, id: \.self) { Text("\($0)").tag($0) }
                Text("Custom").tag(-1)
            }
            .segmentedChoice()
            if isCustom { NumberEntry(spec: spec, state: state, showUnit: true) { studio.set(spec, to: $0, undo: undo) } }
        }
    }
}

private struct IconAction: View {
    var symbol: String
    var label: String
    var on = false
    var action: () -> Void
    @Environment(\.palette) private var palette
    @Environment(\.isEnabled) private var enabled
    var body: some View {
        Button(action: action) {
            Image(systemName: symbol).font(.system(size: 14, weight: .medium))
                .foregroundStyle(on ? palette.accent : palette.tertiary)
                .frame(width: StudioMetrics.minimumHitTarget, height: StudioMetrics.minimumHitTarget)
                .contentShape(Circle())
        }
        .buttonStyle(.plain)
        .opacity(enabled ? 1 : 0.3)
        .help(label)
        .accessibilityLabel(label)
    }
}

private struct NoteEditor: View {
    @ObservedObject var studio: ConfigStudioModel
    var spec: ConfigSettingSpec
    @State var note: String
    @Environment(\.dismiss) private var dismiss
    @Environment(\.undoManager) private var undo
    @Environment(\.palette) private var palette
    var body: some View {
        VStack(alignment: .leading, spacing: 10) {
            Text("Note on \(spec.title)").font(.system(size: 13, weight: .semibold)).foregroundStyle(palette.heading)
            TextField("Why it’s set this way", text: $note, axis: .vertical).lineLimit(2...5).textFieldStyle(.roundedBorder).frame(width: 280)
            HStack {
                if studio.state(spec).note != nil {
                    Button("Remove Note") { studio.setNote(spec, "", undo: undo); dismiss() }.glassAction().controlSize(.large)
                }
                Spacer()
                Button("Save Note") { studio.setNote(spec, note, undo: undo); dismiss() }.prominentAction().controlSize(.large).keyboardShortcut(.defaultAction)
            }
        }
        .padding(16)
        .disabled(studio.isReadOnly)
    }
}

// MARK: - Shared controls

private enum CompareChoice: Hashable { case nobody, loadout(String), player(String) }

/// A setting whose every value has a name in the game's own menus: choose by name.
private struct LabelChoice: View {
    var spec: ConfigSettingSpec
    var state: ConfigSettingState
    var commit: (String) -> Void
    var body: some View {
        let current = state.value.flatMap { value in spec.valueLabels.first { ConfigValues.same(spec, $0.text, value) }?.text }
        let selection = Binding(get: { current ?? "" }, set: { if !$0.isEmpty { commit($0) } })
        // A value outside the named ones (set by hand) still shows as itself.
        let options = spec.valueLabels.map { (value: $0.text, title: $0.title) } + (current == nil ? [(value: "", title: state.value ?? "Not set")] : [])
        // Two to four short options are a segmented control; more, or long labels, are a pop-up.
        if spec.valueLabels.count <= 4 && spec.valueLabels.allSatisfy({ $0.title.count <= 14 }) {
            ScopeSwitch(spec.title, selection: selection, options: options)
        } else {
            PopUpButton(spec.title, selection: selection, options: options)
        }
    }
}

/// Named values from the game's menus, as quick choices beside a number.
private struct LabelPresets: View {
    var spec: ConfigSettingSpec
    var commit: (String) -> Void
    private var presetsIcon: NSImage {
        let name = "Presets for \(spec.title)"
        let image = NSImage(systemSymbolName: "slider.horizontal.3", accessibilityDescription: name) ?? NSImage()
        image.accessibilityDescription = name
        return image
    }
    var body: some View {
        Menu {
            ForEach(spec.valueLabels, id: \.text) { label in
                Button(ConfigValues.display(spec, label.text)) { commit(label.text) }
            }
        } label: {
            Label {
                Text("Presets").accessibilityLabel("Presets for \(spec.title)")
            } icon: {
                Image(nsImage: presetsIcon)
            }
        }
        .menuStyle(.borderlessButton).fixedSize()
        .accessibilityLabel("Presets for \(spec.title)")
        .help("Values the game’s own menus name")
    }
}

private struct ChoiceMenu: View {
    var spec: ConfigSettingSpec
    var state: ConfigSettingState
    var commit: (String) -> Void
    @Environment(\.configControlContext) private var context
    /// A value that isn't one of the choices, or none. A loadout gets its resolution at its first game.
    private var unlisted: String {
        guard spec.name.lowercased() == "r_mode" else { return state.value ?? "Not set" }
        if let value = state.value { return SettingsText.resolution(value) }
        return context?.studio.firstRunResolution.map { SettingsText.resolution($0) + " · set at the first game" } ?? "Set at the first game"
    }
    var body: some View {
        let index = state.value.flatMap { ConfigValues.enumIndex($0, choices: spec.choices) }
        let options = spec.choices.enumerated().map { (value: $0.offset, title: spec.title(forChoice: $0.element)) } + (index == nil ? [(value: -1, title: unlisted)] : [])
        PopUpButton(spec.title, selection: Binding(get: { index ?? -1 }, set: { if spec.choices.indices.contains($0) { commit(spec.choices[$0]) } }), options: options)
    }
}

private struct NumberEntry: View {
    var spec: ConfigSettingSpec
    var state: ConfigSettingState
    var showUnit = false
    var commit: (String) -> Void
    @Environment(\.palette) private var palette
    var body: some View {
        HStack(spacing: 8) {
            CommitField(value: state.value ?? "", label: spec.title, width: 72, alignment: .trailing,
                        validate: { ConfigValues.number($0, type: spec.type).map { ConfigValues.text(number: $0, spec: spec) } }, commit: commit)
            if showUnit {
                // The unit column keeps its width so fields line up down the group.
                Text(spec.unit ?? "").font(StudioTypography.help).foregroundStyle(palette.tertiary).lineLimit(1).fixedSize()
                    .frame(minWidth: 56, alignment: .leading).accessibilityHidden(true)
            }
        }
    }
}

private struct VectorEntry: View {
    var spec: ConfigSettingSpec
    var state: ConfigSettingState
    var commit: (String) -> Void
    var body: some View {
        CommitField(value: state.value ?? "", label: spec.title, width: 160, validate: { text in
            let values = text.split(separator: " ").map { ConfigValues.number(String($0)) }
            guard values.count == spec.vectorCount, values.allSatisfy({ $0 != nil }) else { return nil }
            return values.map { ConfigValues.format($0!) }.joined(separator: " ")
        }, commit: commit)
        .help("\(spec.vectorCount ?? 0) numbers separated by spaces")
    }
}

/// A field that saves on Return or when focus leaves; Escape restores the saved value.
/// `validate` returns the normalized text, or nil to refuse it. Only typing during a focus saves, and
/// only to the context that focus began in: Escape, a new loadout or session, or the saved value
/// changing while unfocused cancels the edit before the draft resets or focus leaves.
struct CommitField: View {
    private struct Edit {
        let origin: ConfigControlContext?
        var pending = false
    }
    /// The saved value and its context, observed together so one callback sees both new halves.
    private struct Source: Equatable {
        let value: String
        let context: ConfigControlContext?
    }
    var value: String
    var label: String
    var width: CGFloat?
    var secure = false
    var plain = false
    var alignment: TextAlignment = .leading
    var prompt: String? = nil
    var validate: (String) -> String? = { $0 }
    var commit: (String) -> Void
    @State private var draft = ""
    @State private var invalid = false
    /// The focus that owns the draft; nil once Escape, a new context or blur ends it.
    @State private var edit: Edit?
    /// The last value and context the draft was synchronized with.
    @State private var source: Source?
    @FocusState private var focused: Bool
    @Environment(\.palette) private var palette
    @Environment(\.configControlContext) private var controlContext

    var body: some View {
        field
            .multilineTextAlignment(alignment)
            .focused($focused)
            .onSubmit(apply)
            .onExitCommand { edit = nil; draft = value; invalid = false; focused = false }
            .onChange(of: focused) { _, gained in
                if gained { edit = Edit(origin: controlContext, pending: invalid) } else { apply(); edit = nil }
            }
            .onChange(of: Source(value: value, context: controlContext)) { _, value in sync(value) }
            .onAppear { draft = value; source = Source(value: value, context: controlContext) }
            .accessibilityLabel(label)
            .accessibilityValue(secure ? "" : draft)
    }
    /// Only the user's typing changes the draft through this binding, so only it makes the edit pending.
    private var text: Binding<String> {
        Binding(get: { draft }, set: { newValue in
            guard newValue != draft else { return }
            draft = newValue
            edit?.pending = true
        })
    }
    @ViewBuilder private var field: some View {
        if plain {
            TextField(label, text: text, prompt: prompt.map { Text($0) }).textFieldStyle(.plain).labelsHidden()
        } else {
            Group {
                if secure { SecureField(label, text: text, prompt: prompt.map { Text($0) }) }
                else { TextField(label, text: text, prompt: prompt.map { Text($0) }) }
            }
            // The rounded field of a form row (LauncherTextField's metrics): 28 tall, radius 7, the field fill.
            .textFieldStyle(.plain).labelsHidden()
            .font(.system(size: 13)).monospacedDigit()
            .padding(.horizontal, 12).frame(width: width, height: 28)
            .background(palette.field, in: RoundedRectangle(cornerRadius: 7, style: .continuous))
            .overlay(RoundedRectangle(cornerRadius: 7, style: .continuous).strokeBorder(invalid ? palette.negative : focused ? palette.accent.opacity(0.75) : palette.wellStroke, lineWidth: focused || invalid ? 2 : 1))
            .shapeAudit(.field, .rounded(7), "text field")
        }
    }
    /// Reads only the callback's snapshot, never this closure's captured `value` or context, which
    /// can still be the previous loadout's. A new context ends the old edit before focus leaves, so the
    /// blur's `apply` finds no edit; a pending draft survives only a value change in its own context.
    private func sync(_ next: Source) {
        let contextChanged = source.map { $0.context != next.context } ?? false
        source = next
        if contextChanged || !focused || edit.map({ $0.origin != next.context }) == true { edit = nil }
        if edit?.pending != true { draft = next.value; invalid = false }
        if contextChanged { focused = false }
    }
    private func apply() {
        guard let current = edit, current.pending else { return }
        guard current.origin == controlContext, current.origin?.isCurrent != false else { edit = nil; draft = value; invalid = false; return }
        guard draft != value else { edit?.pending = false; invalid = false; return }
        guard let normalized = validate(draft) else { invalid = true; NSSound.beep(); return }
        invalid = false
        edit?.pending = false
        draft = normalized
        if normalized != value { commit(normalized) }
    }
}

/// Previews while dragging and saves when the drag ends. Keyboard steps save after a short pause.
struct CommitSlider: View {
    var value: Double
    var range: ClosedRange<Double>
    var step: Double
    var label: String
    var readout: ((Double) -> String)?
    var marker: Double? = nil
    var commit: (Double) -> Void
    @State private var live: Double?
    @State private var dragging = false
    @State private var pending: Task<Void, Never>?
    @State private var liveContext: ConfigControlContext?
    @Environment(\.palette) private var palette
    @Environment(\.configControlContext) private var controlContext

    var body: some View {
        let shown = preview(live ?? value)
        HStack(spacing: 14) {
            slider
                .overlay(alignment: .topLeading) {
                    if let marker, range.contains(marker) {
                        GeometryReader { proxy in
                            Image(systemName: "diamond.fill").font(.system(size: 8)).foregroundStyle(palette.compare)
                                .position(x: 8 + (proxy.size.width - 16) * (marker - range.lowerBound) / (range.upperBound - range.lowerBound), y: -3)
                        }
                        .allowsHitTesting(false).accessibilityHidden(true)
                    }
                }
            if let readout {
                Text(readout(shown)).font(.system(size: 13, weight: .semibold)).monospacedDigit().foregroundStyle(palette.text)
                    .frame(minWidth: 110, alignment: .trailing).accessibilityHidden(true)
            }
        }
        .onChange(of: controlContext) { _, _ in cancel() }
        .onDisappear(perform: cancel)
    }
    private var slider: some View {
        let binding = Binding(get: { preview(live ?? value) }, set: { newValue in
            if live == nil { liveContext = controlContext }
            live = newValue
            guard !dragging else { return }
            pending?.cancel()
            let origin = liveContext
            pending = Task { @MainActor in
                try? await Task.sleep(for: .milliseconds(500))
                guard !Task.isCancelled, !dragging else { return }
                commitLive(origin)
            }
        })
        return Group {
            if step > 0 {
                Slider(value: binding, in: range, step: step, onEditingChanged: editing)
            } else {
                Slider(value: binding, in: range, onEditingChanged: editing)
            }
        }
        .tint(palette.control)
        .accessibilityLabel(label)
        .accessibilityValue(readout.map { $0(preview(live ?? value)) } ?? ConfigValues.format(preview(live ?? value)))
    }
    private func editing(_ active: Bool) {
        dragging = active
        pending?.cancel()
        if !active { commitLive(liveContext) }
    }
    private func commitLive(_ origin: ConfigControlContext?) {
        guard origin == controlContext, origin == liveContext, origin?.isCurrent != false, let current = live else { cancel(); return }
        live = nil; liveContext = nil; pending = nil
        commit(current)
    }
    private func cancel() {
        pending?.cancel(); pending = nil; live = nil; liveContext = nil; dragging = false
    }
    private func preview(_ number: Double) -> Double {
        guard number.isFinite else { return range.lowerBound }
        return min(range.upperBound, max(range.lowerBound, number))
    }
}

// MARK: - Lazy grouped panel

private struct PanelSegment: InsettableShape {
    var radius: CGFloat
    var top: Bool
    var bottom: Bool
    var inset: CGFloat = 0
    func inset(by amount: CGFloat) -> PanelSegment { var copy = self; copy.inset += amount; return copy }
    func path(in rect: CGRect) -> Path {
        let r = rect.insetBy(dx: inset, dy: inset)
        let tr = top ? max(0, radius - inset) : 0, br = bottom ? max(0, radius - inset) : 0
        var path = Path()
        path.move(to: CGPoint(x: r.minX, y: r.minY + tr))
        if tr > 0 { path.addArc(center: CGPoint(x: r.minX + tr, y: r.minY + tr), radius: tr, startAngle: .degrees(180), endAngle: .degrees(270), clockwise: false) }
        path.addLine(to: CGPoint(x: r.maxX - tr, y: r.minY))
        if tr > 0 { path.addArc(center: CGPoint(x: r.maxX - tr, y: r.minY + tr), radius: tr, startAngle: .degrees(270), endAngle: .degrees(0), clockwise: false) }
        path.addLine(to: CGPoint(x: r.maxX, y: r.maxY - br))
        if br > 0 { path.addArc(center: CGPoint(x: r.maxX - br, y: r.maxY - br), radius: br, startAngle: .degrees(0), endAngle: .degrees(90), clockwise: false) }
        path.addLine(to: CGPoint(x: r.minX + br, y: r.maxY))
        if br > 0 { path.addArc(center: CGPoint(x: r.minX + br, y: r.maxY - br), radius: br, startAngle: .degrees(90), endAngle: .degrees(180), clockwise: false) }
        path.closeSubpath()
        return path
    }
}

/// The open outline of a segment: sides always, top and bottom only on the first and last rows.
private struct PanelSegmentEdge: Shape {
    var radius: CGFloat
    var top: Bool
    var bottom: Bool
    func path(in rect: CGRect) -> Path {
        let r = rect.insetBy(dx: 0.5, dy: 0.5)
        let tr = top ? radius - 0.5 : 0, br = bottom ? radius - 0.5 : 0
        var path = Path()
        path.move(to: CGPoint(x: r.minX, y: top ? r.minY + tr : rect.minY))
        path.addLine(to: CGPoint(x: r.minX, y: bottom ? r.maxY - br : rect.maxY))
        if bottom {
            path.addArc(center: CGPoint(x: r.minX + br, y: r.maxY - br), radius: br, startAngle: .degrees(180), endAngle: .degrees(90), clockwise: true)
            path.addLine(to: CGPoint(x: r.maxX - br, y: r.maxY))
            path.addArc(center: CGPoint(x: r.maxX - br, y: r.maxY - br), radius: br, startAngle: .degrees(90), endAngle: .degrees(0), clockwise: true)
        } else { path.move(to: CGPoint(x: r.maxX, y: rect.maxY)) }
        path.addLine(to: CGPoint(x: r.maxX, y: top ? r.minY + tr : rect.minY))
        if top {
            path.addArc(center: CGPoint(x: r.maxX - tr, y: r.minY + tr), radius: tr, startAngle: .degrees(0), endAngle: .degrees(-90), clockwise: true)
            path.addLine(to: CGPoint(x: r.minX + tr, y: r.minY))
            path.addArc(center: CGPoint(x: r.minX + tr, y: r.minY + tr), radius: tr, startAngle: .degrees(-90), endAngle: .degrees(-180), clockwise: true)
        }
        return path
    }
}

private extension View {
    /// One row of an opaque settings panel inside a lazy stack, so long groups stay fast.
    func panelSegment(first: Bool, last: Bool, highlighted: Bool, bad: Bool = false) -> some View {
        modifier(PanelSegmentStyle(first: first, last: last, highlighted: highlighted, bad: bad))
    }
}

private struct PanelSegmentStyle: ViewModifier {
    var first: Bool
    var last: Bool
    var highlighted: Bool
    var bad = false
    @Environment(\.palette) private var palette
    func body(content: Content) -> some View {
        let shape = PanelSegment(radius: SettingsMetrics.radius, top: first, bottom: last)
        content
            .background(highlighted ? palette.selection : bad ? palette.negative.opacity(0.05) : .clear, in: shape)
            .background(palette.panel, in: shape)
            .overlay(alignment: .top) { if !first { Rectangle().fill(palette.separator).frame(height: 1) } }
            .overlay { PanelSegmentEdge(radius: SettingsMetrics.radius, top: first, bottom: last).stroke(highlighted ? palette.selectionStroke : palette.panelStroke, lineWidth: 1) }
    }
}

// MARK: - Edit as text

private struct TextEditorPane: View {
    @ObservedObject var studio: ConfigStudioModel
    @Environment(\.undoManager) private var undo
    @Environment(\.palette) private var palette

    var body: some View {
        VStack(alignment: .leading, spacing: 10) {
            if studio.textStale {
                StudioBanner(title: "This loadout changed on disk while you were editing.",
                             detail: studio.textEdited ? "Revert to see the new version. Your text edits are discarded when you revert." : nil, tone: .caution)
            }
            ConfigCodeEditor(text: studio.text, issues: studio.textIssues, selection: studio.textSelection, editable: !studio.isReadOnly,
                             catalog: studio.catalog, dialect: studio.dialect) { studio.editText($0) }
                .background(palette.well, in: RoundedRectangle(cornerRadius: 16, style: .continuous))
                .overlay(RoundedRectangle(cornerRadius: 16, style: .continuous).strokeBorder(palette.wellStroke, lineWidth: 1))
                .clipShape(RoundedRectangle(cornerRadius: 16, style: .continuous))
                .accessibilityLabel("Loadout as text")
            if !studio.textIssues.isEmpty {
                ScrollView {
                    VStack(alignment: .leading, spacing: 4) {
                        ForEach(studio.textIssues) { issue in
                            Button { studio.textSelection = issue.range } label: {
                                HStack(alignment: .firstTextBaseline, spacing: 8) {
                                    Image(systemName: issue.blocking ? "exclamationmark.circle" : "exclamationmark.triangle")
                                        .foregroundStyle(issue.blocking ? palette.negative : palette.caution).accessibilityHidden(true)
                                    Text("Line \(issue.line), column \(issue.column)").font(.system(size: 12, weight: .semibold)).foregroundStyle(palette.text)
                                    Text(issue.message).font(StudioTypography.help).foregroundStyle(palette.secondary).fixedSize(horizontal: false, vertical: true)
                                    if !issue.excerpt.isEmpty { Text(issue.excerpt).font(.typewriter(12)).foregroundStyle(palette.address).lineLimit(1) }
                                    Spacer(minLength: 0)
                                }
                                .contentShape(Rectangle())
                            }
                            .buttonStyle(.plain)
                            .accessibilityLabel("\(issue.blocking ? "Problem" : "Note") on line \(issue.line), column \(issue.column): \(issue.message)")
                            .accessibilityHint("Shows this line in the editor")
                        }
                    }
                }
                .frame(height: min(96, CGFloat(studio.textIssues.count) * 24))
            }
            HStack(spacing: 10) {
                Image(systemName: "info.circle").foregroundStyle(palette.secondary).accessibilityHidden(true)
                Text(studio.textBlocked ? "Fix the underlined problems to apply your edits." : "Edits apply to the loadout when you choose Apply. Lines the game won’t accept are underlined.")
                    .font(StudioTypography.help).foregroundStyle(palette.secondary).fixedSize(horizontal: false, vertical: true)
                Spacer(minLength: 8)
                Text("\(studio.text.split(omittingEmptySubsequences: false, whereSeparator: \.isNewline).count) lines").font(StudioTypography.help).monospacedDigit()
                    .foregroundStyle(palette.tertiary).fixedSize()
                Button("Revert", action: studio.revertText).glassAction().actionControlSize().disabled(!studio.textEdited)
                Button("Apply Text Edits") { studio.applyText(undo: undo) }.prominentAction().actionControlSize()
                    .disabled(!studio.textEdited || studio.textBlocked || studio.isReadOnly || studio.textStale)
                    .keyboardShortcut("s", modifiers: .command)
            }
        }
    }
}

/// An AppKit text view: native editing, undo and find, with config syntax colouring.
private struct ConfigCodeEditor: NSViewRepresentable {
    var text: String
    var issues: [ConfigTextIssue]
    var selection: NSRange?
    var editable: Bool
    var catalog: ConfigCatalog?
    var dialect: ConfigDialect
    var onChange: (String) -> Void
    @Environment(\.palette) private var palette

    func makeCoordinator() -> Coordinator { Coordinator() }

    func makeNSView(context: Context) -> NSScrollView {
        let scroll = NSTextView.scrollableTextView()
        scroll.drawsBackground = false
        scroll.hasVerticalScroller = true
        guard let view = scroll.documentView as? NSTextView else { return scroll }
        view.isRichText = false
        view.allowsUndo = true
        view.usesFindBar = true
        view.isIncrementalSearchingEnabled = true
        view.drawsBackground = false
        view.isAutomaticQuoteSubstitutionEnabled = false
        view.isAutomaticDashSubstitutionEnabled = false
        view.isAutomaticTextReplacementEnabled = false
        view.isAutomaticSpellingCorrectionEnabled = false
        view.isContinuousSpellCheckingEnabled = false
        view.isGrammarCheckingEnabled = false
        view.smartInsertDeleteEnabled = false
        view.textContainerInset = NSSize(width: 12, height: 14)
        view.delegate = context.coordinator
        view.setAccessibilityLabel("Loadout as text")
        return scroll
    }

    func updateNSView(_ scroll: NSScrollView, context: Context) {
        guard let view = scroll.documentView as? NSTextView else { return }
        context.coordinator.onChange = onChange
        view.isEditable = editable
        let font = NSFont(name: LauncherFonts.typewriter, size: 13) ?? .monospacedSystemFont(ofSize: 13, weight: .regular)
        view.font = font
        view.insertionPointColor = NSColor(palette.accent)
        if view.string != text {
            let selected = view.selectedRanges
            view.string = text
            view.selectedRanges = selected.filter { NSMaxRange($0.rangeValue) <= (text as NSString).length }
        }
        highlight(view, font: font)
        if let selection, selection != context.coordinator.shownSelection, NSMaxRange(selection) <= (view.string as NSString).length {
            context.coordinator.shownSelection = selection
            view.setSelectedRange(selection)
            view.scrollRangeToVisible(selection)
            view.showFindIndicator(for: selection)
            view.window?.makeFirstResponder(view)
        }
    }

    private func highlight(_ view: NSTextView, font: NSFont) {
        guard let storage = view.textStorage else { return }
        let length = storage.length
        storage.beginEditing()
        storage.setAttributes([.font: font, .foregroundColor: NSColor(palette.text)], range: NSRange(location: 0, length: length))
        // Byte offsets are UTF-16 offsets for single-byte text; other text is left plain.
        if view.string.unicodeScalars.allSatisfy({ $0.value <= 255 }) {
            let document = ConfigDocument(data: Data(view.string.unicodeScalars.map { UInt8($0.value) }), dialect: dialect)
            func color(_ range: Range<Int>, _ value: Color) {
                guard range.upperBound <= length, !range.isEmpty else { return }
                storage.addAttribute(.foregroundColor, value: NSColor(value), range: NSRange(location: range.lowerBound, length: range.count))
            }
            for command in document.commands {
                for (index, token) in command.tokens.enumerated() {
                    switch (command.kind, index) {
                    case (.setting, 0), (.bind, 0), (.unbind, 0), (.unbindall, 0), (.exec, 0), (.vstr, 0): color(token.range, palette.secondary)
                    case (.setting, 1), (.bind, 1), (.unbind, 1): color(token.range, palette.heading)
                    default: color(token.range, palette.accent)
                    }
                }
                for comment in command.comments { color(comment, palette.tertiary) }
            }
        }
        for issue in issues where NSMaxRange(issue.range) <= length {
            storage.addAttributes([.underlineStyle: NSUnderlineStyle.thick.rawValue | (issue.blocking ? 0 : NSUnderlineStyle.patternDot.rawValue),
                                   .underlineColor: NSColor(issue.blocking ? palette.negative : palette.caution)], range: issue.range)
        }
        storage.endEditing()
    }

    @MainActor final class Coordinator: NSObject, NSTextViewDelegate {
        var onChange: (String) -> Void = { _ in }
        var shownSelection: NSRange?
        func textDidChange(_ notification: Notification) {
            guard let view = notification.object as? NSTextView else { return }
            onChange(view.string)
        }
    }
}

// MARK: - Jump to any setting

struct JumpPalette: View {
    @ObservedObject var studio: ConfigStudioModel
    @State private var query = ""
    @State private var selection: String?
    @FocusState private var searching: Bool
    @Environment(\.dismiss) private var dismiss
    @Environment(\.palette) private var palette

    var body: some View {
        let results = studio.jumpResults(query)
        VStack(alignment: .leading, spacing: 8) {
            HStack(spacing: 10) {
                Image(systemName: "magnifyingglass").foregroundStyle(palette.secondary).accessibilityHidden(true)
                TextField("Setting or console name", text: $query).textFieldStyle(.plain).font(.system(size: 17)).focused($searching)
                    .accessibilityLabel("Setting name or console name")
                    .onSubmit { go(results.first { $0.name == selection } ?? results.first) }
                    .arrowKeys { move($0, in: results) }
            }
            .padding(.horizontal, 14).frame(height: 46)
            .background(palette.well, in: RoundedRectangle(cornerRadius: 14, style: .continuous))
            .overlay(RoundedRectangle(cornerRadius: 14, style: .continuous).strokeBorder(palette.selectionStroke, lineWidth: 1))
            if results.isEmpty {
                Text("No setting matches. Try a word like “jump”, “turn” or “sound”.").font(.system(size: 13)).foregroundStyle(palette.secondary).padding(14)
                Spacer(minLength: 0)
            } else {
                ScrollViewReader { reader in
                    List(results, selection: $selection) { spec in
                        HStack(spacing: 12) {
                            Image(systemName: spec.group.symbol).foregroundStyle(palette.chipIcon).frame(width: 18).accessibilityHidden(true)
                            VStack(alignment: .leading, spacing: 2) {
                                Text(spec.title).font(.system(size: 14)).foregroundStyle(palette.text)
                                Text(spec.name).font(StudioTypography.consoleName).foregroundStyle(palette.address)
                            }
                            Spacer(minLength: 8)
                            Text(studio.catalogTitle(spec.group)).font(.system(size: 12)).foregroundStyle(palette.secondary)
                            Text(studio.state(spec).display).font(.system(size: 12, weight: .semibold)).foregroundStyle(palette.text).lineLimit(1).frame(width: 96, alignment: .trailing)
                        }
                        .padding(.vertical, 4)
                        .contentShape(Rectangle())
                        .onTapGesture(count: 2) { go(spec) }
                        .tag(spec.name)
                        .id(spec.name)
                        .accessibilityElement(children: .combine)
                        .accessibilityHint("Opens it in Expert")
                    }
                    .listStyle(.plain).scrollContentBackground(.hidden)
                    .onChange(of: selection) { _, name in if let name { reader.scrollTo(name) } }
                }
            }
            // A list of shortcuts, so the keys are boxed caps.
            HStack(spacing: 12) {
                HStack(spacing: 4) { ShortcutKeys(["↑"]); ShortcutKeys(["↓"]); Text("to move") }
                    .accessibilityElement(children: .ignore).accessibilityLabel("Up and down arrows to move")
                HStack(spacing: 4) { ShortcutKeys(["↩"]); Text("to jump") }
                    .accessibilityElement(children: .ignore).accessibilityLabel("Return to jump")
                Spacer()
                Button("Close") { dismiss() }.glassAction().controlSize(.large).keyboardShortcut(.cancelAction)
            }
            .font(StudioTypography.help).foregroundStyle(palette.tertiary)
            .padding(.leading, 6)
        }
        .padding(12)
        .frame(width: 600, height: 440)
        .onAppear { searching = true; selection = results.first?.name }
        .onChange(of: query) { _, _ in selection = studio.jumpResults(query).first?.name }
    }
    private func move(_ direction: MoveCommandDirection, in results: [ConfigSettingSpec]) {
        guard !results.isEmpty else { return }
        let index = results.firstIndex { $0.name == selection } ?? -1
        let next = direction == .down ? min(results.count - 1, index + 1) : max(0, index - 1)
        selection = results[next].name
    }
    private func go(_ spec: ConfigSettingSpec?) {
        guard let spec else { return }
        studio.jump(to: spec)
        dismiss()
    }
}

private extension View {
    /// Up and down move the palette selection while typing (macOS 14+); on 13, Tab reaches the list.
    @ViewBuilder func arrowKeys(_ move: @escaping (MoveCommandDirection) -> Void) -> some View {
        if #available(macOS 14.0, *) {
            self.onKeyPress(.downArrow) { move(.down); return .handled }.onKeyPress(.upArrow) { move(.up); return .handled }
        } else { self }
    }
}
