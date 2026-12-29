import Foundation
import AppKit
import CryptoKit
import Darwin
import Network

// Servers › Hosting: the servers this Mac runs. Each has its own folder under the app's data
// (its config, log, the game's writable files); the game folder is only read. Nothing is contacted
// until a server is started or zPAM is asked for.

/// Where zPAM stands on this Mac for one of its two lines.
enum ZPAMState: Equatable {
    /// Not looked up yet, or the look-up failed (`String` says why).
    case unknown, failed(String)
    case missing(ZPAMRelease)
    case getting(ZPAMRelease, received: Int)
    case ready(version: String)
}

@MainActor final class HostingModel: ObservableObject {
    enum Phase: Equatable {
        case stopped, starting
        case running(since: Date)
        case failed(String)
        /// The port is taken; `next` is the first free one after it.
        case portBusy(next: Int)
    }
    let folder: URL
    private let bindAddress: String
    /// The game app that carries the dedicated servers, and the game data they read.
    var gameBundle: URL
    var dataPath: () -> String = { "" }
    var canStart: () -> Bool = { true }
    var notify: (String) -> Void = { _ in }
    var onStarted: (HostedServer.Reach, GameEngine) -> Void = { _, _ in }
    var onFailure: () -> Void = {}
    /// This Mac's address on its own network, or nil without one; tests and pictures put theirs here.
    var ownAddress: () -> String? = HostingNetwork.localIPv4
    /// Asks the public list. Without one nothing is asked, as in tests and pictures.
    struct PublicList {
        var ownAddress: @MainActor () async -> String?
        var listed: @MainActor (GameEngine) async -> (addresses: [String], answered: Bool)
    }
    var publicList: PublicList?
    /// What the list last said of each running public server.
    @Published private(set) var lookups: [String: HostingLookup] = [:]
    /// Counts the presses of Look Again.
    @Published private(set) var looks = 0
    /// The ports that servers here had since the app started: the list keeps an entry for a while.
    private var usedPorts: [String: Set<Int>] = [:]
    @Published private(set) var servers: [HostedServer] = []
    @Published var selection: String?
    /// A new server that isn't saved yet. Saved servers save as they are edited.
    @Published var draft: HostedServer?
    /// The running server whose settings are shown instead of its running page.
    @Published var editing: String?
    @Published private(set) var phases: [String: Phase] = [:]
    @Published private(set) var invitations: [String: String] = [:]
    @Published private(set) var changingInvitation: Set<String> = []
    // If the reply is lost, retry the same command. Never share an unconfirmed link.
    private var opening: [String: String] = [:]
    @Published private(set) var statuses: [String: HostedStatus] = [:]
    @Published private(set) var logs: [String: [String]] = [:]
    @Published private(set) var zpam: [ZPAMLine: ZPAMState] = [.four: .unknown, .three: .unknown]
    @Published var exporting: HostedServer?
    /// Whether this Mac reaches its network over Wi-Fi. There, AirDrop and Handoff take the radio away
    /// for a moment about twice a second, which players on a hosted server see as freezing and jumping.
    @Published private(set) var onWiFi = false
    private var pathMonitor: NWPathMonitor?
    /// The running server whose whole player list is open as a dialog: its page lists as many as fit.
    @Published var showingPlayers: HostedServer?
    /// The form's Add Map picker is open.
    @Published var addingMap = false
    /// What each server has in its own folder: the maps and mods its host added. Read from disk on load
    /// and after each change, never on a redraw.
    @Published private(set) var contents: [String: HostedContent] = [:]
    /// The server whose “Maps and mods on this server” sheet is open.
    @Published var editingFiles: HostedServer?
    /// The last add that didn't copy anything, shown as a banner at the top of that sheet.
    @Published var filesProblem: HostingCustom.Problem?
    /// A chosen file or folder with the same name as one the server has: the alert asks first.
    @Published var replacing: Replacement?
    /// Copying is under way.
    @Published private(set) var copying = false
    /// Free space on the volume of a server's folder; tests replace it.
    var freeSpace: (URL) -> Int64? = { url in
        var probe = url
        while !FileManager.default.fileExists(atPath: probe.path), probe.pathComponents.count > 1 { probe.deleteLastPathComponent() }
        return (try? probe.resourceValues(forKeys: [.volumeAvailableCapacityForImportantUsageKey]))?.volumeAvailableCapacityForImportantUsage
    }
    private var processes: [String: Process] = [:]
    /// The running servers as they were started: an edit waits for the next start.
    private var started: [String: HostedServer] = [:]
    private var sessionLogs: [String: GameSessionLog] = [:]
    private var poll: Task<Void, Never>?
    private var commands: Task<Void, Never>?
    /// The rows whose Kick is at work.
    private var kicking: Set<String> = []
    private var download: Task<Void, Never>?
    /// The release listing, for tests and the review harness to replace: no network there.
    var listReleases: @Sendable () async throws -> Data = {
        var request = URLRequest(url: ZPAMRelease.releasesURL, timeoutInterval: 20)
        request.setValue("application/vnd.github+json", forHTTPHeaderField: "Accept")
        let (data, response) = try await URLSession.shared.data(for: request)
        guard (response as? HTTPURLResponse)?.statusCode == 200 else { throw URLError(.badServerResponse) }
        return data
    }

    init(folder: URL, gameBundle: URL, bindAddress: String = "0.0.0.0") {
        self.folder = folder; self.gameBundle = gameBundle
        self.bindAddress = bindAddress
        load()
    }

    // MARK: Saved servers

    private var listURL: URL { folder.appendingPathComponent("servers.json") }
    func home(_ id: String) -> URL { folder.appendingPathComponent("servers/\(id)") }
    private func logFolder(_ id: String) -> URL { home(id).appendingPathComponent("logs", isDirectory: true) }
    /// The server's log: the newest start's, or the single file 0.3.0 wrote when there is none yet.
    func logURL(_ id: String) -> URL { latestLog(id) ?? logFolder(id).appendingPathComponent("console.log") }
    /// The log of the server's last start. One per start: the newest ten are kept, 4 MB each, 20 MB a server.
    func latestLog(_ id: String) -> URL? { GameSessionLog.latest(folder: logFolder(id), prefix: "server") }
    private func load() {
        guard let data = try? Data(contentsOf: listURL), let saved = try? JSONDecoder().decode([HostedServer].self, from: data) else { return }
        servers = saved
        selection = saved.first?.id
        // The records first, so nothing looks missing while the archives are read.
        for server in saved { contents[server.id] = HostedContent(files: HostingCustom.readRecord(home: home(server.id)).files) }
        // Servers saved by 0.5.1 had no record: what a host put in their folders by hand is adopted here.
        Task { [weak self] in for server in saved { await self?.refreshContent(server.id) } }
        for line in [ZPAMLine.four, .three] { if let version = installedZPAM(line) { zpam[line] = .ready(version: version) } }
    }
    private func store() {
        do {
            try FileManager.default.createDirectory(at: folder, withIntermediateDirectories: true, attributes: [.posixPermissions: 0o700])
            let encoder = JSONEncoder(); encoder.outputFormatting = [.prettyPrinted, .sortedKeys]
            // The admin passwords are in here, as they are in each server.cfg: the owner alone reads it.
            try encoder.encode(servers).write(to: listURL, options: .atomic)
            try FileManager.default.setAttributes([.posixPermissions: 0o600], ofItemAtPath: listURL.path)
        } catch { notify("Couldn’t save your servers. \(error.localizedDescription)") }
    }
    var selected: HostedServer? { servers.first { $0.id == selection } }
    /// The new server's form is in front: nothing saved is selected.
    var showingDraft: Bool { draft != nil && selection == nil }
    func phase(_ id: String) -> Phase { phases[id] ?? .stopped }
    func isRunning(_ id: String) -> Bool { if case .running = phase(id) { return true }; return phase(id) == .starting }
    var running: [HostedServer] { servers.filter { isRunning($0.id) } }

