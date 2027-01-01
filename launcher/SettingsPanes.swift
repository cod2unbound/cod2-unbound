import SwiftUI
import AppKit
import CoreAudio

// Owner: ship-settings. The Settings window's seven panes, built against the SettingsWin board: General,
// Display, Game Data, Privacy, Updates, Advanced and About. Every change saves itself (no Save button).

/// A pane's short confirmation where the person acted (“Shaders rebuilt.”), read out by VoiceOver.
struct SettingsFeedbackLine: View {
    @ObservedObject var model: LauncherModel
    var pane: SettingsPane
    var undo: (() -> Void)? = nil
    @Environment(\.palette) private var palette
    var body: some View {
        if let feedback = model.settingsFeedback, feedback.pane == pane {
            HStack(spacing: 8) {
                Label(feedback.text, systemImage: feedback.failed ? "exclamationmark.triangle" : "checkmark")
                    .font(.system(size: 12)).foregroundStyle(feedback.failed ? palette.negative : palette.secondary)
                    .fixedSize(horizontal: false, vertical: true)
                    .accessibilityAddTraits(.isStaticText)
                if feedback.undo, let undo { Button("Undo", action: undo).quietAction() }
            }
            .padding(.horizontal, 6)
            .onAppear { NSAccessibility.post(element: NSApp as Any, notification: .announcementRequested, userInfo: [.announcement: feedback.text, .priority: NSAccessibilityPriorityLevel.medium.rawValue]) }
        }
    }
}

// MARK: - General

struct GeneralPane: View {
    @ObservedObject var model: LauncherModel
    @Environment(\.palette) private var palette
    var body: some View {
        SettingsPaneScroll {
            FormSection("Game") {
                FormGroup {
                    FormRow("Game version", detail: model.originalAvailable
                            ? versionDetail
                            : "This copy of the app includes CoD2x only. The full release also includes Original 1.3.") { versionControl }
                    FormRow("Hide CoD2 Unbound while the game is running", detail: "It comes back when you quit the game.", isOn: $model.settings.hideWhilePlaying)
                }
            }
            if model.originalAvailable { VoiceInputRow(model: model) }
            FormSection("Launcher") {
                FormGroup {
                    FormRow("Appearance") {
                        Picker("Appearance", selection: $model.settings.appearance) {
                            ForEach(LauncherAppearance.allCases, id: \.self) { Text($0.title).tag($0) }
                        }
                        .segmentedChoice()
                        .accessibilityLabel("Appearance")
                    }
                    FormRow("Refresh the server list when Servers opens",
                            detail: model.settings.refreshServersOnOpen ? "On, the list refreshes each time you open Servers." : "Off, nothing is contacted until you press Refresh.",
                            isOn: $model.settings.refreshServersOnOpen)
                }
            }
            if model.usesLoadouts {
                Banner(.tip, symbol: "rectangle.on.rectangle", title: "Looking for mouse, brightness, network, HUD or sound?",
                       message: "They live in your loadouts, so every loadout keeps its own.") {
                    Button("Open Configs", action: model.openConfigs).glassAction().controlSize(.large)
                }
            } else {
                Banner(.tip, symbol: "rectangle.on.rectangle", title: "Your loadouts aren’t set up yet",
                       message: "Until they are, the frame rate, mouse and sound settings in Display apply to every game." + (model.configStudio?.migrationError.map { " " + $0 } ?? "")) {
                    Button("Open Configs", action: model.openConfigs).glassAction().controlSize(.large)
                }
            }
        }
    }
    /// The second sentence follows the player's answer to “Don’t ask again” on the switch question.
    private var versionDetail: String {
        model.alwaysUseServerVersion
            ? "Used for the game’s own menu and for Original 1.3 servers. CoD2x servers always start CoD2x; to be asked first again, use Reset Warnings in Advanced."
            : "Used for the game’s own menu and for Original 1.3 servers. CoD2x servers need CoD2x: if you play Original 1.3, the launcher asks before it switches for that match."
    }
    @ViewBuilder private var versionControl: some View {
        if model.originalAvailable {
            // The player's own choice, not a one-match switch to a server's version (Servers may set chosenEngine for that).
            Picker("Game version", selection: Binding(get: { model.installedEngines.contains(model.settings.engine) ? model.settings.engine : .cod2x },
                                                      set: { model.settings.engine = $0 })) {
                ForEach(model.engineOptions, id: \.value) { Text($0.title).tag($0.value) }
            }
            .segmentedChoice()
            .accessibilityLabel("Game version")
        } else {
            Text(CoD2xFiles.engineTitle).font(.system(size: 13, weight: .semibold)).foregroundStyle(palette.text)
            Button("View Release") { NSWorkspace.shared.open(AppUpdate.releases) }.quietAction()
        }
    }
}

/// Read device properties only. Permission and capture belong to the game when the player talks.
private struct VoiceInputRow: View {
    @ObservedObject var model: LauncherModel
    @State private var inputs: [(String, String)] = []
    private var options: [(String, String)] {
        var choices = [("", "System default"), ("off", "Off")] + inputs
        if let saved = model.settings.microphone, !choices.contains(where: { $0.0 == saved }) {
            choices.append((saved, "Unavailable microphone"))
        }
        return choices
    }
    var body: some View {
        FormSection("Voice chat · Original 1.3") {
            FormGroup {
                FormRow("Microphone", detail: "Applies the next time you start the game. If your microphone is missing, voice input stays off until it returns.") {
                    PopUpButton("Microphone", selection: Binding(get: { model.settings.microphone ?? "" },
                        set: { model.settings.microphone = $0.isEmpty ? nil : $0 }), options: options)
                        .frame(maxWidth: 225)
                }
            }
        }
        .task {
            guard !model.snapshot else { return }
            while !Task.isCancelled {
                let found = await Task.detached(priority: .utility) { Self.devices() }.value
                if !inputs.elementsEqual(found, by: ==) { inputs = found }
                try? await Task.sleep(for: .seconds(3))
            }
        }
    }

    nonisolated private static func devices() -> [(String, String)] {
        func property(_ selector: AudioObjectPropertySelector, input: Bool = false) -> AudioObjectPropertyAddress {
            AudioObjectPropertyAddress(mSelector: selector, mScope: input ? kAudioDevicePropertyScopeInput : kAudioObjectPropertyScopeGlobal,
                                       mElement: kAudioObjectPropertyElementMain)
        }
        func string(_ device: AudioDeviceID, _ selector: AudioObjectPropertySelector) -> String? {
            var key = property(selector), value: Unmanaged<CFString>?
            var size = UInt32(MemoryLayout.size(ofValue: value))
            guard AudioObjectGetPropertyData(device, &key, 0, nil, &size, &value) == noErr, let value else { return nil }
            return value.takeRetainedValue() as String
        }
        var key = property(kAudioHardwarePropertyDevices), size: UInt32 = 0
        let system = AudioObjectID(kAudioObjectSystemObject)
        guard AudioObjectGetPropertyDataSize(system, &key, 0, nil, &size) == noErr, size > 0 else { return [] }
        var devices = [AudioDeviceID](repeating: 0, count: Int(size) / MemoryLayout<AudioDeviceID>.stride)
        guard AudioObjectGetPropertyData(system, &key, 0, nil, &size, &devices) == noErr else { return [] }
        return devices.compactMap { device in
            var streams = property(kAudioDevicePropertyStreams, input: true), bytes: UInt32 = 0
            guard AudioObjectGetPropertyDataSize(device, &streams, 0, nil, &bytes) == noErr, bytes > 0,
                  let uid = string(device, kAudioDevicePropertyDeviceUID), !uid.isEmpty,
                  let name = string(device, kAudioObjectPropertyName) else { return nil }
            return ("uid:" + uid, name)
        }
    }
}

// MARK: - Display

