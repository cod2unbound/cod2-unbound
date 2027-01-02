import SwiftUI
import AppKit
import Carbon.HIToolbox

/// Protect typed keys from other processes while the entry field has focus.
@MainActor enum SecureKeyEntry {
    private static var active = false
    static func set(_ on: Bool) {
        guard on != active else { return }
        active = on
        _ = on ? EnableSecureEventInput() : DisableSecureEventInput()
    }
}

/// Setup (the Setup boards): seven steps (eight while usage data is asked) over the dusk scene, each a heading and one card,
/// with Back, the progress dots and the step's actions in the glass bar at the bottom.
struct SetupView: View {
    @ObservedObject var model: LauncherModel
    @Environment(\.palette) var palette
    @Environment(\.accessibilityReduceMotion) private var reduceMotion
    fileprivate enum Focus: Hashable { case folder, key, primary }
    @FocusState private var focus: Focus?
    @State private var dropTarget = false
    /// Where this view's top sits in the window (below the title bar), so the steps keep the board's grid.
    @State private var windowTop: CGFloat = 0
    static let panelWidth: CGFloat = 660
    /// Every step after the welcome keeps its heading at one height (128 points from the window's top),
    /// so nothing jumps as you move through setup; the welcome is centred above the bar.
    static let headingTop: CGFloat = 128, barRoom: CGFloat = 84

    var body: some View {
        ZStack(alignment: .bottom) {
            GeometryReader { proxy in
                let welcome = model.setupStep == .welcome
                ScrollView {
                    VStack(spacing: 12) { content }
                        .frame(maxWidth: .infinity)
                        .padding(.horizontal, 24)
                        .padding(.top, welcome ? 16 : max(16, Self.headingTop - windowTop))
                        .padding(.bottom, Self.barRoom + 16 + (welcome ? windowTop : 0))
                        .frame(minHeight: proxy.size.height, alignment: welcome ? .center : .top)
                }
                .scrollBounceBehavior(.basedOnSize)
                .onGeometryChange(for: CGFloat.self, of: { $0.frame(in: .global).minY }) { windowTop = max(0, $0) }
            }
            SetupBar(model: model, focus: $focus)
                .padding(.bottom, 22).padding(.horizontal, 24)
        }
        .disabled(model.discs?.busy == true)
        .background { SetupBackdrop().ignoresSafeArea() }
        .task(id: model.step * 8 + (model.replacingKey ? 1 : 0) + (model.shaderBusy ? 2 : 0) + (model.steamActive ? 4 : 0)) {
            // The new step must be mounted before its focus target can accept focus.
            focus = nil
            try? await Task.sleep(for: .milliseconds(250))
            if !Task.isCancelled { focusStep() }
        }
        .onChange(of: focus) { _, value in SecureKeyEntry.set(value == .key && !model.snapshot) }
        .onDisappear { SecureKeyEntry.set(false) }
        .onExitCommand { if model.canCancelSetup { model.cancelSetup() } }
        .sheet(isPresented: $model.setupConfigReviewPresented) {
            if let review = model.setupConfig.review {
                ImportReviewSheet(review: review, studio: model.studio,
                                  close: { model.setupConfigReviewPresented = false },
                                  acceptForSetup: model.acceptSetupConfig)
                    .environment(\.palette, palette.onSystemSheet)
                    .environment(\.shapeAudit, nil)
            }
        }
        .animation(.easeInOut(duration: reduceMotion ? 0.15 : 0.22), value: model.step)
    }
    private func focusStep() {
        switch model.setupStep {
        case .data where model.steamActive: focus = model.steam.phase == .offer || model.steam.phase == .done ? .primary : nil
        case .crash, .usage: focus = nil  // neither answer is the default
        case .data where model.dataPath.isEmpty || !model.dataError.isEmpty: focus = .folder
        case .key where !model.keyVerified || model.replacingKey: focus = .key
        case .yours: break  // the name field takes the focus itself (LauncherTextField's autofocus)
        default: focus = .primary
        }
    }
    @ViewBuilder private var content: some View {
        Group {
            switch model.setupStep {
            case .welcome: welcome
            case .data:
                if let selection = model.discs {
                    let hint = selection.busy ? "Keep the disc in the drive until Setup finishes reading it." :
                        selection.plan?.canEject == true && model.setupError.isEmpty ? "You can eject this disc now. Setup keeps a temporary copy until you install or cancel." :
                        "Choose your DVD or add your CDs one at a time. You can also use folders copied from the discs."
                    head("Install from discs", hint)
                    discPanel(selection)
                } else if model.steamActive {
                    head(model.steamHeading.title, model.steamHeading.detail)
                    steamPanel
                } else {
                    head(model.dataPath.isEmpty || !model.dataError.isEmpty ? "Find your game data" : "Game data found",
                         "Choose an installed copy to use it where it is, or copy the game from your discs.")
                    dataPanel
                    if !model.dataError.isEmpty { discButton }
                }
            case .key: head("Enter your CD key", "The 20-character key that came with your game. It unlocks multiplayer on official and CoD2x servers.")
                keyPanel
            case .shaders: head(model.shaderBusy || model.shaderFailed ? "Building the original shaders" : "Original shaders are ready",
                                "Lighting, sky and water as the game draws them on Windows, built on this Mac from your own game files.")
                shaderPanel
            case .yours: head("Make it yours", "Your own config if you have one, your name, and how the game fills your screen. Skip this and you start with the game’s defaults.")
                yoursPanel
            case .crash: head("Send crash reports?", "If the game crashes or stops responding, CoD2 Unbound can send this project a report of what went wrong. It is how problems on Macs like yours get found and fixed. The choice is yours.")
                crashPanel
            case .usage: head(UsageDataQuestion.setupTitle, UsageDataQuestion.setupDetail)
                usagePanel
            case .ready: head("You’re ready to play", "Everything the game needs is in place.")
                readyPanel
            }
            // The Steam offer shows it under the folder it is about.
            if !model.setupError.isEmpty, !(model.setupStep == .data && model.steam.phase == .offer) {
                Banner(.error, symbol: "exclamationmark.triangle", message: model.setupError).frame(width: Self.panelWidth)
            }
        }
        .transition(.opacity)
    }