    func newServer(engine: GameEngine) {
        var server = HostedServer.new(engine: engine)
        // A port no saved server has, from the ones the game's local list asks while there is one.
        let taken = Set(servers.map(\.port))
        if taken.contains(server.port) { server.port = HostingConfig.otherPort(for: server) { !taken.contains($0) } }
        if servers.contains(where: { $0.name == server.name }) { server.name = "My Server \(servers.count + 1)" }
        draft = server
        selection = nil
    }
    func cancelDraft() {
        // Files added to a server that was never kept go with it, to the Trash.
        if let draft, contents[draft.id] != nil, FileManager.default.fileExists(atPath: home(draft.id).path) {
            try? FileManager.default.trashItem(at: home(draft.id), resultingItemURL: nil)
            contents[draft.id] = nil
        }
        draft = nil; if selection == nil { selection = servers.first?.id }
    }
    /// Keeps the new server. What it holds is cleaned where it is used, in the config it becomes.
    @discardableResult func saveDraft() -> HostedServer? {
        guard var server = draft else { return nil }
        if HostingConfig.safe(server.name, limit: 64).isEmpty { server.name = "My Server" }
        if HostingConfig.password(server.adminPassword).isEmpty { server.adminPassword = HostedServer.password() }
        servers.append(server)
        store()
        draft = nil; selection = server.id
        return server
    }
    /// An edit to a saved server, saved at once. A running server uses it the next time it starts.
    func update(_ server: HostedServer) {
        guard let index = servers.firstIndex(where: { $0.id == server.id }), servers[index] != server else { return }
        servers[index] = server
        store()
    }
    func delete(_ server: HostedServer) {
        guard !isRunning(server.id) else { return }
        servers.removeAll { $0.id == server.id }
        store()
        // Its folder goes to the Trash, so a deleted server's log and config can still be recovered.
        if FileManager.default.fileExists(atPath: home(server.id).path) { try? FileManager.default.trashItem(at: home(server.id), resultingItemURL: nil) }
        phases[server.id] = nil; statuses[server.id] = nil; logs[server.id] = nil; contents[server.id] = nil
        if selection == server.id { selection = draft == nil ? servers.first?.id : nil }
    }

    // MARK: Start and stop

    func executable(_ engine: GameEngine) -> URL {
        gameBundle.appendingPathComponent("Contents/MacOS/" + (engine == .cod2x ? "cod2_macos_ded" : "cod2_macos_ded_stock"))
    }
    /// Save and Start, or Start on a saved server. `port` replaces a busy one. What it returns ends when the server's
    /// program has begun or was refused; nil when it was refused at once.
    @discardableResult func start(_ server: HostedServer, port: Int? = nil) -> Task<Void, Never>? {
        guard canStart() else { return nil }
        var server = server
        if let port, port != server.port {
            server.port = port
            if let index = servers.firstIndex(where: { $0.id == server.id }) { servers[index] = server; store() }
        }
        guard !isRunning(server.id) else { return nil }
        let binary = executable(server.engine), data = dataPath()
        if let problem = GameDataFolder.pathProblem(data) {
            onFailure()
            phases[server.id] = .failed(problem)
            return nil
        }
        guard FileManager.default.isExecutableFile(atPath: binary.path) else {
            onFailure()
            phases[server.id] = .failed("This copy of CoD2 Unbound doesn’t include the \(server.engine == .cod2x ? "CoD2x" : "original 1.3") server. Reinstall CoD2 Unbound to restore it."); return nil
        }
        guard !data.isEmpty, FileManager.default.fileExists(atPath: data + "/main/iw_00.iwd") else {
            onFailure()
            phases[server.id] = .failed("The server uses your game files, and they aren’t set up yet. Choose your Call of Duty 2 folder in Settings › Game Data."); return nil
        }
        if server.rules == .zpam, installedZPAM(server.zpamLine) == nil {
            onFailure()
            phases[server.id] = .failed("This server needs zPAM, which isn’t on this Mac yet. Get it in the server’s settings, then start again."); return nil
        }
        // Its archives are read once more, away from the window; until then it counts as starting.
        phases[server.id] = .starting
        let id = server.id
        return Task {
            await refreshContent(id)
            // Stopped, or deleted, before it began.
            guard case .starting = phase(id), processes[id] == nil else { return }
            launch(server, binary: binary, data: data)
        }
    }
    private func launch(_ server: HostedServer, binary: URL, data: String) {
        if HostingConfig.modMissing(server, content(server.id)) {
            onFailure()
            phases[server.id] = .failed("\(HostingCustom.tidy(server.mod)) isn’t in this server’s folder any more. Add it again in Custom files, or choose None."); return
        }
        if !Self.portFree(server.port) {
            onFailure()
            phases[server.id] = .portBusy(next: HostingConfig.otherPort(for: server, free: Self.portFree)); return
        }
        do {
            try prepare(server)
            let process = Process()
            process.executableURL = binary
            process.arguments = try HostingConfig.arguments(server, dataPath: data, home: home(server.id).path, bind: bindAddress, content: content(server.id))
            process.currentDirectoryURL = home(server.id)
            var environment = ProcessInfo.processInfo.environment
            environment["HOME"] = home(server.id).appendingPathComponent("user").path
            process.environment = environment
            // A log per start, with both passwords kept out of it. The server writes into the log's
            // pipe, which outlives this app without stopping the server.
            let log = try GameSessionLog(folder: logFolder(server.id), prefix: "server", secrets: [server.joinPassword, server.adminPassword])
            process.standardOutput = log.pipe; process.standardError = log.pipe; process.standardInput = FileHandle.nullDevice
            let id = server.id
            process.terminationHandler = { [weak self] finished in
                let status = finished.terminationStatus, signalled = finished.terminationReason == .uncaughtSignal
                log.finish()
                Task { @MainActor [weak self] in self?.ended(id, status: status, signalled: signalled) }
            }
            do { try process.run() } catch { log.finish(); throw error }
            log.closeParentWriter()
            sessionLogs[id] = log
            processes[id] = process
            started[id] = server
            usedPorts[id, default: []].insert(server.port)
            phases[id] = .starting
            statuses[id] = nil
            startPolling()
        } catch {
            onFailure()
            phases[server.id] = .failed((error as? LauncherError)?.message ?? "The server couldn’t start. \(error.localizedDescription)")
        }
    }
    /// The server's own folder: its config, the maps and mods its host added, and zPAM's files beside
    /// them when it uses them.
    private func prepare(_ server: HostedServer) throws {
        let content = content(server.id)
        let source = server.rules == .zpam ? installedZPAM(server.zpamLine).map { zpamFolder(server.zpamLine, $0) } : nil
        try HostingFilesCopy.prepareStart(home: home(server.id), keepUpdate: server.rules == .zpam && server.engine == .cod2x,
                                          tracked: Set(content.mapArchives.map { $0.name.lowercased() }), zpam: Self.zpamArchiveNames(in: folder), zpamSource: source) { template in
            template.map { HostingConfig.serverConfig(server, zpamTemplate: $0, content: content) } ?? HostingConfig.serverConfig(server, content: content)
        }
    }
    func stop(_ server: HostedServer) {
        // SIGTERM asks the engine for its normal shutdown, which tells the players and the masters.
        if let process = processes[server.id] { process.terminate() } else { cancelStart(server.id) }
    }

