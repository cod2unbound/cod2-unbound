import AppKit
import Combine
import Security
import SwiftUI

// Owner: ship-servers. Servers: the list, its scope, search, filters and sorting, refresh, favourites,
// the ready check, joining a server (passwords, the game-version switch) and Connect to Address.
// Stored state lives in Model.swift (in this unit's MARK region); methods and derived values live here.

/// All · Favorites · Recent, the switch at the left of the Servers toolbar.
enum ServerScope: String, CaseIterable, Identifiable {
    /// `hosting` is the servers this Mac runs (HostingView.swift), not a slice of the list.
    case all, favorites, recent, hosting
    var id: String { rawValue }
    var title: String {
        switch self { case .all: "All"; case .favorites: "Favorites"; case .recent: "Recent"; case .hosting: "Hosting" }
    }
}

extension ServerFilter: Codable {}

/// The Filters popover. Every field's default shows every server.
struct ServerFilters: Codable, Equatable {
    /// Game version: `.all` (Any), `.codx` (CoD2x) or `.stock` (Original 1.3).
    var version: ServerFilter = .all
    /// A game-mode code (`tdm`), or nil for any mode.
    var mode: String?
    /// Only servers that answered within this many milliseconds, or nil for any ping.
    var maxPing: Int?
    var hideEmpty = false
    var hideFull = false
    var hidePassworded = false
    var hidePunkbuster = false
    static let pingLimits = [50, 100, 150, 250]
    init() {}
    // A file written by another version keeps what it can and defaults the rest.
    init(from decoder: Decoder) throws {
        let c = try decoder.container(keyedBy: CodingKeys.self)
        version = (try? c.decodeIfPresent(ServerFilter.self, forKey: .version)) ?? .all
        mode = try? c.decodeIfPresent(String.self, forKey: .mode)
        maxPing = (try? c.decodeIfPresent(Int.self, forKey: .maxPing)).flatMap { Self.pingLimits.contains($0) ? $0 : nil }
        hideEmpty = (try? c.decodeIfPresent(Bool.self, forKey: .hideEmpty)) ?? false
        hideFull = (try? c.decodeIfPresent(Bool.self, forKey: .hideFull)) ?? false
        hidePassworded = (try? c.decodeIfPresent(Bool.self, forKey: .hidePassworded)) ?? false
        hidePunkbuster = (try? c.decodeIfPresent(Bool.self, forKey: .hidePunkbuster)) ?? false
    }
    /// How many filters are on, for the toolbar's badge and the popover's summary.
    var count: Int { [version != .all, mode != nil, maxPing != nil, hideEmpty, hideFull, hidePassworded, hidePunkbuster].filter { $0 }.count }
    func admits(_ server: GameServer) -> Bool {
        let facts = ServerFacts(server)
        if !server.hasReply && (version != .all || mode != nil || maxPing != nil) { return false }
        if version == .codx && !facts.isCoD2x { return false }
        if version == .stock && facts.isCoD2x { return false }
        if let mode, server.gametype.lowercased() != mode { return false }
        if let maxPing, server.ping >= maxPing { return false }
        if hideEmpty && server.playerCount == 0 { return false }
        if hideFull && facts.occupancy == .full { return false }
        if hidePassworded && server.password { return false }
        if hidePunkbuster && server.punkbuster { return false }
        return true
    }
}

/// Servers' own file, launcher-servers.json in the app home.
struct ServerBrowserPrefs: Codable {
    var filters = ServerFilters()
    /// When you last launched on each server (canonical address), for Connect to Address's recent list.
    var launchedAt: [String: Date] = [:]
    init() {}
    init(from decoder: Decoder) throws {
        let c = try decoder.container(keyedBy: CodingKeys.self)
        filters = (try? c.decodeIfPresent(ServerFilters.self, forKey: .filters)) ?? ServerFilters()
        launchedAt = (try? c.decodeIfPresent([String: Date].self, forKey: .launchedAt)) ?? [:]
    }
}

/// The game version a server runs, in the words the boards use.
enum ServerVersion {
    /// “CoD2x 1.4.6.8” or “Original 1.3”.
    static func label(_ server: GameServer) -> String {
        let facts = ServerFacts(server)
        guard !facts.isCoD2x else { return facts.versionLabel }
        let version = server.version.trimmingCharacters(in: .whitespaces)
        return "Original " + (version.hasPrefix("1.") ? String(version.prefix(8)) : "1.3")
    }
}

/// What Connect to Address accepts, and the join link Copy Join Link writes.
enum ServerAddressInput {
    /// `host:port`, a host name with or without a port, or a `cod2x://` or `cod2://` link, pasted or typed.
    /// Returns the canonical address (with the default port) and a link's password, or nil.
    static func parse(_ text: String) -> (address: String, password: String?)? {
        let trimmed = text.trimmingCharacters(in: .whitespacesAndNewlines)
        guard !trimmed.isEmpty else { return nil }
        let lower = trimmed.lowercased()
        var rest = trimmed
        for scheme in ["cod2x://", "cod2://"] where lower.hasPrefix(scheme) {
            rest = String(trimmed.dropFirst(scheme.count))
            // CoD2x's own command links: `cod2x://%2Bconnect+host:port/`, with an optional password.
            if let link = try? LaunchLink("cod2x://" + rest), let address = try? LaunchLink.canonicalAddress(link.address) {
                return (address, link.password.isEmpty ? nil : link.password)
            }
            break
        }
        rest = (rest.removingPercentEncoding ?? rest).replacingOccurrences(of: "+", with: " ")
        while rest.hasSuffix("/") { rest.removeLast() }
        rest = rest.trimmingCharacters(in: .whitespaces)
        for prefix in ["connect/", "connect "] where rest.lowercased().hasPrefix(prefix) {
            rest = String(rest.dropFirst(prefix.count)).trimmingCharacters(in: .whitespaces)
        }
        guard !rest.isEmpty, !rest.contains(" "), let address = try? LaunchLink.canonicalAddress(rest) else { return nil }
        return (address, nil)
    }
    /// The link CoD2x on Windows and this app both open: `cod2x://%2Bconnect+host:port/`.
    static func joinLink(_ address: String) -> String? {
        guard let canonical = try? LaunchLink.canonicalAddress(address) else { return nil }
        return "cod2x://%2Bconnect+" + canonical + "/"
    }
    /// The game rejects these in a password: quotation marks, semicolons, backslashes and anything outside printable ASCII.
    static func passwordProblem(_ password: String) -> String? {
        let bad = password.unicodeScalars.contains { $0.value < 0x20 || $0.value >= 0x7f || "\";\\".unicodeScalars.contains($0) }
        return bad ? "Passwords can’t contain quotation marks, semicolons, backslashes or letters outside plain English." : nil
    }
}