    // MARK: Pieces
    func head(_ title: String, _ detail: String) -> some View {
        VStack(spacing: 12) {
            // The bar shows the progress; the eyebrow names the step.
            Eyebrow(text: model.setupStep.title)
            Text(title).font(.system(size: 30, weight: .bold)).foregroundStyle(palette.inkOnArt).multilineTextAlignment(.center)
                .accessibilityAddTraits(.isHeader)
            Text(detail).font(.system(size: 15)).foregroundStyle(palette.inkOnArt.opacity(0.82)).multilineTextAlignment(.center)
                .lineSpacing(3).frame(maxWidth: 560).fixedSize(horizontal: false, vertical: true)
        }
        .padding(.bottom, 14)
    }
    /// The card under each heading (radius 22). Its default 6-point inset keeps a 16-point group or
    /// well concentric; a 28-point button in a corner sits 8 in (`cornered`).
    func panel<Content: View>(spacing: CGFloat = 12, padding: CGFloat = 6, @ViewBuilder _ content: () -> Content) -> some View {
        VStack(alignment: .leading, spacing: spacing) { content() }
            .padding(padding)
            .frame(width: Self.panelWidth, alignment: .leading)
            .contentSurface(RoundedRectangle(cornerRadius: 22, style: .continuous))
    }
    func group<Content: View>(@ViewBuilder _ content: () -> Content) -> some View {
        VStack(spacing: 0) { content() }
            .background(palette.well, in: RoundedRectangle(cornerRadius: 16, style: .continuous))
            .overlay(RoundedRectangle(cornerRadius: 16, style: .continuous).strokeBorder(palette.wellStroke, lineWidth: 1))
            .shapeAudit(.container, .rounded(16), "setup group")
    }
    func symbolTile(_ name: String, negative: Bool = false) -> some View {
        Image(systemName: name).font(.system(size: 15, weight: .medium)).foregroundStyle(negative ? palette.negative : palette.accent)
            .frame(width: 30, height: 30)
            .background(palette.selection, in: RoundedRectangle(cornerRadius: 8, style: .continuous))
            .accessibilityHidden(true)
    }
    /// A group row. With `control`, the row is 60 tall so its 28-point button sits 16 from the top,
    /// bottom and side, clear of the group's 16-point corner.
    func row<Trailing: View>(_ symbol: String, _ title: String, _ detail: String, mono: Bool = false, negative: Bool = false,
                                     control: Bool = false, @ViewBuilder trailing: () -> Trailing) -> some View {
        HStack(spacing: 12) {
            symbolTile(symbol, negative: negative)
            VStack(alignment: .leading, spacing: 3) {
                Text(title).font(mono ? .typewriter(14, bold: true) : .system(size: 14, weight: .semibold))
                    .foregroundStyle(palette.text).lineLimit(mono ? 1 : 2).truncationMode(.middle)
                Text(detail).font(.system(size: 12)).foregroundStyle(palette.secondary).fixedSize(horizontal: false, vertical: true)
            }
            .accessibilityElement(children: .combine).accessibilityAddTraits(.isStaticText)
            Spacer(minLength: 8)
            trailing()
        }
        .padding(.horizontal, 16).padding(.vertical, 10).frame(minHeight: control ? 60 : 56)
    }
    func cornered<Content: View>(@ViewBuilder _ content: () -> Content) -> some View { content().padding(2) }
    func divider(inset: CGFloat = 58) -> some View { Rectangle().fill(palette.separator).frame(height: 1).padding(.leading, inset) }
    func note(_ text: String, symbol: String? = nil) -> some View {
        HStack(alignment: .firstTextBaseline, spacing: 6) {
            if let symbol { Image(systemName: symbol).font(.system(size: 11)).accessibilityHidden(true) }
            Text(text).fixedSize(horizontal: false, vertical: true)
        }
        .font(.system(size: 12)).foregroundStyle(palette.secondary)
        .accessibilityElement(children: .combine).accessibilityAddTraits(.isStaticText)
    }