    /// A start whose archives are still being read doesn't go on.
    private func cancelStart(_ id: String) {
        if case .starting = phase(id), processes[id] == nil { phases[id] = nil }
    }

    /// Wait for shutdown before the updater starts downloading. A server that
    /// does not stop in time blocks the install, and the failure names it.
    func stopForUpdate(_ ids: Set<String>) async throws {
        let listed = servers.map(\.id).filter(ids.contains)
        let stopping = (listed + ids.subtracting(listed).sorted()).compactMap { id in processes[id].map { (id, $0) } }
        ids.forEach(cancelStart)
        for (_, process) in stopping where process.isRunning { process.terminate() }
        let deadline = ContinuousClock.now.advanced(by: .seconds(3))
        while stopping.contains(where: { $0.1.isRunning }) {
            guard ContinuousClock.now < deadline else {
                let left = stopping.filter { $0.1.isRunning }.map { id, _ in servers.first { $0.id == id }.map { QuakeColors.plain($0.name) } ?? "" }
                throw AppUpdate.Failure.serversDidNotStop(left)
            }
            try await Task.sleep(for: .milliseconds(50))
        }
    }
    /// For quitting: asks every server to shut down, waits up to three seconds, then ends what is left.
    func stopAllAndWait() {
        servers.forEach { cancelStart($0.id) }
        let running = Array(processes.values)
        guard !running.isEmpty else { return }
        for process in running { process.terminate() }
        let deadline = Date().addingTimeInterval(3)
        while Date() < deadline, running.contains(where: \.isRunning) { usleep(50_000) }
        for process in running where process.isRunning { kill(process.processIdentifier, SIGKILL) }
    }
    private func ended(_ id: String, status: Int32, signalled: Bool) {
        processes[id] = nil
        started[id] = nil
        invitations[id] = nil
        opening[id] = nil
        changingInvitation.remove(id)
        sessionLogs[id] = nil
        statuses[id] = nil
        lookups[id] = nil
        if editing == id { editing = nil }
        refreshLog(id)
        if case .starting = phase(id), status != 0 || signalled {
            onFailure()
            phases[id] = .failed("The server stopped while starting. Its log, below, says why.")
        } else if status != 0 && !signalled {
            onFailure()
            phases[id] = .failed("The server stopped with an error. Its log says why.")
        } else {
            phases[id] = .stopped
        }
        if processes.isEmpty { poll?.cancel(); poll = nil }
    }

    // MARK: What a running server says