struct DisplayPane: View {
    @ObservedObject var model: LauncherModel
    @Environment(\.palette) private var palette
    @State private var customFPS = false
    @State private var beforeRestore: GameSettings?
    private var legacy: Bool { !model.usesLoadouts }
    var body: some View {
        SettingsPaneScroll {
            HStack(alignment: .top, spacing: 20) {
                DisplayPreview(model: model).frame(width: 300)
                VStack(alignment: .leading, spacing: 8) {
                FormGroup {
                    FormRow("Display", detail: model.gameMonitor > 0 ? "Chosen by the loadout for the next game" : "The main display") {
                        Text(model.mainDisplay?.name ?? "Main display").font(.system(size: 13)).foregroundStyle(palette.secondary).lineLimit(1)
                    }
                    FormRow("Mode", detail: ScreenChoice.saved(model.settings.fullscreen).detail) {
                        PopUpButton("Mode", selection: $model.settings.fullscreen, options: ScreenChoice.allCases.map { ($0.rawValue, $0.title) })
                    }
                    if model.offersRenderers {
                        FormRow("Graphics", detail: "Metal is how macOS draws today. OpenGL is the older way, kept in case something looks wrong.") {
                            ScopeSwitch("Graphics", selection: $model.settings.renderer, options: [(.metal, "Metal"), (.openGL, "OpenGL")])
                        }
                        renderScaleRow
                    }
                    if legacy {
                        VStack(alignment: .leading, spacing: 6) {
                            FormRow("Resolution") {
                                PopUpButton("Resolution", selection: Binding(get: { model.settings.resolution }, set: { model.resolutionAdjustment = nil; model.settings.resolution = $0 }), options: model.resolutionOptions)
                            }
                            Text(model.resolutionHelp).font(.system(size: 12)).foregroundStyle(palette.tertiary)
                                .fixedSize(horizontal: false, vertical: true).padding(.horizontal, 20).padding(.bottom, 12)
                        }
                    }
                }
                Text("macOS can turn on Game Mode in macOS Full Screen and Full Screen.")
                    .font(.system(size: 12)).foregroundStyle(palette.tertiary).fixedSize(horizontal: false, vertical: true).padding(.leading, 6)
                if !legacy {
                    Text("These settings apply to every loadout.")
                        .font(.system(size: 12)).foregroundStyle(palette.tertiary).fixedSize(horizontal: false, vertical: true).padding(.leading, 6)
                }
                }
            }
            if legacy {
                FormSection("Picture") {
                    FormGroup {
                        FormRow("Vertical sync", detail: "Stops tearing by matching your display. Adds a little delay; most competitive players leave it off.", isOn: $model.settings.vsync)
                        FormRow("Texture sharpness at a distance", detail: "Anisotropic filtering. Higher is sharper and costs almost nothing on Apple silicon.") {
                            PopUpButton("Texture sharpness at a distance", selection: $model.settings.anisotropy,
                                        options: GameSettings.anisotropyLevels.map { ($0, "\($0)×") })
                        }
                    }
                }
            } else {
                // Resolution, vertical sync and the picture belong to each loadout: the game's own Graphics menu
                // changes them too, and the launcher no longer sets them back at every start.
                Banner(.tip, symbol: "square.stack.3d.up", title: "Resolution, vertical sync and picture quality belong to each loadout.",
                       message: "Change them in Configs or in the game’s own Graphics menu. Either way they stay as you set them.") {
                    Button("Open Configs", action: model.openResolutionSettings).glassAction().controlSize(.large).disabled(!model.canNavigate)
                }
            }
            if legacy {
                FormSection("Frame rate") {
                    FrameRateCrates(fps: $model.settings.fps, custom: $customFPS)
                } footer: {
                    Text("Any cap from 0 to 1000 fps, where 0 means no cap. Servers can enforce their own; CoD2x competitive servers keep it between 125 and 250 fps.")
                }
                FormSection("Mouse and sound") { LegacyMouseGroup(model: model) }
            }
            HStack(alignment: .center, spacing: 12) {
                if let adjustment = model.resolutionAdjustment {
                    Text(adjustment).font(.system(size: 12)).foregroundStyle(palette.secondary).fixedSize(horizontal: false, vertical: true)
                } else if model.settingsFeedback?.pane == .display {
                    SettingsFeedbackLine(model: model, pane: .display) { undoRestore() }
                } else {
                    Label(model.settings == model.savedSettings ? "Saved. Applies the next time the game starts." : "Saving…", systemImage: "checkmark")
                        .font(.system(size: 12)).foregroundStyle(palette.tertiary).padding(.horizontal, 6)
                }
                Spacer(minLength: 8)
                Button("Restore Defaults", action: restore).glassAction().controlSize(.large).disabled(atDefaults)
            }
        }
        .onAppear { customFPS = !FrameCap.isPreset(model.settings.fps); model.refreshDisplay() }
    }
    /// Only the Metal game can draw below full size. With OpenGL the row dims and shows Full, and the
    /// stored choice waits for the player's return to Metal.
    @ViewBuilder private var renderScaleRow: some View {
        let metal = model.drawsWithMetal
        FormRow("Render scale", detail: metal ? "Draws the 3D picture with fewer pixels, then scales it up to fit. The HUD, text and menus stay sharp. Meant for 4K and 5K displays."
                                              : "Needs Metal. OpenGL always draws the 3D picture at full size.") {
            PopUpButton("Render scale", selection: Binding(get: { metal ? model.settings.renderScale : 100 }, set: { model.settings.renderScale = $0 }),
                        options: GameSettings.renderScales.map { ($0, $0 == 100 ? "Full" : "\($0)%") })
                .disabled(!metal)
        }
        .opacity(metal ? 1 : 0.45)
        let reduced = metal && model.settings.renderScale != 100
        FormRow("Sharper scaling", detail: !metal ? "Needs Metal." : reduced
                ? "Uses MetalFX to bring out detail below full size." : "Choose a render scale below Full to use MetalFX.",
                isOn: Binding(get: { reduced && model.settings.sharperScaling }, set: { model.settings.sharperScaling = $0 }))
            .disabled(!reduced).opacity(reduced ? 1 : 0.45)
        FormRow("HDR", detail: metal ? "Makes highlights brighter on displays that support HDR." : "Needs Metal.",
                isOn: Binding(get: { metal && model.settings.hdrEnabled }, set: { model.settings.hdrEnabled = $0 }))
            .disabled(!metal).opacity(metal ? 1 : 0.45)
    }
    private var atDefaults: Bool {
        let d = model.defaultSettings, s = model.settings
        let display = s.fullscreen == d.fullscreen && s.renderer == d.renderer && s.renderScale == d.renderScale
            && s.sharperScaling == d.sharperScaling && s.hdrEnabled == d.hdrEnabled
            && (!legacy || (s.resolution == d.resolution && s.vsync == d.vsync && s.anisotropy == d.anisotropy))
        return display && (!legacy || (s.fps == d.fps && s.rawMouse == d.rawMouse && s.sensitivity == d.sensitivity && s.dpi == d.dpi && s.volume == d.volume))
    }
    private func restore() {
        beforeRestore = model.restoreDisplayDefaults()
        customFPS = !FrameCap.isPreset(model.settings.fps)
        model.settingsFeedback = .init(pane: .display, text: "Defaults restored. Applies the next time the game starts.", undo: true)
    }
    private func undoRestore() {
        guard let previous = beforeRestore else { model.settingsFeedback = nil; return }
        var settings = model.settings
        settings.fullscreen = previous.fullscreen; settings.renderer = previous.renderer; settings.renderScale = previous.renderScale
        settings.sharperScaling = previous.sharperScaling
        settings.hdrEnabled = previous.hdrEnabled
        if legacy { settings.resolution = previous.resolution; settings.vsync = previous.vsync; settings.anisotropy = previous.anisotropy; settings.fps = previous.fps; settings.rawMouse = previous.rawMouse; settings.sensitivity = previous.sensitivity; settings.dpi = previous.dpi; settings.volume = previous.volume }
        model.settings = settings
        customFPS = !FrameCap.isPreset(settings.fps)
        beforeRestore = nil
        model.settingsFeedback = .init(pane: .display, text: "Your settings are back.")
    }
}