    // MARK: Welcome
    private var welcome: some View {
        VStack(spacing: 12) {
            BrandMark().frame(width: 124, height: 124).shadow(color: .black.opacity(0.35), radius: 18, y: 8)
            Eyebrow(text: "Reporting for duty").padding(.top, 14)
            Text("Welcome to CoD2 Unbound").font(.system(size: 40, weight: .bold)).foregroundStyle(palette.inkOnArt).multilineTextAlignment(.center)
                .accessibilityAddTraits(.isHeader)
            Text("Call of Duty 2, running natively on your Mac. Setup takes about two minutes and uses your own copy of the game.")
                .font(.system(size: 15)).foregroundStyle(palette.inkOnArt.opacity(0.82)).multilineTextAlignment(.center).lineSpacing(3)
                .frame(maxWidth: 560).fixedSize(horizontal: false, vertical: true)
            panel(padding: 6) {
                group {
                    row("folder", "Your Call of Duty 2 folder", "From a Windows, Steam or Mac 1.3 install. Used where it is, never changed.") { EmptyView() }
                    divider()
                    row("key", "Your CD key", "The 20 characters that came with the game. Needed for online play.") { EmptyView() }
                    divider()
                    row("circle.lefthalf.filled", "About a minute for shaders", "Built once on this Mac so the game looks as it does on Windows.") { EmptyView() }
                }
            }
            .padding(.top, 14)
            note("Nothing leaves this Mac during setup.", symbol: "lock").padding(.top, 6)
        }
    }

    private func discPanel(_ selection: DiscSelection) -> some View {
        let missing = selection.plan?.missing ?? GameArchives.names
        let detail = missing.isEmpty ? GameFilesWords.about(selection.plan?.bytes ?? 0) :
            missing == ["iw_15.iwd"] && selection.plan?.needsVolume != true ? "Add the version 1.3 folder with iw_15.iwd." :
            "Add another disc or a folder from your copy."
        return panel {
            group {
                row("opticaldisc", "\(16 - missing.count) of 16 game archives found", detail, control: true) {
                    Button("Add Disc…") { model.pickDisc() }.glassAction().controlSize(.large)
                }
                divider()
                row("folder", "Save to", selection.destination.map { PathDisplay.short($0.path) } ?? "Choose a folder for the new copy.", control: true) {
                    Button("Choose Folder…") { model.pickDisc(destination: true) }.glassAction().controlSize(.large)
                }
            }
            HStack {
                if selection.busy { ProgressView().controlSize(.small); Text("Checking game files…") }
                Spacer()
                Button("Cancel") { model.discs = nil; model.setupError = "" }.glassAction().actionControlSize()
                Button("Install", action: model.installDiscs).glassAction().actionControlSize()
                    .disabled(!missing.isEmpty || selection.destination == nil)
            }.padding(.horizontal, 16).padding(.vertical, 6)
        }
    }

    // MARK: Game data
    private var discButton: some View {
        Button("Install from Discs…") { model.pickDisc() }.glassAction().actionControlSize()
    }

