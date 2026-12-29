import SwiftUI
import AppKit

// Servers › Hosting (Host board): the servers this Mac runs, the form that sets one up, the page of
// a running one, and the export for another machine.

struct HostingView: View {
    @ObservedObject var model: LauncherModel
    @ObservedObject var hosting: HostingModel
    @Environment(\.palette) private var palette
    @State private var origin = CGPoint.zero
    /// Start, Stop, Edit and Done replace the page they are on. The keyboard and VoiceOver go to the new page's main
    /// button then, instead of back to the top of the window; a page that opens another way leaves them where they are.
    @FocusState private var onMain: Bool
    @AccessibilityFocusState private var spokenMain: Bool
    @State private var pressedFor: String?
    /// The server whose start was pressed, until it runs: a start that fails brings its form back a moment later.
    @State private var startedFor: String?

    var body: some View {
        // The reader gives the page the window's size and no minimum of its own, so a wide control
        // can never push the split view around.
        GeometryReader { proxy in
            let leading = max(22, 284 - origin.x)
            Group {
                if hosting.servers.isEmpty && hosting.draft == nil { none } else { some(width: proxy.size.width - leading - 32) }
            }
            .padding(.leading, leading).padding(.trailing, 32).padding(.top, 84).padding(.bottom, 24)
            .frame(maxWidth: .infinity, maxHeight: .infinity, alignment: .topLeading)
        }
        .background { ContourBackdrop().ignoresSafeArea() }
        .ignoresSafeArea(.container, edges: .top)
        .background(WindowOriginReader(origin: $origin))
        .modifier(HostingToolbar(model: model, hosting: hosting))
        .onChange(of: shown) { old, new in
            guard let id = pressedFor ?? startedFor else { return }
            pressedFor = nil; startedFor = nil
            guard old.id == id, new.id == id else { return }
            if new.running, hosting.phase(id) == .starting { startedFor = id }
            Task { onMain = true; spokenMain = true }
        }
        .onChange(of: startedFor.map(hosting.phase)) { _, phase in if case .running = phase { startedFor = nil } }
        .sheet(item: $hosting.exporting) { server in HostingExportSheet(hosting: hosting, server: server).sheetShapeAudit() }
        .sheet(item: $hosting.showingPlayers) { server in HostingPlayersSheet(hosting: hosting, server: server).sheetShapeAudit() }
        .sheet(item: $hosting.editingFiles, onDismiss: { hosting.filesProblem = nil }) { server in HostingFilesSheet(hosting: hosting, server: server).sheetShapeAudit() }
    }

    private struct Shown: Equatable { var id: String?; var running: Bool }
    private var shown: Shown {
        let id = hosting.showingDraft ? hosting.draft?.id : hosting.selected?.id
        return Shown(id: id, running: id.map { !hosting.showingDraft && hosting.isRunning($0) && hosting.editing != $0 } ?? false)
    }
    private var main: HostingMain { HostingMain(keyboard: $onMain, spoken: $spokenMain) { pressedFor = $0 } }

    private var none: some View {
        // An empty state (stencil heading, as Design Rules allow), set larger as the page's only content.
        VStack(spacing: 12) {
            Image(systemName: "dot.radiowaves.left.and.right").font(.system(size: 44, weight: .light)).foregroundStyle(palette.secondary).accessibilityHidden(true)
            Text("HOST YOUR OWN SERVER").font(.stencil(34)).tracking(4).foregroundStyle(palette.chipIcon).multilineTextAlignment(.center)
                .accessibilityAddTraits(.isHeader)
            Text("Run a server on this Mac for friends on your network or over the internet, with the original 1.3 or CoD2x, public rules or a competitive zPAM match. Or write the files for a server that runs somewhere else.")
                .font(.system(size: 13)).foregroundStyle(palette.secondary).multilineTextAlignment(.center).frame(maxWidth: 560).fixedSize(horizontal: false, vertical: true)
            HStack(spacing: 10) {
                Button { hosting.newServer(engine: model.chosenEngine) } label: { Label("New Server", systemImage: "plus") }.prominentAction()
                Button("Write a server.cfg…") { hosting.newServer(engine: model.chosenEngine); hosting.exporting = hosting.draft }.glassAction()
            }
            .actionControlSize().padding(.top, 6)
            Text("The server uses your own game files. Nothing is contacted until you start it.")
                .font(StudioTypography.help).foregroundStyle(palette.tertiary)
        }
        .padding(.top, 176)
        .frame(maxWidth: .infinity, maxHeight: .infinity, alignment: .top)
    }

    /// The board's layout at 1440 wide: a 280-point list and two columns beside it. A narrower window
    /// (down to the 1100 minimum) keeps everything inside it: the list narrows, and the form's two
    /// columns become one.
    private func some(width: CGFloat) -> some View {
        let listWidth: CGFloat = width < 900 ? 220 : 300
        let columns = width - listWidth - 20 >= 700 ? 2 : 1
        return HStack(alignment: .top, spacing: 20) {
            list.frame(width: listWidth)
            Group {
                if hosting.showingDraft, let draft = hosting.draft {
                    HostingForm(model: model, hosting: hosting, initial: draft, isNew: true, main: main, columns: columns)
                } else if let server = hosting.selected {
                    if hosting.isRunning(server.id) && hosting.editing != server.id { HostingRunning(model: model, hosting: hosting, server: hosting.asStarted(server), main: main, columns: columns) }
                    else { HostingForm(model: model, hosting: hosting, initial: server, isNew: false, main: main, columns: columns) }
                }
            }
            .frame(maxWidth: .infinity, maxHeight: .infinity, alignment: .topLeading)
        }
    }

    private var list: some View {
        VStack(alignment: .leading, spacing: 6) {
            GroupLabel("Your servers").padding(.horizontal, 8).padding(.top, 4).padding(.bottom, 6)
            if hosting.draft != nil {
                row("New server", "Not saved yet", symbol: "plus", tint: palette.tertiary, selected: hosting.showingDraft) { hosting.selection = nil }
            }
            ForEach(hosting.servers) { server in
                let running = hosting.isRunning(server.id), failed = meta(server) == "Couldn’t start"
                row(server.name, meta(server), symbol: running ? "checkmark.circle" : failed ? "exclamationmark.triangle" : "minus.circle",
                    tint: running ? palette.positive : failed ? palette.negative : palette.tertiary, selected: hosting.selection == server.id) {
                    hosting.selection = server.id
                }
                .contextMenu {
                    // A server that isn't running answers nobody, so there is nothing to pass on.
                    Button("Copy Join Code") { if let code = hosting.joinCode(server) { hosting.copy(code); model.flash("Join code copied: \(code)") } }.disabled(!running || hosting.joinCode(server) == nil)
                    Button("Copy Address") { let address = hosting.joinAddress(server); hosting.copy(address); model.flash("Address copied: \(address)") }.disabled(!running)
                    Divider()
                    Button("Export for Another Machine…") { hosting.exporting = server }
                    Button("Show Its Folder in Finder") { NSWorkspace.shared.activateFileViewerSelecting([hosting.home(server.id)]) }
                        .disabled(!FileManager.default.fileExists(atPath: hosting.home(server.id).path))
                    Divider()
                    Button("Delete Server…") { model.requestDeleteHostedServer(server) }.disabled(running)
                }
            }
            Spacer(minLength: 8)
            Text("A running server keeps going when you close this window. Quitting CoD2 Unbound asks before stopping it.")
                .font(StudioTypography.help).foregroundStyle(palette.tertiary).lineSpacing(1.5).fixedSize(horizontal: false, vertical: true).padding(.horizontal, 8)
        }
        .padding(.vertical, 14).padding(.horizontal, 12)
        .frame(maxHeight: .infinity, alignment: .top)
        .background(palette.panel, in: RoundedRectangle(cornerRadius: 20, style: .continuous))
        .overlay(RoundedRectangle(cornerRadius: 20, style: .continuous).strokeBorder(palette.panelStroke, lineWidth: 1))
        .shapeAudit(.container, .rounded(20), "panel")
    }
    private func row(_ title: String, _ detail: String, symbol: String, tint: Color, selected: Bool, action: @escaping () -> Void) -> some View {
        let shape = RoundedRectangle(cornerRadius: 14, style: .continuous)
        return Button(action: action) {
            HStack(spacing: 12) {
                Image(systemName: symbol).font(.system(size: 15, weight: .medium)).foregroundStyle(tint).frame(width: 18)
                    .accessibilityHidden(true)
                VStack(alignment: .leading, spacing: 3) {
                    Text(title).font(.system(size: 14, weight: .semibold)).foregroundStyle(palette.text).lineLimit(1)
                    Text(detail).font(StudioTypography.help).foregroundStyle(palette.tertiary).lineLimit(1)
                }
                Spacer(minLength: 0)
            }
            .padding(.vertical, 9).padding(.horizontal, 10).frame(minHeight: 48)
            .background(selected ? palette.selection : .clear, in: shape)
            .overlay(shape.strokeBorder(selected ? palette.selectionStroke : .clear, lineWidth: 1))
            .contentShape(shape)
        }
        .buttonStyle(RowButtonStyle(radius: 14))
        .accessibilityLabel("\(title), \(detail)").accessibilityAddTraits(selected ? .isSelected : [])
    }
    private func meta(_ server: HostedServer) -> String {
        switch hosting.phase(server.id) {
        case .running:
            if let status = hosting.statuses[server.id] { return "Running · \(status.players.count) of \(status.maxPlayers) · \(hosting.content(server.id).mapTitle(status.map))" }
            return "Running"
        case .starting: return "Starting…"
        case .failed, .portBusy: return "Couldn’t start"
        case .stopped: return "Stopped · \(server.engine == .cod2x ? "CoD2x" : "Original 1.3")"
        }
    }
}