/// The small drawing beside Display's choices: the main display with the game's picture on it.
struct DisplayPreview: View {
    @ObservedObject var model: LauncherModel
    @Environment(\.palette) private var palette
    var body: some View {
        let shape = RoundedRectangle(cornerRadius: 20, style: .continuous)
        // With loadouts the size is the next game's loadout's; the pane itself only chooses the mode.
        let size = SettingsText.size(model.usesLoadouts ? model.nextGameResolution.value : model.settings.resolution) ?? (1920, 1080)
        let windowed = model.settings.fullscreen == "windowed"
        VStack(spacing: 12) {
            ZStack(alignment: .top) {
                VStack(spacing: 0) {
                    RoundedRectangle(cornerRadius: 10, style: .continuous).strokeBorder(palette.secondary, lineWidth: 2)
                        .frame(width: 228, height: 134)
                    Path { path in
                        path.move(to: CGPoint(x: 14, y: 0)); path.addLine(to: CGPoint(x: 54, y: 0))
                        path.addLine(to: CGPoint(x: 60, y: 20)); path.addLine(to: CGPoint(x: 8, y: 20)); path.closeSubpath()
                    }
                    .fill(palette.track).frame(width: 68, height: 20)
                    Capsule().fill(palette.track).frame(width: 88, height: 4)
                }
                screen(windowed: windowed, size: size).padding(.top, 5)
            }
            Text(model.mainDisplay?.name ?? "Main display").font(.system(size: 12)).foregroundStyle(palette.tertiary)
                .multilineTextAlignment(.center).fixedSize(horizontal: false, vertical: true)
        }
        .padding(18)
        .frame(maxWidth: .infinity, minHeight: 234)
        .background(palette.panel, in: shape)
        .overlay(shape.strokeBorder(palette.panelStroke, lineWidth: 1))
        .shapeAudit(.container, .rounded(20), "display preview")
        .accessibilityElement(children: .ignore)
        .accessibilityLabel(spoken(windowed: windowed, size: size))
        .accessibilityAddTraits(.isImage)
    }
    private func screen(windowed: Bool, size: (width: Int, height: Int)) -> some View {
        let full = CGSize(width: 218, height: 124)
        let native = model.mainDisplay.map { CGSize(width: max(1, $0.nativeWidth), height: max(1, $0.nativeHeight)) } ?? CGSize(width: 16, height: 9)
        let scale = min(full.width / CGFloat(native.width), full.height / CGFloat(native.height))
        let window = windowed ? CGSize(width: min(full.width - 16, max(70, CGFloat(size.width) * scale)), height: min(full.height - 16, max(42, CGFloat(size.height) * scale))) : full
        return ZStack {
            RoundedRectangle(cornerRadius: 6, style: .continuous).fill(windowed ? palette.well : palette.selection)
                .overlay(RoundedRectangle(cornerRadius: 6, style: .continuous).strokeBorder(windowed ? palette.wellStroke : palette.selectionStroke, lineWidth: 1))
                .frame(width: full.width, height: full.height)
            if windowed {
                RoundedRectangle(cornerRadius: 5, style: .continuous).fill(palette.selection)
                    .overlay(RoundedRectangle(cornerRadius: 5, style: .continuous).strokeBorder(palette.selectionStroke, lineWidth: 1))
                    .frame(width: window.width, height: window.height)
            }
            VStack(spacing: 4) {
                Text(model.usesLoadouts ? modeTitle.uppercased() : SettingsText.resolution(model.settings.resolution)).font(.stencil(windowed ? 20 : 26)).foregroundStyle(palette.accent)
                    .lineLimit(1).minimumScaleFactor(0.6)
                Text(caption(windowed: windowed, size: size)).font(.system(size: 11)).foregroundStyle(palette.secondary)
                if let reduced = reducedScale {
                    Text("3D picture at \(reduced)%").font(.system(size: 11, weight: .semibold)).foregroundStyle(palette.accent).padding(.top, 2)
                }
            }
            .frame(width: window.width - 8)
        }
    }
    /// The render scale when the next game draws its 3D picture below full size (Metal only).
    private var reducedScale: Int? { model.drawsWithMetal && model.settings.renderScale != 100 ? model.settings.renderScale : nil }
    private var modeTitle: String { ScreenChoice.saved(model.settings.fullscreen).title }
    private func caption(windowed: Bool, size: (width: Int, height: Int)) -> String {
        if model.usesLoadouts { return windowed ? "beside your other apps" : "fills the display" }
        let aspect = SettingsText.aspect(width: size.width, height: size.height)
        return aspect + " · " + (windowed ? "in a window" : modeTitle)
    }
    private func spoken(windowed: Bool, size: (width: Int, height: Int)) -> String {
        let how = windowed ? "the game in a window" : "the game fills the display"
        let scaled = reducedScale.map { ", with the 3D picture drawn at \($0)%" } ?? ""
        if model.usesLoadouts { return "Preview: \(how), \(modeTitle), on \(model.mainDisplay?.name ?? "the main display")" + scaled }
        return "Preview: \(how), \(size.width) by \(size.height), \(modeTitle), on \(model.mainDisplay?.name ?? "the main display")" + scaled
    }
}

/// Before loadouts are set up, the launcher still applies these to every game.
private struct LegacyMouseGroup: View {
    @ObservedObject var model: LauncherModel
    @Environment(\.palette) private var palette
    var body: some View {
        FormGroup {
            FormRow("Raw mouse input", detail: "Bypasses macOS pointer acceleration.", isOn: $model.settings.rawMouse)
            FormRow("Sensitivity") {
                Slider(value: $model.settings.sensitivity, in: 1...20, step: 0.1).frame(width: 220).accessibilityLabel("Sensitivity")
                    .accessibilityValue(String(format: "%.1f", model.settings.sensitivity))
                Text(String(format: "%.1f", model.settings.sensitivity)).font(.system(size: 14, weight: .semibold)).monospacedDigit().frame(width: 40, alignment: .trailing)
            }
            FormRow("Mouse DPI") {
                TextField("DPI", value: $model.settings.dpi, format: .number.grouping(.never)).textFieldStyle(.plain).multilineTextAlignment(.trailing)
                    // A field inside a form row is the rounded one (.field), as LauncherTextField draws it.
                    .padding(.horizontal, 12).frame(width: 80, height: 28)
                    .background(palette.field, in: RoundedRectangle(cornerRadius: 7, style: .continuous))
                    .overlay(RoundedRectangle(cornerRadius: 7, style: .continuous).strokeBorder(palette.wellStroke, lineWidth: 1))
                    .shapeAudit(.field, .rounded(7), "DPI field")
                    .accessibilityLabel("Mouse DPI")
                HStack(alignment: .firstTextBaseline, spacing: 4) {
                    Text(MouseMath.label(model.settings.cm360)).font(.value).foregroundStyle(palette.accent)
                        .contentTransition(.numericText())
                    Text("cm / 360°").font(.system(size: 13)).foregroundStyle(palette.secondary)
                }
                .frame(width: 140, alignment: .trailing)
                .accessibilityElement(children: .ignore)
                .accessibilityLabel("\(MouseMath.label(model.settings.cm360)) centimetres per full turn")
                .accessibilityAddTraits(.isStaticText)
            }
            FormRow("Volume") {
                Slider(value: $model.settings.volume, in: 0...1).frame(width: 220).accessibilityLabel("Game volume")
                Text("\(Int((model.settings.volume * 100).rounded()))%").font(.system(size: 14, weight: .semibold)).monospacedDigit().frame(width: 40, alignment: .trailing)
            }
        }
    }
}

// MARK: - Game Data

struct GameDataPane: View {
    @ObservedObject var model: LauncherModel
    var body: some View {
        SettingsPaneScroll {
            VStack(alignment: .leading, spacing: 10) {
                FormGroup {
                    GameFolderRow(model: model)
                    FormRow("Check this Mac", detail: model.setupCheck?.detail ?? "Check graphics, free space and the game files.", symbol: "checkmark.shield") {
                        Button("Check Again") { model.checkThisMac() }.glassAction().controlSize(.large)
                    }
                    GameFilesRow(model: model, files: model.gameFiles)
                    KeyRow(model: model)
                    ShaderRow(model: model)
                }
                if let error = model.dataChangeError { Banner(.error, message: error) { Button("Choose Again…", action: model.changeGameData).glassAction().controlSize(.large) } }
                if let message = model.shaderRebuildMessage {
                    Label(message, systemImage: model.approximate ? "exclamationmark.triangle" : "checkmark").font(.system(size: 12))
                        .padding(.horizontal, 6).accessibilityAddTraits(.isStaticText)
                }
                GameFilesBanner(files: model.gameFiles)
                SettingsFeedbackLine(model: model, pane: .gameData)
            }
            FormSection("Your files") {
                FormGroup {
                    FormRow("Loadouts, demos and screenshots",
                            detail: PathDisplay.short(model.home.path) + (model.gameData.myFilesBytes.map { " · " + SettingsText.bytes($0) } ?? ""),
                            symbol: "doc") {
                        Button("Show Data Folder", action: model.showMyFilesInFinder).glassAction().controlSize(.large)
                    }
                    FormRow("Server downloads", detail: ServerDownloads.summary(model.serverDownloads), symbol: "arrow.down.to.line") {
                        Button("Review…") { model.showingServerDownloads = true }.glassAction().controlSize(.large).disabled(model.serverDownloads.isEmpty)
                    }
                    FormRow("Game versions installed", detail: model.originalAvailable ? "Both ship inside the app and update with it."
                            : "CoD2x ships inside the app and updates with it. This copy doesn’t include Original 1.3.", symbol: "cpu") {
                        ForEach(Array(model.installedEngineNames.enumerated()), id: \.offset) { index, name in Badge(name, tone: index == 0 ? .accent : .neutral) }
                    }
                    CoD2xFilesRow(model: model)
                }
            }
            FormGroup {
                FormRow("Set up again", detail: "Walks through game data, CD key and shaders once more. Your loadouts, demos and screenshots stay. You can cancel at any step.") {
                    Button("Set Up Again…", action: model.requestSetUpAgain).glassAction().controlSize(.large).disabled(model.gameRunning || model.shaderBusy)
                }
            }
        }
        .onAppear { model.refreshGameData(); model.refreshCoD2xFiles(); model.refreshServerDownloads() }
        // The game downloads while this pane stands open behind it.
        .onChange(of: model.gameRunning) { _, running in if !running { model.refreshServerDownloads() } }
        .onReceive(NotificationCenter.default.publisher(for: NSApplication.didBecomeActiveNotification)) { _ in model.refreshServerDownloads() }
        .onDisappear { model.dataChangeError = nil; model.shaderRebuildMessage = nil }
        .sheet(isPresented: $model.showingServerDownloads) { ServerDownloadsSheet(model: model).sheetShapeAudit() }
    }
}