    /// Follows the network path from the first server start on; nothing is asked of the network itself.
    private func watchNetwork() {
        guard pathMonitor == nil else { return }
        let monitor = NWPathMonitor()
        monitor.pathUpdateHandler = { [weak self] path in
            let wifi = HostingNetwork.isWiFi(satisfied: path.status == .satisfied, preferred: path.availableInterfaces.first?.type)
            Task { @MainActor [weak self] in self?.onWiFi = wifi }
        }
        monitor.start(queue: .global(qos: .utility))
        pathMonitor = monitor
    }
    /// What a running server was started with, whatever its settings say by now.
    func asStarted(_ server: HostedServer) -> HostedServer { started[server.id] ?? server }
    private func startPolling() {
        watchNetwork()
        guard poll == nil else { return }
        poll = Task { [weak self] in
            while !Task.isCancelled {
                await self?.refresh()
                try? await Task.sleep(for: .seconds(3))
            }
        }
    }
    private func refresh() async {
        for server in servers where processes[server.id] != nil {
            let port = asStarted(server).port, id = server.id
            let answer = await Task.detached { HostingNetwork.exchange(port: port, command: "getstatus") }.value
            guard processes[id] != nil else { continue }
            if let status = answer.flatMap(HostedStatus.parse) {
                statuses[id] = status
                if case .starting = phase(id) {
                    phases[id] = .running(since: Date())
                    onStarted(server.reach, server.engine)
                }
            }
            refreshLog(id)
        }
    }
    /// The last lines of the server's console, read from the end of its log.
    func refreshLog(_ id: String) {
        guard let handle = try? FileHandle(forReadingFrom: logURL(id)) else { return }
        defer { try? handle.close() }
        let size = (try? handle.seekToEnd()) ?? 0
        try? handle.seek(toOffset: size > 32768 ? size - 32768 : 0)
        guard let data = try? handle.readToEnd() else { return }
        let lines = String(decoding: data, as: UTF8.self).split(separator: "\n", omittingEmptySubsequences: true).suffix(200)
        logs[id] = lines.map { HostingModel.plain(String($0)) }
    }
    /// A console line without the game's colour codes (^1 … ^9).
    static func plain(_ line: String) -> String {
        line.replacingOccurrences(of: #"\^[0-9]"#, with: "", options: .regularExpression)
    }
    /// Runs on the server's own admin channel on this Mac, one after the other.
    private func admin(_ server: HostedServer, _ work: @escaping @Sendable (_ command: @Sendable (String) async -> String?) async -> Void) {
        let server = asStarted(server), password = HostingConfig.password(server.adminPassword)
        guard isRunning(server.id), !password.isEmpty else { return }
        let port = server.port, previous = commands
        commands = Task.detached {
            await previous?.value
            await work { command in
                let answer = HostingNetwork.console(port: port, command: "rcon \(password) \(command)", list: command == "status")
                // The engine drops an admin command that comes within half a second of the last one.
                try? await Task.sleep(for: .milliseconds(550))
                return answer
            }
        }
    }
    func changeInvitation(_ server: HostedServer) {
        let id = server.id
        guard case .running(let since) = phase(id), !changingInvitation.contains(id),
              !HostingConfig.password(asStarted(server).adminPassword).isEmpty else { return }
        let create = invitations[id] == nil
        let group = invitations[id] ?? opening[id] ?? UUID().uuidString.lowercased().replacingOccurrences(of: "-", with: "")
        if create { opening[id] = group }
        changingInvitation.insert(id)
        admin(server) { [weak self] command in
            guard await self?.follows(id, since) == true else { return }
            let answer = await command((create ? "inviteOpen " : "inviteClose ") + group)
            let confirmed = answer?.hasPrefix(create ? "print\nInvitation open\n" : "print\nInvitation closed\n") == true
            await self?.invitationChanged(id, since: since, group: create ? group : nil, confirmed: confirmed)
        }
    }

    private func invitationChanged(_ id: String, since: Date, group: String?, confirmed: Bool) {
        guard follows(id, since) else { return }
        changingInvitation.remove(id)
        guard confirmed else {
            notify("The server didn’t confirm the invitation change. Try again.")
            return
        }
        opening[id] = nil
        invitations[id] = group
    }

    func nextMap(_ server: HostedServer) { admin(server) { _ = await $0("map_rotate") } }
    func kick(_ player: HostedStatus.Player, from server: HostedServer) {
        let server = asStarted(server), port = server.port, shown = statuses[server.id]?.players ?? [], key = "\(server.id) \(player.id) \(player.name)"
        // A second click while the first is at work would only say that the player is gone.
        guard isRunning(server.id), !kicking.contains(key), !HostingConfig.password(server.adminPassword).isEmpty else { return }
        kicking.insert(key)
        admin(server) { [weak self] command in
            let outcome = await HostedKick.run(player, shown: shown, command: command) { HostingNetwork.exchange(port: port, command: "getstatus") }
            await self?.kicked(key, outcome)
        }
    }
    private func kicked(_ key: String, _ outcome: HostedKick.Outcome) async {
        kicking.remove(key)
        if let notice = HostedKick.notice(outcome) { notify(notice) }
        await refresh()
    }
    /// The address people on the same network join with.
    func localAddress(_ server: HostedServer) -> String { "\(ownAddress() ?? "127.0.0.1"):\(asStarted(server).port)" }

    // MARK: The public list

    /// The address people on the internet join with, while the list says one.
    func internetAddress(_ server: HostedServer) -> String? { isRunning(server.id) ? lookups[server.id]?.address : nil }
    /// Looks for a running public server in the public list, now and then every three minutes, for as long as its page
    /// is open: the page cancels this when it goes. Nothing is asked for a server that isn't public.
    func followPublicList(_ server: HostedServer) async {
        guard let publicList, asStarted(server).reach == .listed, case .running(let since) = phase(server.id) else { return }
        let server = asStarted(server), id = server.id
        while !Task.isCancelled {
            if let last = lookups[id]?.at {
                let left = HostingLookup.interval - Date().timeIntervalSince(last)
                if left > 0 { do { try await Task.sleep(for: .seconds(left)) } catch { return } }
            }
            let own = await publicList.ownAddress()
            guard follows(id, since) else { return }
            // Known before the list is through: friends can have the code already.
            if let own, lookups[id]?.address == nil { lookups[id] = HostingLookup(at: lookups[id]?.at, address: "\(own):\(server.port)") }
            let list = own == nil ? ([], false) : await publicList.listed(server.engine)
            guard follows(id, since) else { return }
            let others = Set(servers.filter { $0.id != id }.map(\.port)).union(usedPorts.values.joined())
            lookups[id] = HostingLookup.result(own: own, port: server.port, others: others, listed: list.0, answered: list.1,
                                               runningFor: Date().timeIntervalSince(since), at: Date())
        }
    }
    /// Whether the page is still open on the same run of the server.
    private func follows(_ id: String, _ since: Date) -> Bool { !Task.isCancelled && phase(id) == .running(since: since) }
    func lookAgain(_ server: HostedServer) {
        lookups[server.id] = HostingLookup(address: lookups[server.id]?.address)
        looks += 1
    }

    /// What the server's own menu copies: what the most friends can use.
    func joinAddress(_ server: HostedServer) -> String { internetAddress(server) ?? localAddress(server) }
    func joinCode(_ server: HostedServer) -> String? { JoinCode.code(for: joinAddress(server)) }
    func copy(_ text: String) {
        NSPasteboard.general.clearContents(); NSPasteboard.general.setString(text, forType: .string)
    }

    static func portFree(_ port: Int) -> Bool { HostingNetwork.portFree(port) }

    // MARK: Custom maps and mods

    struct Replacement: Identifiable, Equatable {
        var server: HostedServer
        var source: URL
        var file: HostedFile
        var message: String
        var id: String { file.id }
    }
    func content(_ id: String) -> HostedContent { contents[id] ?? .none }
    /// Everything that reads or changes the servers' own folders for their custom files, one at a time and away from the
    /// window: a large archive takes a while to read, and two writers of one record would lose an entry.
    private let filesQueue = DispatchQueue(label: "com.cod2unbound.hosting-files", qos: .userInitiated)
    private func onFiles<T: Sendable>(_ work: @escaping @Sendable () -> T) async -> T {
        await withCheckedContinuation { done in filesQueue.async { done.resume(returning: work()) } }
    }
    /// Reads what the server's folder holds, adopting archives a host put there by hand, and keeps the
    /// record in step with it.
    func refreshContent(_ id: String) async {
        let home = home(id), folder = folder
        let content = await onFiles { () -> HostedContent in
            guard let held = try? HeldFolder.open(home, create: false) else { return HostedContent() }
            let result = HostingCustom.reconcile(home: home, zpam: Self.zpamArchiveNames(in: folder))
            // Through the folder as it was opened: one that went to the Trash meanwhile isn't made again.
            if result.changed { try? HostingCustom.writeRecord(result.record, held) }
            return HostedContent(files: result.record.files)
        }
        guard current(id) != nil, contents[id] != content else { return }
        contents[id] = content
    }
    /// The archive names of every zPAM version kept on this Mac.
    nonisolated private static func zpamArchiveNames(in folder: URL) -> Set<String> {
        let manager = FileManager.default, base = folder.appendingPathComponent("zpam")
        var names = Set<String>()
        for line in (try? manager.contentsOfDirectory(atPath: base.path)) ?? [] {
            for version in (try? manager.contentsOfDirectory(atPath: base.appendingPathComponent(line).path)) ?? [] {
                for name in (try? manager.contentsOfDirectory(atPath: base.appendingPathComponent("\(line)/\(version)").path)) ?? [] { names.insert(name.lowercased()) }
            }
        }
        return names
    }
    /// The server as the form holds it: a saved one, or the draft.
    private func current(_ id: String) -> HostedServer? { servers.first { $0.id == id } ?? (draft?.id == id ? draft : nil) }
    private func save(_ server: HostedServer) { if draft?.id == server.id { draft = server } else { update(server) } }

    /// Copies chosen archives and mod folders into the server's own folder. A name the server already
    /// has asks first (`replacing`); a problem stops at that item and says so (`filesProblem`).
    func addFiles(_ sources: [URL], to server: HostedServer) async {
        filesProblem = nil
        for source in sources {
            guard let server = current(server.id) else { return }
            let file: HostedFile
            // A large map pack takes a while to read: not on the main thread.
            do { file = try await Task.detached { try HostingCustom.inspect(source) }.value } catch {
                filesProblem = (error as? HostingCustom.Problem) ?? .notArchive(source.lastPathComponent); return
            }
            if let there = content(server.id).files.first(where: { $0.kind == file.kind && $0.name.lowercased() == file.name.lowercased() }) {
                replacing = Replacement(server: server, source: source, file: file, message: Self.replaceMessage(file, source: source, there: there, home: home(server.id)))
                return
            }
            guard await copy(file, from: source, to: server, replacing: nil) else { return }
        }
    }
    /// The Replace alert's answer.
    func replace(_ replacement: Replacement) async {
        replacing = nil
        guard let server = current(replacement.server.id) else { return }
        let there = content(server.id).files.first { $0.kind == replacement.file.kind && $0.name.lowercased() == replacement.file.name.lowercased() }
        _ = await copy(replacement.file, from: replacement.source, to: server, replacing: there)
    }
    static func replaceMessage(_ file: HostedFile, source: URL, there: HostedFile, home: URL) -> String {
        let format = DateFormatter(); format.dateFormat = "d MMM"; format.locale = Locale(identifier: "en_GB")
        func date(_ url: URL) -> String { ((try? url.resourceValues(forKeys: [.contentModificationDateKey]))?.contentModificationDate).map(format.string(from:)) ?? "an unknown day" }
        let kind = file.kind == .mod ? "a mod folder" : "a file"
        return "This server already has \(kind) with that name. The one you chose is \(HostingCustom.size(file.bytes)), from \(date(source)); "
            + "the one there is \(HostingCustom.size(there.bytes)), from \(date(HostingCustom.destination(there, home: home)))."
    }
    private func copy(_ file: HostedFile, from source: URL, to server: HostedServer, replacing there: HostedFile?) async -> Bool {
        let home = home(server.id)
        if let free = freeSpace(home), free < file.bytes {
            filesProblem = .room(file.name, needed: file.bytes, free: free); return false
        }
        copying = true
        defer { copying = false }
        let result: Result<Void, Error> = await onFiles { Result { _ = try HostingFilesCopy.place(file, from: source, home: home, replacing: there) } }
        await refreshContent(server.id)
        if case .failure(let error) = result {
            notify("Couldn’t copy “\(file.name)”. \(error.localizedDescription)"); return false
        }
        // The first mod added is the one the server starts with.
        if file.kind == .mod, var changed = current(server.id), changed.mod.isEmpty || HostingConfig.modMissing(changed, content(server.id)) {
            changed.mod = file.name; save(changed)
        }
        return true
    }
    /// Removes the server's copy of an added file: only what the launcher copied, nothing else in the folder.
    /// Its maps leave the rotation, and a removed mod is no longer chosen.
    func removeFile(_ file: HostedFile, from server: HostedServer) async {
        let home = home(server.id)
        let result: Result<Void, Error> = await onFiles { Result { _ = try HostingFilesCopy.remove(file, home: home) } }
        await refreshContent(server.id)
        if case .failure(let error) = result {
            notify("Couldn’t remove “\(file.name)”. \(error.localizedDescription)"); return
        }
        guard var changed = current(server.id) else { return }
        if file.kind == .mod, changed.mod.lowercased() == file.name.lowercased() { changed.mod = "" }
        let content = content(server.id)
        if !HostingConfig.gameTypes(changed, content).contains(changed.gameType) { changed.gameType = "tdm" }
        let playable = Set(HostingCatalog.maps + HostingConfig.customMaps(changed, content).map { $0.map.lowercased() })
        let kept = changed.maps.filter { playable.contains($0.lowercased()) }
        changed.maps = kept.isEmpty ? ["mp_toujane"] : kept
        save(changed)
    }

    // MARK: zPAM

    private func zpamFolder(_ line: ZPAMLine, _ version: String) -> URL { folder.appendingPathComponent("zpam/\(line.rawValue)/\(version)") }
    /// The newest version of this line that is fully on this Mac.
    func installedZPAM(_ line: ZPAMLine) -> String? {
        let base = folder.appendingPathComponent("zpam/\(line.rawValue)")
        let versions = (try? FileManager.default.contentsOfDirectory(atPath: base.path)) ?? []
        return versions.filter { version in
            FileManager.default.fileExists(atPath: base.appendingPathComponent("\(version)/server.cfg").path)
                && ((try? FileManager.default.contentsOfDirectory(atPath: base.appendingPathComponent(version).path)) ?? []).contains { $0.hasSuffix(".iwd") }
        }.max { $0.compare($1, options: .numeric) == .orderedAscending }
    }
    /// Asks GitHub which zPAM is current. Called when the form shows Competitive · zPAM, never before.
    func lookUpZPAM(_ line: ZPAMLine) async {
        if let version = installedZPAM(line) { zpam[line] = .ready(version: version); return }
        if case .getting = zpam[line] { return }
        do {
            let listing = try await listReleases()
            guard let release = ZPAMRelease.newest(line, in: listing) else { zpam[line] = .failed("The zPAM project’s releases don’t list a download with a checksum right now."); return }
            if case .getting = zpam[line] { return }
            zpam[line] = .missing(release)
        } catch {
            zpam[line] = .failed("The zPAM project’s releases on GitHub couldn’t be reached. Check your connection and try again.")
        }
    }
    func getZPAM(_ line: ZPAMLine) {
        guard case .missing(let release) = zpam[line] else { return }
        zpam[line] = .getting(release, received: 0)
        let destination = zpamFolder(line, release.version), scratch = folder.appendingPathComponent("zpam/.download-\(UUID().uuidString)")
        let progress: @Sendable (Int) -> Void = { [weak self] received in
            Task { @MainActor [weak self] in
                if case .getting(let current, _) = self?.zpam[line], current == release { self?.zpam[line] = .getting(release, received: received) }
            }
        }
        download = Task { [weak self] in
            do {
                try await ZPAMInstaller.install(release, into: destination, scratch: scratch, progress: progress)
                self?.zpam[line] = .ready(version: release.version)
            } catch is CancellationError {
                self?.zpam[line] = .missing(release)
            } catch {
                self?.zpam[line] = .failed((error as? LauncherError)?.message ?? "zPAM couldn’t be downloaded. \(error.localizedDescription)")
            }
            try? FileManager.default.removeItem(at: scratch)
        }
    }
    func cancelZPAM() { download?.cancel() }

    // MARK: Export

    /// Writes the export into a new folder inside `parent`; returns the folder.
    func export(_ server: HostedServer, to parent: URL, passwords: Bool, matchSettings: Bool) throws -> URL {
        var template: String?
        var release: ZPAMRelease?
        if server.rules == .zpam, matchSettings {
            if let version = installedZPAM(server.zpamLine) {
                template = try? String(contentsOf: zpamFolder(server.zpamLine, version).appendingPathComponent("server.cfg"), encoding: .isoLatin1)
            }
            if case .missing(let known) = zpam[server.zpamLine] { release = known }
        }
        let files = HostingConfig.export(server, zpamTemplate: template, zpam: release, passwords: passwords, matchSettings: matchSettings, content: content(server.id))
        var target = parent.appendingPathComponent(HostingConfig.fileName(server) + "-server")
        var number = 2
        while FileManager.default.fileExists(atPath: target.path) { target = parent.appendingPathComponent("\(HostingConfig.fileName(server))-server-\(number)"); number += 1 }
        try FileManager.default.createDirectory(at: target, withIntermediateDirectories: false)
        for (name, text) in files {
            let url = target.appendingPathComponent(name)
            try Data(text.utf8).write(to: url, options: .atomic)
            if name.hasSuffix(".sh") { try FileManager.default.setAttributes([.posixPermissions: 0o755], ofItemAtPath: url.path) }
        }
        return target
    }

    #if COD2_LAUNCHER_SNAPSHOTS || COD2_HOSTING_TESTS
    // MARK: Review harness and tests

    func preview(servers: [HostedServer], selection: String?, draft: HostedServer? = nil, editing: String? = nil, phases: [String: Phase] = [:], statuses: [String: HostedStatus] = [:],
                 logs: [String: [String]] = [:], zpam: [ZPAMLine: ZPAMState] = [:], exporting: HostedServer? = nil,
                 showingPlayers: HostedServer? = nil, onWiFi: Bool = false, contents: [String: HostedContent] = [:],
                 editingFiles: HostedServer? = nil, filesProblem: HostingCustom.Problem? = nil, replacing: Replacement? = nil, lookups: [String: HostingLookup] = [:]) {
        self.lookups = lookups
        self.servers = servers; self.selection = selection; self.draft = draft; self.editing = editing; self.phases = phases; self.statuses = statuses; self.logs = logs
        for (line, state) in zpam { self.zpam[line] = state }
        self.exporting = exporting; self.showingPlayers = showingPlayers; self.onWiFi = onWiFi
        ownAddress = { "192.168.1.20" }
        self.contents = contents; self.editingFiles = editingFiles; self.filesProblem = filesProblem; self.replacing = replacing
    }
    #endif
}

/// The copying and removing of a server's custom files, off the main thread, and the files a server start
/// writes. The server's home is opened once per edit without following a link, and its `main` or mod folder
/// below it the same way; every step then goes through those held folders, so a folder swapped for a link part
/// way through is never followed, and the edit is refused once it sees the swap. New files are copied into a
/// hidden folder inside the server's home and checked there first; the files they replace or remove are kept
/// aside until the record no longer lists them, and put back when anything fails. No file the launcher didn't
/// put there is replaced.
enum HostingFilesCopy {
    /// The server's own folder at a start: its config, and zPAM's files beside the host's when it uses them.
    /// `keepUpdate` keeps the archives a completed CoD2x engine update named; `config` writes the config
    /// from zPAM's own template, or without one.
    static func prepareStart(home: URL, keepUpdate: Bool, tracked: Set<String>, zpam: Set<String>, zpamSource: URL?,
                             config: (String?) -> String) throws {
        let root = try HeldFolder.open(home, create: true)
        // The server writes its config, logs and settings here: never through a link to another place.
        let main = try root.folder("main", mode: 0o700)
        for name in ["logs", "user"] { _ = try root.folder(name, mode: 0o700) }
        var text = config(nil)
        // Keep the archives named by a completed engine update when starting the same rules again.
        struct UpdateState: Decodable { let zpam: String; let maps: String? }
        var updated = Set<String>()
        if keepUpdate {
            if let data = main.read("zpam.json", limit: 1 << 20), let state = try? JSONDecoder().decode(UpdateState.self, from: data) {
                updated = Set([state.zpam, state.maps].compactMap { $0?.lowercased() })
            }
        } else if let kind = main.type("zpam.json"), kind != S_IFDIR {
            try main.remove("zpam.json")
        }
        for name in main.names().sorted()
        where (name as NSString).pathExtension.lowercased() == "iwd" && !tracked.contains(name.lowercased())
            && !updated.contains(name.lowercased()) && HostingCustom.isZPAMArchive(name, known: zpam) && main.type(name) != S_IFDIR {
            HostingFileSteps.checked("zpam")
            try main.remove(name)
        }
        if let source = zpamSource {
            for archive in try FileManager.default.contentsOfDirectory(at: source, includingPropertiesForKeys: nil)
            where archive.pathExtension == "iwd" && !tracked.contains(archive.lastPathComponent.lowercased()) {
                let name = archive.lastPathComponent
                if updated.contains(name.lowercased()), main.type(name) != nil { continue }
                // A hard link costs no space; a copy when the folders are on different volumes.
                guard linkat(AT_FDCWD, archive.path, main.descriptor, name, 0) != 0 else { continue }
                let input = try FileHandle(forReadingFrom: archive)
                _ = try main.copy(input, as: name, limit: .max)
            }
            if let template = try? String(contentsOf: source.appendingPathComponent("server.cfg"), encoding: .isoLatin1) {
                text = config(template)
            }
        }
        HostingFileSteps.checked("settings")
        // As before, a link in the config's place is replaced itself.
        try main.replace(HostingConfig.configName, with: Data(text.utf8), mode: 0o600, replacingLink: true)
        try root.confirm(main)
    }