/// Server passwords the player chose to remember: the login keychain, one item per server, never synced.
enum ServerPasswords {
    private static var service: String { (Bundle.main.bundleIdentifier ?? "com.cod2unbound.app") + ".server-password" }
    private static func query(_ address: String) -> [String: Any] {
        [kSecClass as String: kSecClassGenericPassword, kSecAttrService as String: service, kSecAttrAccount as String: address]
    }
    static func read(_ address: String) -> String? {
        var request = query(address)
        request[kSecReturnData as String] = true
        request[kSecMatchLimit as String] = kSecMatchLimitOne
        var item: CFTypeRef?
        guard SecItemCopyMatching(request as CFDictionary, &item) == errSecSuccess, let data = item as? Data else { return nil }
        return String(data: data, encoding: .utf8)
    }
    static func save(_ password: String, for address: String) -> Bool {
        let data = Data(password.utf8)
        let updated = SecItemUpdate(query(address) as CFDictionary, [kSecValueData as String: data] as CFDictionary)
        if updated == errSecSuccess { return true }
        guard updated == errSecItemNotFound else { return false }
        var item = query(address)
        item[kSecValueData as String] = data
        item[kSecAttrLabel as String] = "CoD2 Unbound server password (\(address))"
        item[kSecAttrSynchronizable as String] = false
        return SecItemAdd(item as CFDictionary, nil) == errSecSuccess
    }
    static func remove(_ address: String) { SecItemDelete(query(address) as CFDictionary) }
}

extension GameServer {
    static func saved(_ address: String, name: String?) -> GameServer {
        GameServer(address: address, fields: name.map { ["sv_hostname": $0] } ?? [:], ping: -1, players: [])
    }
}

@MainActor extension LauncherModel {
    // MARK: Lists
    /// The selected server, only while it's visible: the selection never points at a hidden server.
    var selected: GameServer? { visibleServers.first { $0.address == selectedServer } }
    var recentServers: [GameServer] { recent(limit: 12) }
    var favoriteServers: [GameServer] {
        library.favorites.sorted().map { address in
            servers.first { $0.address == address } ?? library.cache.first { $0.address == address } ?? savedServer(address)
        }
    }
    func savedServer(_ address: String) -> GameServer {
        .saved(address, name: library.recentServerNames[address])
    }
    private func recent(limit: Int) -> [GameServer] {
        library.recent.prefix(limit).compactMap { address in servers.first { $0.address == address } ?? library.cache.first { $0.address == address } }
    }
    /// The servers in the current scope, before search and filters.
    var scopedServers: [GameServer] { currentLists.scoped }
    /// The same after search and filters, in the chosen order: the rows on the page.
    var visibleServers: [GameServer] { currentLists.visible }
    /// One redraw of the page reads these many times, and a refresh redraws it many times a second.
    private var currentLists: (scoped: [GameServer], visible: [GameServer]) {
        if let serverLists { return serverLists }
        let scoped = serversInScope()
        let lists = (scoped, shown(scoped))
        serverLists = lists
        return lists
    }
    private func serversInScope() -> [GameServer] {
        switch serverScope {
        case .all: servers
        case .favorites: favoriteServers
        case .recent: library.recent.prefix(30).map { address in
            knownServer((try? LaunchLink.canonicalAddress(address)) ?? address) ?? savedServer(address)
        }
        case .hosting: []
        }
    }
    private func shown(_ scoped: [GameServer]) -> [GameServer] {
        let query = search.trimmingCharacters(in: .whitespacesAndNewlines)
        let filters = serverFilters
        return sort.sorted(scoped.filter { server in
            guard filters.admits(server) else { return false }
            if query.isEmpty { return true }
            let name = QuakeColors.plain(server.name)
            let fields = server.hasReply ? [name, server.map, MapCatalog.displayName(server.map), server.mod, server.address] : [name, server.address]
            return fields.joined(separator: " ").localizedCaseInsensitiveContains(query)
        }, ascending: sortAscending)
    }
    /// Game modes the Filters popover offers: those the list holds, plus the one chosen.
    var serverModes: [String] {
        var codes = Set((servers + library.cache).map { $0.gametype.lowercased() }.filter { $0 != "—" && !$0.isEmpty })
        if let mode = serverFilters.mode { codes.insert(mode) }
        return codes.sorted { GameModes.long($0).localizedStandardCompare(GameModes.long($1)) == .orderedAscending }
    }
    var searchOrFiltersOn: Bool { !search.trimmingCharacters(in: .whitespaces).isEmpty || serverFilters.count > 0 }
    func knownServer(_ address: String) -> GameServer? {
        func same(_ server: GameServer) -> Bool { (try? LaunchLink.canonicalAddress(server.address)) == address }
        return servers.first(where: same) ?? library.cache.first(where: same)
    }
    func remember(_ server: GameServer) {
        let normalized = try? LaunchLink.canonicalAddress(server.address)
        if let index = servers.firstIndex(where: { (try? LaunchLink.canonicalAddress($0.address)) == normalized }) { servers[index] = server }
        else { servers.append(server) }
    }
    func isFavorite(_ address: String) -> Bool { library.favorites.contains(address) }
    func favorite(_ address: String) {
        if library.favorites.contains(address) { library.favorites.remove(address) } else { library.favorites.insert(address) }
        saveLibrary()
    }
    /// The star: removing from the Favorites scope asks first; elsewhere it just toggles.
    func toggleFavorite(_ server: GameServer) {
        if isFavorite(server.address) && serverScope == .favorites { requestRemoveFavorite(server) } else { favorite(server.address) }
    }
    /// Sidebar › a favourite, and Home › a recent server: the server in the list, selected. One without a
    /// reply isn't in All, so Home shows it in Recent and the sidebar in Favorites.
    func showServer(_ address: String, fromRecent: Bool = false) {
        navigate(to: .servers)
        let replied = knownServer((try? LaunchLink.canonicalAddress(address)) ?? address) != nil
        if fromRecent, !replied {
            serverScope = .recent
        } else if !scopedServers.contains(where: { $0.address == address }) {
            serverScope = isFavorite(address) && !replied ? .favorites : .all
        }
        selectedServer = address
        if selected == nil { clearServerFilters(); selectedServer = address }
    }
    /// Home › All Recent: Servers on the Recent scope, with nothing hiding a recent server.
    func showRecentServers() {
        navigate(to: .servers)
        guard page == .servers else { return }
        serverScope = .recent
        search = ""
        if visibleServers.count < scopedServers.count { serverFilters = ServerFilters() }
    }
    /// Clear Search and Filters.
    func clearServerFilters() { search = ""; serverFilters = ServerFilters() }
    func sortServers(by key: ServerSort) {
        if sort == key { sortAscending.toggle() }
        else { sort = key; sortAscending = key != .players }
    }