/// The button of a server's page that gets the keyboard and VoiceOver when the page takes another one's place.
private struct HostingMain {
    var keyboard: FocusState<Bool>.Binding
    var spoken: AccessibilityFocusState<Bool>.Binding
    /// A button that replaces the page of this server was pressed.
    var pressed: (String) -> Void
}
private extension View {
    func mainButton(_ main: HostingMain) -> some View { focused(main.keyboard).accessibilityFocused(main.spoken) }
}

/// Hosting's toolbar: the same scope switch as the rest of Servers, then Export and New Server.
private struct HostingToolbar: ViewModifier {
    @ObservedObject var model: LauncherModel
    @ObservedObject var hosting: HostingModel
    func body(content: Content) -> some View {
        #if COD2_LIQUID_GLASS
        if #available(macOS 26.0, *) {
            content.toolbar {
                leading
                // With no servers yet the page itself offers New Server and the export, as the board draws it.
                if hasServers { ToolbarSpacer(.flexible); ToolbarItem { export }; ToolbarSpacer(.fixed); ToolbarItem { new } }
            }
        } else { legacy(content) }
        #else
        legacy(content)
        #endif
    }
    private func legacy(_ content: Content) -> some View {
        content.toolbar {
            leading
            if hasServers { ToolbarItem { Spacer() }; ToolbarItem { export }; ToolbarItem { new } }
        }
    }
    private var hasServers: Bool { !(hosting.servers.isEmpty && hosting.draft == nil) }
    @ToolbarContentBuilder private var leading: some ToolbarContent {
        ToolbarItem(placement: .navigation) {
            ScopeSwitch("Which servers", selection: $model.serverScope, options: ServerScope.allCases.map { ($0, $0.title) })
        }
    }
    private var export: some View {
        Button { hosting.exporting = hosting.showingDraft ? hosting.draft : hosting.selected } label: {
            Label("Export for Another Machine…", systemImage: "doc.text").labelStyle(.titleAndIcon).font(.system(size: 13, weight: .semibold))
        }
        .disabled(hosting.draft == nil && hosting.selected == nil)
        .help("Write \(HostingConfig.configName) and start commands for a Linux or Windows server. Nothing is uploaded.")
    }
    private var new: some View {
        Button { hosting.newServer(engine: model.chosenEngine) } label: {
            Label("New Server", systemImage: "plus").labelStyle(.titleAndIcon).font(.system(size: 13, weight: .semibold))
        }
        .help("Set up another server on this Mac")
    }
}

// MARK: - Form

private struct HostingForm: View {
    @ObservedObject var model: LauncherModel
    @ObservedObject var hosting: HostingModel
    /// The server as it was when the form appeared. A new one lives in `hosting.draft` until it is
    /// started or saved; a saved one saves with every edit.
    var initial: HostedServer
    var isNew: Bool
    var main: HostingMain
    /// Two columns as on the board, or one when the window is too narrow for two.
    var columns = 2
    @Environment(\.palette) private var palette
    @State private var showAdmin = false

    private var server: Binding<HostedServer> {
        let initial = initial, isNew = isNew, hosting = hosting
        return Binding(get: { (isNew ? hosting.draft : hosting.servers.first { $0.id == initial.id }) ?? initial },
                       set: { if isNew { hosting.draft = $0 } else { hosting.update($0) } })
    }
    private func hint(_ current: HostedServer) -> String {
        if hosting.isRunning(current.id) { return "Changes apply the next time it starts." }
        if HostingConfig.modMissing(current, hosting.content(current.id)) { return "The mod is missing." }
        guard current.rules == .zpam else { return "Port \(String(current.port))" }
        switch hosting.zpam[current.zpamLine] ?? .unknown {
        case .ready: return "Port \(String(current.port))"
        case .getting: return "Start is ready when zPAM is."
        default: return "Competitive rules need zPAM first."
        }
    }

    var body: some View {
        let current = server.wrappedValue
        VStack(alignment: .leading, spacing: 14) {
            HStack(alignment: .center, spacing: 12) {
                VStack(alignment: .leading, spacing: 3) {
                    Text(isNew ? "New server" : current.name).font(.system(size: 22, weight: .bold)).foregroundStyle(palette.heading).lineLimit(1)
                        .accessibilityAddTraits(.isHeader)
                    // One column has no room for the hint beside the buttons: it goes under the name.
                    if columns == 1 { Text(hint(current)).font(StudioTypography.help).foregroundStyle(palette.tertiary).lineLimit(1) }
                }
                Spacer(minLength: 12)
                if columns == 2 { Text(hint(current)).font(StudioTypography.help).foregroundStyle(palette.tertiary).lineLimit(1) }
                if hosting.isRunning(current.id) {
                    Button("Done") { main.pressed(current.id); hosting.editing = nil }.prominentAction().actionControlSize().mainButton(main)
                } else {
                    Group {
                        if isNew { Button("Cancel") { hosting.cancelDraft() } } else { Button("Delete Server…") { model.requestDeleteHostedServer(current) } }
                    }
                    .glassAction().actionControlSize()
                    let missing = HostingConfig.modMissing(current, hosting.content(current.id))
                    Button("Start Server") { if let saved = isNew ? hosting.saveDraft() : current { main.pressed(saved.id); hosting.start(saved) } }
                        .prominentAction().actionControlSize().mainButton(main).disabled((current.rules == .zpam && !zpamReady(current)) || missing || hosting.copying)
                        .help(missing ? "Add the mod again in Custom files, or choose None" : current.rules == .zpam && !zpamReady(current) ? "Get zPAM first" : "Starts the server on this Mac")
                }
            }
            problem(current)
            if HostingCustom.outOfRoom(current, hosting.content(current.id)) {
                Banner(symbol: "exclamationmark.triangle", title: HostingCustom.roomTitle, message: HostingCustom.roomMessage) {
                    Button("Host With CoD2x") { server.wrappedValue.engine = .cod2x }.glassAction().controlSize(.large).fixedSize()
                }
            }
            ScrollView {
                let layout = columns == 2 ? AnyLayout(HStackLayout(alignment: .top, spacing: 20)) : AnyLayout(VStackLayout(alignment: .leading, spacing: 18))
                layout {
                    VStack(alignment: .leading, spacing: 0) {
                        label("Server")
                        // A narrow column: each row puts its title and control on one line and its help under both.
                        FormGroup {
                            FormWideRow("Name", detail: "What players see in the server list.") {
                                LauncherTextField("Server name", text: server.name, width: 200)
                            }
                            FormWideRow("Game version", detail: current.engine == .cod2x
                                        ? "Anyone with CoD2x \(CoD2xFiles.version) or newer can join, on Mac, Windows or Linux. A running CoD2x server asks CoD2x’s update service about new versions."
                                        : "Anyone with the original 1.3 can join, on Mac or Windows.") {
                                Picker("Game version", selection: server.engine) {
                                    Text("CoD2x").tag(GameEngine.cod2x); Text("Original 1.3").tag(GameEngine.original)
                                }
                                .segmentedChoice()
                                .accessibilityLabel("Game version")
                            }
                            FormWideRow("Who can join", detail: current.reach.detail) {
                                PopUpButton("Who can join", selection: server.reach, options: HostedServer.Reach.allCases.map { ($0, $0.title) })
                            }
                            if current.engine == .original {
                                FormRow("Voice chat", detail: "Let players talk to each other on this server.", isOn: server.voiceChat)
                            }
                            FormRow("Players") {
                                PopUpButton("Players", selection: server.players, options: [2, 4, 6, 8, 10, 12, 14, 16, 20, 24, 32].map { ($0, "\($0)") })
                            }
                            FormWideRow("Password to join", detail: "Leave empty for an open server.") {
                                LauncherTextField("Password to join", text: server.joinPassword, prompt: "None", secure: true, width: 180)
                            }
                            FormWideRow("Admin password", detail: "For controlling the server from inside the game. Kept on this Mac.") {
                                HStack(spacing: 8) {
                                    LauncherTextField("Admin password", text: server.adminPassword, secure: !showAdmin, monospaced: true, width: 120)
                                    Button(showAdmin ? "Hide" : "Show") { showAdmin.toggle() }.glassAction().controlSize(.large).fixedSize()
                                }
                            }
                        }
                        // Only a server with custom files has anything for players to download.
                        if !hosting.content(current.id).isEmpty { playerDownloads(current) }
                    }
                    .frame(maxWidth: .infinity, alignment: .topLeading)
                    VStack(alignment: .leading, spacing: 0) {
                        label("Match")
                        FormGroup {
                            FormWideRow("Rules", detail: current.rules.detail) {
                                Picker("Rules", selection: server.rules) { ForEach(HostedServer.Rules.allCases, id: \.self) { Text($0.title).tag($0) } }
                                    .segmentedChoice()
                                    .accessibilityLabel("Rules")
                            }
                            customRows(current)
                            if current.rules == .zpam { zpamRows(current) } else {
                                FormRow("Game type") { gameTypeMenu(current) }
                                FormRow("Friendly fire", isOn: server.friendlyFire)
                            }
                        }
                        label("Maps, in order").padding(.top, 14)
                        maps(current)
                    }
                    .frame(maxWidth: .infinity, alignment: .topLeading)
                }
            }
        }
        .task(id: "\(current.rules.rawValue)-\(current.engine.rawValue)") {
            // The zPAM project's releases are asked only once the form shows Competitive · zPAM.
            if current.rules == .zpam, !model.snapshot { await hosting.lookUpZPAM(current.zpamLine) }
        }
    }
    /// A section title above a form group (.sec-title): SF 13 semibold, secondary, sentence case.
    private func label(_ text: String) -> some View {
        Text(text).font(.system(size: 13, weight: .semibold)).foregroundStyle(palette.secondary).padding(.horizontal, 6).padding(.bottom, 8).accessibilityAddTraits(.isHeader)
    }
    private func zpamReady(_ server: HostedServer) -> Bool { if case .ready = hosting.zpam[server.zpamLine] { return true }; return false }