/// Server downloads: the maps and mods the game fetched from servers the player joined, each with
/// Remove (to the Trash), and Remove All after a question. Nothing can be removed while the game runs.
struct ServerDownloadsSheet: View {
    @ObservedObject var model: LauncherModel
    @Environment(\.palette) private var palette
    private static let day: DateFormatter = { let format = DateFormatter(); format.dateFormat = "d MMM"; format.locale = Locale(identifier: "en_GB"); return format }()

    var body: some View {
        let items = model.serverDownloads
        let running = model.gameRunning
        VStack(alignment: .leading, spacing: 16) {
            HStack(alignment: .top, spacing: 14) {
                Image(systemName: "arrow.down.to.line").font(.system(size: 20, weight: .medium)).foregroundStyle(palette.accent)
                    .frame(width: 44, height: 44).background(palette.selection, in: RoundedRectangle(cornerRadius: 12, style: .continuous)).accessibilityHidden(true)
                VStack(alignment: .leading, spacing: 4) {
                    Text("Server downloads").font(.system(size: 17, weight: .semibold)).foregroundStyle(palette.heading).accessibilityAddTraits(.isHeader)
                    Text("Maps and mods the game downloaded from servers you joined. If a server needs one again, the game downloads it again.")
                        .font(.system(size: 13)).foregroundStyle(palette.secondary).lineSpacing(2).fixedSize(horizontal: false, vertical: true)
                }
                Spacer(minLength: 0)
            }
            if running { Banner(.neutral, message: "The game is running and may be using these files. Quit the game to remove them.") }
            VStack(alignment: .leading, spacing: 6) {
                HStack(spacing: 12) {
                    column("Folder").frame(width: 104, alignment: .leading)
                    column("Name").frame(maxWidth: .infinity, alignment: .leading)
                    column("Size").frame(width: 64, alignment: .trailing)
                    column("Downloaded").frame(width: 76, alignment: .leading)
                    Color.clear.frame(width: 70, height: 1)
                }
                .padding(.horizontal, FormMetrics.rowInset(.inset))
                .accessibilityHidden(true)
                ScrollView {
                    FormGroup {
                        if items.isEmpty { FormRow("No server downloads", detail: nil) { EmptyView() } }
                        ForEach(items) { item in row(item, running: running) }
                    }
                }
                .frame(maxHeight: 284).fixedSize(horizontal: false, vertical: true)
            }
            Text(ServerDownloads.footer(items)).font(.system(size: 12)).foregroundStyle(palette.tertiary).padding(.horizontal, 6).fixedSize(horizontal: false, vertical: true)
            HStack(spacing: 8) {
                Button("Remove All…") {
                    let total = HostingCustom.size(items.reduce(0) { $0 + $1.bytes })
                    model.serverDownloadsConfirmation = ConfirmationRequest(title: "Move all \(items.count) server downloads to the Trash?",
                                                  message: "\(total). The game downloads a file again when a server you join needs it. Your own files and the game’s files aren’t touched.",
                                                  actionTitle: "Move to Trash") { model.removeServerDownloads(items) }
                }
                .destructiveAction().actionControlSize().disabled(running || items.isEmpty)
                Spacer(minLength: 8)
                Button("Done") { model.showingServerDownloads = false }.prominentAction().actionControlSize().keyboardShortcut(.defaultAction)
            }
            .padding(.top, 2)
        }
        .padding(22)
        .frame(width: 640, alignment: .leading)
        .environment(\.formContext, .inset)
        .confirmationAlert($model.serverDownloadsConfirmation)
    }
    private func column(_ title: String) -> some View { Text(title).font(.system(size: 11, weight: .semibold)).foregroundStyle(palette.tertiary) }
    private func row(_ item: ServerDownloads.Item, running: Bool) -> some View {
        HStack(spacing: 12) {
            Text(item.folder).frame(width: 104, alignment: .leading).foregroundStyle(palette.secondary).lineLimit(1).truncationMode(.middle)
            Text(item.name).frame(maxWidth: .infinity, alignment: .leading).foregroundStyle(palette.text).lineLimit(1).truncationMode(.middle)
            Text(HostingCustom.size(item.bytes)).frame(width: 64, alignment: .trailing).monospacedDigit().foregroundStyle(palette.secondary)
            Text(Self.day.string(from: item.date)).frame(width: 76, alignment: .leading).foregroundStyle(palette.secondary)
            Button("Remove") { model.removeServerDownloads([item]) }.glassAction().controlSize(.regular).frame(width: 70).disabled(running)
                .accessibilityLabel(item.removeLabel)
        }
        .font(.system(size: 13))
        .padding(.horizontal, FormMetrics.rowInset(.inset)).frame(minHeight: 40)
        .overlay(alignment: .top) { Rectangle().fill(palette.separator).frame(height: 1) }
        .accessibilityElement(children: .contain)
        .accessibilityLabel("\(item.name), in \(item.folder), \(HostingCustom.size(item.bytes))")
    }
}

private struct GameFolderRow: View {
    @ObservedObject var model: LauncherModel
    var body: some View {
        let found = model.gameData.found && !model.dataPath.isEmpty
        FormRow("Game data", detail: model.dataPath.isEmpty ? "No game folder chosen yet." : found ? model.dataPathDisplay + " · All 16 game archives · Version 1.3"
                : model.dataPathDisplay + " · Not there now. Is its drive connected?", symbol: "folder") {
            StatusLabel(found ? .ready : .wontWork, found ? "Found" : "Not found")
            Button("Show in Finder", action: model.showGameDataInFinder).glassAction().controlSize(.large).disabled(!found)
            Button("Change…", action: model.changeGameData).glassAction().controlSize(.large).disabled(model.gameRunning || model.shaderBusy)
        }
    }
}

/// Whether every game file is whole: the last check's answer, or the check while it runs.
private struct GameFilesRow: View {
    @ObservedObject var model: LauncherModel
    @ObservedObject var files: GameFilesChecker
    var body: some View {
        FormRow("Game files", detail: files.detail, symbol: "checkmark.shield", progress: files.progress.map { $0.total > 0 ? Double($0.done) / Double($0.total) : 0 }) {
            if files.isChecking {
                Button("Cancel", action: files.cancel).glassAction().controlSize(.large).accessibilityLabel("Cancel the check of the game files")
            } else {
                if let result = files.result {
                    let damaged = result.damaged.count
                    StatusLabel(damaged == 0 ? .ready : .damaged, GameFilesWords.status(damaged: damaged))
                }
                Button("Verify Game Files", action: files.verify).glassAction().controlSize(.large)
                    .disabled(model.dataPath.isEmpty || !model.gameData.found)
            }
        }
    }
}

/// The damaged files by name, and where to get them again.
private struct GameFilesBanner: View {
    @ObservedObject var files: GameFilesChecker
    var body: some View {
        if let damaged = files.result?.damaged, !damaged.isEmpty, !files.isChecking {
            Banner(.error, title: GameFilesWords.bannerTitle(damaged), message: GameFilesWords.bannerText(damaged))
        }
    }
}

private struct KeyRow: View {
    @ObservedObject var model: LauncherModel
    var body: some View {
        let ending = model.gameData.keyEnding
        FormRow("CD key", detail: ending.map { SettingsText.maskedKey(lastFour: $0) + " · Stored only on this Mac. " + KeyWords.online } ?? "No key stored. The game needs one to join servers.",
                symbol: "key") {
            StatusLabel(ending == nil ? .wontWork : .ready, ending == nil ? "Missing" : KeyWords.fits)
            Button(ending == nil ? "Add Key…" : "Replace…", action: model.presentReplaceKey).glassAction().controlSize(.large)
        }
    }
}

private struct ShaderRow: View {
    @ObservedObject var model: LauncherModel
    var body: some View {
        FormRow("Shaders", detail: model.shaderSummary, symbol: "circle.lefthalf.filled") {
            if model.shaderBusy {
                ProgressView(value: Double(model.shaderCount), total: Double(LauncherModel.shaderTotal)).frame(width: 90)
                    .accessibilityLabel("Building shaders").accessibilityValue("\(model.shaderCount) of \(LauncherModel.shaderTotal)")
            } else {
                StatusLabel(model.approximate ? .needsChange : .ready, model.approximate ? "Approximate" : "Ready")
            }
            Button("Rebuild", action: model.rebuildShaders).glassAction().controlSize(.large)
                .disabled(model.shaderBusy || model.gameRunning || model.dataPath.isEmpty || !model.gameData.found)
                .help("Build the shaders again from your game files")
        }
    }
}