    // MARK: Status
    func savedServerStatus(_ server: GameServer) -> String? { library.savedServerStatus(server) }

    /// The list's age for other pages (“Refreshed 2 minutes ago”).
    var serverCacheAge: String {
        guard let date = library.cachedAt else { return "Not refreshed yet" }
        if Date().timeIntervalSince(date) < 60 { return "Refreshed just now" }
        let formatter = RelativeDateTimeFormatter()
        formatter.unitsStyle = .full
        return "Refreshed \(formatter.localizedString(for: date, relativeTo: Date()))"
    }
    /// Never refreshed and nothing cached: nothing has been contacted yet.
    var serversNeverRefreshed: Bool { servers.isEmpty && library.cache.isEmpty && library.cachedAt == nil }
    /// The toolbar's status pill.
    func serverStatusLine(now: Date = Date()) -> String {
        if refreshing { return refreshAsked == 0 ? "Asking the master servers…" : "\(refreshAnswered) of \(refreshAsked) answered" }
        let total = scopedServers.count, shown = visibleServers.count
        if serversNeverRefreshed && total == 0 { return "Not refreshed yet" }
        let count = shown == total ? "\(total) \(total == 1 ? "server" : "servers")" : "\(shown) of \(total) servers"
        if shown != total { return count }
        guard let date = library.cachedAt else { return count }
        if mastersDidNotAnswer { return "\(count) · from \(Self.clock(date, now: now))" }
        return "\(count) · \(Self.age(date, now: now))"
    }
    /// “just now”, “2 min ago”, “3 h ago”, then a date.
    static func age(_ date: Date, now: Date = Date()) -> String {
        let seconds = max(0, now.timeIntervalSince(date))
        if seconds < 60 { return "just now" }
        if seconds < 3600 { return "\(Int(seconds / 60)) min ago" }
        if seconds < 86_400 { return "\(Int(seconds / 3600)) h ago" }
        return date.formatted(.dateTime.day().month(.abbreviated))
    }
    /// “14:02” today, otherwise “8 Nov, 14:02”.
    static func clock(_ date: Date, now: Date = Date()) -> String {
        let time = date.formatted(date: .omitted, time: .shortened)
        return Calendar.current.isDate(date, inSameDayAs: now) ? time : date.formatted(.dateTime.day().month(.abbreviated)) + ", " + time
    }

