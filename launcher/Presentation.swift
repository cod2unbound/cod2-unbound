import Foundation

// Formatting and feed parsing shared by the views and the unit tests (Foundation only).

enum Scenery: Int, CaseIterable, Sendable { case desert, europe, winter }

enum MapCatalog {
    private struct Entry { var name: String; var region: String; var scenery: Scenery }
    // Stock multiplayer maps by BSP name. Names follow the server browser's
    // convention; regions describe where each battle is set.
    private static let stock: [String: Entry] = [
        "toujane": Entry(name: "Toujane", region: "NORTH AFRICA", scenery: .desert),
        "matmata": Entry(name: "Matmata", region: "NORTH AFRICA", scenery: .desert),
        "decoy": Entry(name: "Decoy", region: "NORTH AFRICA", scenery: .desert),
        "carentan": Entry(name: "Carentan", region: "NORMANDY", scenery: .europe),
        "brecourt": Entry(name: "Brécourt", region: "NORMANDY", scenery: .europe),
        "dawnville": Entry(name: "Dawnville", region: "NORMANDY", scenery: .europe),
        "breakout": Entry(name: "Breakout", region: "NORMANDY", scenery: .europe),
        "farmhouse": Entry(name: "Farmhouse", region: "NORMANDY", scenery: .europe),
        "trainstation": Entry(name: "Trainstation", region: "NORMANDY", scenery: .europe),
        "burgundy": Entry(name: "Burgundy", region: "FRANCE", scenery: .europe),
        "rhine": Entry(name: "Rhine", region: "GERMANY", scenery: .europe),
        "leningrad": Entry(name: "Leningrad", region: "EASTERN FRONT", scenery: .winter),
        "railyard": Entry(name: "Railyard", region: "EASTERN FRONT", scenery: .winter),
        "harbor": Entry(name: "Harbor", region: "EASTERN FRONT", scenery: .winter),
        "downtown": Entry(name: "Downtown", region: "EASTERN FRONT", scenery: .winter),
        "stalingrad": Entry(name: "Stalingrad", region: "EASTERN FRONT", scenery: .winter),
    ]
    static var stockKeys: [String] { stock.keys.sorted() }

    /// Lowercase BSP name without the `mp_` prefix, or nil for unsafe metadata.
    static func key(_ map: String) -> String? {
        guard !map.isEmpty, map.utf8.count <= 64,
              map.utf8.allSatisfy({ (65...90).contains($0) || (97...122).contains($0) || (48...57).contains($0) || $0 == 95 }) else { return nil }
        let lower = map.lowercased()
        let key = lower.hasPrefix("mp_") ? String(lower.dropFirst(3)) : lower
        return key.isEmpty ? nil : key
    }
    static func displayName(_ map: String) -> String {
        guard let key = key(map) else { return "Unknown map" }
        if let entry = stock[key] { return entry.name }
        return key.split(separator: "_").map { $0.prefix(1).uppercased() + $0.dropFirst() }.joined(separator: " ")
    }
    static func region(_ map: String) -> String? { key(map).flatMap { stock[$0]?.region } }
    static func scenery(_ map: String) -> Scenery {
        guard let key = key(map) else { return .desert }
        if let entry = stock[key] { return entry.scenery }
        // Custom maps get a stable scene; server metadata is untrusted, so stay bounded.
        let seed = key.utf8.reduce(0) { ($0 &* 31 &+ Int($1)) & 0xffff }
        return Scenery(rawValue: seed % 3) ?? .desert
    }
}

enum GameModes {
    private static let names = ["tdm": "Team Deathmatch", "dm": "Deathmatch", "sd": "Search & Destroy",
                                "hq": "Headquarters", "ctf": "Capture the Flag"]
    static func short(_ code: String) -> String {
        let trimmed = code.trimmingCharacters(in: .whitespaces)
        return trimmed.isEmpty || trimmed == "—" ? "—" : String(trimmed.prefix(12)).uppercased()
    }
    static func long(_ code: String) -> String { names[code.lowercased()] ?? short(code) }
}

struct ServerFacts: Equatable {
    var isCoD2x: Bool
    var versionLabel: String
    var pingLevel: Int
    var occupancy: Occupancy
    var access: String
    enum Occupancy: Equatable { case empty, open, full }

    init(_ server: GameServer) {
        let version = server.version
        isCoD2x = version.hasPrefix("1.4") || server.fields["protocol"] == "120"
        let shown = version == "1.4.x" ? "1.4" : String(version.prefix(16))
        versionLabel = isCoD2x ? "CoD2x \(shown)" : "Original \(shown)"
        pingLevel = Self.pingLevel(server.ping)
        occupancy = server.playerCount == 0 ? .empty : (server.maxPlayers > 0 && server.playerCount >= server.maxPlayers ? .full : .open)
        access = server.password ? "Password" : "Open"
    }
    static func pingLevel(_ ping: Int) -> Int { ping < 40 ? 4 : ping < 60 ? 3 : ping < 80 ? 2 : 1 }
}

/// The player's frame cap (com_maxfps, 0–1000; 0 is no cap), shown as plain data.
enum FrameCap {
    /// Quick picks in Settings, with neutral captions; any other value is entered by hand.
    static let presets: [(value: Int, caption: String)] = [(125, "Low"), (250, "Default"), (333, "High"), (1000, "Engine maximum")]
    static func isPreset(_ fps: Int) -> Bool { presets.contains { $0.value == fps } }
    static func customCaption(_ fps: Int) -> String { fps == 0 ? "Unlimited" : "Custom value" }
}

enum MouseMath {
    /// Distance for a full turn: counts per 360° (360 / (yaw × sensitivity)) divided by DPI, in centimetres.
    static func centimetresPer360(dpi: Double, sensitivity: Double, yaw: Double = 0.022) -> Double? {
        guard dpi.isFinite, sensitivity.isFinite, yaw.isFinite, dpi > 0, sensitivity > 0, yaw > 0 else { return nil }
        return 360 / (yaw * sensitivity) / dpi * 2.54
    }
    static func label(_ value: Double?) -> String { value.map { String(format: "%.1f", $0) } ?? "—" }
    static func turnLabel(_ distance: Double?) -> String {
        distance.map { "\(label($0)) cm per full turn" } ?? "Distance unavailable"
    }
}