/// CoD2x's own menus and icons, which the app can't ship: fetched or copied only when the player asks.
private struct CoD2xFilesRow: View {
    @ObservedObject var model: LauncherModel
    var body: some View {
        let known = [CoD2xFiles.Message.installed, CoD2xFiles.Message.notInstalled]
#if COD2_CODX_147
        let detail = "Get menus, icons, fonts and translations from the CoD2x project (6.7 MB) or copy them from a Windows game folder with CoD2x."
#else
        let detail = "CoD2x’s own menus and icons, which can’t ship with the app: download them from the CoD2x project (2.6 MB) or copy them from a Windows game folder with CoD2x."
#endif
        FormRow("CoD2x menus and icons", detail: known.contains(model.cod2xFilesMessage) ? detail : detail + "\n" + model.cod2xFilesMessage, symbol: "square.grid.2x2") {
            if model.cod2xFilesBusy {
                ProgressView().controlSize(.small).accessibilityLabel(model.cod2xFilesMessage)
                Button("Cancel", action: model.cancelCoD2xFiles).glassAction().controlSize(.large)
            } else if model.cod2xFilesInstalled {
                StatusLabel(.ready, "Installed")
                Button("Remove", action: model.removeCoD2xFiles).glassAction().controlSize(.large).disabled(model.gameRunning)
            } else {
                Button("Copy From Folder…", action: model.chooseCoD2xFolder).glassAction().controlSize(.large).disabled(model.gameRunning)
                    .help("Copy them from a Windows Call of Duty 2 folder that has CoD2x installed")
                Button("Download", action: model.downloadCoD2xFiles).glassAction().controlSize(.large).disabled(model.gameRunning)
            }
        }
    }
}

// MARK: - Privacy

struct PrivacyPane: View {
    @ObservedObject var model: LauncherModel
    @Environment(\.palette) private var palette
    var body: some View {
        SettingsPaneScroll {
            Banner(.tip, symbol: "lock", message: "CoD2 Unbound has no account. Its crash reports and usage data stay off unless you turn them on. The game and the launcher also contact the services listed below.")
            FormSection("Sharing") {
                FormGroup {
                    // Only a build with a report receiver offers it; without one nothing is ever sent.
                    if model.crashReportService != nil {
                        FormRow("Send crash reports to CoD2 Unbound",
                                detail: "If the game crashes or freezes: what failed and when, the game version, your macOS version and Mac model, and the game’s report. Reports that may contain your CD key stay on this Mac.") {
                            Button("See What’s Sent…") { model.privacyDetailsShown = true }.quietAction()
                                .popover(isPresented: $model.privacyDetailsShown, arrowEdge: .bottom) { CrashReportContents(model: model) }
                            SwitchToggle("Send crash reports to CoD2 Unbound", isOn: $model.settings.sendCrashReports)
                        }
                    }
                    FormRow("Send CoD2x crash reports to the CoD2x project",
                            detail: "Errors and faults in CoD2x’s own code, sent by CoD2x to the people who make it. Reports can include recent CoD2x log text. A crash or freeze report also includes the game’s command line, folder paths, loaded libraries and part of the game’s memory. Changes apply the next time CoD2x starts.",
                            isOn: $model.settings.sendCoD2xReports)
#if COD2_CODX_147
                    FormRow("Share game translations with CoD2x",
                            detail: "CoD2x receives your game and system languages, the CoD2x version, an ID for this installation and an ID for this computer. It also receives the names of your language archives and files. If CoD2x requests missing translations or fonts, the game sends those files to help support your language. Sharing starts the next time CoD2x opens. Turning it off stops new requests.",
                            isOn: $model.settings.shareCoD2xTranslations)
#endif
                    // Only a build with the sending key offers it; without one nothing is ever sent.
                    if model.usageAvailable {
                        FormRow(UsageDataQuestion.switchTitle, detail: UsageDataQuestion.switchDetail) {
                            Button("See What’s Sent…") { model.present(.usagePreview) }.quietAction()
                                .help("What usage data holds, and one event exactly as it is sent")
                            SwitchToggle(UsageDataQuestion.switchTitle, isOn: $model.usageSwitch)
                        }
                        if let short = model.usageInstallNumberShort, let full = model.usageInstallNumberFull {
                            FormRow(UsageDataQuestion.numberTitle, detail: UsageDataQuestion.numberDetail) {
                                Text(short).font(.typewriter(12)).foregroundStyle(palette.address).fixedSize()
                                    .help(full)
                                    .accessibilityLabel("Install number")
                                    .accessibilityValue(full)
                                Button(UsageDataQuestion.reset) { model.resetUsageNumber() }.glassAction().controlSize(.large)
                                    .help("Make a new number, so later sessions don’t link to earlier ones")
                            }
                        }
                    }
                }
            }
            FormSection("On this Mac") {
                FormGroup {
                    FormRow("Match summaries", detail: "Notes on how each match ran, so Check-up can advise you. Kept on this Mac, the last \(MatchSummaries.recordLimit) matches.") {
                        Button("Delete Summaries…", action: model.requestDeleteSummaries).glassAction().controlSize(.large)
                            .disabled(model.matchSummaryCount == 0 || model.gameRunning)
                        SwitchToggle("Match summaries", isOn: $model.settings.matchSummariesEnabled)
                    }
                }
            } footer: {
                VStack(alignment: .leading, spacing: 6) {
                    Text("The launcher keeps up to 10 local game session logs, up to 20 MiB in total, and what led up to the game’s last 5 errors, crashes or freezes. Passwords and CD keys are removed. Find them in Advanced › Logs.")
                    Text(summaryCount)
                    SettingsFeedbackLine(model: model, pane: .privacy).padding(.horizontal, -6)
                }
            }
            FormSection("What CoD2 Unbound contacts") {
                FormGroup {
                    ForEach(model.privacyContacts, id: \.who) { line in ContactRow(who: line.who, when: line.when) }
                }
            } footer: {
                Link(PrivacyContacts.noticeTitle, destination: PrivacyContacts.noticeURL)
                    .font(.system(size: 13)).foregroundStyle(palette.link)
            }
        }
        .onAppear { model.refreshMatchCount() }
    }
    private var summaryCount: String {
        let count = model.matchSummaryCount
        let kept = count == 0 ? "No match summaries on this Mac yet." : count == 1 ? "1 match summary on this Mac." : "\(count) match summaries on this Mac."
        return kept + (model.settings.matchSummariesEnabled ? "" : " Turning this off keeps the ones already here.")
    }
}

/// One line of “What CoD2 Unbound contacts”: who, and when.
private struct ContactRow: View {
    var who: String
    var when: String
    @Environment(\.palette) private var palette
    var body: some View {
        HStack(alignment: .firstTextBaseline, spacing: 16) {
            Text(who).font(.system(size: 14)).foregroundStyle(palette.text).frame(width: 190, alignment: .leading)
            Text(when).font(.system(size: 13)).foregroundStyle(palette.secondary).lineSpacing(1.5)
                .frame(maxWidth: .infinity, alignment: .leading).fixedSize(horizontal: false, vertical: true)
        }
        .padding(.horizontal, FormMetrics.rowInset(.panel)).padding(.vertical, 11)
        .frame(minHeight: 40)
        .overlay(alignment: .top) { Rectangle().fill(palette.separator).frame(height: 1) }
        .accessibilityElement(children: .combine)
        .accessibilityAddTraits(.isStaticText)
    }
}

/// See What's Sent…: the fields a crash report carries, with this Mac's values (CrashReporting.envelope).
struct CrashReportContents: View {
    @ObservedObject var model: LauncherModel
    @Environment(\.palette) private var palette
    var body: some View {
        VStack(alignment: .leading, spacing: 12) {
            Text("What a crash report holds").font(.system(size: 15, weight: .semibold)).foregroundStyle(palette.heading).accessibilityAddTraits(.isHeader)
            VStack(alignment: .leading, spacing: 8) {
                ForEach(model.crashReportFields, id: \.name) { field in
                    HStack(alignment: .firstTextBaseline, spacing: 12) {
                        Text(field.name).font(.system(size: 12, weight: .semibold)).foregroundStyle(palette.text).frame(width: 96, alignment: .leading)
                        Text(field.value).font(.system(size: 12)).foregroundStyle(palette.secondary).fixedSize(horizontal: false, vertical: true)
                    }
                    .accessibilityElement(children: .combine).accessibilityAddTraits(.isStaticText)
                }
            }
            Text("Reports that may contain a CD key stay on this Mac. The service is asked to leave out your network address. The launcher remembers reports the service accepted.")
                .font(.system(size: 12)).foregroundStyle(palette.tertiary).fixedSize(horizontal: false, vertical: true)
        }
        .padding(18)
        .frame(width: 420)
    }
}

// MARK: - Updates