    @ViewBuilder private var dataPanel: some View {
        if !model.dataError.isEmpty {
            panel {
                group {
                    row("folder", PathDisplay.short(model.attemptedDataPath), model.dataProblemSummary,
                        mono: true, negative: true, control: true) {
                        Button("Choose Folder…", action: model.pickData).glassAction().controlSize(.large).focused($focus, equals: .folder)
                    }
                }
                cornered { Banner(.error, symbol: "exclamationmark.triangle", message: model.dataError) }
                if model.dataIsUnfinishedSteam {
                    cornered { Button("Finish the Download…", action: model.finishSteamDownload).glassAction().controlSize(.large) }
                } else if model.dataLook != nil {
                    cornered { Button("Check Again", action: model.checkDataAgain).glassAction().controlSize(.large) }
                }
            }
            .dropZone(model: model, targeted: $dropTarget)
        } else if !model.dataPath.isEmpty {
            panel {
                group {
                    row("folder", model.dataPathDisplay, model.dataFoundSummary, mono: true) { StatusLabel(.ready, "Game data found") }
                    divider()
                    note("Used where it is. Nothing is copied or changed. Configs, demos and screenshots get their own folder. The files are checked in the background; you can go on.")
                        .padding(.horizontal, 16).padding(.vertical, 12).frame(maxWidth: .infinity, alignment: .leading)
                }
                group {
                    row("checkmark.shield", "Check this Mac", model.setupCheck?.detail ?? "Check graphics, free space and the game files before saving.",
                        negative: model.setupCheck?.problem != nil, control: true) {
                        Button(model.setupCheck == nil ? "Check this Mac" : "Check Again") { model.checkThisMac() }.glassAction().controlSize(.large)
                    }
                }
                cornered {
                    HStack(spacing: 10) {
                        Button("Choose a Different Folder…", action: model.pickData).glassAction().actionControlSize().focused($focus, equals: .folder)
                        discButton
                    }.padding(.horizontal, 14)
                }
            }
            .dropZone(model: model, targeted: $dropTarget)
        } else {
            panel {
                VStack(spacing: 8) {
                    Image(systemName: "folder").font(.system(size: 34, weight: .light)).foregroundStyle(palette.accent).accessibilityHidden(true)
                    Text("Drag your Call of Duty 2 folder here").font(.system(size: 15, weight: .semibold)).foregroundStyle(palette.text)
                    Text("It’s the folder that contains “main”. Windows or Mac 1.3 data both work.").font(.system(size: 12)).foregroundStyle(palette.secondary)
                    HStack(spacing: 10) {
                        Button("Choose Folder…", action: model.pickData).glassAction().actionControlSize().focused($focus, equals: .folder)
                        discButton
                    }.padding(.top, 6)
                }
                .frame(maxWidth: .infinity).padding(.vertical, 16).padding(.horizontal, 20)
                .background(palette.well, in: RoundedRectangle(cornerRadius: 16, style: .continuous))
                .overlay(RoundedRectangle(cornerRadius: 16, style: .continuous)
                    .strokeBorder(dropTarget ? palette.accent : palette.wellStroke, style: StrokeStyle(lineWidth: dropTarget ? 2 : 1, dash: [6, 4])))
                .shapeAudit(.container, .rounded(16), "drop zone")
                .accessibilityElement(children: .contain)
                .accessibilityLabel("Drop zone for your Call of Duty 2 folder")
                group {
                    ForEach(Array([("Windows PC", "Copy the “Call of Duty 2” folder from Program Files to this Mac."),
                                   ("Steam", "Right-click the game, then Manage › Browse Local Files."),
                                   ("Mac release", "Open the Call of Duty 2 folder in Applications.")].enumerated()), id: \.offset) { index, item in
                        if index > 0 { Rectangle().fill(palette.separator).frame(height: 1).padding(.leading, 16) }
                        HStack(spacing: 12) {
                            Text(item.0).font(.system(size: 13, weight: .semibold)).foregroundStyle(palette.text).frame(width: 150, alignment: .leading)
                            Text(item.1).font(.system(size: 13)).foregroundStyle(palette.secondary).fixedSize(horizontal: false, vertical: true)
                            Spacer(minLength: 0)
                        }
                        .padding(.horizontal, 16).frame(minHeight: 44)
                        .accessibilityElement(children: .combine).accessibilityAddTraits(.isStaticText)
                    }
                }
                group {
                    if model.steamUnfinished != nil {
                        row("arrow.down.circle", "Your Steam download isn’t finished",
                            "What is there is kept; only the rest is fetched.", control: true) {
                            Button("Finish the Download…", action: model.resumeSteamUnfinished).glassAction().controlSize(.large)
                        }
                    } else {
                        row("arrow.down.circle", "Own it on Steam, but not installed anywhere?", "CoD2 Unbound can download your copy for you. About 3.7 GB.", control: true) {
                            Button("Download from Steam…", action: model.offerSteam).glassAction().controlSize(.large)
                        }
                    }
                }
                Link("Other ways to get the files", destination: URL(string: "https://cod2unbound.com/guides/mac")!)
                    .font(.system(size: 13)).foregroundStyle(palette.link).frame(maxWidth: .infinity).padding(.bottom, 8)
            }
            .dropZone(model: model, targeted: $dropTarget)
        }
    }