    // MARK: Refresh
    /// Servers opened: read the saved filters once, and refresh when Settings › General asks for it.
    func serversAppeared() {
        loadServerPrefsOnce()
        guard refreshServersOnOpen, !snapshot, !refreshing else { return }
        if let date = library.cachedAt, Date().timeIntervalSince(date) < 120 { return }
        refresh()
    }
    /// Asks the saved servers at once and the master servers for the list beside them; every server a master
    /// names joins as it arrives. Answers appear as they come; Stop keeps what has arrived.
    func refresh() {
        refresh(masters: ServerQueries.masterAddresses(), query: ServerQueries.server)
    }
    /// `masters` yields the servers each master packet names and ends when every master has finished.
    func refresh(masters: AsyncStream<[String]>, query: @escaping @MainActor @Sendable (String) async -> GameServer?) {
        guard !snapshot, !refreshing else { return }
        loadServerPrefsOnce()
        if let list = UsageServerList(rawValue: serverScope.rawValue) { recordUsage(.serverListRefreshed(list)) }
        library.rememberRecentServerNames(servers)
        let run = ServerRefresh(ServerRefreshQueue(library, shown: servers))
        refreshRun = run
        refreshing = true; refreshAsked = run.queue.addresses.count; refreshFinished = 0; refreshAnswered = 0
        browserTask = Task {
            await withTaskGroup(of: Void.self) { group in
                group.addTask { await run.listen(to: masters) }
                var shownAt: ContinuousClock.Instant?, savedAt = ContinuousClock.now, saved = 0
                while !Task.isCancelled {
                    if run.waiting < ServerRefreshQueue.window,
                       let address = run.queue.take(silentToo: run.mastersAnswered || run.mastersFinished) {
                        run.waiting += 1
                        group.addTask { await run.ask(address, query) }
                    } else if run.mastersFinished, run.waiting == 0 { break }
                    let now = ContinuousClock.now
                    if run.changed, shownAt.map({ $0.duration(to: now) >= .milliseconds(100) }) ?? true { show(run); shownAt = now }
                    // A quit or a crash from here on keeps these answers; the list's age changes only at the end.
                    if run.answered.count > saved, savedAt.duration(to: now) >= .seconds(2) {
                        show(run); library.cache = servers; saveLibrary()
                        saved = run.answered.count; shownAt = now; savedAt = now
                    }
                    try? await Task.sleep(for: ServerRefreshQueue.spacing)
                }
            }
            show(run)
            let stopped = Task.isCancelled
            if run.mastersAnswered { mastersDidNotAnswer = false } else if !stopped { mastersDidNotAnswer = true }
            if !stopped || !run.answered.isEmpty {
                library.rememberRecentServerNames(servers)
                let complete = run.mastersAnswered && !stopped
                if complete {
                    library.silentAddresses = run.queue.addresses.subtracting(run.answered)
                    servers.removeAll { library.silentAddresses.contains($0.address) }
                }
                // Stopped early, the rows not reached are as old as they were, and so is the list.
                if complete || (run.mastersAnswered && servers.allSatisfy { run.answered.contains($0.address) }) { library.cachedAt = Date() }
                library.cache = servers
                saveLibrary()
            }
            refreshing = false; refreshRun = nil
            let count = "\(run.answered.count) \(run.answered.count == 1 ? "server" : "servers")"
            if !stopped, !run.mastersAnswered { recordUsage(.errorShown(.serverList)) }
            studio.announce(stopped ? "Refresh stopped. \(count) answered." : run.mastersAnswered ? "\(count) answered." : "The master servers didn’t answer.")
            loadArtwork()
        }
    }
    func cancelRefresh() { browserTask?.cancel() }
    /// Quitting during a refresh: one last write keeps the answers since the save every two seconds. It waits for
    /// no server, and the list's age stays as it was, as for any refresh that didn't finish.
    func saveRefreshOnQuit() {
        guard refreshing, let run = refreshRun, !run.answered.isEmpty else { return }
        show(run)
        library.cache = servers
        saveLibrary()
    }
    /// Puts what has arrived into the list in one change: an answer replaces its server's row, a new server joins.
    private func show(_ run: ServerRefresh) {
        guard run.changed else { return }
        run.changed = false
        if refreshAsked != run.queue.addresses.count { refreshAsked = run.queue.addresses.count }
        if refreshFinished != run.done { refreshFinished = run.done }
        guard !run.arrived.isEmpty else { return }
        refreshAnswered = run.answered.count
        var list = servers
        let rows = Dictionary(list.enumerated().map { ($1.address, $0) }, uniquingKeysWith: { first, _ in first })
        for server in run.arrived {
            if let row = rows[server.address] { list[row] = server } else { list.append(server) }
        }
        run.arrived = []
        servers = list
    }
    /// The details panel's sentence for a server without a reply. macOS doesn't tell an app that its Local Network
    /// access is off, so a silent server on this network only names the place to look.
    func savedServerHelp(_ server: GameServer) -> String? {
        guard let help = library.savedServerHelp(server) else { return nil }
        let bytes = server.address.prefix { $0 != ":" }.split(separator: ".").compactMap { UInt8($0) }
        guard library.silentAddresses.contains(server.address), bytes.count == 4, bytes[0] == 10 || (bytes[0], bytes[1]) == (192, 168)
                || (bytes[0], bytes[1]) == (169, 254) || (bytes[0] == 172 && (16...31).contains(bytes[1])) else { return help }
        return help + " If Local Network access is off, turn on CoD2 Unbound in System Settings › Privacy & Security › Local Network."
    }
    /// Server row and details panel › Refresh This Server: asks that one server again and records what came of it.
    func refreshServer(_ server: GameServer) {
        guard !snapshot else { return }
        Task { await refreshServer(server, query: ServerQueries.server) }
    }
    func refreshServer(_ server: GameServer, query: @MainActor @Sendable (String) async -> GameServer?) async {
        let name = QuakeColors.plain(server.name)
        guard let fresh = await query(server.address) else {
            library.recordMissingReply(server.address)
            saveLibrary()
            flash("\(name) didn’t answer. It may be offline or busy; try again in a moment."); return
        }
        remember(fresh)
        library.recordReply(fresh)
        saveLibrary()
        flash("\(QuakeColors.plain(fresh.name)) answered: \(fresh.playerCount) of \(fresh.maxPlayers) players, \(fresh.ping) ms.")
    }

    // MARK: Saved filters and choices
    private var serverPrefsURL: URL { home.appendingPathComponent("launcher-servers.json") }
    func loadServerPrefsOnce() {
        guard !serverPrefsLoaded else { return }
        serverPrefsLoaded = true
        guard !snapshot, let data = try? Data(contentsOf: serverPrefsURL), let prefs = try? JSONDecoder().decode(ServerBrowserPrefs.self, from: data) else { return }
        serverPrefs = prefs
        if serverFilters != prefs.filters { serverFilters = prefs.filters }
    }
    func saveServerPrefs() {
        serverPrefs.filters = serverFilters
        guard !snapshot, serverPrefsLoaded else { return }
        do { try PrivateFile.write(JSONEncoder().encode(serverPrefs), to: serverPrefsURL) }
        catch { notice = "Your server filters couldn’t be saved." }
    }
    /// Settings › General › Refresh the server list when Servers opens.
    var refreshServersOnOpen: Bool { settings.refreshServersOnOpen }
    /// Shared with Settings › Advanced › Reset Warnings.
    var alwaysUseServerVersion: Bool {
        get { isWarningDismissed(DismissibleWarning.switchVersion) }
        set {
            if newValue { dismissWarning(DismissibleWarning.switchVersion) }
            else { settings.dismissedWarnings.remove(DismissibleWarning.switchVersion) }
        }
    }
    /// When you last launched on a server, for Connect to Address's recent addresses.
    func lastLaunched(_ address: String) -> Date? {
        (try? LaunchLink.canonicalAddress(address)).flatMap { serverPrefs.launchedAt[$0] }
    }
    private func stampLaunch(_ address: String) {
        loadServerPrefsOnce()
        serverPrefs.launchedAt[address] = Date()
        // Only what Recent can show is kept.
        let kept = Set(library.recent.prefix(30).compactMap { try? LaunchLink.canonicalAddress($0) } + [address])
        serverPrefs.launchedAt = serverPrefs.launchedAt.filter { kept.contains($0.key) }
        saveServerPrefs()
    }