/// What was checked about a CD key: its characters fit together. Only a server says whether it may play.
enum KeyWords {
    static let fits = "Key looks right"
    static let online = "Whether it may play online is decided when you join a server."
}

enum StencilDate {
    private static let months = ["JAN", "FEB", "MAR", "APR", "MAY", "JUN", "JUL", "AUG", "SEP", "OCT", "NOV", "DEC"]
    static func day(_ date: Date, calendar: Calendar = .current) -> String {
        let parts = calendar.dateComponents([.day, .month], from: date)
        return String(format: "%02d ", parts.day ?? 1) + months[((parts.month ?? 1) - 1 + 12) % 12]
    }
    static func dayAndTime(_ date: Date, calendar: Calendar = .current) -> String {
        let parts = calendar.dateComponents([.hour, .minute], from: date)
        return day(date, calendar: calendar) + String(format: " %02d:%02d", parts.hour ?? 0, parts.minute ?? 0)
    }
}

struct Dispatch: Codable, Equatable, Sendable {
    var stamp: String
    var title: String
    var summary: String
    var link: String?
    /// When it was published, which orders What’s New. Entries an older build stored have none.
    var date: Date? = nil
    /// A release’s version ("0.3.0"); news has none.
    var version: String? = nil
    /// A place in the app that a news entry opens instead of a link (NewsFeed.places).
    var open: String? = nil
    static let bundled = [
        Dispatch(stamp: "PREVIEW", title: "CoD2 Unbound 0.7.1", summary: "Install from CDs with one drive. Add CoD2x menus and icons on Windows and Linux. The browser game fits the tab when you turn your phone.",
                 link: "https://github.com/cod2unbound/cod2-unbound/releases"),
        Dispatch(stamp: "AHEAD", title: "What’s next", summary: "We plan to test Linux on more computers and Steam Deck.",
                 link: "https://github.com/cod2unbound/cod2-unbound/blob/main/docs/ROADMAP.md"),
    ]
}

/// The project’s news file, `docs/news.json` on the main branch: short notes that are not releases, and
/// what comes next. It is fetched with the update check, so news needs no new build. Plain text only:
/// a title, a sentence, and either a github.com link or a place in the app to open.
///
///     { "items": [ { "date": "2026-11-21", "title": "…", "summary": "…", "open": "configs" } ],
///       "next":  { "title": "…", "summary": "…", "link": "https://github.com/…" } }
///
/// An item dated in the future stays hidden until that day.
enum NewsFeed {
    static let url = URL(string: "https://raw.githubusercontent.com/cod2unbound/cod2-unbound/main/docs/news.json")!
    static let mirrorURL = URL(string: "https://cod2unbound.com/update/news.json")!
    static let places = ["configs", "servers", "library", "updates"]
    struct Feed: Equatable { var items: [Dispatch] = []; var next: Dispatch? = nil }
    private struct Item: Decodable { var date: String?; var title: String?; var summary: String?; var link: String?; var open: String? }
    private struct File: Decodable { var items: [Item]?; var next: Item? }

    /// A 404 from the primary feed means there is no news. A failed check keeps the news already shown.
    static func fetch(using fetch: AppUpdate.FeedFetch = AppUpdate.fetchFeed) async -> Feed? {
        for source in [url, mirrorURL] {
            guard !Task.isCancelled else { return nil }
            var request = URLRequest(url: source)
            request.timeoutInterval = 15; request.cachePolicy = .reloadIgnoringLocalCacheData
            request.setValue("CoD2-Unbound-Launcher", forHTTPHeaderField: "User-Agent")
            guard let (data, response) = try? await fetch(request), let code = (response as? HTTPURLResponse)?.statusCode else { continue }
            if code == 200 { return try? parse(data) }
            if code == 404 && source == url { return Feed() }
        }
        return nil
    }

    static func parse(_ data: Data, now: Date = Date(), calendar: Calendar = .current) throws -> Feed {
        guard data.count <= 65_536 else { throw LauncherError(message: "The news file is too large.") }
        let file = try JSONDecoder().decode(File.self, from: data)
        var items: [Dispatch] = []
        for item in (file.items ?? []).prefix(50) {
            guard var entry = dispatch(item), let day = item.date.flatMap({ date($0, calendar: calendar) }), day <= now else { continue }
            entry.date = day; entry.stamp = StencilDate.day(day, calendar: calendar)
            items.append(entry)
        }
        items.sort { ($0.date ?? .distantPast) > ($1.date ?? .distantPast) }
        return Feed(items: Array(items.prefix(5)), next: file.next.flatMap(dispatch))
    }
    private static func dispatch(_ item: Item) -> Dispatch? {
        let title = text(item.title, limit: 80)
        guard !title.isEmpty else { return nil }
        let link = item.link.flatMap { $0.hasPrefix("https://github.com/") && $0.count <= 256 && !$0.contains(where: \.isWhitespace) ? $0 : nil }
        return Dispatch(stamp: "NEXT", title: title, summary: text(item.summary, limit: 160), link: link,
                        open: item.open.flatMap { places.contains($0) ? $0 : nil })
    }
    /// One line of plain text: control and formatting characters become spaces, runs of spaces close up.
    private static func text(_ raw: String?, limit: Int) -> String {
        let flat = String(String.UnicodeScalarView((raw ?? "").unicodeScalars.prefix(2_000).map { CharacterSet.controlCharacters.contains($0) || CharacterSet.newlines.contains($0) ? " " : $0 }))
        let line = flat.split(separator: " ", omittingEmptySubsequences: true).joined(separator: " ")
        return line.count > limit ? String(line.prefix(limit - 1)).trimmingCharacters(in: .whitespaces) + "…" : line
    }
    /// The start of a `YYYY-MM-DD` day in `calendar`; nil for anything else, including days that don’t exist.
    private static func date(_ raw: String, calendar: Calendar) -> Date? {
        let parts = raw.split(separator: "-", omittingEmptySubsequences: false)
        guard raw.count == 10, parts.count == 3, parts.allSatisfy({ $0.allSatisfy(\.isASCII) && $0.allSatisfy(\.isNumber) }),
              let year = Int(parts[0]), let month = Int(parts[1]), let day = Int(parts[2]), year >= 2026,
              let date = calendar.date(from: DateComponents(year: year, month: month, day: day)) else { return nil }
        let back = calendar.dateComponents([.year, .month, .day], from: date)
        return back.year == year && back.month == month && back.day == day ? date : nil
    }
}

