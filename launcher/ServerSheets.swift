import SwiftUI

// Owner: ship-servers. Sheets for joining servers (AllSheets board): Connect to Address, a server's
// password, and switching the game version for one match.

/// File › Connect to Address… (⌘L) and the Servers toolbar: accepts a join code, `host:port`, a host name with
/// or without a port, or a `cod2x://`/`cod2://` link; asks that one server and shows what answered. A join code
/// is read here and nowhere else.
struct ConnectSheet: View {
    @ObservedObject var model: LauncherModel
    @State private var address: String
    @State private var password = ""
    @State private var addFavorite = false
    @State private var lookup = Lookup.idle
    @Environment(\.palette) private var palette
    enum Lookup { case idle, asking(String), answered(GameServer), silent(String) }
    init(model: LauncherModel, address: String?) {
        self.model = model
        let input = ServerAddressInput.parse(address ?? "")
        _address = State(initialValue: input?.address ?? address ?? "")
        _password = State(initialValue: input?.password ?? "")
        #if COD2_LAUNCHER_SNAPSHOTS
        if let typed = model.previewTyped { _address = State(initialValue: typed) }
        #endif
    }
    private var invitation: PrivateInvitation? { PrivateInvitation(address.trimmingCharacters(in: .whitespacesAndNewlines)) }
    private var code: JoinCode.Reading { JoinCode.read(address) }
    private var parsed: (address: String, password: String?)? {
        if let invitation { return (invitation.address, nil) }
        return switch code {
        case .server(let server): (server, nil)
        case .wrong: nil
        case .none: ServerAddressInput.parse(address)
        }
    }
    private var invalid: Bool { !address.trimmingCharacters(in: .whitespacesAndNewlines).isEmpty && parsed == nil }
    private var passwordProblem: String? { ServerAddressInput.passwordProblem(password) }
    var body: some View {
        SheetScaffold(icon: .symbol("link"), title: "Connect to an address", message: "For a server that isn’t in the list, or one a friend sent you.",
                      actions: [.cancel { model.dismissSheet() },
                                .primary("Join", symbol: "play.fill", enabled: parsed != nil && passwordProblem == nil && model.canJoinServer, join)]) {
            VStack(alignment: .leading, spacing: 8) {
                LauncherTextField("Server address", text: $address, prompt: "Address or join code", shape: .capsule, monospaced: true, invalid: invalid, autofocus: true)
                    .onSubmit(join)
                status.padding(.leading, 8)
            }
            LauncherTextField("Server password", text: $password, prompt: "Password, only if the server needs one", shape: .capsule, secure: true,
                              invalid: passwordProblem != nil)
            if let invitation {
                explained("Private invitation · \(invitation.engine.versionName) · \(invitation.address)",
                          "Join starts a new game. The host can disconnect everyone who joins with this invitation.", palette.secondary)
            } else {
                FormGroup { FormRow("Add to Favorites", isOn: $addFavorite) }
            }
            if let passwordProblem {
                Label(passwordProblem, systemImage: "exclamationmark.triangle").font(.system(size: 12)).foregroundStyle(palette.negative)
                    .fixedSize(horizontal: false, vertical: true).padding(.leading, 8)
            }
            if invitation == nil { recent }
        } note: {
            Text("Accepts a join code, an address, a name with a port, or a cod2x:// or cod2:// link.")
        }
        .task(id: parsed?.address) { await ask(parsed?.address) }
        .onChange(of: address) { _, _ in if let link = parsed?.password, password.isEmpty { password = link } }
    }

    @ViewBuilder private var status: some View {
        if code == .wrong {
            explained("This join code can’t be right.", "Compare it with the one your friend sent, or ask for the address.", palette.negative)
        } else if invalid {
            Label("Use a host name or IP address, with an optional port from 1 to 65535. For example, 203.0.113.24:28960.", systemImage: "exclamationmark.triangle")
                .font(.system(size: 12)).foregroundStyle(palette.negative).fixedSize(horizontal: false, vertical: true)
        } else {
            switch lookup {
            case .idle: EmptyView()
            case .asking(let target):
                HStack(spacing: 6) { ProgressView().controlSize(.mini); Text("Asking \(target)…") }
                    .font(.system(size: 12)).foregroundStyle(palette.secondary)
                    .accessibilityElement(children: .combine)
            case .answered(let server) where server.punkbuster:
                explained("\(answer(server)) · needs PunkBuster", "CoD2 Unbound doesn’t include it, and this server lets nobody in without it.", palette.caution)
            case .answered(let server) where code != .none:
                explained(answer(server), "This code stands for \(server.address).", palette.positive, symbol: "checkmark.circle")
            case .answered(let server):
                StatusLabel(.ready, answer(server))
            case .silent(let target) where code != .none:
                explained("Nothing answered at \(target).", JoinCode.isPrivate(target)
                    ? "This code is for people on the host’s own network. If you aren’t on it, ask for the code under “Over the internet”."
                    : "The code itself is right. The server may have stopped, or its router doesn’t let you in. You can still join and the game will try to connect.", palette.caution)
            case .silent(let target):
                Label("Nothing answered at \(target). Check the address and port. You can still join and the game will try to connect.", systemImage: "exclamationmark.triangle")
                    .font(.system(size: 12)).foregroundStyle(palette.caution).fixedSize(horizontal: false, vertical: true)
                    .accessibilityElement(children: .combine)
            }
        }
    }