    @ViewBuilder private func problem(_ current: HostedServer) -> some View {
        switch hosting.phase(current.id) {
        case .failed(let message): Banner(.error, title: "The server couldn’t start", message: "\(message) (\(UsageError.hosting.code))")
        case .portBusy(let next):
            Banner(.error, title: "The server couldn’t start: port \(String(current.port)) is already in use.",
                   message: "Another server or a running game is using it. The next free port is \(String(next)). (\(UsageError.hosting.code))") {
                Button("Use \(String(next)) and Start") { if let saved = hosting.saveDraft() ?? hosting.selected { main.pressed(saved.id); hosting.start(saved, port: next) } }
                    .prominentAction().controlSize(.large)
            }
        default: EmptyView()
        }
    }

    @ViewBuilder private func zpamRows(_ current: HostedServer) -> some View {
        let megabytes: (Int) -> String = { "\(($0 + 524_288) / 1_048_576) MB" }
        switch hosting.zpam[current.zpamLine] ?? .unknown {
        case .unknown:
            FormWideRow("Looking up zPAM…", detail: "Asking the zPAM project’s releases on GitHub which version is current.") { ProgressView().controlSize(.small) }
        case .failed(let message):
            FormWideRow("zPAM couldn’t be looked up", detail: message) {
                Button("Try Again") { Task { await hosting.lookUpZPAM(current.zpamLine) } }.glassAction().controlSize(.large)
            }
        case .missing(let release):
            FormWideRow("zPAM isn’t on this Mac yet",
                        detail: "The match mod competitive servers run, made by the author of CoD2x. \(megabytes(release.bytes)) with its map pack, from the zPAM project’s releases on GitHub. Checked after download and kept beside your servers; your game folder is not touched.") {
                Button("Get zPAM \(release.version)") { hosting.getZPAM(current.zpamLine) }.prominentAction().controlSize(.large).fixedSize()
            }
        case .getting(let release, let received):
            FormWideRow("Getting zPAM \(release.version)…", detail: "\(megabytes(received).dropLast(3)) of \(megabytes(release.bytes))") {
                HStack(spacing: 10) {
                    ProgressBar("Downloading zPAM", value: Double(received) / Double(max(1, release.bytes))).frame(minWidth: 60, maxWidth: 180)
                    Button("Cancel") { hosting.cancelZPAM() }.glassAction().controlSize(.regular).fixedSize()
                }
            }
        case .ready(let version):
            FormWideRow("zPAM \(version)", detail: current.engine == .cod2x ? "Installed. A running match server checks CoD2x’s update service and keeps zPAM current by itself."
                                                                            : "Installed, for the original 1.3.") {
                StatusLabel(.ready)
            }
            FormWideRow("Match mode", detail: "zPAM’s own name for the format.") {
                PopUpButton("Match mode", selection: server.matchMode, options: HostingCatalog.matchModes.map { ($0.id, $0.title) })
            }
            FormWideRow("Players get maps from", detail: "zPAM’s map pack is fetched by each player’s game from this address.") {
                Text("cod2x.me · zPAM’s default").font(.system(size: 13)).foregroundStyle(palette.secondary).lineLimit(1)
            }
        }
    }

    // MARK: Custom files, mod and player downloads

    /// Custom files and Mod, right after Rules: the mod comes from the custom files, and zPAM rules decide it.
    @ViewBuilder private func customRows(_ current: HostedServer) -> some View {
        let content = hosting.content(current.id)
        FormWideRow("Custom files", detail: "Maps and mods for this server only.") {
            HStack(spacing: 10) {
                Text(HostingCustom.summary(content)).font(.system(size: 13)).monospacedDigit().foregroundStyle(palette.secondary).lineLimit(1)
                Button(content.isEmpty ? "Add…" : "Edit…") { hosting.filesProblem = nil; hosting.editingFiles = current }
                    .glassAction().controlSize(.regular).fixedSize().disabled(hosting.copying)
            }
        }
        if current.rules == .zpam {
            FormWideRow("Mod", detail: "Set by the competitive rules.") {
                Picker("Mod", selection: .constant(0)) { Text(zpamTitle(current)).tag(0) }
                    .pickerStyle(.menu).labelsHidden().fixedSize().capsuleControls().disabled(true).accessibilityLabel("Mod")
            }
            .opacity(0.55)
        } else {
            let missing = HostingConfig.modMissing(current, content)
            FormWideRow("Mod") { modMenu(current, content) } detail: {
                if missing {
                    Label("\(HostingCustom.tidy(current.mod)) isn’t in this server’s folder any more. Add it again in Custom files, or choose None.", systemImage: "exclamationmark.triangle")
                        .foregroundStyle(palette.negative)
                } else if content.mods.isEmpty {
                    Text("Add a mod in Custom files to choose it here.")
                } else if current.mod.isEmpty {
                    Text("The server starts without a mod.")
                } else {
                    Text("The server starts with this mod. Its game types join the list under Game type.")
                }
            }
        }
    }
    private func zpamTitle(_ current: HostedServer) -> String {
        if case .ready(let version) = hosting.zpam[current.zpamLine] ?? .unknown { return "zPAM \(version)" }
        return "zPAM"
    }
    /// None, the mods added to this server, then Add Maps or Mods… below a separator.
    private func modMenu(_ current: HostedServer, _ content: HostedContent) -> some View {
        let add = "\u{1}add", missing = HostingConfig.modMissing(current, content)
        let selection = Binding<String>(get: { current.mod }, set: { value in
            if value == add { hosting.filesProblem = nil; hosting.editingFiles = current; return }
            var changed = current; changed.mod = value
            if !HostingConfig.gameTypes(changed, content).contains(changed.gameType) { changed.gameType = "tdm" }
            server.wrappedValue = changed
        })
        return Picker("Mod", selection: selection) {
            Text("None").tag("")
            ForEach(content.mods) { mod in Text(mod.displayName).tag(mod.name) }
            // A chosen mod that is gone still shows its name, so the problem below it reads against it.
            if missing { Text(HostingCustom.tidy(current.mod)).tag(current.mod) }
            Divider()
            Text("Add Maps or Mods…").tag(add)
        }
        .pickerStyle(.menu).labelsHidden().fixedSize().capsuleControls().accessibilityLabel("Mod")
    }
    /// The stock game types, then a heading over the running mod's own.
    private func gameTypeMenu(_ current: HostedServer) -> some View {
        let mod = HostingConfig.activeMod(current, hosting.content(current.id))
        return Picker("Game type", selection: server.gameType) {
            ForEach(HostingCatalog.gameTypes, id: \.id) { Text($0.title).tag($0.id) }
            if let mod, !mod.gameTypes.isEmpty {
                Section("From \(mod.displayName)") {
                    ForEach(mod.gameTypes, id: \.self) { Text(mod.gameTypeTitle($0)).tag($0) }
                }
            }
        }
        .pickerStyle(.menu).labelsHidden().fixedSize().capsuleControls().accessibilityLabel("Game type")
    }
    /// The left column's last group, shown when the server has custom files.
    private func playerDownloads(_ current: HostedServer) -> some View {
        let content = hosting.content(current.id)
        let check = HostingDownloads.check(current.downloadAddress)
        return VStack(alignment: .leading, spacing: 0) {
            label("Player downloads").padding(.top, 14)
            FormGroup {
                FormRow("Let players download these files", detail: HostingCustom.downloadsLine(current, content)) {
                    SwitchToggle("Let players download these files", isOn: server.allowDownload)
                }
                if current.rules == .open {
                    FormWideRow("Web address for faster downloads") {
                        Button("How To") { NSWorkspace.shared.open(HostingCatalog.customGuide) }.glassAction().controlSize(.regular).help("Opens the server guide on GitHub")
                    } detail: {
                        VStack(alignment: .leading, spacing: 6) {
                            LauncherTextField("Web address for faster downloads", text: server.downloadAddress, prompt: "https://", invalid: check.problem != nil)
                                .frame(maxWidth: .infinity)
                            if let problem = check.problem {
                                Label(problem, systemImage: "exclamationmark.triangle").foregroundStyle(palette.negative)
                            } else {
                                Text(HostingCustom.addressDetail(current, content)).fixedSize(horizontal: false, vertical: true)
                            }
                        }
                    }
                    .disabled(!current.allowDownload)
                    .opacity(current.allowDownload ? 1 : 0.55)
                }
            }
            Button("Show Files in Finder") {
                let folder = hosting.home(current.id)
                NSWorkspace.shared.activateFileViewerSelecting([FileManager.default.fileExists(atPath: folder.appendingPathComponent("main").path) ? folder.appendingPathComponent("main") : folder])
            }
            .buttonStyle(.plain).font(.system(size: 13)).foregroundStyle(palette.link).padding(.horizontal, 6).padding(.top, 8)
        }
    }