struct UpdatesPane: View {
    @ObservedObject var model: LauncherModel
    @Environment(\.palette) private var palette
    var body: some View {
        SettingsPaneScroll {
            UpdateCard(model: model, hosting: model.hosting)
            if model.updateError { Banner(.error, message: model.updateMessage) }
            SettingsFeedbackLine(model: model, pane: .updates)
            FormGroup {
                FormRow("Check for updates automatically", detail: "Once a day, when the launcher is open. Nothing is downloaded until you choose Install.",
                        isOn: $model.settings.checkUpdatesAutomatically)
            }
            FormSection("Game versions") {
                FormGroup {
                    FormRow(CoD2xFiles.engineTitle, detail: "The version current CoD2x servers expect. Updates arrive with the app.") { StatusLabel(.ready, "Current") }
                    FormRow("Original 1.3", detail: model.originalAvailable ? "The final official patch. It doesn’t change." : "Not included in this copy of the app.") {
                        Text(model.originalAvailable ? "Final" : "Not included").font(.system(size: 12, weight: .semibold)).foregroundStyle(palette.secondary)
                    }
                }
            }
            Button(action: model.openReleaseNotes) {
                HStack(spacing: 6) { Text("Release notes for every version"); Image(systemName: "arrow.up.forward.square").imageScale(.small) }
            }
            .quietAction().help(AppUpdate.releases.absoluteString)
        }
    }
}

/// The Updates pane's status: what's installed, what was found, and the one next action.
struct UpdateCard: View {
    @ObservedObject var model: LauncherModel
    @ObservedObject var hosting: HostingModel
    @Environment(\.palette) private var palette
    private static let cardHeight: CGFloat = 104
    var body: some View {
        let shape = RoundedRectangle(cornerRadius: 20, style: .continuous)
        VStack(alignment: .leading, spacing: 0) {
            HStack(spacing: 18) {
                BrandMark().frame(width: 64, height: 64).accessibilityHidden(true)
                VStack(alignment: .leading, spacing: 4) {
                    Text(title).font(.system(size: 17, weight: .semibold)).foregroundStyle(palette.heading).fixedSize(horizontal: false, vertical: true)
                    Text(subtitle).font(.system(size: 13)).foregroundStyle(palette.secondary).fixedSize(horizontal: false, vertical: true)
                }
                .frame(maxWidth: .infinity, alignment: .leading)
                .accessibilityElement(children: .combine).accessibilityAddTraits(.isStaticText)
                ViewThatFits(in: .horizontal) {
                    HStack(spacing: 10) { actions }.fixedSize(horizontal: true, vertical: false)
                    VStack(alignment: .trailing, spacing: 8) { actions }
                }
            }
            .padding(.leading, 20).padding(.trailing, (Self.cardHeight - ControlMetrics.action) / 2)
            .frame(minHeight: Self.cardHeight)
            if !affected.isEmpty {
                Divider().overlay(palette.separator)
                HStack(alignment: .top, spacing: 12) {
                    Image(systemName: "exclamationmark.triangle")
                        .foregroundStyle(palette.accent).accessibilityHidden(true)
                    VStack(alignment: .leading, spacing: 5) {
                        ForEach(affected) { server in
                            Text(server.summary).fontWeight(.semibold).foregroundStyle(palette.heading)
                        }
                        Text("Installing reopens the launcher and stops your \(affected.count == 1 ? "server" : "servers").")
                            .foregroundStyle(palette.secondary)
                    }
                    .fixedSize(horizontal: false, vertical: true)
                }
                .font(.system(size: 13))
                .padding(.horizontal, 20).padding(.vertical, 12)
            }
        }
        .frame(maxWidth: .infinity, minHeight: Self.cardHeight)
        .background(palette.panel, in: shape)
        .overlay(shape.strokeBorder(palette.panelStroke, lineWidth: 1))
        .shapeAudit(.container, .rounded(20), "update status")
        .accessibilityElement(children: .contain)
    }
    private var affected: [UpdateHostedServer] {
        guard case .ready(_, true) = model.updateState else { return [] }
        return model.updateHostedServers
    }
    private var checked: String { model.lastUpdateCheck.map { "Last checked " + SettingsText.when($0) + "." } ?? "Not checked yet." }
    private var title: String {
        switch model.updateState {
        case .notChecked: "CoD2 Unbound \(model.version)"
        case .checking: "Checking for updates…"
        case .upToDate: "CoD2 Unbound \(model.version) is up to date"
        case .ready(let version, let installable): installable ? "CoD2 Unbound \(version) is ready to install" : "CoD2 Unbound \(version.isEmpty ? "update" : version) is available"
        case .installing: "Installing CoD2 Unbound \(model.updateOffer?.version ?? "")"
        case .failed: model.updateFailedStage == .install ? UpdateWords.installFailed : "Couldn’t check for updates"
        case .updated(let version, _): UpdateWords.updated(version)
        }
    }
    private var subtitle: String {
        switch model.updateState {
        case .notChecked: checked
        case .checking: "Asking for the latest release."
        case .upToDate: checked
        case .ready(_, let installable):
            installable ? "A \(SettingsText.bytes(Int64(model.updateOffer?.archiveSize ?? 0))) download." +
                (affected.isEmpty ? " Installing takes a few seconds and reopens the launcher." : "")
                : "It can’t be installed from here. Download it from its release page."
        case .installing(let message): message
        case .failed: model.updateFailedStage == .install ? UpdateWords.unchanged(model.version) : "\(checked) You have \(model.version)."
        case .updated(_, let previous): UpdateWords.updatedDetail(before: previous, checked: checked)
        }
    }
    @ViewBuilder private var actions: some View {
        switch model.updateState {
        case .checking, .installing:
            ProgressView().controlSize(.small).accessibilityLabel(model.updateMessage)
            if model.canCancelUpdate { Button("Cancel", action: model.cancelUpdate).glassAction().actionControlSize() }
        case .ready(_, let installable):
            if !model.updateNotes.isEmpty { Button("What’s New", action: model.showWhatsNew).glassAction().actionControlSize() }
            if installable {
                Button(affected.isEmpty ? "Install and Relaunch" : affected.count == 1 ? "Stop Server and Install…" : "Stop Servers and Install…",
                       action: model.installUpdate).prominentAction().actionControlSize().disabled(model.gameRunning)
            }
            else { Button("Open Release Page") { NSWorkspace.shared.open(model.releaseURL ?? AppUpdate.releases) }.prominentAction().actionControlSize() }
        case .failed:
            Button(UpdateWords.tryAgain, action: model.retryUpdate).glassAction().actionControlSize()
        case .updated:
            Button(UpdateWords.whatsNew, action: model.showInstalledNotes).glassAction().actionControlSize()
            Button(UpdateWords.checkNow, action: model.checkUpdates).glassAction().actionControlSize()
        case .notChecked, .upToDate:
            Button(UpdateWords.checkNow, action: model.checkUpdates).glassAction().actionControlSize()
        }
    }
}

/// Home's release status and actions, as before the redesign (ship-home-library may replace this with its pill).
struct UpdateStatusView: View {
    @ObservedObject var model: LauncherModel
    @Environment(\.palette) private var palette
    var body: some View {
        VStack(alignment: .leading, spacing: 12) {
            HStack(alignment: .top, spacing: 10) {
                if model.checkingUpdates || model.installingUpdate { ProgressView().controlSize(.small).accessibilityLabel(model.updateMessage) }
                else { Image(systemName: model.updateError ? "exclamationmark.triangle" : model.releaseURL != nil ? "arrow.down.circle" : model.updateWasChecked ? "checkmark.circle" : "arrow.clockwise").foregroundStyle(model.updateError ? palette.negative : palette.secondary).accessibilityHidden(true) }
                VStack(alignment: .leading, spacing: 4) {
                    Text("CoD2 Unbound \(model.version)").font(.system(size: 14, weight: .semibold)).foregroundStyle(palette.heading)
                    Text(model.updateMessage).font(.system(size: 13)).foregroundStyle(palette.secondary).fixedSize(horizontal: false, vertical: true)
                }
            }
            ViewThatFits(in: .horizontal) {
                HStack(spacing: 10) { actions }
                VStack(alignment: .leading, spacing: 10) { actions }
            }
        }
        .frame(maxWidth: .infinity, alignment: .leading)
        .accessibilityElement(children: .contain)
    }
    @ViewBuilder private var actions: some View {
        if model.updateOffer != nil {
            Button("Install Update", action: model.installUpdate).glassAction().disabled(model.installingUpdate || model.checkingUpdates || model.gameRunning)
                .help("Download this version, check it and replace the app. CoD2 Unbound restarts.")
        } else {
            Button(model.checkingUpdates ? "Checking…" : "Check for Updates…", action: model.checkUpdates).glassAction().disabled(model.checkingUpdates)
        }
        if let url = model.releaseURL { Link("View Release", destination: url).font(.system(size: 13)).foregroundStyle(palette.link) }
    }
}

// MARK: - Advanced