    // MARK: Joining a server
    /// The engine the next game would normally start with (Settings › General), ignoring a one-match switch.
    var normalEngine: GameEngine { installedEngines.contains(settings.engine) ? settings.engine : .cod2x }
    /// An accepted switch from Original 1.3 to CoD2x for one match.
    var matchEngineOverride: GameEngine? {
        guard let match = matchEngine, match.engine == .cod2x, installedEngines.contains(.cod2x),
              gameRunning || normalEngine.check(server: knownServer(match.address), lookedUp: true) == .needsCoD2x else { return nil }
        return match.engine
    }
    /// Use the normal engine when it can join. Check a CoD2x server's loadout for CoD2x when available.
    func launchEngine(for server: GameServer?) -> GameEngine {
        let normal = normalEngine
        return normal.check(server: server, lookedUp: true) == .needsCoD2x && installedEngines.contains(.cod2x) ? .cod2x : normal
    }
    /// Join from the list, its details, a menu or Home. nil uses the selected server.
    func connect(_ server: GameServer? = nil, source: UsageJoinSource? = nil) {
        guard let server = server ?? selected else { return }
        join(server.address, source: source ?? (page == .servers && serverScope == .favorites ? .favorite : .list))
    }
    /// Every launch on a server comes here. What would stop the player there is asked first (`asksFirst`), then a
    /// locked server's password (filled in when it was remembered); then the game starts, and the version check
    /// happens in `admit(_:)` on the way. `anyway`: the player chose Try Anyway on a server that needs PunkBuster.
    func join(_ address: String, password: String? = nil, loadout: String? = nil, source: UsageJoinSource? = nil, anyway: Bool = false, invitation: PrivateInvitation? = nil) {
        let context = usageDismissedJoinContext
        usageDismissedJoinContext = nil
        guard let canonical = try? LaunchLink.canonicalAddress(address) else { notice = "This server address isn’t valid."; recordUsage(.errorShown(.serverAddress)); return }
        let how = source ?? (loadout == nil
            ? (page == .servers && serverScope == .hosting && context == nil ? .list : Self.usageJoinSource(address: canonical, pendingAddress: context?.address, pendingSource: context?.source))
            : (serverScope == .favorites ? .favorite : .list))
        let server = knownServer(canonical)
        if asksFirst(JoinRequest(address: canonical, password: password, loadout: loadout, source: how, anyway: anyway, invitation: invitation)) { return }
        if let server, server.password, password == nil {
            if let loadout { try? useLoadoutForServer(loadout, address: server.address) }
            // The game version is asked first: its answer can be no, and then no password is needed.
            if activeGamePID == nil, !alwaysUseServerVersion, installedEngines.contains(.cod2x), matchEngine?.address != canonical,
               normalEngine.check(server: server, lookedUp: true) == .needsCoD2x, let link = try? LaunchLink.direct(server.address) {
                present(.switchVersion(EngineRequest(link: link, join: JoinRequest(address: canonical, loadout: loadout, source: how, anyway: anyway))))
                return
            }
            present(.password(server: server.address, anyway: anyway))
            usageJoinSheetContext = (canonical, how)
            return
        }
        do {
            var link = try LaunchLink.direct(server?.address ?? canonical, password: password ?? "")
            link.invitation = invitation
            link.usageSource = how; link.anyway = anyway
            try serverConnection.select(address: link.address)
            if let loadout { try useLoadoutForServer(loadout, address: link.address) }
            if activeGamePID != nil { try openLink(link) }
            else { pendingLink = link; play() }
        } catch { notice = ConfigImportReviewModel.message(for: error); recordUsage(.errorShown(.serverJoin)) }
    }
    /// Asks what would only come up once the game has started: a server that needs PunkBuster sends the player
    /// away, and without a CD key the game joins nothing. False when there is nothing to ask.
    private func asksFirst(_ request: JoinRequest) -> Bool {
        // Unattended runs have nobody to answer.
        guard !unattended else { return false }
        if !request.anyway, knownServer(request.address)?.punkbuster == true { present(.punkbuster(request)); return true }
        if !snapshot { keyVerified = KeyStore.hasValidKey(at: preferences) }
        if !keyVerified { present(.joinKey(request)); return true }
        return false
    }
    private var unattended: Bool { ProcessInfo.processInfo.environment["COD2_SETUP_NONINTERACTIVE"] == "1" }
    /// The sheet's name for the server that is being joined.
    func joinName(_ address: String) -> String { knownServer(address).map { QuakeColors.plain($0.name) } ?? address }
    /// Try Anyway, and Save and Join once the key is stored: the same join goes on.
    func goOn(_ request: JoinRequest, anyway: Bool = false) {
        dismissSheet()
        join(request.address, password: request.password, loadout: request.loadout, source: request.source, anyway: anyway || request.anyway, invitation: request.invitation)
    }
    /// Save and Join: stores the key where Settings stores it. The error to show in the sheet, or nil when the join goes on.
    func saveKeyAndJoin(_ key: String, _ request: JoinRequest) -> String? {
        if let error = saveReplacementKey(key) { return error }
        guard activeGamePID == nil else {
            dismissSheet()
            notice = "Your CD key is saved. Close the game, then join again: it reads the key when it starts."
            return nil
        }
        goOn(request)
        return nil
    }