/// Home’s What’s New card: releases and notes from the project’s news file, newest
/// first, with what comes next last. Both arrive with the update check; until one has answered the card
/// holds one line about this version, with no date.
enum HomeDispatches {
    static func builtIn(version: String) -> Dispatch {
        Dispatch(stamp: "NOW", title: "CoD2 Unbound \(version)",
                 summary: version == "0.7.1" ? (Dispatch.bundled.first?.summary ?? "")
                        : version == "0.7.0" ? "Play on Linux with both editions. On Mac and Windows, copy game files from disc or invite friends to a private match. Try touch controls in your browser."
                        : version == "0.6.3" ? "See a recorded match from above, with players, paths, kills and heat maps. Going back in a recording is quick at any point, and walls and posters look as in the original game."
                        : version == "0.6.2" ? "Send friends a join code instead of an address. See whether your server is in the public list, and read every player’s numbers in a recording."
                        : version == "0.6.1" ? "Report a problem without a GitHub account. The launcher says before you join when a server needs PunkBuster, and a kick on your server meets only the player you mean."
                        : version == "0.5.3" ? "Uninstall with a choice for your files, a Kick that works for every player, and fixes for Mac and Windows."
                        : version == "0.5.2" ? "Open a recording to see its rounds and kills, and watch from any of them. Host servers with your own maps and mods. Downloads resume, retry and say why they failed. On Mac, sound dropouts are fixed."
                        : version == "0.5.1" ? "Join Server, Create Server and damaged recordings no longer crash the game. On Windows, the resolution list comes from your display, keypad paging scrolls the scoreboard and r_gpuSync works as in the original."
                        : version == "0.5.0" ? "CoD2 Unbound comes to Windows 10 and 11: one signed installer, the same launcher and both editions, Original 1.3 and CoD2x."
                        : version == "0.4.9" ? "Setup finds CrossOver and Wine copies. Setup asks you to move or copy the game folder to a shorter path when its path is too long for the game. Player Setups has a backup catalogue. Updates warn hosts before install. Refresh asks previously silent servers last."
                        : version == "0.4.8" ? "Join from Connect to Address while the game is open. The Original 1.3 game window is now titled CoD2 Unbound when using Metal."
                        : version == "0.4.7" ? "Join now connects in Original 1.3, even with the game open. Approximate shaders are marked in the window title."
                        : version == "0.4.6" ? "A saved server list that was full, favorites included, comes back the next time the game starts."
                        : version == "0.4.5" ? "Launch opens the game at its own menu, servers say Join, and setup can bring in your own config."
                        : version == "0.4.4" ? "The game checks input more strictly, LAN-only servers stay off public services, and config check previews hide passwords."
                        : version == "0.4.3" ? "Updates and the news on Home keep working when GitHub can’t be reached: the launcher asks cod2unbound.com instead."
                        : version == "0.4.2" ? "The launcher asks once whether you want to send usage data. It stays off unless you say yes, and Settings › Privacy lets you change your mind."
                        : version == "0.4.1" ? "Share one of your loadouts with other players from Configs, and a round of fixes for Metal, voice chat and the launcher."
                        : version == "0.4.0" ? "The game now draws with Metal, the graphics system macOS uses today. OpenGL stays as a choice in Settings › Display."
                        : version == "0.3.7" ? "A tidier launcher: every page has the same titles, labels, buttons and switches. Nothing in the game changed."
                        : version == "0.3.6" ? "A new name and a new icon. Your settings, loadouts and game files are where you left them."
                        : version == "0.3.5" ? "Setup can download your copy of the game from Steam: scan a QR code with the Steam app, and nothing about your account is typed."
                        : version == "0.3.4" ? "A switch in Settings › Privacy sends crash reports to the project. It is off until you turn it on."
                        : version == "0.3.3" ? "The project has a new home at github.com/cod2unbound."
                        : version == "0.3.2" ? "A console you can read on 4K, 5K and 6K screens, and a launcher that shows your loadout where it showed frame rate."
                        : version == "0.3.1" ? "Friends on Windows and Linux can join a CoD2x server you host, and a log for each server start."
                        : version == "0.3.0" ? "CoD2x 1.4.6.8 beside the original 1.3, loadouts, and one-click updates."
                                             : "What changed in this version is in the release notes.",
                 link: "https://github.com/cod2unbound/cod2-unbound/releases", version: version)
    }
    /// At most `rows` lines. The running version’s line is always among them: its release as fetched,
    /// else the built-in one.
    static func list(version: String, releases: [Dispatch], news: [Dispatch] = [], next: Dispatch? = nil, rows: Int = 3) -> [Dispatch] {
        let mine = releases.first { $0.version == version || $0.title == version || $0.title.hasSuffix(" " + version) } ?? builtIn(version: version)
        let dated = (releases + news).filter { $0.date != nil && $0 != mine }
        let all = (dated + [mine]).sorted { ($0.date ?? .distantPast) > ($1.date ?? .distantPast) }
        var top = Array(all.prefix(max(1, rows - (next == nil ? 0 : 1))))
        if !top.contains(mine) { top[top.count - 1] = mine }
        return top + (next.map { [$0] } ?? [])
    }
}

enum ReleaseNotes {
    static let url = URL(string: "https://api.github.com/repos/cod2unbound/cod2-unbound/releases?per_page=10")!
    static let mirrorURL = URL(string: "https://cod2unbound.com/update/releases.json")!

