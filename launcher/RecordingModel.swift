import Foundation

// The recordings of Library › Demos: what the first message of each file says, for its row, and the one
// recording whose page is open. The reading itself is in RecordingFacts.swift.

/// A recording on disk as the reader and its memory know it.
struct RecordingFile: Equatable, Sendable {
    var url: URL
    var key: RecordingHeaderCache.Key
    init(url: URL, bytes: Int, modified: Double) {
        self.url = url; key = .init(name: url.lastPathComponent, bytes: bytes, modified: modified)
    }
    init(url: URL) {
        var url = url
        url.removeAllCachedResourceValues()
        let values = try? url.resourceValues(forKeys: [.fileSizeKey, .contentModificationDateKey])
        self.init(url: url, bytes: values?.fileSize ?? 0, modified: values?.contentModificationDate?.timeIntervalSince1970 ?? 0)
    }
}

@MainActor final class RecordingsModel: ObservableObject {
    /// What stands on the right of the page.
    enum Side: Hashable { case kills, players, map }
    /// A player on one map of the recording.
    struct PlayerChoice: Hashable { var part: Int, id: Int }
    /// The open page.
    struct Page: Equatable {
        var file: RecordingFile
        var reading = RecordingReading.loading
        var content: RecordingPage?
        /// nil is All rounds.
        var round: RecordingPage.Round.ID?
        var kill: RecordingPage.Kill.ID?
        var side = Side.kills { didSet { player = nil } }
        /// The player whose numbers are open; nil is the table of all.
        var player: PlayerChoice?
        /// The match seen from above, once the player asked for it. It keeps its moment while the page is there.
        var map: RecordingMapModel?
        /// The list the arrow keys work in when the page opens again: the kills, or as always the first.
        var keysInKills = false
    }
    /// A recording being watched, and what was open when it was started: its page, or the list.
    struct Watched { var url: URL, page: Page? }
    var watched: Watched?
    /// By file name. A file that isn't here reads as it always did: map from its name, “Recorded match”.
    @Published private(set) var headers: [String: RecordingHeader] = [:]
    @Published var page: Page?
    /// The Save Statistics sheet of the open page.
    @Published var savesStatistics = false
    @Published var statisticsKind = RecordingExport.table
    /// Draws a map from above, by the name its server gave.
    var planOf: (String) async -> MapPlan? = { _ in nil }
    /// Called when rows learned something new, so their pictures can be loaded.
    var headersChanged: () -> Void = {}

    private let tool: URL, cacheURL: URL?, limits: RecordingProgram.Limits, weapons: WeaponNames
    private var cache: RecordingHeaderCache?
    private var files: [RecordingFile] = []
    /// Files the program didn't answer about. They are left alone until the launcher starts again.
    private var unanswered: Set<RecordingHeaderCache.Key> = []
    private var rows: Task<Void, Never>?
    private var pageRead: Task<Void, Never>?

    init(tool: URL, cacheURL: URL?, limits: RecordingProgram.Limits = .init(), weapons: WeaponNames = .bundled) {
        self.tool = tool; self.cacheURL = cacheURL; self.limits = limits; self.weapons = weapons
    }

    // MARK: Rows

    /// The list was read again from disk. Known files show at once; the others are read one after the other,
    /// newest first, while the list is already there.
    func update(_ files: [RecordingFile]) {
        self.files = files
        var cache = self.cache ?? cacheURL.map(RecordingHeaderCache.load) ?? RecordingHeaderCache()
        let changed = cache.keep(Set(files.map(\.key)))
        self.cache = cache
        if changed { save() }
        publish()
        followPage()
        guard rows == nil else { return }
        rows = Task { [weak self] in await self?.readRows() }
    }
    /// The rows are read to the end.
    func rowsFinished() async { await rows?.value }

    private func nextUnread() -> RecordingFile? {
        files.first { cache?.knows($0.key) != true && !unanswered.contains($0.key) }
    }
    private func readRows() async {
        defer { rows = nil }
        guard FileManager.default.isExecutableFile(atPath: tool.path) else { return }
        var shown = ContinuousClock.now, waiting = false, unsaved = 0
        while !Task.isCancelled, let file = nextUnread() {
            let answer = await RecordingProgram.read(file.url, header: true, tool: tool, limits: limits)
            if let answer, answer.status == 0 || answer.status == 1 { cache?.remember(RecordingHeader(answer), for: file.key); waiting = true; unsaved += 1 }
            else { unanswered.insert(file.key) }
            // A long list changes a few times a second, not once for each file.
            if waiting, ContinuousClock.now - shown > .milliseconds(200) { publish(); shown = .now; waiting = false }
            if unsaved >= 50 { save(); unsaved = 0 }
        }
        if waiting { publish() }
        if unsaved > 0 { save() }
    }
    private func publish() {
        let current = Dictionary(files.compactMap { file in cache?.header(file.key).map { (file.key.name, $0) } }) { first, _ in first }
        guard current != headers else { return }
        headers = current; headersChanged()
    }
    private func save() {
        guard let cacheURL, let cache else { return }
        try? cache.save(cacheURL)
    }