    // MARK: CD key
    @ViewBuilder private var keyPanel: some View {
        if model.keyVerified && !model.replacingKey {
            panel {
                group {
                    row("key", "A CD key is already stored on this Mac", "•••• •••• •••• •••• " + (model.storedKeyTail ?? "••••"), control: true) {
                        StatusLabel(.ready, KeyWords.fits)
                        Button("Replace…", action: model.replaceKey).glassAction().controlSize(.large)
                    }
                }
                note("Continue keeps this key. You never have to type it again to move on. " + KeyWords.online).padding(.horizontal, 18)
                note(PrivacyContacts.cdKeyNote, symbol: "lock").padding(.horizontal, 18).padding(.bottom, 8)
            }
        } else {
            let check = model.keyCheck
            // The 56-point capsule can't be concentric in the card's corner, so it sits 22 in; Paste rides
            // inside its trailing end, concentric with it (the board's Paste beside a 56-point field would
            // sit at a different height from it).
            panel(padding: 22) {
                TextField("CD key", text: Binding(get: { KeyFormat.display(model.keyInput) }, set: { model.keyInput = KeyFormat.display($0); model.setupError = "" }),
                              prompt: Text("XXXX XXXX XXXX XXXX XXXX").foregroundColor(palette.tertiary))
                        .textFieldStyle(.plain).font(.typewriter(22, bold: true)).tracking(2.6)
                        .foregroundStyle(palette.heading).autocorrectionDisabled().focused($focus, equals: .key)
                        .padding(.leading, 24).padding(.trailing, 100).frame(height: 56)
                        .background(palette.well, in: Capsule())
                        .overlay(Capsule().strokeBorder(check == .mismatch ? palette.negative : check == .verified ? palette.positive : focus == .key ? palette.accent : palette.wellStroke,
                                                        lineWidth: focus == .key || check == .mismatch || check == .verified ? 2 : 1))
                        .shapeAudit(.field, .capsule, "key field")
                        .onSubmit { if model.keyReady { model.nextSetup() } }
                        .accessibilityLabel("CD key, twenty characters")
                        .accessibilityValue(check == .mismatch ? "The checksum doesn’t match" : check == .verified ? KeyWords.fits : "")
                        .overlay(alignment: .trailing) {
                            Button("Paste", action: model.pasteKey).glassAction().actionControlSize().padding(.trailing, 10)
                        }
                switch check {
                case .mismatch:
                    Banner(.error, symbol: "exclamationmark.triangle", message: "The checksum doesn’t match. Check for a mistyped character: 0 and O, 1 and I are the usual ones.")
                case .verified:
                    VStack(alignment: .leading, spacing: 4) {
                        StatusLabel(.ready, KeyWords.fits + ".")
                        note(KeyWords.online)
                    }
                    .padding(.leading, 8)
                case .typing(let left):
                    note("\(left) character\(left == 1 ? "" : "s") to go. Spaces and dashes are fine.").padding(.leading, 8)
                case .blank:
                    note("Spaces and dashes are fine. Find it on the manual, the disc sleeve, or in Steam under Manage › CD keys.").padding(.leading, 8)
                }
                note(PrivacyContacts.cdKeyNote, symbol: "lock")
                    .padding(.horizontal, 8)
            }
        }
    }