    /// Each map is a tile with its picture, so two maps are told apart at a glance and not only by name.
    private func maps(_ current: HostedServer) -> some View {
        let box = RoundedRectangle(cornerRadius: FormMetrics.radius(.panel), style: .continuous)
        return VStack(alignment: .leading, spacing: 8) {
            LazyVGrid(columns: Array(repeating: GridItem(.flexible(), spacing: 10, alignment: .top), count: 4), alignment: .leading, spacing: 12) {
                ForEach(Array(current.maps.enumerated()), id: \.offset) { index, map in
                    HostingMapTile(artwork: model.artwork, map: map, title: hosting.content(current.id).mapTitle(map), order: index + 1, canRemove: current.maps.count > 1,
                                   custom: !HostingCatalog.maps.contains(HostingCatalog.stockMap(map.lowercased()))) { server.wrappedValue.maps.remove(at: index) }
                        .draggable(map)
                        .dropDestination(for: String.self) { items, _ in
                            guard let moved = items.first, let from = current.maps.firstIndex(of: moved), from != index else { return false }
                            var maps = current.maps
                            maps.remove(at: from); maps.insert(moved, at: min(index, maps.count))
                            server.wrappedValue.maps = maps
                            return true
                        }
                }
                Button { hosting.addingMap = true } label: {
                    VStack(alignment: .leading, spacing: 6) {
                        Color.clear.aspectRatio(4.0 / 3.0, contentMode: .fit)
                            .overlay(Image(systemName: "plus").font(.system(size: 17, weight: .semibold)).accessibilityHidden(true))
                            .overlay(RoundedRectangle(cornerRadius: HostingMapTile.radius, style: .continuous)
                                .strokeBorder(palette.selectionStroke, style: StrokeStyle(lineWidth: 1, dash: [3, 3])))
                        Text("Add Map").font(.system(size: 12, weight: .semibold)).lineLimit(1)
                    }
                    .foregroundStyle(palette.accent)
                    .contentShape(RoundedRectangle(cornerRadius: HostingMapTile.radius, style: .continuous))
                }
                .buttonStyle(.plain)
                .disabled((HostingCatalog.maps + HostingConfig.customMaps(current, hosting.content(current.id)).map(\.map)).allSatisfy(current.maps.contains))
                .accessibilityLabel("Add Map").accessibilityHint("Shows the maps that aren’t in the rotation yet, with their pictures")
                .popover(isPresented: $hosting.addingMap, arrowEdge: .leading) {
                    HostingMapPicker(artwork: model.artwork, maps: Binding(get: { server.wrappedValue.maps }, set: { server.wrappedValue.maps = $0 }),
                                     custom: HostingConfig.customMaps(current, hosting.content(current.id)), title: hosting.content(current.id).mapTitle) { hosting.addingMap = false }
                        .studioPopover()
                }
            }
            .padding(HostingMapTile.inset).frame(maxWidth: .infinity, alignment: .leading)
            .background(palette.panel, in: box).overlay(box.strokeBorder(palette.panelStroke, lineWidth: 1))
            Text("Drag to reorder. The server starts on the first map.").font(StudioTypography.help).foregroundStyle(palette.tertiary).padding(.horizontal, 6)
        }
    }
}

/// One map in the rotation: its loading screen from the person's own game (or the drawn scene when
/// there is none), its place in the order, and Remove.
private struct HostingMapTile: View {
    static let inset: CGFloat = 10
    static var radius: CGFloat { Concentric.radius(in: FormMetrics.radius(.panel), inset: inset) }
    @ObservedObject var artwork: MapArtworkStore
    var map: String
    var title: String
    var order: Int
    var canRemove: Bool
    /// A map from the server's custom files: tagged, so the host sees which maps players may download.
    var custom = false
    var remove: () -> Void
    @Environment(\.palette) private var palette

    var body: some View {
        let name = title
        VStack(alignment: .leading, spacing: 6) {
            Color.clear.aspectRatio(4.0 / 3.0, contentMode: .fit)
                .overlay { MapArtFrame(map: map, image: artwork.image(for: map), size: .fill, radius: Self.radius) }
                .overlay(RoundedRectangle(cornerRadius: Self.radius, style: .continuous).strokeBorder(palette.panelStroke, lineWidth: 1))
                .overlay(alignment: .topLeading) {
                    Text("\(order)").font(.stencil(13)).monospacedDigit().foregroundStyle(Palette.dark.numeral)
                        .padding(.horizontal, 5).frame(minWidth: 20, minHeight: 20)
                        .background(Color.black.opacity(0.66), in: RoundedRectangle(cornerRadius: 6, style: .continuous))
                        .padding(5).accessibilityHidden(true)
                }
                .overlay(alignment: .topTrailing) {
                    Button(action: remove) {
                        Image(systemName: "xmark").font(.system(size: 8, weight: .heavy)).foregroundStyle(Palette.dark.heading)
                            .frame(width: 20, height: 20)
                            .background(Color.black.opacity(0.66), in: Circle())
                            .overlay(Circle().strokeBorder(Color.white.opacity(0.16), lineWidth: 1))
                            .frame(width: StudioMetrics.minimumHitTarget, height: StudioMetrics.minimumHitTarget).contentShape(Circle())
                    }
                    .buttonStyle(.plain).disabled(!canRemove).opacity(canRemove ? 1 : 0.4)
                    .accessibilityLabel("Remove \(name)")
                    .help(canRemove ? "Remove \(name) from the rotation" : "A server needs at least one map")
                }
                .overlay(alignment: .bottomLeading) {
                    if custom {
                        Text("Custom").font(.system(size: 10, weight: .semibold)).foregroundStyle(Palette.dark.heading)
                            .padding(.horizontal, 6).padding(.vertical, 2)
                            .background(Color.black.opacity(0.66), in: RoundedRectangle(cornerRadius: 5, style: .continuous))
                            .padding(5).accessibilityHidden(true)
                    }
                }
            Text(name).font(.system(size: 12, weight: .semibold)).foregroundStyle(palette.text).lineLimit(1).truncationMode(.tail)
        }
        .accessibilityElement(children: .contain)
        .accessibilityLabel("\(name), map \(order)\(custom ? ", custom" : "")\(order == 1 ? ", the server starts here" : "")")
    }
}

/// Add Map: the maps not in the rotation yet, each with its picture and where it is set. Clicking
/// one adds it; the picker stays open so several can be added.
private struct HostingMapPicker: View {
    @ObservedObject var artwork: MapArtworkStore
    @Binding var maps: [String]
    /// Maps from the server's custom files, each with the archive or mod folder it comes from.
    var custom: [(map: String, file: String)] = []
    var title: (String) -> String = { MapCatalog.displayName($0) }
    var done: () -> Void
    @Environment(\.palette) private var palette
    private static let tile: CGFloat = 108

    var body: some View {
        let stock = HostingCatalog.maps.filter { !maps.contains($0) }
        let extra = custom.filter { !maps.contains($0.map) }
        let available = stock + extra.map(\.map)
        VStack(alignment: .leading, spacing: 12) {
            HStack(alignment: .firstTextBaseline) {
                Text("Add a map").padding(.leading, 6).font(.system(size: 17, weight: .semibold)).foregroundStyle(palette.heading).accessibilityAddTraits(.isHeader)
                Spacer(minLength: 12)
                Text(available.isEmpty ? "Every map is in the rotation" : "\(available.count) not in the rotation").font(StudioTypography.help).monospacedDigit().foregroundStyle(palette.tertiary)
            }
            // A large pack scrolls, so Done stays in reach.
            if available.count > 24 { ScrollView { grids(stock, extra) }.frame(height: 560) } else { grids(stock, extra) }
            HStack(spacing: 12) {
                Text("Click a map to add it to the end of the rotation.").font(StudioTypography.help).foregroundStyle(palette.tertiary).padding(.leading, 6)
                Spacer(minLength: 12)
                Button("Done", action: done).glassAction().keyboardShortcut(.defaultAction)
            }
        }
        .frame(width: 4 * (Self.tile + 12) + 3 * 4)
        .padding(.horizontal, 14).padding(.top, 16).padding(.bottom, 14)
    }
    private func grids(_ stock: [String], _ extra: [(map: String, file: String)]) -> some View {
        VStack(alignment: .leading, spacing: 12) {
            if !stock.isEmpty { grid(stock.map { ($0, MapCatalog.region($0).map { $0.capitalized } ?? " ") }) }
            if !extra.isEmpty {
                Text("From this server’s custom files").font(StudioTypography.help).foregroundStyle(palette.tertiary).padding(.leading, 6).padding(.top, 4)
                    .accessibilityAddTraits(.isHeader)
                grid(extra.map { ($0.map, $0.file) })
            }
        }
    }
    /// Tiles with a second line: where a stock map is set, or the file a custom map comes from.
    private func grid(_ items: [(map: String, second: String)]) -> some View {
        LazyVGrid(columns: Array(repeating: GridItem(.fixed(Self.tile + 12), spacing: 4, alignment: .top), count: 4), alignment: .leading, spacing: 4) {
            ForEach(items, id: \.map) { item in
                let name = title(item.map)
                Button { maps.append(item.map) } label: {
                    VStack(alignment: .leading, spacing: 6) {
                        MapArtFrame(map: item.map, image: artwork.image(for: item.map), size: .fill, radius: 8)
                            .frame(width: Self.tile, height: Self.tile * 3 / 4)
                            .overlay(RoundedRectangle(cornerRadius: 8, style: .continuous).strokeBorder(palette.panelStroke, lineWidth: 1))
                        VStack(alignment: .leading, spacing: 1) {
                            Text(name).font(.system(size: 12, weight: .semibold)).foregroundStyle(palette.text).lineLimit(1)
                            Text(item.second).font(.system(size: 11)).foregroundStyle(palette.tertiary).lineLimit(1).truncationMode(.middle)
                        }
                        .padding(.horizontal, 2)
                    }
                    .padding(6)
                    .contentShape(RoundedRectangle(cornerRadius: 14, style: .continuous))
                }
                .buttonStyle(RowButtonStyle(radius: 14))
                .accessibilityLabel("Add \(name)\(item.second.trimmingCharacters(in: .whitespaces).isEmpty ? "" : ", \(item.second)")")
            }
        }
    }
}