    // MARK: The page

    func open(_ url: URL) {
        page = Page(file: RecordingFile(url: url))
        readPage()
    }
    /// Leaving the page ends the program that reads for it.
    func close() {
        pageRead?.cancel(); pageRead = nil
        page?.map?.stop()
        if page != nil { page = nil }
        savesStatistics = false
    }
    /// Back to the list, by the player.
    func leave() { cameBack = page != nil; close() }
    /// The list takes the keyboard again, once.
    var cameBack = false
    func pageFinished() async { await pageRead?.value }

    /// The page as it was left. A file that changed is read again; one that is gone has no page.
    func reopen(_ left: Page) -> Bool {
        guard let now = files.first(where: { $0.url.path == left.file.url.path }) else { return false }
        page = now.key == left.file.key ? left : Page(file: now)
        if page?.reading == .loading { readPage() }
        return true
    }

    private func readPage() {
        pageRead?.cancel()
        guard let file = page?.file else { return }
        pageRead = Task { [weak self, tool, limits] in
            let answer = await RecordingProgram.read(file.url, header: false, tool: tool, limits: limits)
            guard !Task.isCancelled else { return }
            let reading = await Task.detached(priority: .userInitiated) { RecordingReading(answer) }.value
            guard !Task.isCancelled, let self, self.page?.file == file else { return }
            self.show(reading)
        }
    }
    func show(_ reading: RecordingReading) {
        page?.reading = reading
        page?.content = RecordingPage(reading, weapons: weapons)
    }
    /// The open recording after the list was read again: still there, renamed, changed or gone.
    private func followPage() {
        guard let page else { return }
        if let same = files.first(where: { $0.url.path == page.file.url.path }) {
            if same.key != page.file.key { self.page = Page(file: same); readPage() }
        } else if let renamed = files.first(where: { $0.key.bytes == page.file.key.bytes && $0.key.modified == page.file.key.modified }) {
            self.page?.file = renamed
            // What is being read belongs to the old name.
            if page.reading == .loading { readPage() }
        } else { close() }
    }

    // MARK: The match from above

    /// Shows the map: at the round chosen in the list, unless the moment lies in it already, and with a player when one was asked for.
    func showMap(following player: PlayerChoice? = nil) {
        guard let current = page, let facts = current.reading.facts, let content = current.content else { return }
        let map = current.map ?? RecordingMapModel(current.reading, facts: facts, content: content)
        page?.map = map
        page?.side = .map
        loadMap()
        if let player, facts.parts.indices.contains(player.part) {
            let part = facts.parts[player.part]
            map.heat = nil; map.followed = player.id
            if map.clock.time < part.start || map.clock.time >= part.end { map.clock.seek(part.start) }
        } else if let chosen = current.round, facts.parts.indices.contains(chosen.part), let round = facts.parts[chosen.part].rounds.first(where: { $0.number == chosen.number }),
                  map.clock.time < round.start || map.clock.time >= round.until {
            map.clock.seek(round.start)
        }
    }

    /// Reads what the map still lacks: after a failure, or when the page was left meanwhile.
    func loadMap() {
        #if COD2_LAUNCHER_SNAPSHOTS
        if previews { return }
        #endif
        guard let page, let map = page.map else { return }
        map.load(page.file.url, tool: tool, limits: limits, planOf: planOf)
    }

    // MARK: Moving through the page

    func choose(round: RecordingPage.Round.ID?) {
        guard page != nil else { return }
        page?.round = round; page?.kill = nil; page?.side = .kills
    }
    /// The arrow keys in the rounds list; All rounds is its first row.
    func moveRound(_ step: Int) {
        guard let content = page?.content else { return }
        let all: [RecordingPage.Round.ID?] = [nil] + content.parts.flatMap(\.rounds).map(\.id)
        let current = all.firstIndex(of: page?.round) ?? 0
        choose(round: all[min(all.count - 1, max(0, current + step))])
    }
    func moveKill(_ step: Int) {
        guard let page, let content = page.content else { return }
        let all = content.kills(in: page.round).flatMap(\.kills).map(\.id)
        guard !all.isEmpty else { return }
        guard let current = page.kill.flatMap(all.firstIndex(of:)) else { self.page?.kill = step > 0 ? all.first : all.last; return }
        self.page?.kill = all[min(all.count - 1, max(0, current + step))]
    }
    /// Where the chosen kill or round begins, for Return.
    var chosenKill: RecordingPage.Kill? { page?.content?.parts.flatMap(\.kills).first { $0.id == page?.kill } }

    #if COD2_LAUNCHER_SNAPSHOTS
    // MARK: Review harness
    func preview(headers: [String: RecordingHeader]) { self.headers = headers }
    func preview(open file: RecordingFile, reading: RecordingReading) { previews = true; page = Page(file: file); show(reading) }
    /// The harness has no files to read a map from.
    private var previews = false
    #endif
}