    // MARK: Shaders
    @ViewBuilder private var shaderPanel: some View {
        if model.shaderBusy {
            let counted = model.shaderCount > 0
            panel(padding: 16) {
                VStack(alignment: .leading, spacing: 10) {
                    HStack {
                        Text(model.shaderMessage).font(.system(size: 14, weight: .semibold)).foregroundStyle(palette.text)
                        Spacer()
                        if counted {
                            Text("\(model.shaderCount) of \(LauncherModel.shaderTotal)").font(.system(size: 13)).foregroundStyle(palette.secondary).monospacedDigit()
                        }
                    }
                    .accessibilityElement(children: .combine).accessibilityAddTraits(.isStaticText)
                    ProgressBar("Building shaders", value: counted ? Double(model.shaderCount) / Double(LauncherModel.shaderTotal) : nil)
                        .accessibilityValue(counted ? "\(model.shaderCount) of \(LauncherModel.shaderTotal)" : "Starting")
                    note("Built once, on this Mac, from your own game files. Nothing is downloaded. You can keep this window in the background.")
                }
                .padding(8)
            }
        } else if model.shaderFailed {
            panel {
                cornered {
                    Banner(.error, symbol: "exclamationmark.triangle", title: "The original shaders couldn’t be built",
                           message: "The game still runs with approximate shaders, which lose clouds and most lighting detail. If you own the Mac version, its shaders work too.")
                }
                cornered {
                    HStack(spacing: 8) {
                        Button("Try Again") { model.prepareShaders() }.glassAction().controlSize(.large)
                        Button("Choose Mac Copy…", action: model.pickShaders).glassAction().controlSize(.large)
                        Spacer(minLength: 0)
                    }
                }
            }
        } else {
            panel {
                group {
                    row("circle.lefthalf.filled", "Original shaders",
                        model.shaderSeconds.map { "\(LauncherModel.shaderTotal) built in \($0) second\($0 == 1 ? "" : "s"). Kept for next time." }
                            ?? "\(LauncherModel.shaderTotal) built on this Mac earlier. Kept for next time.") { StatusLabel(.ready, "Ready") }
                }
            }
        }
    }

    // MARK: Make it yours
    private var yoursPanel: some View {
        panel(spacing: 16, padding: 16) {
            configChoices
            VStack(alignment: .leading, spacing: 8) {
                Text("Name other players see").font(.system(size: 13, weight: .semibold)).foregroundStyle(palette.secondary).padding(.leading, 6)
                HStack(spacing: 12) {
                    LauncherTextField("In-game name", text: Binding(get: { model.setupName }, set: { value in
                        model.setupName = value; model.setupNameError = PlayerNameRules.problem(value)
                    }), prompt: "Unknown Soldier", shape: .capsule, invalid: model.setupNameError != nil, autofocus: true)
                        .onSubmit { model.nextSetup() }
                    HStack(spacing: 4) {
                        Text(model.setupConfig.importedName == model.setupName ? "From your config. Shows as" : "Shows as")
                            .foregroundStyle(palette.secondary)
                        QuakeName(name: model.setupName.isEmpty ? "Unknown Soldier" : model.setupName).fontWeight(.semibold).lineLimit(1)
                    }
                    .font(.system(size: 12)).fixedSize()
                    .accessibilityElement(children: .combine).accessibilityAddTraits(.isStaticText)
                }
                if let error = model.setupNameError { Text(error).font(.system(size: 12)).foregroundStyle(palette.negative).padding(.leading, 6) }
            }
            VStack(alignment: .leading, spacing: 8) {
                Text("How the game fills your screen").font(.system(size: 13, weight: .semibold)).foregroundStyle(palette.secondary).padding(.leading, 6)
                    .accessibilityAddTraits(.isHeader)
                HStack(alignment: .top, spacing: 10) {
                    ForEach(ScreenChoice.setup) { mode in
                        SetupChoiceCrate(title: mode.title, detail: mode.detail, selected: model.setupDisplayMode == mode.rawValue,
                                         group: "How the game fills your screen", recommended: mode == .spaces) {
                            model.setupDisplayMode = mode.rawValue
                        }
                        // The badge needs more room than a third of the row beside the longest name.
                        .frame(width: mode == .spaces ? 272 : nil)
                    }
                }
                .fixedSize(horizontal: false, vertical: true) // One height for the row's cards.
            }
            note("All three can be changed any time: the config in Configs, the name on your player card, the display in Settings.").padding(.leading, 6)
        }
    }