    @discardableResult
    static func place(_ file: HostedFile, from source: URL, home: URL, replacing there: HostedFile?,
                      saveRecord: (HostingCustom.Record, HeldFolder) throws -> Void = { try HostingCustom.writeRecord($0, $1) }) throws -> HostingCustom.Record {
        let root = try HeldFolder.open(home, create: true)
        var record = HostingCustom.readRecord(root)
        // Only files the record says the launcher copied may be replaced.
        let owned = there.flatMap { old in record.files.first { $0.id == old.id } }
        let ownedNames = Set((owned?.copied ?? []).map { $0.lowercased() })
        let baseName = file.kind == .map ? "main" : file.name
        let existing = try root.folderIfThere(baseName)
        for relative in file.copied {
            guard file.kind == .map ? relative == file.name : HostingCustom.safeRelative(relative) else { throw OwnFiles.changed }
            guard let existing, let spot = try existing.parent(of: relative, create: false), let kind = spot.folder.type(spot.name) else { continue }
            guard ownedNames.contains(relative.lowercased()), kind == S_IFREG else { throw OwnFiles.notOurs(spot.name) }
        }

        let scratchName = ".incoming-\(UUID().uuidString)"
        let scratch = try root.newFolder(scratchName, mode: 0o700)
        var cleanup = true
        defer { if cleanup { scratch.removeContents(); root.removeFolder(scratchName) } }
        let incoming = try scratch.folder("new", mode: 0o700).folder(baseName, mode: 0o700)
        try copyIn(file, from: source, into: incoming)
        // The record describes the copy the server will read, so the copy is read again, through its folder.
        var staged = try HostingCustom.inspect(held: incoming, kind: file.kind, name: file.name)
        guard staged.copied == file.copied.sorted(), staged.bytes == file.bytes, staged.archives == file.archives else { throw OwnFiles.changed }
        staged.copied = file.copied

        let base = try existing ?? root.folder(baseName, mode: 0o700)
        let aside = try scratch.folder("old", mode: 0o700)
        var saved: [String] = [], published: [String] = []
        do {
            for relative in owned?.copied ?? [] {
                guard let spot = try? base.parent(of: relative, create: false), spot.folder.type(spot.name) == S_IFREG,
                      let keep = try aside.parent(of: relative, create: true) else { continue }
                HostingFileSteps.checked("aside")
                try spot.folder.move(spot.name, to: keep.folder, as: keep.name)
                saved.append(relative)
            }
            for relative in file.copied {
                guard let spot = try base.parent(of: relative, create: true), let from = try incoming.parent(of: relative, create: false) else { throw OwnFiles.changed }
                HostingFileSteps.checked("publish")
                // Fails when anything is there by now: nothing is overwritten.
                try from.folder.move(from.name, to: spot.folder, as: spot.name)
                published.append(relative)
            }
            // The folder the files went into must still be the one the server's home names.
            try root.confirm(base)
            record.files.removeAll { $0.id == file.id }
            record.files.append(staged)
            try saveRecord(record, root)
        } catch {
            do {
                for relative in published.reversed() {
                    guard let spot = try base.parent(of: relative, create: false) else { throw OwnFiles.changed }
                    try spot.folder.remove(spot.name)
                }
                try moveBack(saved, from: aside, to: base)
            } catch {
                // The old files stay in the hidden folder rather than being lost.
                cleanup = false
            }
            throw error
        }
        if file.kind == .mod, let owned { removeEmptyFolders(base, owned.copied) }
        return record
    }