private struct HostingRunning: View {
    @ObservedObject var model: LauncherModel
    @ObservedObject var hosting: HostingModel
    var server: HostedServer
    var main: HostingMain
    /// Two beside each other, or one that scrolls where the window is too narrow for two.
    var columns = 2
    @Environment(\.palette) private var palette

    var body: some View {
        Group { if columns == 1 { ScrollView { page } } else { page } }
            // Only while this page is open, and only for a public server.
            .task(id: Following(server: server.id, phase: hosting.phase(server.id), looks: hosting.looks)) { await hosting.followPublicList(server) }
    }
    private struct Following: Equatable {
        var server: String
        var phase: HostingModel.Phase
        var looks: Int
    }
    private var page: some View {
        let status = hosting.statuses[server.id], players = status?.players ?? []
        return VStack(alignment: .leading, spacing: 14) {
            // One row as on the board; a window too narrow for the name beside the buttons puts them under it.
            ViewThatFits(in: .horizontal) {
                HStack(alignment: .center, spacing: 12) { title; Spacer(minLength: 12); actions(status) }
                VStack(alignment: .leading, spacing: 10) { title; HStack(spacing: 8) { actions(status) } }.frame(maxWidth: .infinity, alignment: .leading)
            }
            HStack(spacing: 14) {
                tile(status.map { "\($0.players.count)" } ?? "—", suffix: status.map { " / \($0.maxPlayers)" } ?? "", "players", numeral: true)
                let content = hosting.content(server.id), mod = HostingConfig.activeMod(server, content)
                tile(status.map { content.mapTitle($0.map) } ?? "Starting…", suffix: "",
                     status.map { [mod?.gameTypeTitle($0.gameType) ?? HostingCatalog.gameTypeTitle($0.gameType), $0.matchInfo].compactMap { $0 }.joined(separator: " · ") } ?? "The first map is loading")
                tile(server.engine == .cod2x ? "CoD2x" : "Original 1.3", suffix: "", server.rules.title)
                tile(String(server.port), suffix: "", "UDP port", numeral: true)
            }
            // Let the tallest value set the row height without taking space from the log.
            .fixedSize(horizontal: false, vertical: true)
            if let line = HostingCustom.runningLine(server, hosting.content(server.id)) {
                Label(line, systemImage: "square.on.square").font(.system(size: 13)).foregroundStyle(palette.secondary)
                    .padding(.horizontal, 6).fixedSize(horizontal: false, vertical: true)
            }
            if columns == 1 {
                VStack(alignment: .leading, spacing: 20) { joining(players, shown: 6); log.frame(height: 295) }
            } else {
                HStack(alignment: .top, spacing: 20) {
                    // The page never runs past the window: as many players as fit, and the rest behind
                    // All Players, which opens every one of them as a dialog. Where even How to join is
                    // taller than the window, this column scrolls.
                    ViewThatFits(in: .vertical) {
                        joining(players, shown: players.count)
                        joining(players, shown: 10)
                        joining(players, shown: 8)
                        joining(players, shown: 6)
                        joining(players, shown: 4)
                        joining(players, shown: 3)
                        joining(players, shown: 2)
                        joining(players, shown: 1)
                        joining(players, shown: 0)
                        ScrollView { joining(players, shown: 6) }
                    }
                    .frame(maxWidth: .infinity, maxHeight: .infinity, alignment: .topLeading)
                    log.frame(maxWidth: .infinity, maxHeight: .infinity, alignment: .topLeading)
                }
            }
        }
    }
    private func joining(_ players: [HostedStatus.Player], shown: Int) -> some View {
        VStack(alignment: .leading, spacing: 0) {
            label("How to join")
            FormGroup {
                let address = hosting.localAddress(server)
                FormWideRow("On your network") {
                    HostingJoinCopies(hosting: hosting, address: address, place: .network)
                } detail: {
                    VStack(alignment: .leading, spacing: 3) {
                        HostingJoinAddress(address: address)
                        // Off the ports the game's own list asks, friends need the address: say so here.
                        if !server.inLocalList {
                            Text("Not in the game’s own local list, which looks at ports \(String(server.listedPorts.lowerBound)) to \(String(server.listedPorts.upperBound)). Friends connect to this address.")
                        }
                    }
                }
                internet
                FormWideRow("Invite link", detail: "Opens CoD2 Unbound on a friend’s Mac on your network. The password is not in the link.") {
                    HostingCopyButton(hosting: hosting, title: "Copy Link", text: (try? LaunchLink.direct(address))?.url)
                }
                FormWideRow("Private invitation", detail: "For friends on your network. Stop sharing to disconnect these guests. Direct links and join codes still work.") {
                    if let id = hosting.invitations[server.id] {
                        let invite = PrivateInvitation(address: address, engine: hosting.asStarted(server).engine, id: id)
                        HostingCopyButton(hosting: hosting, title: "Copy invitation", text: invite?.url)
                        Button("Stop sharing") { hosting.changeInvitation(server) }.glassAction()
                            .disabled(hosting.changingInvitation.contains(server.id))
                    } else {
                        Button("Create invitation") { hosting.changeInvitation(server) }.glassAction()
                            .disabled(hosting.phase(server.id) == .starting || hosting.changingInvitation.contains(server.id) || JoinCode.code(for: address) == nil)
                    }
                }
                if hosting.onWiFi {
                    FormWideRow("This Mac is on Wi-Fi", detail: "AirDrop and Handoff can make players freeze for a moment. A network cable is steadier.") {
                        Button("Why") { NSWorkspace.shared.open(HostingCatalog.wifiGuide) }.glassAction().controlSize(.large).help("Opens the server guide on GitHub")
                    }
                }
            }
            .fixedSize(horizontal: false, vertical: true)
            Text("A join code is the address in a short form. It is made on this Mac and holds nothing else. Whoever has a code can read the address from it.")
                .font(StudioTypography.help).foregroundStyle(palette.tertiary).lineSpacing(1.5).fixedSize(horizontal: false, vertical: true)
                .padding(.horizontal, 6).padding(.top, 8)
            label("Players").padding(.top, 14)
            playerRows(players, shown: shown)
        }
        .frame(maxWidth: .infinity, alignment: .topLeading)
    }
    /// What the public list says of a public server, with its code once the internet address is known.
    @ViewBuilder private var internet: some View {
        if server.reach == .listed {
            let lookup = hosting.lookups[server.id] ?? HostingLookup()
            FormWideRow("Over the internet") {
                if let address = lookup.address { HostingJoinCopies(hosting: hosting, address: address, place: .internet) }
            } detail: {
                VStack(alignment: .leading, spacing: 5) {
                    if let address = lookup.address { HostingJoinAddress(address: address) }
                    HStack(spacing: 8) {
                        HostingLookupLabel(lookup: lookup)
                        Spacer(minLength: 0)
                        if lookup.state != .looking {
                            Button("Look Again") { hosting.lookAgain(server) }.glassAction().controlSize(.large).fixedSize()
                                .help("Asks the public list now. While this page is open it is asked every three minutes.")
                        }
                    }
                    Text(lookup.detail(port: server.port))
                    if lookup.state == .notSeen { steps }
                }
            }
        } else {
            FormWideRow(HostingLookup.networkTitle, detail: HostingLookup.networkDetail) {
                Button("Edit…") { edit() }.glassAction().controlSize(.large).fixedSize()
                    .accessibilityLabel("Edit who can join").help("Change its settings. They apply the next time it starts.")
            }
        }
    }
    private var steps: some View {
        VStack(alignment: .leading, spacing: 3) {
            ForEach(Array(HostingLookup.steps(port: server.port, local: hosting.ownAddress()).enumerated()), id: \.offset) { index, step in
                HStack(alignment: .firstTextBaseline, spacing: 5) {
                    Text("\(index + 1).").monospacedDigit()
                    if index == 0 {
                        Text(Self.linked(step)).tint(palette.link).help("How To opens the server guide on GitHub")
                    } else { Text(step) }
                }
            }
        }
        .padding(.leading, 4)
    }
    private static func linked(_ step: String) -> AttributedString {
        var link = AttributedString("How To")
        link.link = HostingCatalog.portGuide
        return AttributedString(step + " ") + link
    }
    private var log: some View {
        VStack(alignment: .leading, spacing: 0) {
            HStack(alignment: .firstTextBaseline) {
                label("Server log")
                Spacer()
                Button("Show in Finder") { NSWorkspace.shared.activateFileViewerSelecting([hosting.logURL(server.id)]) }.buttonStyle(.plain)
                    .font(.system(size: 13)).foregroundStyle(palette.link).padding(.trailing, 6)
            }
            ScrollViewReader { proxy in
                ScrollView {
                    LazyVStack(alignment: .leading, spacing: 2) {
                        ForEach(Array((hosting.logs[server.id] ?? []).enumerated()), id: \.offset) { index, line in
                            Text(line).font(.typewriter(12)).foregroundStyle(palette.secondary).textSelection(.enabled).id(index)
                                .frame(maxWidth: .infinity, alignment: .leading)
                        }
                    }
                    .padding(.vertical, 12).padding(.horizontal, 14)
                }
                .onChange(of: hosting.logs[server.id]?.count) { _, count in if let count, count > 0 { proxy.scrollTo(count - 1, anchor: .bottom) } }
            }
            .background(palette.well, in: RoundedRectangle(cornerRadius: 12, style: .continuous))
            .overlay(RoundedRectangle(cornerRadius: 12, style: .continuous).strokeBorder(palette.wellStroke, lineWidth: 1))
            .accessibilityLabel("Server log")
        }
    }
    private var title: some View {
        HStack(alignment: .firstTextBaseline, spacing: 14) {
            Text(server.name).font(.system(size: 22, weight: .bold)).foregroundStyle(palette.heading).lineLimit(1).accessibilityAddTraits(.isHeader)
            TimelineView(.periodic(from: .now, by: 30)) { context in
                StatusLabel(.ready, running(now: context.date))
            }
        }
    }
    private func edit() { main.pressed(server.id); hosting.editing = server.id }
    @ViewBuilder private func actions(_ status: HostedStatus?) -> some View {
        Group {
            // Not Stop Server, though it stands where Start Server was: a second press would end the server.
            Button("Edit…") { edit() }.glassAction().help("Change its settings. They apply the next time it starts.").fixedSize().mainButton(main)
            Button("Next Map") { hosting.nextMap(server) }.glassAction().disabled(status == nil).fixedSize()
            Button { model.join("127.0.0.1:\(server.port)", password: server.joinPassword.isEmpty ? nil : server.joinPassword) } label: { Label("Join", systemImage: "play.fill") }
                .prominentAction().disabled(status == nil || !model.canNavigate).fixedSize()
            Button("Stop Server") { main.pressed(server.id); hosting.stop(server) }.destructiveAction().fixedSize()
        }
        .controlSize(.large)
    }
    private func playerRows(_ players: [HostedStatus.Player], shown: Int) -> some View {
        let shown = min(shown, players.count)
        return FormGroup {
            if players.isEmpty {
                FormRow("No one is on the server yet", detail: "Share a code or an address from above.") { EmptyView() }
            } else {
                ForEach(players.prefix(shown)) { player in HostingPlayerRow(hosting: hosting, server: server, player: player) }
                if shown < players.count {
                    FormRow(shown == 0 ? "\(players.count) players" : "\(players.count - shown) more") {
                        Button("All \(players.count) Players…") { hosting.showingPlayers = server }.glassAction().controlSize(.regular).fixedSize()
                    }
                }
            }
        }
    }
    private func running(now: Date) -> String {
        guard case .running(let since) = hosting.phase(server.id) else { return "Starting…" }
        let minutes = max(0, Int(now.timeIntervalSince(since) / 60))
        return minutes < 1 ? "Running" : minutes < 60 ? "Running for \(minutes) min" : "Running for \(minutes / 60) h \(minutes % 60) min"
    }
    /// A section title above a form group (.sec-title): SF 13 semibold, secondary, sentence case.
    private func label(_ text: String) -> some View {
        Text(text).font(.system(size: 13, weight: .semibold)).foregroundStyle(palette.secondary).padding(.horizontal, 6).padding(.bottom, 8).accessibilityAddTraits(.isHeader)
    }
    /// A fact card: a count or the port as a stencil numeral (30, so 28 and up), words in SF 20.
    private func tile(_ value: String, suffix: String, _ caption: String, numeral: Bool = false) -> some View {
        VStack(alignment: .leading, spacing: 5) {
            Group {
                if numeral {
                    Text("\(Text(value).foregroundStyle(palette.numeral))\(Text(suffix).font(.stencil(18)).foregroundStyle(palette.tertiary))")
                        .font(.stencil(30)).monospacedDigit()
                } else {
                    Text(value).font(.system(size: 20, weight: .semibold)).foregroundStyle(palette.heading)
                }
            }
            .lineLimit(1).minimumScaleFactor(0.6)
            Text(caption).font(StudioTypography.help).foregroundStyle(palette.tertiary).lineLimit(1)
        }
        .padding(16).frame(maxWidth: .infinity, maxHeight: .infinity, alignment: .leading)
        .background(palette.panel, in: RoundedRectangle(cornerRadius: 20, style: .continuous))
        .overlay(RoundedRectangle(cornerRadius: 20, style: .continuous).strokeBorder(palette.panelStroke, lineWidth: 1))
        .accessibilityElement(children: .ignore).accessibilityLabel("\(value)\(suffix) \(caption)").accessibilityAddTraits(.isStaticText)
    }
}