    private var configChoices: some View {
        let config = model.setupConfig
        return VStack(alignment: .leading, spacing: 8) {
            Text("Your config").font(.system(size: 13, weight: .semibold)).foregroundStyle(palette.secondary).padding(.leading, 6)
                .accessibilityAddTraits(.isHeader)
            HStack(alignment: .top, spacing: 10) {
                SetupChoiceCrate(title: "The game’s defaults", detail: "Start as the game ships. Change anything later in Configs.",
                                 selected: !config.custom, group: "Your config", choose: model.useSetupDefaults)
                SetupChoiceCrate(title: "My own config", detail: "A .cfg file, or a player profile from a Windows install. You review it before anything is used.",
                                 selected: config.custom, group: "Your config") {
                    if !config.custom { model.pickSetupConfig() }
                }
            }
            .fixedSize(horizontal: false, vertical: true)
            if config.reading {
                ProgressView("Reading \(config.filename)…").controlSize(.small)
            } else if let error = config.error {
                Banner(.error, title: "Couldn’t read it",
                       message: "\(error) You continue with the game’s defaults unless you choose another file.") {
                    Button("Choose Another…", action: model.pickSetupConfig).glassAction().actionControlSize()
                }
            } else if config.review != nil {
                group {
                    row("doc.text", config.filename, self.configSummary(config), mono: true) {
                        if config.accepted != nil { StatusLabel(.ready, "Ready") }
                    }
                }
                HStack(spacing: 8) {
                    Spacer(minLength: 0)
                    Button("Review…", action: model.showSetupConfigReview).glassAction().actionControlSize()
                    Button("Choose Another…", action: model.pickSetupConfig).glassAction().actionControlSize()
                }
            } else if let profile = model.setupSuggestedProfile {
                group {
                    row("person", "A player profile is in your game folder", "\(profile.profileName), from the install you chose. Nothing in it changes.", control: true) {
                        Button("Use This Profile", action: model.useSuggestedSetupProfile).glassAction().controlSize(.large)
                    }
                }
            }
        }
        .task(id: model.dataPath) { if !model.snapshot { await model.scanSetupProfiles() } }
    }

    private func configSummary(_ config: SetupConfigDraft) -> String {
        guard let accepted = config.accepted else { return "Review this config to choose what goes into your Main loadout." }
        let count = accepted.selectedIDs.count
        return count == 1 ? "1 reviewed change goes into your Main loadout." : "\(count) reviewed changes go into your Main loadout."
    }

    // MARK: Ready
    private var readyPanel: some View {
        VStack(spacing: 12) {
            panel(padding: 6) {
                group {
                    row("folder", "Game data", "\(model.dataPathDisplay) · Version 1.3") { StatusLabel(.ready, "Found") }
                    divider()
                    if model.keyVerified {
                        row("key", "CD key", "Stored only on this Mac") { StatusLabel(.ready, KeyWords.fits) }
                    } else {
                        row("key", "CD key", "Not entered. Most servers need it; add it from your player card.") { StatusLabel(.needsChange, "Skipped") }
                    }
                    divider()
                    if model.approximate {
                        row("circle.lefthalf.filled", "Shaders", "Approximate: clouds and most lighting detail are missing. Rebuild them in Settings › Game Data.") {
                            StatusLabel(.needsChange, "Approximate")
                        }
                    } else {
                        row("circle.lefthalf.filled", "Shaders", "Original, built on this Mac") { StatusLabel(.ready, "Ready") }
                    }
                    divider()
                    row("person", "Player and display", model.setupPlayerSummary) { StatusLabel(.ready, "Set") }
                    if model.crashReportService != nil {
                        divider()
                        if model.settings.sendCrashReports {
                            row("ladybug", "Crash reports", "Sent to the project if the game crashes · Change in Settings › Privacy") { StatusLabel(.ready, "On") }
                        } else {
                            row("ladybug", "Crash reports", "Not sent · Change in Settings › Privacy") { StatusLabel(.notMeasured, "Off") }
                        }
                    }
                }
            }
            if let address = model.setupServerAddress {
                note("Next: join \(address)", symbol: "dot.radiowaves.left.and.right")
            }
            note("Run setup again any time from Settings › Game Data.").padding(.top, 6)
        }
    }
}

/// A choice card on Make it yours.
private struct SetupChoiceCrate: View {
    var title: String
    var detail: String
    var selected: Bool
    var group: String
    var recommended = false
    var choose: () -> Void
    @Environment(\.palette) private var palette
    var body: some View {
        Button(action: choose) {
            VStack(alignment: .leading, spacing: 6) {
                HStack(spacing: 6) {
                    Text(title).font(.system(size: 14, weight: .semibold)).foregroundStyle(palette.heading).fixedSize()
                    Spacer(minLength: 0)
                    if recommended { Badge("Recommended", tone: .accent) }
                }
                Text(detail).font(.system(size: 11)).foregroundStyle(palette.secondary).lineSpacing(1).fixedSize(horizontal: false, vertical: true)
            }
            .padding(.horizontal, 14).padding(.vertical, 14)
            .frame(maxWidth: .infinity, minHeight: 84, maxHeight: .infinity, alignment: .topLeading)
            .background(selected ? palette.selection : palette.crate, in: RoundedRectangle(cornerRadius: 16, style: .continuous))
            .overlay(RoundedRectangle(cornerRadius: 16, style: .continuous).strokeBorder(selected ? palette.selectionStroke : palette.wellStroke, lineWidth: 1))
            .contentShape(RoundedRectangle(cornerRadius: 16, style: .continuous))
        }
        .buttonStyle(.plain)
        .shapeAudit(.container, .rounded(16), "setup choice")
        .accessibilityLabel("\(title)\(recommended ? ", recommended" : ""). \(detail)")
        .accessibilityAddTraits(selected ? [.isSelected] : [])
        .accessibilityHint(group)
    }
}