struct AdvancedPane: View {
    @ObservedObject var model: LauncherModel
    @Environment(\.palette) private var palette
    @State private var copied: (text: String, copied: Bool)?
    var body: some View {
        SettingsPaneScroll {
            FormSection("Extra launch options") { LaunchOptionsEditor(model: model) }
            FormSection("Troubleshooting") {
                FormGroup {
                    FormRow("Logs", detail: "The last 10 game sessions, up to 20 MiB on this Mac. Show in Finder selects the latest.") {
                        Button("Show in Finder", action: model.showLogsInFinder).glassAction().controlSize(.large)
                        Button("Copy Last Game Log") { copied = model.copyLastGameLog() }.glassAction().controlSize(.large)
                    }
                    FormRow("Warnings you dismissed", detail: warningsDetail) {
                        Button("Reset Warnings", action: model.resetWarnings).glassAction().controlSize(.large).disabled(model.settings.dismissedWarnings.isEmpty)
                    }
                    FormRow("Launcher settings", detail: "Returns everything in this window to how it started. Loadouts, demos, screenshots and your CD key stay.") {
                        Button("Reset Settings…", action: model.requestResetSettings).destructiveAction().controlSize(.large)
                    }
                }
            } footer: {
                VStack(alignment: .leading, spacing: 6) {
                    if let copied {
                        Label(copied.text, systemImage: copied.copied ? "doc.on.clipboard" : "info.circle").foregroundStyle(palette.secondary)
                            .accessibilityAddTraits(.isStaticText)
                    }
                    SettingsFeedbackLine(model: model, pane: .advanced).padding(.horizontal, -6)
                }
            }
            FormGroup {
                FormRow("Uninstall CoD2 Unbound", detail: "Moves the app to the Trash. You choose whether your loadouts, demos and screenshots stay.") {
                    Button("Uninstall…", action: model.openUninstall).glassAction().controlSize(.large).disabled(!model.canUninstall)
                }
            }
        }
        .sheet(isPresented: Binding(get: { model.uninstall != nil }, set: { if !$0 { model.cancelUninstall() } })) { UninstallSheet(model: model).sheetShapeAudit() }
        .onChange(of: copied?.text) { if let text = copied?.text { NSAccessibility.post(element: NSApp as Any, notification: .announcementRequested, userInfo: [.announcement: text]) } }
    }
    private var warningsDetail: String {
        let count = model.settings.dismissedWarnings.count
        return "Brings back every “Don’t ask again” prompt." + (count == 0 ? " None are turned off now." : count == 1 ? " One is turned off now." : " \(count) are turned off now.")
    }
}

/// Extra launch options: one per line, kept as typed, checked as you type.
private struct LaunchOptionsEditor: View {
    @ObservedObject var model: LauncherModel
    @Environment(\.palette) private var palette
    @State private var cleared: String?
    var body: some View {
        let shape = RoundedRectangle(cornerRadius: 20, style: .continuous)
        let text = model.advancedDraft ?? model.settings.advanced
        VStack(alignment: .leading, spacing: 10) {
            TextEditor(text: Binding(get: { model.advancedDraft ?? model.settings.advanced }, set: model.editAdvancedOptions))
                .font(.typewriter(13)).scrollContentBackground(.hidden)
                .autocorrectionDisabled()
                .padding(.horizontal, 8).padding(.vertical, 8)
                .frame(height: 96)
                .background(palette.well, in: RoundedRectangle(cornerRadius: 12, style: .continuous))
                .overlay(RoundedRectangle(cornerRadius: 12, style: .continuous).stroke(model.advancedError == nil ? palette.wellStroke : palette.negative, lineWidth: 1))
                .shapeAudit(.inset, .rounded(12), "dvar editor")
                .accessibilityLabel("Extra launch options, one per line")
                // A box of several lines types Tab, and it takes the focus first: the rest of the page was out of the keyboard's reach.
                .onKeyPress(keys: [.tab, KeyEquivalent("\u{19}")]) { press in
                    guard let window = NSApp.currentEvent?.window ?? NSApp.keyWindow else { return .ignored }
                    if press.modifiers.contains(.shift) { window.selectPreviousKeyView(nil) } else { window.selectNextKeyView(nil) }
                    return .handled
                }
            if let error = model.advancedError {
                Label(error, systemImage: "exclamationmark.triangle").font(.system(size: 12)).foregroundStyle(palette.negative)
                    .fixedSize(horizontal: false, vertical: true).accessibilityAddTraits(.isStaticText)
                Text("Your last valid options still apply.").font(.system(size: 12)).foregroundStyle(palette.secondary)
            } else if !model.advancedIgnoredLines.isEmpty {
                // MARK: - ship-integrate
                let lines = model.advancedIgnoredLines.map(String.init).joined(separator: ", ")
                let subject = model.advancedIgnoredLines.count == 1 ? "The option on line" : "The options on lines"
                let explanation = model.advancedIgnoredLines.count == 1
                    ? "comes from your loadout and is ignored here. Change it in Configs."
                    : "come from your loadout and are ignored here. Change them in Configs."
                Label("\(subject) \(lines) \(explanation)",
                      systemImage: "info.circle").font(.system(size: 12)).foregroundStyle(palette.caution).fixedSize(horizontal: false, vertical: true)
                    .accessibilityAddTraits(.isStaticText)
            }
            HStack(alignment: .center, spacing: 12) {
                Text(cleared == nil ? "Passed to the game when it starts, one per line. For experts: a wrong option can stop the game from starting." : "Cleared.")
                    .font(.system(size: 12)).foregroundStyle(palette.tertiary).fixedSize(horizontal: false, vertical: true)
                    .frame(maxWidth: .infinity, alignment: .leading)
                if let previous = cleared {
                    Button("Undo") { model.editAdvancedOptions(previous); cleared = nil }.glassAction().controlSize(.large)
                } else {
                    Button("Clear") { cleared = text; model.editAdvancedOptions("") }.glassAction().controlSize(.large).disabled(text.isEmpty)
                }
            }
        }
        .padding(20)
        .background(palette.panel, in: shape)
        .overlay(shape.strokeBorder(palette.panelStroke, lineWidth: 1))
        .shapeAudit(.container, .rounded(20), "launch options")
    }
}

// MARK: - About

struct AboutPane: View {
    @ObservedObject var model: LauncherModel
    @Environment(\.palette) private var palette
    @State private var copied = false
    var body: some View {
        SettingsPaneScroll(showOverflow: true) {
            HStack(alignment: .center, spacing: 22) {
                BrandMark().frame(width: 112, height: 112).shadow(color: .black.opacity(palette.dark ? 0.45 : 0.18), radius: 16, y: 8).accessibilityHidden(true)
                VStack(alignment: .leading, spacing: 8) {
                    Text("COD2 UNBOUND").font(.stencil(50)).tracking(1).lineLimit(1).minimumScaleFactor(0.6).foregroundStyle(palette.heading)
                        .accessibilityLabel("CoD2 Unbound").accessibilityAddTraits(.isHeader)
                    HStack(spacing: 8) {
                        HStack(spacing: 6) {
                            Text("Version \(model.version)").font(.system(size: 14)).foregroundStyle(palette.secondary)
                            if !model.build.isEmpty { Text("(\(model.build))").font(.typewriter(13)).foregroundStyle(palette.tertiary) }
                        }
                        .accessibilityElement(children: .combine).accessibilityAddTraits(.isStaticText)
                        Button { model.copyVersionInfo(); copied = true } label: {
                            Label(copied ? "Copied" : "Copy Version Info", systemImage: copied ? "checkmark" : "doc.on.doc")
                        }
                        .glassAction().controlSize(.regular)
                        .help("Copy the version, game versions, macOS, Mac model, shaders and display, as Report a Problem shows them")
                        .task(id: copied) { if copied { try? await Task.sleep(for: .seconds(2)); copied = false } }
                        Button(action: model.saveProblemReport) { Label(ProblemReportWords.action, systemImage: "ladybug") }
                            .glassAction().controlSize(.regular)
                    }
                    Text("Call of Duty 2 multiplayer, on every platform. Free and open source. You bring your own copy of the game.")
                        .font(.system(size: 13)).foregroundStyle(palette.secondary).frame(maxWidth: 520, alignment: .leading).fixedSize(horizontal: false, vertical: true)
                }
            }
            .padding(.horizontal, 4).padding(.top, 4)
            AboutFacts(model: model)
            HStack(spacing: 8) {
                Button(action: model.openReleaseNotes) { AboutLabel("Release Notes", "doc.text") }.glassAction().actionControlSize()
                Button(action: model.openWebsite) { AboutLabel("Website", "globe") }.glassAction().actionControlSize()
                Button(action: model.reportProblem) { AboutLabel("Report a Problem…", "ladybug") }.glassAction().actionControlSize()
                Button(action: model.showAcknowledgements) { AboutLabel("Acknowledgements", "person.2") }.glassAction().actionControlSize()
                Spacer(minLength: 8)
                Button("Check for Updates…") { model.settingsPane = .updates; model.checkUpdates() }.glassAction().actionControlSize()
                    .disabled(model.checkingUpdates || model.installingUpdate)
            }
            if let link = TipPage.link {
                FormGroup {
                    FormRow(TipPage.title, detail: "\(TipPage.body) \(TipPage.opens)") {
                        Button(TipPage.action) { NSWorkspace.shared.open(link) }.glassAction().controlSize(.regular)
                    }
                }
            }
            FormSection("Built on") {
                FormGroup {
                    ForEach(AboutCredits.rows(metal: model.offersRenderers), id: \.name) { row in CreditRow(name: row.name, what: row.what, licence: row.licence) }
                }
            }
            Text("Call of Duty is a registered trademark of Activision Publishing, Inc. CoD2 Unbound is a community project and is not affiliated with or endorsed by Activision. No game content is included.")
                .font(.system(size: 12)).foregroundStyle(palette.tertiary).fixedSize(horizontal: false, vertical: true).padding(.horizontal, 6)
        }
    }
}