/// An address as friends type it: the join code first, then the address it stands for. An address that nobody else
/// can use (this Mac without a network) has no code.
private struct HostingJoinAddress: View {
    var address: String
    @Environment(\.palette) private var palette
    var body: some View {
        HStack(alignment: .firstTextBaseline, spacing: 11) {
            if let code = JoinCode.code(for: address) { Text(code).font(.typewriter(15, bold: true)).foregroundStyle(palette.heading) }
            Text(address).font(.typewriter(12)).foregroundStyle(palette.address)
        }
        .textSelection(.enabled)
    }
}
/// Where the look-up stands: a word with a sign of its own, so its colour is never all that tells.
private struct HostingLookupLabel: View {
    var lookup: HostingLookup
    @Environment(\.palette) private var palette
    var body: some View {
        let words = lookup.title(time: lookup.at?.formatted(date: .omitted, time: .shortened) ?? "")
        switch lookup.state {
        case .looking:
            HStack(spacing: 6) {
                ProgressView().controlSize(.mini).accessibilityHidden(true)
                Text(words).font(.system(size: 12, weight: .semibold)).foregroundStyle(palette.secondary)
            }
        case .seen: StatusLabel(.ready, words)
        case .notSeen: StatusLabel(.needsChange, words)
        case .noAnswer: StatusLabel(.notMeasured, words)
        }
    }
}
private struct HostingJoinCopies: View {
    var hosting: HostingModel
    var address: String
    var place: HostingPlace
    var body: some View {
        HStack(spacing: 8) {
            if let code = JoinCode.code(for: address) { HostingCopyButton(hosting: hosting, title: "Copy Code", text: code, spoken: place.copyCode(code)) }
            HostingCopyButton(hosting: hosting, title: "Copy Address", text: address, spoken: place.copyAddress(address))
        }
    }
}
/// Copies a text and says Copied for a moment, as wide as before.
private struct HostingCopyButton: View {
    var hosting: HostingModel
    var title: String
    var text: String?
    var spoken: String?
    @State private var copied = 0
    @State private var shown = false
    var body: some View {
        Button {
            guard let text else { return }
            hosting.copy(text); shown = true; copied += 1
            NSAccessibility.post(element: NSApp as Any, notification: .announcementRequested, userInfo: [.announcement: "Copied."])
        } label: {
            ZStack { Text(title).opacity(shown ? 0 : 1); Text("Copied").opacity(shown ? 1 : 0) }
        }
        .glassAction().controlSize(.large).fixedSize().disabled(text == nil)
        .accessibilityLabel(spoken ?? title)
        .task(id: copied) {
            guard shown else { return }
            try? await Task.sleep(for: .seconds(2))
            if !Task.isCancelled { shown = false }
        }
    }
}

// MARK: - Export

private struct HostingExportSheet: View {
    @ObservedObject var hosting: HostingModel
    var server: HostedServer
    @Environment(\.palette) private var palette
    @State private var passwords = false
    @State private var matchSettings = true

    var body: some View {
        SheetScaffold(icon: .symbol("doc.text"), title: "Export “\(server.name)” for another machine",
                      message: "Writes a folder you can copy to a Linux or Windows server. Nothing is uploaded.", width: 560,
                      actions: [.cancel { hosting.exporting = nil }, .primary("Export…") { export() }]) {
            FormGroup {
                FormRow(HostingConfig.configName, detail: "Name, rules, maps and limits, with a comment on every line.") { included }
                FormRow("Start commands", detail: "One for Linux, one for Windows, for \(server.engine == .cod2x ? "CoD2x" : "the original 1.3").") { included }
                if server.rules == .zpam {
                    FormRow("zPAM match settings", detail: "The match mode and its rules. zPAM’s files are not copied; the read-me links the release to download.") {
                        SwitchToggle("Include zPAM match settings", isOn: $matchSettings)
                    }
                }
                FormRow("Passwords", detail: passwords ? "On, the file holds your passwords. Share it with care." : "Off, the file says CHANGE_ME where each password goes.") {
                    SwitchToggle("Include passwords", isOn: $passwords)
                }
            }
        } note: {
            Text("Game files are never included.")
        }
    }
    private var included: some View { StatusLabel(.ready, "Included") }
    private func export() {
        let panel = NSOpenPanel()
        panel.canChooseFiles = false; panel.canChooseDirectories = true; panel.canCreateDirectories = true; panel.allowsMultipleSelection = false
        panel.message = "Choose where to put the server’s folder."; panel.prompt = "Export"
        guard panel.runModal() == .OK, let parent = panel.url else { return }
        do {
            let folder = try hosting.export(server, to: parent, passwords: passwords, matchSettings: matchSettings)
            hosting.exporting = nil
            NSWorkspace.shared.activateFileViewerSelecting([folder])
        } catch { hosting.notify("Couldn’t write the files. \(error.localizedDescription)") }
    }
}