    /// What is so, and under it what that means.
    private func explained(_ line: String, _ meaning: String, _ color: Color, symbol: String = "exclamationmark.triangle") -> some View {
        VStack(alignment: .leading, spacing: 4) {
            Label(line, systemImage: symbol).fontWeight(.semibold).foregroundStyle(color)
            Text(meaning).foregroundStyle(palette.secondary).padding(.leading, 22)
        }
        .font(.system(size: 12)).fixedSize(horizontal: false, vertical: true).accessibilityElement(children: .combine)
    }

    private func answer(_ server: GameServer) -> String {
        "\(QuakeColors.plain(server.name)) answered · \(MapCatalog.displayName(server.map)) · \(server.playerCount) of \(server.maxPlayers) players · \(server.ping) ms\(server.password ? " · needs a password" : "")"
    }

    @ViewBuilder private var recent: some View {
        let entries = model.library.recent.prefix(4).map { address in (address, model.knownServer((try? LaunchLink.canonicalAddress(address)) ?? address)) }
        if !entries.isEmpty {
            VStack(alignment: .leading, spacing: 4) {
                Text("Recent addresses").font(.system(size: 12, weight: .semibold)).foregroundStyle(palette.secondary)
                    .padding(.leading, 4).padding(.bottom, 2).accessibilityAddTraits(.isHeader)
                ForEach(entries, id: \.0) { entry in
                    Button { address = entry.0 } label: {
                        HStack(spacing: 12) {
                            Text(entry.0).font(.typewriter(13)).foregroundStyle(palette.address).frame(width: 170, alignment: .leading)
                            Text(entry.1.map { QuakeColors.plain($0.name) } ?? "Not seen in the list").foregroundStyle(palette.secondary).lineLimit(1)
                                .frame(maxWidth: .infinity, alignment: .leading)
                            if let date = model.lastLaunched(entry.0) {
                                Text(date.formatted(.dateTime.day(.twoDigits).month(.abbreviated))).font(.system(size: 12)).foregroundStyle(palette.tertiary)
                            }
                        }
                        .font(.system(size: 13))
                        .padding(.horizontal, 8).frame(height: 30).contentShape(Rectangle())
                    }
                    .buttonStyle(RowButtonStyle(radius: 8))
                    .accessibilityLabel("Use \(entry.0)\(entry.1.map { ", " + QuakeColors.plain($0.name) } ?? "")")
                }
            }
        }
    }

    /// Waits for typing to pause, then asks that one server for its status (never in the review harness).
    private func ask(_ target: String?) async {
        guard let target else { lookup = .idle; return }
        if model.snapshot {
            lookup = model.knownServer(target).map(Lookup.answered) ?? .silent(target); return
        }
        lookup = .asking(target)
        try? await Task.sleep(for: .milliseconds(600))
        guard !Task.isCancelled else { return }
        if let server = await ServerQueries.server(target) {
            guard !Task.isCancelled else { return }
            lookup = .answered(server)
        } else if !Task.isCancelled {
            lookup = .silent(target)
        }
    }

    private func join() {
        guard let parsed, passwordProblem == nil, model.canJoinServer else { return }
        let target: String
        if case .answered(let server) = lookup, (try? LaunchLink.canonicalAddress(server.address)) == parsed.address {
            model.remember(server)
            if !model.library.cache.contains(where: { $0.address == server.address }) { model.library.cache.append(server) }
            target = server.address
        } else {
            target = parsed.address
        }
        if invitation == nil, addFavorite {
            if !model.isFavorite(target) { model.favorite(target) } else { model.saveLibrary() }
        }
        model.dismissSheet()
        model.join(target, password: password.isEmpty && invitation == nil ? nil : password,
                   source: invitation == nil ? nil : .link, invitation: invitation)
    }
}