    /// CoD2x can join either server version. Original 1.3 checks an unseen server once and asks
    /// before switching to CoD2x for the match, unless the player saved that choice.
    func admit(_ link: LaunchLink) -> Bool {
        loadServerPrefsOnce()
        let address = (try? LaunchLink.canonicalAddress(link.address)) ?? link.address
        if let match = matchEngine, match.address != address || matchEngineOverride == nil {
            matchEngine = nil; followEngine()
        }
        // A server the launcher hasn't heard from is asked once, whichever version the game starts with.
        if !unattended, !checkedAddresses.contains(address), knownServer(address) == nil { lookUp(address, for: link); return false }
        if asksFirst(JoinRequest(address: address, password: link.password.isEmpty && link.invitation == nil ? nil : link.password,
                                source: link.usageSource, anyway: link.anyway, invitation: link.invitation)) {
            pendingLink = nil; fastPlay = false
            return false
        }
        if let invitation = link.invitation {
            guard address == invitation.address, installedEngines.contains(invitation.engine) else {
                pendingLink = nil; fastPlay = false
                notice = "This invitation needs a matching game version and server address."
                return false
            }
            stampLaunch(address)
            return true
        }
        switch normalEngine.check(server: knownServer(address), lookedUp: checkedAddresses.contains(address)) {
        case .go:
            stampLaunch(address); return true
        case .lookUp:
            lookUp(address, for: link)
            return false
        case .needsCoD2x:
            guard installedEngines.contains(.cod2x) else {
                pendingLink = nil; fastPlay = false
                notice = "This server runs CoD2x, which this copy of CoD2 Unbound doesn’t include. Reinstall the app to get it."
                recordUsage(.errorShown(.serverVersion))
                return false
            }
            if matchEngineOverride != nil { stampLaunch(address); return true }
            if alwaysUseServerVersion { useEngineForMatch(address: address); stampLaunch(address); return true }
            pendingLink = nil; fastPlay = false
            present(.switchVersion(EngineRequest(link: link)))
            return false
        }
    }
    private func lookUp(_ address: String, for link: LaunchLink) {
        guard lookingUp.insert(address).inserted else { return }
        Task {
            if let server = await ServerQueries.server(address) { remember(server) }
            lookingUp.remove(address); checkedAddresses.insert(address)
            if pendingLink?.url == link.url, !gameRunning { play() }
        }
    }
    /// The Switching game version sheet's Join: start the server's version for this match.
    func joinWithServerVersion(_ request: EngineRequest, dontAskAgain: Bool) {
        dismissSheet()
        if dontAskAgain { alwaysUseServerVersion = true }
        guard let address = try? LaunchLink.canonicalAddress(request.link.address) else { return }
        if normalEngine.check(server: knownServer(address), lookedUp: true) == .needsCoD2x, installedEngines.contains(.cod2x) {
            useEngineForMatch(address: address)
        }
        if let waiting = request.join { goOn(waiting); return }
        do { try serverConnection.select(address: request.link.address) } catch { notice = error.localizedDescription; return }
        pendingLink = request.link
        play()
    }
    /// The engine for one match; the normal one comes back (with Config Studio's dialect) when the game ends.
    private func useEngineForMatch(address: String) {
        matchEngine = (address, .cod2x)
        if matchEngineReset == nil {
            matchEngineReset = $gameRunning.removeDuplicates().dropFirst().sink { [weak self] running in
                MainActor.assumeIsolated {
                    guard !running, let self, self.matchEngine != nil else { return }
                    // Published values change after this runs; finish once the game has ended.
                    Task { @MainActor in
                        guard !self.gameRunning else { return }
                        self.matchEngine = nil; self.followEngine()
                    }
                }
            }
        }
        followEngine()
    }

    // MARK: Passwords
    /// A password remembered for this server on this Mac (the review harness keeps them in memory).
    func savedPassword(for address: String) -> String? {
        guard let canonical = try? LaunchLink.canonicalAddress(address) else { return nil }
        return snapshot ? previewPasswords[canonical] : ServerPasswords.read(canonical)
    }
    /// Remember or forget a server's password; false when the keychain refused it.
    @discardableResult func rememberPassword(_ password: String?, for address: String) -> Bool {
        guard let canonical = try? LaunchLink.canonicalAddress(address) else { return false }
        if snapshot { previewPasswords[canonical] = password; return true }
        guard let password else { ServerPasswords.remove(canonical); return true }
        return ServerPasswords.save(password, for: canonical)
    }

    // MARK: Ready check
    /// The session the ready check reads: Configs' own (the review harness attaches one to a preview).
    var readySession: ConfigStudioSession? { studio.session ?? configStudio }
    /// A connection alternative does not change the active loadout in Studio.
    func useLoadoutForServer(_ id: String, address: String) throws {
        guard let configStudio = readySession, !configStudio.isReadOnly else { throw ConfigProfileError.gameRunning }
        _ = try configStudio.readProfile(id)
        try serverConnection.select(address: address)
        try serverConnection.useProfile(id)
        objectWillChange.send()
    }
    /// requireFresh false: the launch re-checking a fix the player confirmed (ConfigReadyCheck.evaluate).
    func readyCheck(for address: String, requireFresh: Bool = true) throws -> ConfigReadyReport? {
        guard let readyChecker, let configStudio = readySession else { return nil }
        let normalized = try LaunchLink.canonicalAddress(address)
        let server = knownServer(normalized)
        let chosenID = serverConnection.address == normalized ? serverConnection.profileID : nil
        guard let profile = try chosenID.map(configStudio.readProfile) ?? configStudio.readActive() else { return nil }
        return readyChecker.evaluate(server: server, profile: profile, mode: launchEngine(for: server).catalogMode,
            advancedChain: try configStudio.readAdvancedChain(profileID: profile.profile.id), requireFresh: requireFresh)
    }
    /// Another saved loadout that already suits this server (“Use “Scrim””), or nil: one the ready check
    /// would pass, needing no change of its own (values the server sets while you play don't count).
    func fittingLoadout(for address: String, except current: String?) -> ConfigProfile? {
        guard let readyChecker, let configStudio = readySession, let normalized = try? LaunchLink.canonicalAddress(address) else { return nil }
        let server = knownServer(normalized)
        let mode = launchEngine(for: server).catalogMode
        for summary in studio.profiles where summary.id != current {
            guard let profile = try? configStudio.readProfile(summary.id) else { continue }
            let chain = try? configStudio.readAdvancedChain(profileID: summary.id)
            let report = readyChecker.evaluate(server: server, profile: profile, mode: mode, advancedChain: chain)
            let kind = ReadyCheckPresentation(report: report, loadout: summary.displayName, studio: studio, rules: ServerReadyCheckModel.rules).kind
            if kind == .matches || kind == .serverSets { return summary }
        }
        return nil
    }
    func fixForServerOnly(_ address: String) throws {
        guard let configStudio = readySession, !configStudio.isReadOnly else { throw ConfigProfileError.gameRunning }
        try serverConnection.select(address: address)
        guard let report = try readyCheck(for: address) else { throw ConfigReadyCheckError.noVerifiedFix }
        try serverConnection.fix(report: report)
        objectWillChange.send()
    }
    /// Query one endpoint, including addresses absent from the master list. Selection and staged
    /// choices remain the caller's decision.
    func refreshReadyCheck(for address: String) async throws -> ConfigReadyReport? {
        let normalized = try LaunchLink.canonicalAddress(address)
        if let server = await ServerQueries.server(normalized) {
            if let index = servers.firstIndex(where: { (try? LaunchLink.canonicalAddress($0.address)) == normalized }) {
                servers[index] = server
            } else {
                servers.append(server)
            }
        }
        return try readyCheck(for: normalized)
    }