/// Maps and mods on this server: what the host added, each with Remove, and Add… for more. Problems with
/// a chosen item show as a banner at the top; a name the server already has asks before it is replaced.
private struct HostingFilesSheet: View {
    @ObservedObject var hosting: HostingModel
    var server: HostedServer
    @Environment(\.palette) private var palette

    var body: some View {
        let content = hosting.content(server.id)
        VStack(alignment: .leading, spacing: 16) {
            HStack(alignment: .top, spacing: 14) {
                Image(systemName: "square.on.square").font(.system(size: 20, weight: .medium)).foregroundStyle(palette.accent)
                    .frame(width: 44, height: 44).background(palette.selection, in: RoundedRectangle(cornerRadius: 12, style: .continuous))
                    .accessibilityHidden(true)
                VStack(alignment: .leading, spacing: 4) {
                    Text("Maps and mods on this server").font(.system(size: 17, weight: .semibold)).foregroundStyle(palette.heading).accessibilityAddTraits(.isHeader)
                    Text("Players need these files to join “\(server.name)”. Add .iwd map files, or a mod folder with .iwd files in it.")
                        .font(.system(size: 13)).foregroundStyle(palette.secondary).lineSpacing(2).fixedSize(horizontal: false, vertical: true)
                }
                Spacer(minLength: 0)
            }
            if let problem = hosting.filesProblem { Banner(.error, title: problem.title, message: problem.message) }
            if content.isEmpty {
                VStack(spacing: 8) {
                    Image(systemName: "square.on.square").font(.system(size: 20, weight: .regular)).foregroundStyle(palette.secondary).accessibilityHidden(true)
                    Text("No maps or mods yet").font(.system(size: 14, weight: .semibold)).foregroundStyle(palette.text)
                    Text("This server plays the stock maps. Add a map pack or a mod and its maps appear in Add Map.")
                        .font(.system(size: 12)).foregroundStyle(palette.secondary).multilineTextAlignment(.center).frame(maxWidth: 400).fixedSize(horizontal: false, vertical: true)
                }
                .frame(maxWidth: .infinity).padding(.vertical, 30)
                .background(palette.well, in: RoundedRectangle(cornerRadius: FormMetrics.radius(.inset), style: .continuous))
                .overlay(RoundedRectangle(cornerRadius: FormMetrics.radius(.inset), style: .continuous).strokeBorder(palette.wellStroke, lineWidth: 1))
            } else {
                ScrollView {
                    FormGroup { ForEach(content.files) { file in row(file) } }
                }
                .frame(maxHeight: 320).fixedSize(horizontal: false, vertical: true)
            }
            Text(HostingCustom.footer(content)).font(.system(size: 12)).foregroundStyle(palette.tertiary).padding(.horizontal, 6).fixedSize(horizontal: false, vertical: true)
            HStack(spacing: 8) {
                Group {
                    if content.isEmpty { Button(action: choose) { Label("Add…", systemImage: "plus") }.prominentAction() }
                    else { Button(action: choose) { Label("Add…", systemImage: "plus") }.glassAction() }
                }
                .actionControlSize().disabled(hosting.copying)
                if hosting.copying { ProgressView().controlSize(.small).accessibilityLabel("Copying") }
                Spacer(minLength: 8)
                Group {
                    if content.isEmpty { Button("Done") { hosting.editingFiles = nil }.glassAction() }
                    else { Button("Done") { hosting.editingFiles = nil }.prominentAction() }
                }
                .actionControlSize().keyboardShortcut(.defaultAction).disabled(hosting.copying)
            }
            .padding(.top, 2)
        }
        .padding(22)
        .frame(width: 576, alignment: .leading)
        .environment(\.formContext, .inset)
        .alert(hosting.replacing.map { "Replace “\($0.file.name)” on this server?" } ?? "", isPresented: Binding(get: { hosting.replacing != nil }, set: { if !$0 { hosting.replacing = nil } }),
               presenting: hosting.replacing) { replacement in
            Button("Keep Current", role: .cancel) { hosting.replacing = nil }
            Button("Replace") { Task { await hosting.replace(replacement) } }.keyboardShortcut(.defaultAction)
        } message: { replacement in Text(replacement.message) }
    }
    private func row(_ file: HostedFile) -> some View {
        HStack(spacing: 12) {
            Image(systemName: file.kind == .mod ? "folder" : "square.on.square").font(.system(size: 13, weight: .medium)).foregroundStyle(palette.accent)
                .frame(width: 28, height: 28).background(palette.selection, in: RoundedRectangle(cornerRadius: 8, style: .continuous)).accessibilityHidden(true)
            VStack(alignment: .leading, spacing: 3) {
                HStack(spacing: 6) {
                    Text(file.displayName).font(.system(size: 14)).foregroundStyle(palette.text).lineLimit(1).truncationMode(.middle)
                    Badge(file.badge)
                }
                Text(file.detail).font(.system(size: 12)).foregroundStyle(palette.tertiary).lineLimit(2).fixedSize(horizontal: false, vertical: true)
            }
            .frame(maxWidth: .infinity, alignment: .leading)
            Text(HostingCustom.size(file.bytes)).font(.system(size: 12)).monospacedDigit().foregroundStyle(palette.tertiary).fixedSize()
            Button("Remove") { Task { await hosting.removeFile(file, from: server) } }.glassAction().controlSize(.regular).fixedSize().disabled(hosting.copying || hosting.isRunning(server.id))
                .accessibilityLabel("Remove \(file.displayName) from this server")
                .help(hosting.isRunning(server.id) ? "Stop the server to remove its files" : "Removes this server’s copy. Your own file stays where it is.")
        }
        .padding(.horizontal, FormMetrics.rowInset(.inset)).padding(.vertical, 10)
        .overlay(alignment: .top) { Rectangle().fill(palette.separator).frame(height: 1) }
        .accessibilityElement(children: .contain)
    }
    private func choose() {
        let panel = NSOpenPanel()
        panel.canChooseFiles = true; panel.canChooseDirectories = true; panel.allowsMultipleSelection = true; panel.resolvesAliases = true
        panel.message = "Choose .iwd map files, or a mod folder with .iwd files in it."; panel.prompt = "Add"
        guard panel.runModal() == .OK, !panel.urls.isEmpty else { return }
        let urls = panel.urls
        Task { await hosting.addFiles(urls, to: server) }
    }
}

/// One player on a running server, with the button that removes them.
private struct HostingPlayerRow: View {
    var hosting: HostingModel
    var server: HostedServer
    var player: HostedStatus.Player
    @Environment(\.palette) private var palette
    var body: some View {
        FormRow(player.shown, minHeight: 40) {
            Text("\(player.ping) ms").font(.system(size: 12)).monospacedDigit().foregroundStyle(palette.tertiary)
            Button("Kick") { hosting.kick(player, from: server) }.glassAction().controlSize(.regular)
                .accessibilityLabel("Remove \(player.shown) from the server")
        }
    }
}

/// Everyone on a running server, when its page has room for only some of them.
private struct HostingPlayersSheet: View {
    @ObservedObject var hosting: HostingModel
    var server: HostedServer
    var body: some View {
        let status = hosting.statuses[server.id]
        let players = status?.players ?? []
        SheetScaffold(icon: .symbol("person.2"), title: "Players on \(server.name)",
                      message: status.map { "\(players.count) of \($0.maxPlayers). Kick removes a player; they \(HostedKick.joinAgain(server))." } ?? "The server isn’t answering.",
                      actions: [.primary("Done") { hosting.showingPlayers = nil }]) {
            ScrollView {
                FormGroup {
                    if players.isEmpty { FormRow("No one is on the server", detail: nil) { EmptyView() } }
                    ForEach(players) { player in HostingPlayerRow(hosting: hosting, server: server, player: player) }
                }
            }
            .frame(maxHeight: 380)
        }
    }
}

#if COD2_LAUNCHER_SNAPSHOTS
// MARK: - Review harness