    /// Copies what the host chose into the staging folder. The chosen folder is opened one level at a time
    /// without following a link: a link that appeared in it since it was read is refused, not followed.
    private static func copyIn(_ file: HostedFile, from source: URL, into incoming: HeldFolder) throws {
        var remaining = file.bytes
        if file.kind == .map {
            let opened = open(source.path, O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK)
            guard opened >= 0 else { throw OwnFiles.changed }
            remaining -= try incoming.copy(FileHandle(fileDescriptor: opened, closeOnDealloc: true), as: file.name, limit: remaining)
            return
        }
        guard let chosen = try? HeldFolder.open(source, create: false) else { throw OwnFiles.changed }
        for relative in file.copied {
            guard let from = try? chosen.parent(of: relative, create: false), let input = from.folder.openFile(from.name),
                  let to = try incoming.parent(of: relative, create: true) else { throw OwnFiles.changed }
            remaining -= try to.folder.copy(input, as: to.name, limit: remaining)
        }
    }
    /// Puts files kept aside back where they were.
    private static func moveBack(_ relatives: [String], from aside: HeldFolder, to base: HeldFolder) throws {
        for relative in relatives.reversed() {
            guard let from = try aside.parent(of: relative, create: false), let to = try base.parent(of: relative, create: false) else { throw OwnFiles.changed }
            try from.folder.move(from.name, to: to.folder, as: to.name)
        }
    }