    // MARK: Copying
    func copyServer(_ server: GameServer, link: Bool = false) {
        guard let value = link ? ServerAddressInput.joinLink(server.address) : server.address else { return }
        NSPasteboard.general.clearContents(); NSPasteboard.general.setString(value, forType: .string)
        flash(link ? "Join link copied: \(value)" : "Address copied: \(value)")
    }
    /// A short confirmation in the status toast that clears itself.
    func flash(_ message: String) {
        notice = message
        studio.announce(message)
        Task { try? await Task.sleep(for: .seconds(3)); if notice == message { notice = "" } }
    }

    // MARK: Menu commands and sheets this unit owns
    /// File › Connect to Address… (⌘L), the Servers toolbar, and `cod2x://` links with the address filled in.
    func connectToAddress(_ address: String? = nil, source: UsageJoinSource = .typedAddress) {
        loadServerPrefsOnce()
        present(.connect(address: address))
        if let address = address.flatMap({ ServerAddressInput.parse($0)?.address }) {
            usageJoinSheetContext = (address, source)
        }
    }
    /// Server › Join Selected Server.
    func joinSelectedServer() { connect() }
    /// Server › Add to Favorites (⌘D) for the selected server.
    func toggleFavoriteSelected() { if let selected { toggleFavorite(selected) } }
    /// Server › Copy Address (⇧⌘C) for the selected server.
    func copySelectedAddress() { if let selected { copyServer(selected) } }
    /// Server row › Copy Join Link.
    func copyJoinLink(_ server: GameServer) { copyServer(server, link: true) }
    /// Server › Clear Recent Servers.
    func clearRecentServers() {
        library.recent = []; library.played = [:]; library.recentServerNames = [:]; saveLibrary()
        serverPrefs.launchedAt = [:]; saveServerPrefs()
    }
    /// Server › Filters… (⌥⌘F): Servers with its Filters popover open.
    func showServerFilters() {
        navigate(to: .servers)
        guard page == .servers else { return }
        serverFiltersPresented = true
    }
    /// Removing a favourite from the Favorites scope or the sidebar asks first.
    func requestRemoveFavorite(_ server: GameServer) {
        let inRecent = library.recent.contains(server.address), inList = servers.contains { $0.address == server.address }
        let message = inList && inRecent ? "It stays in the server list and in Recent." : inList ? "It stays in the server list."
            : inRecent ? "It stays in Recent." : "You can add it again with Connect to Address."
        confirm(ConfirmationRequest(title: "Remove “\(QuakeColors.plain(server.name))” from Favorites?", message: message,
                                    actionTitle: "Remove", destructive: false) { [weak self] in
            if self?.library.favorites.contains(server.address) == true { self?.favorite(server.address) }
        })
    }

    /// Deleting a hosted server asks first; its folder goes to the Trash.
    func requestDeleteHostedServer(_ server: HostedServer) {
        confirm(ConfirmationRequest(title: "Delete “\(server.name)”?", message: "Its settings are removed. Its folder, with the log, moves to the Trash.",
                                    actionTitle: "Delete") { [weak self] in self?.hosting.delete(server) })
    }
    /// Quitting with servers running asks first: they can't keep running without the app.
    /// gameAnswered: the player already chose Quit Launcher Only or Quit Both for a running game.
    func confirmQuitWithServers(gameAnswered: Bool = false) {
        let count = hosting.running.count
        confirm(ConfirmationRequest(title: count == 1 ? "“\(hosting.running[0].name)” is still running" : "\(count) servers are still running",
                                    message: "Quitting CoD2 Unbound stops \(count == 1 ? "it" : "them"). Players on \(count == 1 ? "it" : "them") are disconnected.",
                                    actionTitle: count == 1 ? "Stop Server and Quit" : "Stop Servers and Quit") { [weak self] in
            self?.hostingQuitConfirmed = true; self?.quitConfirmed = gameAnswered
            NSApp.terminate(nil)
        })
    }