/// Join on a server that needs PunkBuster, however the player came to it. Such a server refuses this game.
struct PunkBusterSheet: View {
    @ObservedObject var model: LauncherModel
    var request: JoinRequest
    @Environment(\.palette) private var palette
    var body: some View {
        SheetScaffold(icon: .symbol("shield"), title: "“\(model.joinName(request.address))” needs PunkBuster",
                      message: "This server lets nobody in without PunkBuster, an anti-cheat program. CoD2 Unbound doesn’t include it, so the server would send you away.",
                      width: 500, actions: [back]) {
            Text("Try Anyway helps only if the server has switched PunkBuster off since it last answered.")
                .font(.system(size: 12)).foregroundStyle(palette.secondary).fixedSize(horizontal: false, vertical: true).padding(.leading, 6)
        } note: {
            Button("Try Anyway") { model.goOn(request, anyway: true) }.quietAction().disabled(!model.canJoinServer)
        }
    }
    private var back: SheetAction {
        var action = SheetAction.primary("Back to Servers") { model.dismissSheet(); model.navigate(to: .servers) }
        action.initialFocus = true
        return action
    }
}

/// Join a locked server: the password (filled in when it was remembered), and whether to keep it
/// in this Mac's keychain.
struct PasswordSheet: View {
    @ObservedObject var model: LauncherModel
    var address: String
    var anyway: Bool
    @State private var password: String
    @State private var remember: Bool
    private let saved: Bool
    @Environment(\.palette) private var palette
    init(model: LauncherModel, address: String, anyway: Bool = false) {
        self.model = model; self.address = address; self.anyway = anyway
        let existing = model.savedPassword(for: address)
        saved = existing != nil
        _password = State(initialValue: existing ?? "")
        _remember = State(initialValue: true)
    }
    private var name: String { model.knownServer((try? LaunchLink.canonicalAddress(address)) ?? address).map { QuakeColors.plain($0.name) } ?? address }
    private var problem: String? { ServerAddressInput.passwordProblem(password) }
    var body: some View {
        SheetScaffold(icon: .symbol("lock"), title: "“\(name)” needs a password", message: "The people who run the server hand it out.", width: 460,
                      actions: [.cancel { model.dismissSheet() }, .primary("Join", symbol: "play.fill", enabled: !password.isEmpty && problem == nil && model.canJoinServer, join)]) {
            VStack(alignment: .leading, spacing: 10) {
                LauncherTextField("Password for \(name)", text: $password, prompt: "Password", shape: .capsule, secure: true, invalid: problem != nil, autofocus: true)
                    .onSubmit(join)
                if let problem {
                    Label(problem, systemImage: "exclamationmark.triangle").font(.system(size: 12)).foregroundStyle(palette.negative)
                        .fixedSize(horizontal: false, vertical: true)
                }
                Checkbox("Remember for this server, on this Mac only", isOn: $remember).padding(.leading, 6)
                    .help(saved ? "Untick to forget the saved password when you join" : "Keeps the password in your keychain on this Mac; it never syncs")
            }
        }
    }
    private func join() {
        guard !password.isEmpty, problem == nil, model.canJoinServer else { return }
        model.dismissSheet()
        if remember {
            if !model.rememberPassword(password, for: address) {
                model.flash("The password couldn’t be saved in your keychain, so it was used for this game only.")
            }
        } else if saved {
            model.rememberPassword(nil, for: address)
        }
        model.join(address, password: password, anyway: anyway)
    }
}

/// Start CoD2x for a CoD2x server when the player's normal version is Original 1.3.
struct SwitchVersionSheet: View {
    @ObservedObject var model: LauncherModel
    var request: EngineRequest
    @State private var dontAsk = false
    var body: some View {
        let server = (try? LaunchLink.canonicalAddress(request.link.address)).flatMap(model.knownServer)
        let target = GameEngine.cod2x
        let normal = model.normalEngine
        let name = server.map { QuakeColors.plain($0.name) } ?? request.link.address
        let loadout = model.usesLoadouts ? model.studio.activeProfile?.displayName : nil
        SheetScaffold(icon: .symbol("cpu"), title: "“\(name)” runs \(server.map(ServerVersion.label) ?? target.versionName)",
                      message: "You normally play \(normal.versionName). CoD2 Unbound will start \(target.versionName) for this match and go back to \(normal.versionName) afterwards."
                        + (loadout.map { " Your \($0) loadout works on both." } ?? ""),
                      width: 480,
                      actions: [.cancel { model.dismissSheet() },
                                .primary("Join with \(target.versionName)", symbol: "play.fill", enabled: model.canNavigate) {
                                    model.joinWithServerVersion(request, dontAskAgain: dontAsk)
                                }]) {
            Checkbox("Don’t ask again; always join CoD2x servers with CoD2x", isOn: $dontAsk).padding(.leading, 6)
                .help("Settings › Advanced › Reset Warnings brings this question back")
        }
    }
}