    struct Feed: Equatable {
        var dispatches: [Dispatch]; var latestVersion: String?; var latestAssets: [ReleaseAsset] = []
        var latestURL: URL?
        var listedByGitHub = true
        /// What's New for the newest release (ship-settings).
        var latestNotes: [ReleaseNoteItem] = []
    }
    private struct Asset: Decodable { var name: String?; var size: Int?; var browser_download_url: String? }
    private struct Release: Decodable {
        var assets: [Asset]?
        var tag_name: String?
        var name: String?
        var body: String?
        var published_at: String?
        var html_url: String?
        var draft: Bool?
        var prerelease: Bool?
    }
    static func fetch(using fetch: AppUpdate.FeedFetch = AppUpdate.fetchFeed) async throws -> Feed {
        func read(_ url: URL, github: Bool) async throws -> Feed {
            var request = URLRequest(url: url)
            request.timeoutInterval = 15
            request.setValue("CoD2-Unbound-Launcher", forHTTPHeaderField: "User-Agent")
            if github { request.setValue("application/vnd.github+json", forHTTPHeaderField: "Accept") }
            let (data, response) = try await fetch(request)
            guard (response as? HTTPURLResponse)?.statusCode == 200 else { throw LauncherError(message: "Release service is unavailable. Try again later.") }
            var feed = try parse(data)
            feed.listedByGitHub = github
            return feed
        }
        do { return try await read(url, github: true) }
        catch {
            try Task.checkCancellation()
            return try await read(mirrorURL, github: false)
        }
    }