    #if COD2_LAUNCHER_SNAPSHOTS
    // MARK: Review harness
    /// Review-harness states for this unit's screens; true when `screen` is one of them.
    func previewServers(_ screen: String) -> Bool {
        if screen.hasPrefix("servers-hosting") { page = .servers; serverScope = .hosting; previewHosting(screen); return true }
        let base = servers
        switch screen {
        case "servers": page = .servers
        case "servers-custom":
            // Server details of a server that runs a mod and a custom map (ServersCustom board).
            page = .servers
            var fields = base[1].fields
            fields["sv_hostname"] = "^3Iron ^7Larks · Realism"; fields["mapname"] = "mp_saltmarsh"; fields["fs_game"] = "northwind"; fields["shortversion"] = "1.4.6.8"
            fields["clients"] = "11"; fields["sv_maxclients"] = "20"
            let larks = GameServer(address: "198.51.100.62:28960", fields: fields, ping: 24, players: base[0].players)
            servers = [base[0], larks] + base.dropFirst()
            selectedServer = larks.address
        case "servers-punkbuster", "servers-punkbuster-join", "servers-connect-punkbuster":
            // A server whose answer says that PunkBuster is on, with the number original servers send.
            page = .servers
            var fields = base[1].fields
            fields["sv_hostname"] = "^2Old Guard ^7· Veterans"; fields["mapname"] = "mp_burgundy"; fields["pb"] = "12962305"
            fields["clients"] = "7"; fields["sv_maxclients"] = "22"
            let guards = GameServer(address: "203.0.113.112:28960", fields: fields, ping: 20, players: Array(base[1].players.prefix(7)))
            servers = [base[0], guards] + base.dropFirst()
            selectedServer = guards.address
            if screen == "servers-punkbuster-join" { join(guards.address) }
            if screen == "servers-connect-punkbuster" { sheet = .connect(address: guards.address) }
        case "servers-join-key":
            page = .servers; keyVerified = false; selectedServer = base[1].address
            join(base[1].address)
        case "servers-filters":
            page = .servers; serverFilters.hideEmpty = true; serverFilters.maxPing = 100; serverFiltersPresented = true
        case "servers-refreshing":
            // The first four answers, by ping, while the rest are still being asked.
            page = .servers; refreshing = true; refreshAsked = 212; refreshFinished = 92; refreshAnswered = 86
            servers = [base[0], base[1], base[6], base[2]]
        case "servers-many":
            // A long list with an old age: the longest status the toolbar shows while nothing is refreshed.
            page = .servers; mastersDidNotAnswer = false
            library.cachedAt = Date().addingTimeInterval(-23 * 60)
            servers += (0..<(1200 - servers.count)).map { index in
                var row = base[index % base.count].fields
                row["sv_hostname"] = "Lantern Yard \(index + 1)"
                return GameServer(address: "198.51.\(100 + index / 250).\(index % 250 + 1):28960", fields: row, ping: 90 + index % 200, players: [])
            }
        case "servers-refreshing-empty":
            page = .servers; servers = []; library.cache = []; library.cachedAt = nil; selectedServer = nil; refreshing = true
        case "servers-never", "servers-no-cache":
            page = .servers; servers = []; library.cache = []; library.cachedAt = nil; selectedServer = nil
        case "servers-filtered", "servers-empty":
            page = .servers; search = "zzz"; serverFilters.hideEmpty = true; serverFilters.maxPing = 100
        case "servers-no-reply":
            page = .servers; mastersDidNotAnswer = true
            library.cachedAt = Calendar.current.date(bySettingHour: 14, minute: 2, second: 0, of: Date())
        case "servers-favorites": page = .servers; serverScope = .favorites
        case "servers-favorites-empty": page = .servers; serverScope = .favorites; library.favorites = []; selectedServer = nil
        case "servers-remove-favorite":
            // The star in the Favorites scope asks first (AllSheets › Remove favorite).
            page = .servers; serverScope = .favorites
            if let server = base.first(where: { QuakeColors.plain($0.name) == "Desert Fox SD" }) { selectedServer = server.address; toggleFavorite(server) }
        case "servers-recent": page = .servers; serverScope = .recent
        // A saved server that didn't answer, and a favorite no refresh has reached (ServersSilent board).
        case "servers-favorites-silent", "servers-recent-silent", "servers-favorites-not-refreshed":
            page = .servers; serverScope = screen == "servers-recent-silent" ? .recent : .favorites
            let nameless = "192.0.2.51:28960"
            library.recentServerNames[base[1].address] = base[1].name
            servers = [base[0]]
            library.recent = [base[0].address, base[1].address, nameless]
            library.silentAddresses = [base[1].address, nameless]
            if screen == "servers-favorites-silent" { library.favorites = [base[0].address, base[1].address]; selectedServer = base[1].address }
            if screen == "servers-favorites-not-refreshed" {
                library.favorites = [base[0].address, nameless]; library.recent = [base[0].address]; library.silentAddresses = []; selectedServer = nameless
            }
        case "servers-inspector-empty": page = .servers; selectedServer = nil
        case "servers-connect", "servers-connect-error", "servers-connect-empty", "servers-connect-code", "servers-connect-code-wrong", "servers-connect-code-silent",
             "servers-connect-code-network":
            page = .servers
            // The recent addresses show when each was last played.
            for (index, address) in library.recent.prefix(4).enumerated() {
                serverPrefs.launchedAt[(try? LaunchLink.canonicalAddress(address)) ?? address] = Calendar.current.date(byAdding: .day, value: -(3 + index * 6), to: Date())
            }
            // The join codes stand for 203.0.113.24, which answers, for 198.51.100.77 and for 192.168.1.20.
            previewTyped = ["servers-connect-code": "SC07-266Z", "servers-connect-code-wrong": "SC07-26GZ", "servers-connect-empty": "",
                            "servers-connect-code-silent": JoinCode.code(for: "198.51.100.77:28960")!, "servers-connect-code-network": "R2M0-256A"][screen]
            sheet = .connect(address: screen == "servers-connect" ? "203.0.113.24:28960" : "invalid address;quit")
        case "servers-password":
            page = .servers
            let locked = base[4].address
            previewPasswords[(try? LaunchLink.canonicalAddress(locked)) ?? locked] = "scrimnight"
            sheet = .password(server: locked)
        case "servers-version":
            page = .servers; settings.engine = .original
            if let link = try? LaunchLink.direct(base[0].address) { _ = admit(link) }
        default: return false
        }
        return true
    }
    #endif
}

/// One refresh while it runs: who is still to be asked and what has come back.
@MainActor final class ServerRefresh {
    var queue: ServerRefreshQueue
    var waiting = 0, done = 0
    var mastersAnswered = false, mastersFinished = false
    /// Something the page shows changed since it was last shown.
    var changed = false
    var arrived: [GameServer] = []
    var answered: Set<String> = []
    init(_ queue: ServerRefreshQueue) { self.queue = queue }
    func listen(to masters: AsyncStream<[String]>) async {
        for await found in masters where !found.isEmpty {
            mastersAnswered = true; changed = true
            queue.discover(found)
        }
        mastersFinished = true
    }
    func ask(_ address: String, _ query: @MainActor @Sendable (String) async -> GameServer?) async {
        let server = await query(address)
        waiting -= 1; done += 1; changed = true
        if let server { arrived.append(server); answered.insert(address) }
    }
}