    /// Only the files the record says were copied; a mod's folder goes too once nothing else is in it.
    @discardableResult
    static func remove(_ file: HostedFile, home: URL) throws -> HostingCustom.Record {
        guard OwnFiles.exists(home) else { return HostingCustom.Record() }
        let root = try HeldFolder.open(home, create: false)
        var record = HostingCustom.readRecord(root)
        guard let owned = record.files.first(where: { $0.id == file.id }) else { return record }
        let baseName = owned.kind == .map ? "main" : owned.name
        record.files.removeAll { $0.id == owned.id }
        guard let base = try root.folderIfThere(baseName) else {
            try HostingCustom.writeRecord(record, root)
            return record
        }
        // The files go aside into a hidden folder first, and are deleted once the record no longer lists them.
        let scratchName = ".incoming-\(UUID().uuidString)"
        let scratch = try root.newFolder(scratchName, mode: 0o700)
        var cleanup = true
        defer { if cleanup { scratch.removeContents(); root.removeFolder(scratchName) } }
        var moved: [String] = []
        do {
            for relative in owned.copied {
                // A file inside a folder that is a link is left where it is.
                guard let spot = try? base.parent(of: relative, create: false), spot.folder.type(spot.name) == S_IFREG,
                      let keep = try scratch.parent(of: relative, create: true) else { continue }
                HostingFileSteps.checked("remove")
                try spot.folder.move(spot.name, to: keep.folder, as: keep.name)
                moved.append(relative)
            }
            // The folder the files came from must still be the one the server's home names.
            try root.confirm(base)
            try HostingCustom.writeRecord(record, root)
        } catch {
            do { try moveBack(moved, from: scratch, to: base) } catch { cleanup = false }
            throw error
        }
        if owned.kind == .mod {
            removeEmptyFolders(base, owned.copied)
            // The mod's folder too, once nothing but Finder's .DS_Store is in it.
            if base.names() == [".DS_Store"], base.type(".DS_Store") == S_IFREG { try? base.remove(".DS_Store") }
            if base.names().isEmpty, (try? root.confirm(base)) != nil { root.removeFolder(baseName) }
        }
        return record
    }