/// An About button's label: its symbol in a fixed box, so every button in the row is the same height.
private struct AboutLabel: View {
    var title: String
    var symbol: String
    init(_ title: String, _ symbol: String) { self.title = title; self.symbol = symbol }
    var body: some View {
        Label { Text(title) } icon: { Image(systemName: symbol).imageScale(.small).frame(width: 16, height: 14) }
    }
}

/// About's three facts. The graphics line says what the next game draws with: Metal, or OpenGL and whether
/// the player's original shaders are built.
private struct AboutFacts: View {
    @ObservedObject var model: LauncherModel
    @Environment(\.palette) private var palette
    var body: some View {
        let shape = RoundedRectangle(cornerRadius: 20, style: .continuous)
        let versions = model.installedEngineNames
        HStack(spacing: 0) {
            fact("Game versions", versions.joined(separator: " · "), versions.count > 1 ? "Both included" : "Original 1.3 isn’t in this copy", edge: false)
            fact("Requires", "macOS 26 or later", "Apple silicon", edge: true)
            if model.drawsWithMetal {
                fact("Graphics", "Metal", "OpenGL stays as a choice in Settings", edge: true)
            } else {
                fact("Graphics", model.approximate ? "OpenGL, approximate shaders" : "OpenGL, original look",
                     model.approximate ? "Setup builds the original ones from your game"
                        : model.offersRenderers ? "Metal is a choice in Settings" : "Metal isn’t in this copy of the app", edge: true)
            }
        }
        .background(palette.panel, in: shape)
        .overlay(shape.strokeBorder(palette.panelStroke, lineWidth: 1))
        .shapeAudit(.container, .rounded(20), "about facts")
    }
    private func fact(_ key: String, _ value: String, _ detail: String, edge: Bool) -> some View {
        VStack(alignment: .leading, spacing: 5) {
            GroupLabel(key, header: false)
            Text(value).font(.system(size: 14, weight: .semibold)).foregroundStyle(palette.text).fixedSize(horizontal: false, vertical: true)
            Text(detail).font(.system(size: 12)).foregroundStyle(palette.tertiary).fixedSize(horizontal: false, vertical: true)
        }
        .padding(.vertical, 14).padding(.horizontal, 20)
        .frame(maxWidth: .infinity, maxHeight: .infinity, alignment: .topLeading)
        .overlay(alignment: .leading) { if edge { Rectangle().fill(palette.separator).frame(width: 1) } }
        .accessibilityElement(children: .combine)
        .accessibilityAddTraits(.isStaticText)
    }
}

/// About › Built on: what the app is made from, in short (Acknowledgements has every licence in full).
enum AboutCredits {
    /// `metal`: this app carries the engines that draw with Metal, and so the library they use.
    static func rows(metal: Bool) -> [(name: String, what: String, licence: String?)] {
        var rows: [(name: String, what: String, licence: String?)] = [
            ("opencod2", "The reconstructed engine this port is built on.", "No licence"),
            ("CoD2x", "The community patch multiplayer runs on. Rebuilt from how it behaves; none of its code ships.", nil),
            ("vkd3d", "Compiles the game’s own shaders on your Mac.", "LGPL-2.1"),
            ("SDL", "Windows, input and sound for the game.", "Zlib"),
            ("Typefaces", "Big Shoulders Stencil and Courier Prime.", "OFL-1.1"),
        ]
        if metal { rows.insert(("mtld3d", "Draws the game with Metal.", "Zlib"), at: 3) }
        return rows
    }
}

private struct CreditRow: View {
    var name: String
    var what: String
    var licence: String?
    @Environment(\.palette) private var palette
    var body: some View {
        HStack(alignment: .center, spacing: 16) {
            Text(name).font(.system(size: 14, weight: .semibold)).foregroundStyle(palette.text).frame(width: 170, alignment: .leading)
                .fixedSize(horizontal: false, vertical: true)
            Text(what).font(.system(size: 13)).foregroundStyle(palette.secondary).frame(maxWidth: .infinity, alignment: .leading)
                .fixedSize(horizontal: false, vertical: true)
            if let licence { Badge(licence) }
        }
        .padding(.horizontal, FormMetrics.rowInset(.panel)).padding(.vertical, 11)
        .frame(minHeight: 42)
        .overlay(alignment: .top) { Rectangle().fill(palette.separator).frame(height: 1) }
        .accessibilityElement(children: .combine)
        .accessibilityAddTraits(.isStaticText)
    }
}

// MARK: - Shared with Config Studio (moved from the old Settings page)

/// Ammo-crate frame-cap quick picks (`FrameCap.presets`) and a custom value from 0 (no cap) to 1000.
struct FrameRateCrates: View {
    @Binding var fps: Int
    @Binding var custom: Bool
    @Environment(\.palette) private var palette
    @Environment(\.accessibilityReduceMotion) private var reduceMotion
    var body: some View {
        LazyVGrid(columns: [GridItem(.adaptive(minimum: 104), spacing: 10)], alignment: .leading, spacing: 10) {
            ForEach(FrameCap.presets, id: \.value) { preset in
                crate("\(preset.value)", preset.caption, selected: !custom && fps == preset.value) { fps = preset.value; custom = false }
            }
            if custom {
                VStack(alignment: .leading, spacing: 6) {
                    TextField("FPS", value: Binding(get: { fps }, set: { fps = min(1000, max(0, $0)) }), format: .number.grouping(.never)).textFieldStyle(.plain)
                        .font(.stencil(34)).foregroundStyle(palette.accent).frame(height: 34)
                        .accessibilityLabel("Custom frame cap, 0 to 1000 frames per second, 0 for no cap")
                    Text("fps · \(FrameCap.customCaption(fps))").font(.system(size: 11)).foregroundStyle(palette.secondary)
                }
                .crateStyle(selected: true, palette: palette)
            } else {
                Button { withAnimation(reduceMotion ? nil : .launcherSpring) { custom = true } } label: {
                    VStack(alignment: .leading, spacing: 6) {
                        Text("—").font(.stencil(34)).foregroundStyle(palette.numeral).frame(height: 34)
                        Text("Custom value").font(.system(size: 11)).foregroundStyle(palette.secondary)
                    }
                    .crateStyle(selected: false, palette: palette)
                }
                .buttonStyle(.plain)
                .accessibilityLabel("Custom frame cap")
            }
        }
    }
    private func crate(_ number: String, _ caption: String, selected: Bool, action: @escaping () -> Void) -> some View {
        Button(action: action) {
            VStack(alignment: .leading, spacing: 6) {
                Text(number).font(.stencil(34)).tracking(0.68).foregroundStyle(selected ? palette.accent : palette.numeral).frame(height: 34)
                Text("fps · \(caption)").font(.system(size: 11)).foregroundStyle(palette.secondary).lineSpacing(1.5).fixedSize(horizontal: false, vertical: true)
            }
            .crateStyle(selected: selected, palette: palette)
        }
        .buttonStyle(.plain)
        .accessibilityLabel("\(number) frames per second, \(caption)")
        .accessibilityAddTraits(selected ? .isSelected : [])
    }
}

private extension View {
    func crateStyle(selected: Bool, palette: Palette) -> some View {
        self.padding(.vertical, 14).padding(.horizontal, 16)
            .frame(maxWidth: .infinity, minHeight: 112, alignment: .topLeading)
            .background(selected ? palette.selection : palette.crate, in: RoundedRectangle(cornerRadius: 16, style: .continuous))
            .overlay(RoundedRectangle(cornerRadius: 16, style: .continuous).stroke(selected ? palette.selectionStroke : palette.wellStroke, lineWidth: 1))
            .contentShape(RoundedRectangle(cornerRadius: 16, style: .continuous))
            .shapeAudit(.container, .rounded(16), "crate")
    }
}