extension LauncherModel {
    /// The Hosting board's states, with invented sample data.
    func previewHosting(_ screen: String) {
        var friends = HostedServer.new(id: "friends", name: "Friday Night Rifles")
        friends.adminPassword = "sample"
        var scrim = HostedServer.new(id: "scrim", name: "Scrim Room")
        scrim.adminPassword = "sample"; scrim.rules = .zpam; scrim.port = 28961; scrim.maps = ["mp_toujane", "mp_dawnville", "mp_matmata"]
        let release = ZPAMRelease(version: "4.12", asset: "zpam412.zip", url: ZPAMRelease.projectURL, bytes: 183_607_173, sha256: String(repeating: "0", count: 64))
        let status = HostedStatus(map: "mp_toujane", gameType: "tdm", maxPlayers: 12,
                                  players: [.init(id: 0, name: "Sample Player", score: 14, ping: 4), .init(id: 1, name: "Second Sample", score: 9, ping: 21),
                                            .init(id: 2, name: "Third Sample", score: 3, ping: 38)])
        let log = ["CoD2 MP 1.3 build mac-arm64", "Opening IP socket: 0.0.0.0:28960", "execing server.cfg", "------ Server Initialization ------",
                   "Server: mp_toujane", "-----------------------------------", "Sample Player connected", "Second Sample connected", "Third Sample connected"]
        // The custom maps and mods boards (proposed, 0.5.2): invented files, mod and servers.
        if screen.hasPrefix("servers-hosting-custom") || screen.hasPrefix("servers-hosting-files") {
            previewCustom(screen); return
        }
        switch screen {
        case "servers-hosting-new", "servers-hosting-add-map":
            hosting.preview(servers: [], selection: nil, draft: HostedServer.new(id: "draft", name: "My Server"))
            hosting.addingMap = screen.hasSuffix("add-map")
        case "servers-hosting-running-wifi":
            hosting.preview(servers: [friends, scrim], selection: "friends", phases: ["friends": .running(since: Date().addingTimeInterval(-41 * 60))],
                            statuses: ["friends": status], logs: ["friends": log], onWiFi: true)
        case "servers-hosting-zpam-missing", "servers-hosting-zpam-getting", "servers-hosting-zpam-ready":
            let state: ZPAMState = screen.hasSuffix("missing") ? .missing(release) : screen.hasSuffix("getting") ? .getting(release, received: 71_303_168) : .ready(version: "4.12")
            hosting.preview(servers: [friends, scrim], selection: "scrim", zpam: [.four: state])
        case "servers-hosting-port-busy":
            hosting.preview(servers: [friends, scrim], selection: "friends", phases: ["friends": .portBusy(next: 28962)])
        case "servers-hosting-running":
            hosting.preview(servers: [friends, scrim], selection: "friends", phases: ["friends": .running(since: Date().addingTimeInterval(-41 * 60))],
                            statuses: ["friends": status], logs: ["friends": log])
        case "servers-hosting-internet-looking", "servers-hosting-internet-seen", "servers-hosting-internet-unseen", "servers-hosting-internet-silent":
            friends.reach = .listed
            let time = Calendar.current.date(bySettingHour: 20, minute: 14, second: 0, of: Date()), address = "203.0.113.24:28960"
            let lookup = screen.hasSuffix("looking") ? HostingLookup(address: address) : screen.hasSuffix("silent") ? HostingLookup(state: .noAnswer, at: time)
                : HostingLookup(state: screen.hasSuffix("unseen") ? .notSeen : .seen, at: time, address: address)
            hosting.preview(servers: [friends, scrim], selection: "friends", phases: ["friends": .running(since: Date().addingTimeInterval(-9 * 60))],
                            statuses: ["friends": lookup.state == .seen ? status : HostedStatus(map: "mp_toujane", gameType: "tdm", maxPlayers: 12, players: [])],
                            logs: ["friends": log], lookups: ["friends": lookup])
        case "servers-hosting-full", "servers-hosting-players":
            // A full server: the page lists the players it has room for, the dialog all of them.
            var full = status
            full.players = (0..<12).map { .init(id: $0, name: ["Sample Player", "Second Sample", "Third Sample"][$0 % 3] + ($0 < 3 ? "" : " \($0 + 1)"), score: 20 - $0, ping: 4 + $0 * 7) }
            hosting.preview(servers: [friends, scrim], selection: "friends", phases: ["friends": .running(since: Date().addingTimeInterval(-41 * 60))],
                            statuses: ["friends": full], logs: ["friends": log], showingPlayers: screen.hasSuffix("players") ? friends : nil)
        case "servers-hosting-export":
            hosting.preview(servers: [friends, scrim], selection: "scrim", zpam: [.four: .ready(version: "4.12")], exporting: scrim)
        default:
            hosting.preview(servers: [], selection: nil)
        }
    }
    private func previewCustom(_ screen: String) {
        let pack = HostedFile(kind: .map, name: "coastal_pack.iwd", copied: ["coastal_pack.iwd"], maps: ["mp_kestrel_ridge", "mp_saltmarsh"],
                              archives: ["coastal_pack.iwd"], bytes: 96_000_000, archiveBytes: 96_000_000)
        let mill = HostedFile(kind: .map, name: "old_mill.iwd", copied: ["old_mill.iwd"], maps: ["mp_old_mill"], archives: ["old_mill.iwd"], bytes: 21_000_000, archiveBytes: 21_000_000)
        let mod = HostedFile(kind: .mod, name: "northwind", copied: ["z_northwind.iwd"], maps: [], gameTypes: ["hold_the_line", "fireteam"], title: "Northwind Realism",
                             archives: ["z_northwind.iwd"], bytes: 31_000_000, archiveBytes: 31_000_000)
        var custom = HostedServer.new(id: "northwind", name: "Northwind Customs")
        custom.adminPassword = "sample"; custom.mod = "northwind"; custom.maps = ["mp_toujane", "mp_saltmarsh", "mp_carentan", "mp_kestrel_ridge", "mp_old_mill"]
        custom.reach = .listed; custom.joinPassword = "sample"
        var scrim = HostedServer.new(id: "scrim", name: "Sunday Rifles · Scrim"); scrim.adminPassword = "sample"
        var lan = HostedServer.new(id: "lan", name: "LAN night", engine: .original); lan.adminPassword = "sample"; lan.port = 28962
        var contents = ["northwind": HostedContent(files: [pack, mill, mod])]
        var problem: HostingCustom.Problem?
        var replacing: HostingModel.Replacement?
        var phases: [String: HostingModel.Phase] = [:], statuses: [String: HostedStatus] = [:], logs: [String: [String]] = [:]
        var files = false
        switch screen {
        case "servers-hosting-custom-add-map": hosting.addingMap = true; custom.maps = ["mp_toujane", "mp_carentan", "mp_railyard", "mp_brecourt", "mp_saltmarsh"]
        case "servers-hosting-custom-bad-address": custom.downloadAddress = "maps.example.net/cod2"
        case "servers-hosting-custom-address": custom.downloadAddress = "https://maps.example.net/cod2"
        case "servers-hosting-custom-zpam", "servers-hosting-custom-zpam-running":
            custom.rules = .zpam
            if screen.hasSuffix("running") { phases["northwind"] = .running(since: Date().addingTimeInterval(-42 * 60)) }
        case "servers-hosting-custom-room":
            custom.engine = .original
            let more = ["harbor_yard", "quarry_road", "winter_farm", "canal_bridge", "north_station", "vineyard"].map { name in
                HostedFile(kind: .map, name: name + ".iwd", copied: [name + ".iwd"], maps: ["mp_" + name], archives: [name + ".iwd"], bytes: 18_000_000, archiveBytes: 18_000_000)
            }
            contents["northwind"] = HostedContent(files: [pack, mill, mod] + more)
        case "servers-hosting-custom-downloads-off": custom.allowDownload = false
        case "servers-hosting-custom-mod-missing": contents["northwind"] = HostedContent(files: [pack, mill])
        case "servers-hosting-custom-running":
            phases["northwind"] = .running(since: Date().addingTimeInterval(-42 * 60))
            statuses["northwind"] = HostedStatus(map: "mp_saltmarsh", gameType: "tdm", maxPlayers: 12,
                                                 players: [.init(id: 0, name: "Sgt. Morrow", score: 14, ping: 4), .init(id: 1, name: "vargr", score: 9, ping: 31),
                                                           .init(id: 2, name: "Mako", score: 6, ping: 38), .init(id: 3, name: "nyx", score: 3, ping: 52)])
            logs["northwind"] = ["Opening IP socket: 0.0.0.0:28960", "execing server.cfg", "------ Server Initialization ------", "Server: mp_saltmarsh",
                                 "-----------------------------------", "vargr connected", "Mako connected", "nyx connected"]
        case "servers-hosting-files": files = true
        case "servers-hosting-files-empty":
            files = true; contents["northwind"] = HostedContent(); custom.mod = ""; custom.maps = ["mp_toujane", "mp_carentan", "mp_railyard", "mp_brecourt"]
        case "servers-hosting-files-bad": files = true; problem = .notArchive("quarry_v2.zip")
        case "servers-hosting-files-no-iwd": files = true; problem = .noArchives("realism_beta")
        case "servers-hosting-files-room": files = true; problem = .room("coastal_pack.iwd", needed: 96_000_000, free: 40_000_000)
        case "servers-hosting-files-replace":
            files = true
            replacing = .init(server: custom, source: URL(fileURLWithPath: "/tmp/old_mill.iwd"), file: mill,
                              message: "This server already has a file with that name. The one you chose is 23 MB, from 14 Dec; the one there is 21 MB, from 2 Dec.")
        default: break
        }
        hosting.preview(servers: [custom, scrim, lan], selection: "northwind", phases: phases, statuses: statuses, logs: logs, contents: contents,
                        editingFiles: files ? custom : nil, filesProblem: problem, replacing: replacing)
    }
}
#endif