    /// Parses the GitHub Releases format used by both sources. Nothing is downloaded here; the
    /// latest release's files are only listed, for Install Update (AppUpdate). A release without this
    /// Mac's archive (the browser version's, or one for Windows only) is no update and no news here.
    static func parse(_ data: Data, limit: Int = 3, calendar: Calendar = .current) throws -> Feed {
        guard data.count <= 1_000_000 else { throw LauncherError(message: "The release feed is too large.") }
        let releases = try JSONDecoder().decode([Release].self, from: data).prefix(50).filter { $0.draft != true && hasArchive($0) }
        var dispatches: [Dispatch] = []
        for release in releases.prefix(limit) {
            let tag = String((release.tag_name ?? "").prefix(32))
            let title = String((release.name ?? "").trimmingCharacters(in: .whitespacesAndNewlines).prefix(80))
            var stamp = "NEW"
            let date = release.published_at.flatMap { ISO8601DateFormatter().date(from: $0) }
            if let date { stamp = StencilDate.day(date, calendar: calendar) }
            let link = releaseLink(release.html_url)
            dispatches.append(Dispatch(stamp: stamp, title: title.isEmpty ? "CoD2 Unbound \(version(tag))" : title,
                                       summary: summary(release.body ?? ""), link: link, date: date, version: tag.isEmpty ? nil : version(tag)))
        }
        let newest = releases.first { $0.prerelease != true }
        let assets = (newest?.assets ?? []).prefix(64).compactMap { asset -> ReleaseAsset? in
            guard let name = asset.name, let size = asset.size, let link = asset.browser_download_url, let url = URL(string: link) else { return nil }
            return ReleaseAsset(name: name, size: size, url: url)
        }
        return Feed(dispatches: dispatches, latestVersion: newest?.tag_name.map(version), latestAssets: assets,
                    latestURL: releaseLink(newest?.html_url).flatMap(URL.init(string:)), latestNotes: items(newest?.body ?? ""))
    }
    private static func hasArchive(_ release: Release) -> Bool {
        guard let tag = release.tag_name else { return false }
        let name = AppUpdate.archiveName(version(tag))
        return release.assets?.contains { $0.name == name } == true
    }
    static func releaseLink(_ link: String?) -> String? {
        guard let link, link.hasPrefix("https://github.com/") || link.hasPrefix("https://cod2unbound.com/") else { return nil }
        return String(link.prefix(256))
    }
    static func version(_ tag: String) -> String {
        String(tag.trimmingCharacters(in: .whitespaces).drop { $0 == "v" || $0 == "V" }.prefix(32))
    }
    static func isNewer(_ candidate: String, than current: String) -> Bool {
        guard let offered = orderedVersion(candidate), let installed = orderedVersion(current) else { return false }
        if offered.release != installed.release {
            return offered.release.lexicographicallyPrecedes(installed.release) == false
        }
        return offered.commits > installed.commits
    }
    private static func orderedVersion(_ version: String) -> (release: [Int], commits: Int)? {
        let parts = version.split(separator: "+", omittingEmptySubsequences: false)
        guard parts.count <= 2, let base = parts.first,
              base.wholeMatch(of: #/(?:0|[1-9][0-9]*)(?:\.(?:0|[1-9][0-9]*)){2}/#) != nil else { return nil }
        let release = base.split(separator: ".").compactMap { Int($0) }
        guard release.count == 3, release.allSatisfy({ $0 <= 65_535 }) else { return nil }
        if parts.count == 1 || parts[1] == "unknown" { return (release, 0) }
        guard let suffix = parts[1].wholeMatch(of: #/([1-9][0-9]*)\.g[0-9a-f]{8,40}/#),
              let commits = Int32(suffix.1) else { return nil }
        return (release, Int(commits))
    }
    /// First prose paragraph of a Markdown body, without markup, at most `length` characters.
    static func summary(_ body: String, length: Int = 160) -> String {
        let lines = body.prefix(65_536).replacingOccurrences(of: "\r\n", with: "\n").components(separatedBy: "\n")
        var paragraph: [String] = []
        for raw in lines {
            var line = raw.trimmingCharacters(in: .whitespaces)
            if line.hasPrefix("#") || line.hasPrefix("```") || line.hasPrefix("|") || line.hasPrefix(">") || line.hasPrefix("<") {
                if !paragraph.isEmpty { break } else { continue }
            }
            if line.isEmpty { if !paragraph.isEmpty { break } else { continue } }
            for marker in ["- ", "* ", "+ "] where line.hasPrefix(marker) { line.removeFirst(2) }
            paragraph.append(line)
        }
        var text = paragraph.joined(separator: " ")
        text = text.replacingOccurrences(of: #"!?\[([^\]]*)\]\([^)]*\)"#, with: "$1", options: .regularExpression)
        text = text.replacingOccurrences(of: #"[*`]+"#, with: "", options: .regularExpression)
        text = text.replacingOccurrences(of: #"\s+"#, with: " ", options: .regularExpression).trimmingCharacters(in: .whitespaces)
        guard text.count > length else { return text }
        let cut = text.prefix(length)
        if let end = cut.lastIndex(where: { $0 == "." }), cut.distance(from: cut.startIndex, to: end) > length / 2 { return String(cut[...end]) }
        let words = cut.split(separator: " ").dropLast()
        return words.joined(separator: " ") + "…"
    }
}

struct ReleaseAsset: Codable, Equatable, Sendable { var name: String; var size: Int; var url: URL }

// MARK: - ship-settings

/// Settings › General › Appearance. `system` follows macOS.
enum LauncherAppearance: String, Codable, Sendable, CaseIterable {
    case system, light, dark
    var title: String {
        switch self { case .system: "Match System"; case .light: "Light"; case .dark: "Dark" }
    }
}

/// Keys of the “Don’t ask again” choices kept in `GameSettings.dismissedWarnings`. A unit that adds a
/// prompt adds its key here; Settings › Advanced › Reset Warnings brings every one back.
enum DismissibleWarning {
    /// Servers: launching on a server that runs the other game version (ship-servers).
    static let switchVersion = "switch-version"
}

/// Settings wording that the unit tests check: times, sizes, shapes, the masked CD key.
enum SettingsText {
    /// “today at 14:02”, “yesterday at 21:30”, “on 8 Nov at 21:30”, in the Mac's own time format.
    static func when(_ date: Date, now: Date = Date(), calendar: Calendar = .current, locale: Locale = .current) -> String {
        let time = DateFormatter()
        time.locale = locale; time.calendar = calendar; time.timeZone = calendar.timeZone
        time.dateStyle = .none; time.timeStyle = .short
        let clock = time.string(from: date)
        if calendar.isDate(date, inSameDayAs: now) { return "today at \(clock)" }
        if let yesterday = calendar.date(byAdding: .day, value: -1, to: now), calendar.isDate(date, inSameDayAs: yesterday) { return "yesterday at \(clock)" }
        let day = DateFormatter()
        day.locale = locale; day.calendar = calendar; day.timeZone = calendar.timeZone
        day.setLocalizedDateFormatFromTemplate(calendar.isDate(date, equalTo: now, toGranularity: .year) ? "dMMM" : "dMMMyyyy")
        return "on \(day.string(from: date)) at \(clock)"
    }
    /// A file size with its unit, as Finder shows it (“48 MB”).
    static func bytes(_ count: Int64) -> String {
        ByteCountFormatter.string(fromByteCount: max(0, count), countStyle: .file)
    }
    /// “2560 × 1440” from the game's `2560x1440`.
    static func resolution(_ value: String) -> String { value.replacingOccurrences(of: "x", with: " × ") }
    static func size(_ value: String) -> (width: Int, height: Int)? {
        let parts = value.split(separator: "x").compactMap { Int($0) }
        return parts.count == 2 && parts[0] > 0 && parts[1] > 0 ? (parts[0], parts[1]) : nil
    }
    /// The shape of a picture in the words people use: 16:9, 16:10, 4:3, 21:9, or “1.55:1” when it's none of them.
    static func aspect(width: Int, height: Int) -> String {
        guard width > 0, height > 0 else { return "" }
        let ratio = Double(width) / Double(height)
        let known: [(String, Double)] = [("16:9", 16.0 / 9), ("16:10", 1.6), ("4:3", 4.0 / 3), ("5:4", 1.25), ("3:2", 1.5), ("21:9", 64.0 / 27), ("32:9", 32.0 / 9)]
        if let match = known.first(where: { abs($0.1 - ratio) / $0.1 < 0.012 }) { return match.0 }
        return String(format: "%.2f:1", ratio)
    }
    /// The CD key as Settings shows it: only its last four characters.
    static func maskedKey(lastFour: String) -> String { "•••• •••• •••• •••• " + lastFour.uppercased() }
}

/// One line of What's New, from a release's notes: its group as a tag (New, Changed, Fixed, or the group's own name; empty
/// without one), the first sentence, the rest.
struct ReleaseNoteItem: Codable, Equatable, Sendable {
    var tag: String
    var title: String
    var detail: String
}

extension ReleaseNotes {
    /// The headings that say what kind of change follows, as the badge shows it.
    private static let kinds = ["added": "New", "changed": "Changed", "fixed": "Fixed", "new": "New", "improved": "Changed"]
    /// Where a release's points for players end.
    private static let otherParts: Set<String> = ["known limitations", "technical", "for hosts", "for releases", "for contributors", "know before you install"]
    /// Whether `tag` is a kind of change (New, Changed, Fixed) and not the name of a group (“Custom maps and mods”).
    static func isKind(_ tag: String) -> Bool { kinds.values.contains(tag) }
    /// The group with what only the other system gets. The Windows launcher leaves out “On Mac”.
    static let otherSystem = "On Windows"

    /// The points of a release's notes that are for players, each with its group as a tag, its first sentence as
    /// the title and the rest shortened to `length`. They are the bullets under “For players”; its groups are the
    /// headings and the bold lines below it, and “New”, “Added”, “Changed”, “Improved” and “Fixed” become New,
    /// Changed and Fixed. Notes without that part give the bullets under those five headings, and notes with
    /// neither give everything before “Known limitations” and “Technical”. At most `limit` points, shared among
    /// the groups so that a long one doesn't hide the others. Pictures and HTML are skipped.
    /// The group named exactly `other` is left out, unless there is nothing else.
    static func items(_ body: String, limit: Int = 12, length: Int = 180, leavingOut other: String? = otherSystem) -> [ReleaseNoteItem] {
        let lines = body.prefix(200_000).replacingOccurrences(of: "\r\n", with: "\n").components(separatedBy: "\n")
            .map { (raw: $0, text: $0.trimmingCharacters(in: .whitespaces)) }
        let headings = lines.map { heading($0.text) }
        let forPlayers = headings.contains { $0?.key == "for players" }
        let byKind = !forPlayers && headings.contains { $0.map { $0.level >= 3 && !$0.bold && kinds[$0.key] != nil } == true }
        var groups: [[ReleaseNoteItem]] = [[]]
        /// The group the next bullets belong to; nil outside the points for players. Empty: they have no group.
        var tag: String? = forPlayers || byKind ? nil : ""
        var level = 0
        var bullet: [String] = []
        func flush() {
            defer { bullet = [] }
            guard let tag, !bullet.isEmpty else { return }
            let text = plain(bullet.joined(separator: " "))
            guard !text.isEmpty else { return }
            let end = text.range(of: #"[.:!?](\s|$)"#, options: .regularExpression)
            let title = end.map { String(text[..<$0.lowerBound]) } ?? text
            let detail = end.map { String(text[$0.upperBound...]).trimmingCharacters(in: .whitespaces) } ?? ""
            groups[groups.count - 1].append(ReleaseNoteItem(tag: tag, title: cut(title, to: 160), detail: shorten(detail, to: length)))
        }
        for (line, heading) in zip(lines, headings) {
            if let heading {
                flush()
                let kind = kinds[heading.key]
                if otherParts.contains(heading.key) { tag = nil }
                else if forPlayers {
                    if heading.key == "for players" { tag = ""; level = heading.level }
                    else if tag != nil { tag = kind ?? (!heading.bold && heading.level <= level ? nil : heading.name) }
                } else if byKind {
                    if !heading.bold { tag = heading.level >= 3 ? kind : nil }
                } else if tag != nil { tag = heading.level >= 3 ? heading.name : "" }
                groups.append([])
            } else if line.raw.hasPrefix("- ") || line.raw.hasPrefix("* ") { flush(); bullet = [String(line.text.dropFirst(2))] }
            else if line.text.isEmpty || line.text.hasPrefix("<") || line.text.hasPrefix("![") { flush() }
            else if !bullet.isEmpty { bullet.append(line.text) }
        }
        flush()
        let kept = groups.filter { $0.first.map { $0.tag != other } ?? false }
        if !kept.isEmpty { groups = kept }
        var shown = groups.map { _ in 0 }, left = min(limit, groups.reduce(0) { $0 + $1.count })
        while left > 0 {
            for index in groups.indices where left > 0 && shown[index] < groups[index].count { shown[index] += 1; left -= 1 }
        }
        return zip(groups, shown).flatMap { $0.prefix($1) }
    }
    /// A Markdown heading, or a line that is bold from end to end, which counts as the lowest level.
    private static func heading(_ line: String) -> (name: String, key: String, level: Int, bold: Bool)? {
        let marks = line.prefix { $0 == "#" }.count
        let bold = marks == 0 && line.count > 4 && line.hasPrefix("**") && line.hasSuffix("**") && !line.dropFirst(2).dropLast(2).contains("**")
        guard marks > 0 || bold else { return nil }
        let name = String(plain(String(line.dropFirst(marks))).prefix(60))
        return (name, name.lowercased(), bold ? 7 : marks, bold)
    }
    private static func plain(_ text: String) -> String {
        text.replacingOccurrences(of: #"!?\[([^\]]*)\]\([^)]*\)"#, with: "$1", options: .regularExpression)
            .replacingOccurrences(of: #"[*`]+"#, with: "", options: .regularExpression)
            .replacingOccurrences(of: #"\s+"#, with: " ", options: .regularExpression).trimmingCharacters(in: .whitespaces)
    }
    /// Whole sentences where more than half the room holds them, else whole words.
    private static func shorten(_ text: String, to length: Int) -> String {
        guard text.count > length else { return text }
        let start = text.prefix(length)
        if let stop = start.lastIndex(of: "."), start.distance(from: start.startIndex, to: stop) > length / 2 { return String(start[...stop]) }
        return cut(text, to: length)
    }
    private static func cut(_ text: String, to length: Int) -> String {
        guard text.count > length else { return text }
        let words = text.prefix(length).split(separator: " ")
        return words.count < 2 ? String(text.prefix(length)) : words.dropLast().joined(separator: " ") + "…"
    }
}

/// What Report a Problem and Copy Version Info show: the same lines, never the CD key or the player's name.
struct ReportDetails: Equatable, Sendable {
    var version: String
    var build: String
    var engines: [String]
    var macOS: String
    var model: String
    var shaders: String
    var display: String
    var lines: [String] {
        ["CoD2 Unbound \(version)" + (build.isEmpty || build == version ? "" : " (\(build))"),
         engines.joined(separator: " · "), "macOS \(macOS) · \(model)", "Shaders: \(shaders) · Display: \(display)"]
    }
    var text: String { lines.joined(separator: "\n") }
    /// A new issue on the project's bug form, its fields filled from these lines (GitHub's issue-form
    /// query parameters, by field id). The person decides whether to post the issue.
    func issueURL(repository: String = "cod2unbound/cod2-unbound") -> URL? {
        var parts = URLComponents(string: "https://github.com/\(repository)/issues/new")
        parts?.queryItems = [
            URLQueryItem(name: "template", value: "bug_report.yml"),
            URLQueryItem(name: "version", value: lines[0].replacingOccurrences(of: "CoD2 Unbound ", with: "")),
            URLQueryItem(name: "macos", value: macOS),
            URLQueryItem(name: "model", value: model),
            URLQueryItem(name: "steps", value: "Game versions: \(lines[1])\nShaders: \(shaders)\nDisplay: \(display)\n\n1. "),
        ]
        return parts?.url
    }
}

/// Settings › Privacy › What CoD2 Unbound contacts. Each line was checked against the code that does it
/// (Network.swift, ModelSettings.swift, Core.swift's AppUpdate and CoD2xFiles, ConfigImport, the engine's
/// cod2x_features.c update check); README.md's “What the app sends” says the same.
enum PrivacyContacts {
    static let noticeTitle = "Read the full privacy notice"
    static let noticeURL = URL(string: "https://cod2unbound.com/privacy")!
    static let cdKeyNote = "Stored only on this Mac. For online key checks, the game can send your CD key, its hash and your anonymous-play setting to Activision. A server you join gets the hash."
    static let lines: [(who: String, when: String)] = [
        ("Master servers", "The launcher asks Activision’s and the CoD2x project’s for server addresses when the list refreshes. In the game’s own browser, Original 1.3 asks Activision’s and CoD2x asks both."),
        ("Activision’s key server", "When the game checks your key for online play, as the original game does: your CD key, a hash of it and your anonymous-play setting."),
        ("Game servers", "The launcher asks servers in the list for their status when it refreshes, and checks an address you enter. A server you join gets your player name, a hash of your CD key, game settings and a server password if used. CoD2x also sends its IDs for this Mac. The server gets what you do in the match, including any text or voice chat you send."),
        ("Addresses a server names", "A server can name a web address for the game to download maps and mods from, and with CoD2x, one to upload the match recording to."),
        ("The CoD2x project", "With CoD2x, its update check each time the game’s menu opens: your CoD2x version, a hash of your CD key, CoD2x’s IDs for this Mac, worked out from its hardware, and a short description of macOS: its version and build, the country from the language setting if available, and whether it runs in a virtual machine or as administrator. This is how CoD2x’s update check works; CoD2x servers use the same IDs when you join. zPAM files a server needs come from its site."),
        ("GitHub", "When you check for or install updates, which also fetches the news on Home; when Configs loads player setups; when you download the Steam download tool, CoD2x’s menus and icons, or zPAM for a server you host. In Report a Problem, Look on GitHub asks for open issues with a few of your words, and Open GitHub opens a form in your browser with what you wrote and the details you left ticked."),
        ("Steam", "Only if you choose to download the game from Steam in setup. The download tool contacts Steam to sign in with the QR code you approve on your phone and to download the game. The launcher never sees your Steam name or password. The tool’s saved sign-in is deleted when the download ends, stops or is cancelled."),
        ("Servers you host", "Only while one runs. Set to The Internet, it lists itself on the master servers, with its settings and the names, scores and pings of the players on it. While its page is open, the launcher asks the CoD2x list which internet address this Mac has, and looks for the server in the public list, again every three minutes. For a server on your network only, neither is asked. When a player joins an internet server you host, it asks Activision’s key server to check their key, sending the player’s network address, the mod it runs, a one-time number for the check, whether anonymous checks are allowed, and the player’s key hash if it has one. A CoD2x server, even one for your network only, asks the CoD2x project about new versions, with its CoD2x version, platform and installed zPAM version if present."),
        ("Crash reports", "Only with the CoD2 Unbound crash reports switch above on. The launcher remembers reports the service accepted."),
        ("CoD2x crash reports", "Only with the CoD2x crash reports switch above on when you start CoD2x. It sends what failed, the CoD2x version, system details and recent CoD2x log text. A fatal error can include a stack trace. A crash or freeze in CoD2x’s own code also includes its time, server and process details, the game’s command line and folder paths, loaded modules, and the affected thread’s stack, registers and samples of its memory. These crash and freeze reports go out on a later start, including any still waiting from earlier runs."),
        ("Config links", "Only a link you paste into Configs to import from it."),
        ("cod2unbound.com, for reports", "When you open Report a Problem, to learn whether it takes reports, and when you send one: what you wrote and the details you left ticked, with keys, passwords and addresses blanked. It posts them as a public issue on GitHub. It counts reports under a scrambled code for your connection, by the hour and by the day, and doesn’t keep your network address. It also keeps a checksum of the text, so that the same report isn’t posted twice. Both go a day after the last report."),
        ("cod2unbound.com", "As a fallback for updates, the news on Home and the Player Setups catalogue. When you choose Share Setup: the cleaned config, the name you type, the game and app versions, and how many lines were left out and why. The setup is posted publicly on GitHub. Stop Sharing sends the request number and its private token."),
    ]
}

/// The page where a player can leave a tip. While `address` is empty the launcher shows nothing about tips anywhere.
/// The three launchers have the same address and words (tools/tests/test_tip_page.py).
enum TipPage {
    static let address = ""
    static let link = page(address)
    static let title = "Support CoD2 Unbound"
    static let body = "If you like CoD2 Unbound, you can leave a tip."
    static let opens = "Opens Ko-fi in your browser."
    static let action = "Leave a Tip"
    static let contact = (who: "Ko-fi", when: "Only when you click to leave a tip, in Settings › About or What’s New. Your browser opens our tip page there. The launcher itself sends nothing.")
    /// The address if it is one of Ko-fi's pages, nil for anything else.
    static func page(_ address: String) -> URL? {
        let start = "https://ko-fi.com/"
        guard address.hasPrefix(start) else { return nil }
        let name = address.dropFirst(start.count)
        guard !name.isEmpty, name.utf8.allSatisfy({ (48...57).contains($0) || (65...90).contains($0) || (97...122).contains($0) || $0 == 95 }) else { return nil }
        return URL(string: address)
    }
    /// `body` with its words "leave a tip" as the link, for the line under What's New.
    static func line(_ link: URL) -> AttributedString {
        var text = AttributedString(body)
        if let words = text.range(of: "leave a tip") { text[words].link = link }
        return text
    }
}

struct MediaFacts: Equatable {
    var modifiedAt: Date?
    var map: String?
    var stamp: String
    var size: String
    init(name: String, date: Date?, bytes: Int?, calendar: Calendar = .current) {
        modifiedAt = date
        map = Self.mapHint(name)
        stamp = date.map { StencilDate.dayAndTime($0, calendar: calendar) } ?? ""
        size = bytes.map(Self.sizeLabel) ?? ""
    }
    /// Recognizes a stock map name in a file name such as `toujane_tdm_1004_2114.dm_1`.
    static func mapHint(_ name: String) -> String? {
        let tokens = name.lowercased().split { !$0.isLetter }.map(String.init)
        return tokens.first { MapCatalog.stockKeys.contains($0) }
    }
    static func sizeLabel(_ bytes: Int) -> String {
        let value = Double(max(bytes, 0))
        if value < 1_000 { return "\(Int(value)) B" }
        if value < 1_000_000 { return String(format: "%.0f KB", value / 1_000) }
        if value < 1_000_000_000 { return String(format: "%.1f MB", value / 1_000_000) }
        return String(format: "%.1f GB", value / 1_000_000_000)
    }
}

enum KeyFormat {
    /// Up to 20 key characters, uppercased, in groups of four for display.
    static func groups(_ input: String) -> [String] {
        let characters = Array(input.uppercased().filter { $0.isASCII && ($0.isLetter || $0.isNumber) }.prefix(20))
        return stride(from: 0, to: characters.count, by: 4).map { String(characters[$0..<min($0 + 4, characters.count)]) }
    }
    static func display(_ input: String) -> String { groups(input).joined(separator: " ") }
    /// The four stamped lines of the setup dog tag.
    static func tag(_ input: String) -> [String] {
        let g = groups(input)
        func group(_ index: Int) -> String { index < g.count ? g[index].padding(toLength: 4, withPad: "·", startingAt: 0) : "····" }
        return ["\(group(0)) \(group(1))", "\(group(2)) \(group(3))", group(4), "COD2 · 1.3"]
    }
}

enum PlayerProfile {
    /// Shown when the engine has not saved a name yet; the launcher never invents one.
    static let unnamed = "Player"
    /// The engine's active profile from `main/players/active.txt` (its first token), if it is a safe folder name.
    static func activeProfile(_ text: String) -> String? {
        let trimmed = text.prefix(256).trimmingCharacters(in: .whitespacesAndNewlines)
        let token: Substring
        if trimmed.hasPrefix("\"") { token = trimmed.dropFirst().prefix { $0 != "\"" } }
        else { token = trimmed.prefix { !$0.isWhitespace } }
        guard !token.isEmpty, token.count <= 64, token != ".", token != "..",
              !token.contains(where: { "/\\:".contains($0) || $0.isNewline || ($0.asciiValue ?? 32) < 32 }) else { return nil }
        return String(token)
    }
    /// The `name` dvar from the engine's own config. Read-only: the launcher never rewrites config_mp.cfg.
    static func name(config: String) -> String? {
        for line in config.prefix(262_144).components(separatedBy: .newlines).reversed() {
            let trimmed = line.trimmingCharacters(in: .whitespaces)
            guard trimmed.lowercased().hasPrefix("seta name ") || trimmed.lowercased().hasPrefix("set name ") else { continue }
            var value = trimmed.drop { $0 != " " }.dropFirst().drop { $0 != " " }.trimmingCharacters(in: .whitespaces)
            if value.hasPrefix("\""), value.hasSuffix("\""), value.count >= 2 { value = String(value.dropFirst().dropLast()) }
            let bounded = String(value.prefix(64))
            return QuakeColors.plain(bounded).trimmingCharacters(in: .whitespaces).isEmpty ? nil : bounded
        }
        return nil
    }
}

/// Scrims that keep hero text at 4.5:1 over the player's own loading screens.
enum ScrimMath {
    static func linear(_ channel: UInt8) -> Double {
        let c = Double(channel) / 255
        return c <= 0.04045 ? c / 12.92 : pow((c + 0.055) / 1.055, 2.4)
    }
    static func luminance(_ r: UInt8, _ g: UInt8, _ b: UInt8) -> Double { 0.2126 * linear(r) + 0.7152 * linear(g) + 0.0722 * linear(b) }
    static func contrast(_ a: Double, _ b: Double) -> Double { (max(a, b) + 0.05) / (min(a, b) + 0.05) }
    static func encode(_ linear: Double) -> Double { linear <= 0.0031308 ? 12.92 * linear : 1.055 * pow(linear, 1 / 2.4) - 0.055 }
    static func decode(_ encoded: Double) -> Double { encoded <= 0.04045 ? encoded / 12.92 : pow((encoded + 0.055) / 1.055, 2.4) }
    /// Low and high percentile luminance (2nd and 98th by default) of straight RGBA pixels inside a normalized region.
    static func percentiles(rgba: Data, width: Int, height: Int, region: (x: Double, y: Double, width: Double, height: Double),
                            lower: Double = 0.02, upper: Double = 0.98) -> (low: Double, high: Double)? {
        guard width > 0, height > 0, rgba.count == width * height * 4 else { return nil }
        let x0 = max(0, Int(Double(width) * region.x)), x1 = min(width, Int(Double(width) * (region.x + region.width)))
        let y0 = max(0, Int(Double(height) * region.y)), y1 = min(height, Int(Double(height) * (region.y + region.height)))
        guard x1 > x0, y1 > y0 else { return nil }
        let step = max(1, Int(sqrt(Double((x1 - x0) * (y1 - y0)) / 4096)))
        var values: [Double] = []
        rgba.withUnsafeBytes { raw in
            let p = raw.bindMemory(to: UInt8.self)
            for y in stride(from: y0, to: y1, by: step) {
                for x in stride(from: x0, to: x1, by: step) {
                    let o = (y * width + x) * 4
                    values.append(luminance(p[o], p[o + 1], p[o + 2]))
                }
            }
        }
        values.sort()
        let index = { (fraction: Double) in min(values.count - 1, max(0, Int(Double(values.count) * fraction))) }
        return (values[index(lower)], values[index(upper)])
    }
    // SwiftUI composites in gamma-encoded sRGB, so these blend there and judge the result in
    // linear light. A slight overshoot covers the gap between a grey estimate and real colour.
    /// Opacity of a black scrim so the brightest likely pixel stays behind light text at `target`.
    static func darkScrim(high: Double, text: Double, target: Double = 4.5) -> Double {
        let allowed = (text + 0.05) / (target * 1.04) - 0.05
        guard high > allowed else { return 0.35 }
        guard allowed > 0 else { return 0.92 }
        return min(0.92, max(0.35, 1 - encode(allowed) / encode(high)))
    }
    /// Opacity of a paper wash so the darkest likely pixel stays behind dark text at `target`.
    static func lightWash(low: Double, text: Double, paper: Double, target: Double = 4.5) -> Double {
        let needed = (text + 0.05) * target * 1.04 - 0.05
        guard low < needed else { return 0.3 }
        guard paper > needed else { return 0.95 }
        return min(0.95, max(0.3, (encode(needed) - encode(low)) / (encode(paper) - encode(low))))
    }
}