    /// Empty folders a mod's files were in, deepest first. Removing a folder removes only an empty one and
    /// never follows a link.
    private static func removeEmptyFolders(_ base: HeldFolder, _ copied: [String]) {
        let folders = Set(copied.compactMap { relative -> [String]? in
            let parts = relative.split(separator: "/").dropLast()
            return parts.isEmpty ? nil : parts.indices.map { parts[...$0].joined(separator: "/") }
        }.joined()).sorted { $0.count > $1.count }
        for folder in folders {
            guard let spot = try? base.parent(of: folder, create: false) else { continue }
            spot.folder.removeFolder(spot.name)
        }
    }
}

/// Downloads a zPAM release, checks it against the size and SHA-256 its release publishes, and keeps
/// only what a server needs from it: the archives and zPAM's own server.cfg.
enum ZPAMInstaller {
    static func install(_ release: ZPAMRelease, into destination: URL, scratch: URL, progress: @escaping @Sendable (Int) -> Void) async throws {
        let manager = FileManager.default
        try manager.createDirectory(at: scratch, withIntermediateDirectories: true, attributes: [.posixPermissions: 0o700])
        let archive = scratch.appendingPathComponent("zpam.zip")
        manager.createFile(atPath: archive.path, contents: nil)
        let handle = try FileHandle(forWritingTo: archive)
        defer { try? handle.close() }
        var request = URLRequest(url: release.url, timeoutInterval: 60)
        request.cachePolicy = .reloadIgnoringLocalCacheData
        let (bytes, response) = try await URLSession.shared.bytes(for: request)
        guard (response as? HTTPURLResponse)?.statusCode == 200 else { throw LauncherError(message: "The zPAM download was refused by GitHub. Try again later.") }
        var hash = SHA256(), buffer = Data(capacity: 1 << 18), received = 0
        for try await byte in bytes {
            buffer.append(byte)
            if buffer.count == 1 << 18 {
                received += buffer.count
                guard received <= release.bytes else { throw LauncherError(message: "The zPAM download is larger than its release says, so it wasn’t kept.") }
                hash.update(data: buffer); try handle.write(contentsOf: buffer); buffer.removeAll(keepingCapacity: true)
                progress(received)
                try Task.checkCancellation()
            }
        }
        received += buffer.count
        hash.update(data: buffer); try handle.write(contentsOf: buffer); try handle.close()
        let digest = hash.finalize().map { String(format: "%02x", $0) }.joined()
        guard received == release.bytes, digest == release.sha256 else {
            throw LauncherError(message: "The zPAM download doesn’t match the checksum its release publishes, so it wasn’t kept.")
        }
        progress(received)
        // Unpacked in its own empty folder; only plain files with the expected names leave it.
        let unpacked = scratch.appendingPathComponent("unpacked")
        try manager.createDirectory(at: unpacked, withIntermediateDirectories: true)
        try await run("/usr/bin/ditto", ["-x", "-k", archive.path, unpacked.path])
        let main = unpacked.appendingPathComponent("main")
        let names = try manager.contentsOfDirectory(atPath: main.path).filter { name in
            name == "server.cfg" || (name.hasSuffix(".iwd") && name.lowercased().hasPrefix("zpam") && name.allSatisfy { $0.isASCII && ($0.isLetter || $0.isNumber || $0 == "_" || $0 == ".") })
        }
        guard names.contains("server.cfg"), names.contains(where: { $0.hasSuffix(".iwd") }) else {
            throw LauncherError(message: "The zPAM download doesn’t hold the files a server needs.")
        }
        let staging = destination.deletingLastPathComponent().appendingPathComponent(".\(destination.lastPathComponent).incoming")
        try? manager.removeItem(at: staging)
        try manager.createDirectory(at: staging, withIntermediateDirectories: true, attributes: [.posixPermissions: 0o700])
        for name in names {
            let source = main.appendingPathComponent(name)
            guard (try source.resourceValues(forKeys: [.isRegularFileKey, .isSymbolicLinkKey])).isRegularFile == true else {
                throw LauncherError(message: "The zPAM download holds something that isn’t a plain file, so it wasn’t kept.")
            }
            try manager.moveItem(at: source, to: staging.appendingPathComponent(name))
        }
        try? manager.removeItem(at: destination)
        try manager.moveItem(at: staging, to: destination)
    }
    private static func run(_ tool: String, _ arguments: [String]) async throws {
        try await withCheckedThrowingContinuation { (continuation: CheckedContinuation<Void, Error>) in
            let process = Process()
            process.executableURL = URL(fileURLWithPath: tool); process.arguments = arguments
            process.standardOutput = FileHandle.nullDevice; process.standardError = FileHandle.nullDevice
            process.terminationHandler = { finished in
                if finished.terminationStatus == 0 { continuation.resume() }
                else { continuation.resume(throwing: LauncherError(message: "The zPAM download couldn’t be unpacked.")) }
            }
            do { try process.run() } catch { continuation.resume(throwing: error) }
        }
    }
}

/// The few UDP exchanges hosting needs with a server on this Mac.
enum HostingNetwork {
    /// Sends one connectionless command to 127.0.0.1 and returns the answer's text, or nil in a second. The game's
    /// text has no fixed encoding, so each byte is one character (Latin-1), and names compare as the game holds them.
    static func exchange(port: Int, command: String, timeout: Int = 1) -> String? {
        packets(port: port, command: command, timeout: timeout) { _ in nil }.first.flatMap { String(data: $0, encoding: .isoLatin1) }
    }
    /// The answer to an admin command. The engine cuts a long one into packets; `list` reads on to the empty line that
    /// ends `status`, and gives nil when it never comes.
    static func console(port: Int, command: String, list: Bool) -> String? {
        let mark = Data("print\n".utf8)
        var text = Data()
        let received = packets(port: port, command: command, timeout: 1) { packet in
            guard list, packet.starts(with: mark) else { return nil }
            text += packet.dropFirst(mark.count)
            // A name could end a packet the same way: a moment more tells.
            return text.suffix(2) == Data("\n\n".utf8) ? 100 : 1000
        }
        guard list else { return received.first.flatMap { String(data: $0, encoding: .isoLatin1) } }
        return text.suffix(2) == Data("\n\n".utf8) ? String(data: text, encoding: .isoLatin1) : nil
    }
    /// The packets of an answer without their mark. `more` says how many milliseconds to wait for another one.
    private static func packets(port: Int, command: String, timeout: Int, more: (Data) -> Int?) -> [Data] {
        let descriptor = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP)
        guard descriptor >= 0 else { return [] }
        defer { close(descriptor) }
        var address = sockaddr_in()
        address.sin_family = sa_family_t(AF_INET); address.sin_port = in_port_t(port).bigEndian
        address.sin_addr.s_addr = inet_addr("127.0.0.1")
        let packet = [UInt8](repeating: 0xff, count: 4) + Array(command.utf8)
        let sent = withUnsafePointer(to: &address) { pointer in
            pointer.withMemoryRebound(to: sockaddr.self, capacity: 1) { sendto(descriptor, packet, packet.count, 0, $0, socklen_t(MemoryLayout<sockaddr_in>.size)) }
        }
        guard sent == packet.count else { return [] }
        var result: [Data] = [], buffer = [UInt8](repeating: 0, count: 16384), wait = timeout * 1000
        while result.count < 64 {
            var limit = timeval(tv_sec: wait / 1000, tv_usec: Int32(wait % 1000) * 1000)
            setsockopt(descriptor, SOL_SOCKET, SO_RCVTIMEO, &limit, socklen_t(MemoryLayout<timeval>.size))
            let count = recv(descriptor, &buffer, buffer.count, 0)
            guard count > 4 else { break }
            result.append(Data(buffer[4..<count]))
            guard let next = more(result[result.count - 1]) else { break }
            wait = next
        }
        return result
    }
    /// Wi-Fi only when the path works and the interface the system prefers is Wi-Fi: wired, a VPN in
    /// front, no network or any doubt is not Wi-Fi.
    static func isWiFi(satisfied: Bool, preferred: NWInterface.InterfaceType?) -> Bool { satisfied && preferred == .wifi }
    /// Whether nothing on this Mac holds the UDP port.
    static func portFree(_ port: Int) -> Bool {
        guard (1025...65535).contains(port) else { return false }
        let descriptor = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP)
        guard descriptor >= 0 else { return false }
        defer { close(descriptor) }
        var address = sockaddr_in()
        address.sin_family = sa_family_t(AF_INET); address.sin_port = in_port_t(port).bigEndian
        address.sin_addr.s_addr = INADDR_ANY
        return withUnsafePointer(to: &address) { pointer in
            pointer.withMemoryRebound(to: sockaddr.self, capacity: 1) { bind(descriptor, $0, socklen_t(MemoryLayout<sockaddr_in>.size)) }
        } == 0
    }
    /// This Mac's address on the local network: the first IPv4 address of an active Ethernet or Wi-Fi interface.
    static func localIPv4() -> String? {
        var list: UnsafeMutablePointer<ifaddrs>?
        guard getifaddrs(&list) == 0, let first = list else { return nil }
        defer { freeifaddrs(list) }
        for interface in sequence(first: first, next: { $0.pointee.ifa_next }) {
            let flags = Int32(interface.pointee.ifa_flags)
            guard let address = interface.pointee.ifa_addr, address.pointee.sa_family == UInt8(AF_INET),
                  flags & IFF_UP != 0, flags & IFF_LOOPBACK == 0, String(cString: interface.pointee.ifa_name).hasPrefix("en") else { continue }
            var host = [CChar](repeating: 0, count: Int(NI_MAXHOST))
            if getnameinfo(address, socklen_t(address.pointee.sa_len), &host, socklen_t(host.count), nil, 0, NI_NUMERICHOST) == 0 {
                return String(decoding: host.prefix { $0 != 0 }.map { UInt8(bitPattern: $0) }, as: UTF8.self)
            }
        }
        return nil
    }
}