/// The bottom bar: Back, one dot per step with “Step N of 7”, then Cancel (Set Up Again), the step's
/// second action and its default action.
private struct SetupBar: View {
    @ObservedObject var model: LauncherModel
    var focus: FocusState<SetupView.Focus?>.Binding
    @Environment(\.palette) private var palette
    var body: some View {
        let step = model.setupStep, steps = model.setupSteps
        let index = steps.firstIndex(of: step) ?? 0
        HStack(spacing: 8) {
            if step != .welcome {
                Button("Back", action: model.backSetup).glassAction().actionControlSize().disabled(model.shaderBusy)
            }
            HStack(spacing: 6) {
                ForEach(steps) { item in
                    Capsule().fill(item == step ? palette.accent : item.rawValue < step.rawValue ? palette.positive : palette.track)
                        .frame(width: item == step ? 26 : 14, height: 5)
                }
            }
            .padding(.leading, 10)
            .accessibilityElement(children: .ignore)
            .accessibilityLabel("Step \(index + 1) of \(steps.count), \(step.title)")
            .accessibilityAddTraits(.isStaticText)
            Text("Step \(index + 1) of \(steps.count)").font(.system(size: 12)).foregroundStyle(palette.secondary).padding(.leading, 8)
                .accessibilityHidden(true)
            Spacer(minLength: 8)
            if model.canCancelSetup {
                Button("Cancel", action: model.cancelSetup).glassAction().actionControlSize().keyboardShortcut(.cancelAction)
            }
            if let alternate = model.setupAlternateTitle {
                Button(alternate, action: model.alternateSetup).glassAction().actionControlSize()
            }
            Button(model.setupPrimaryTitle, action: model.nextSetup)
                .prominentAction().actionControlSize().keyboardShortcut(step == .crash || step == .usage ? nil : .defaultAction)
                .disabled(!model.setupCanContinue).focused(focus, equals: .primary)
        }
        // 36-point buttons sit 10 in from every edge of the 56-point capsule.
        .padding(.horizontal, 10).frame(height: 56)
        .frame(maxWidth: 860)
        .glassSurface(Capsule())
    }
}

private extension View {
    /// Setup's data step accepts a folder dropped anywhere on its card.
    func dropZone(model: LauncherModel, targeted: Binding<Bool>) -> some View {
        dropDestination(for: URL.self) { urls, _ in
            guard let url = urls.first else { return false }
            _ = model.chooseData(url)
            return true
        } isTargeted: { targeted.wrappedValue = $0 }
    }
}

/// The setup screen's full-bleed dusk (or daylight) scene, behind a heavier vignette.
struct SetupBackdrop: View {
    @Environment(\.palette) private var palette
    var body: some View {
        ZStack {
            HeroScene(scenery: .desert, dark: palette.dark)
            GrainOverlay(opacity: palette.dark ? 0.13 : 0.1, blend: palette.dark ? .overlay : .multiply)
            if palette.dark {
                EllipticalGradient(stops: [.init(color: .black.opacity(0.55), location: 0), .init(color: .black.opacity(0.45), location: 0.6), .init(color: .black.opacity(0.25), location: 1)],
                                   center: UnitPoint(x: 0.5, y: 0.46), startRadiusFraction: 0, endRadiusFraction: 0.7)
            } else {
                EllipticalGradient(stops: [.init(color: palette.ground.opacity(0.75), location: 0), .init(color: palette.ground.opacity(0.55), location: 0.6), .init(color: palette.ground.opacity(0.3), location: 1)],
                                   center: UnitPoint(x: 0.5, y: 0.46), startRadiusFraction: 0, endRadiusFraction: 0.7)
            }
        }
        .accessibilityHidden(true)
    }
}
