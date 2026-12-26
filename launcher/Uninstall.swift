import Foundation
import Security

/// What Settings › Advanced › Uninstall… removes and how. Every place is one this app makes, written
/// down here; nothing is found by searching. Files move to the Trash, the app itself last, so a
/// removal that stops halfway can be repeated.
struct UninstallChoice: Equatable, Sendable {
    /// Move the player's files too; keeping them is what the sheet opens with.
    var files = false
    /// Remove the CD key too, whatever happens to the files.
    var cdKey = false
}

struct UninstallPlaces: Sendable {
    /// The account's home folder.
    var user: URL
    var app: URL
    var bundleID: String
    /// The Call of Duty 2 game folder in use; it is never touched, wherever it lies.
    var gameFolder = ""

    static let supportFolder = "Library/Application Support/CoD2 Unbound"
    static let olderFolders = ["CoD2 Silicon", "CoD2x Native"].map { "Library/Application Support/" + $0 }
    static let keyFile = ".cod2/preferences"
    static let olderID = "io.github.stixzoor.cod2silicon"

    struct Item: Equatable, Sendable {
        enum Kind: Sendable { case folder, file }
        /// From the home folder, never empty.
        var path: String
        var kind: Kind
        var isKey = false
    }
    var support: URL { user.appendingPathComponent(Self.supportFolder) }
    var key: URL { user.appendingPathComponent(Self.keyFile) }

    var files: [Item] { [.init(path: Self.supportFolder, kind: .folder)] }
    /// The app was CoD2 Silicon, and before that CoD2x Native.
    var older: [Item] {
        Self.olderFolders.map { .init(path: $0, kind: .folder) }
            + Self.systemItems(Self.olderID) + [Self.preferences(Self.olderID)]
    }
    var keyItems: [Item] { [.init(path: Self.keyFile, kind: .file, isKey: true)] }
    var caches: [Item] {
        [.init(path: "Library/Caches/cod2-d3d9metal", kind: .folder)]
            + domains.flatMap(Self.systemItems)
    }
    /// The launcher's preferences and the game's, which macOS keeps by identifier.
    var domains: [String] { Self.validID(bundleID) ? [bundleID, bundleID + ".game"] : [] }
    var passwordService: String? { Self.validID(bundleID) ? bundleID + ".server-password" : nil }
    static let olderPasswordService = olderID + ".server-password"

    static func preferences(_ id: String) -> Item { .init(path: "Library/Preferences/\(id).plist", kind: .file) }
    /// What macOS makes for an app by its identifier.
    private static func systemItems(_ id: String) -> [Item] {
        [.init(path: "Library/Caches/\(id)", kind: .folder), .init(path: "Library/HTTPStorages/\(id)", kind: .folder),
         .init(path: "Library/HTTPStorages/\(id).binarycookies", kind: .file),
         .init(path: "Library/Saved Application State/\(id).savedState", kind: .folder)]
    }
    /// An identifier becomes part of a path, so it holds nothing but letters, digits, dots and hyphens.
    static func validID(_ id: String) -> Bool {
        let parts = id.split(separator: ".", omittingEmptySubsequences: false)
        return parts.count >= 3 && parts.allSatisfy { part in
            !part.isEmpty && part.utf8.allSatisfy { (48...57).contains($0) || (65...90).contains($0) || (97...122).contains($0) || $0 == 45 }
        }
    }
}

struct UninstallFailure: Error, Equatable, Identifiable, Sendable {
    enum Reason: Equatable, Sendable { case linkedFolder, linkedFile, refused, gameFolder, keychain }
    var path: String
    var reason: Reason
    var isKey = false
    var id: String { path }
}

/// Where a file really is, one step at a time, following nothing.
enum UninstallPath {
    enum Found: Equatable { case missing, ready(URL), linked, other }

    /// `item` below `user`, when every folder on the way and the item itself are what they should be.
    static func find(_ item: UninstallPlaces.Item, in user: URL) -> Found {
        guard let home = real(user.path), home != "/" else { return .other }
        let parts = item.path.split(separator: "/", omittingEmptySubsequences: false).map(String.init)
        guard !parts.isEmpty, parts.allSatisfy({ !$0.isEmpty && $0 != "." && $0 != ".." }) else { return .other }
        var path = home
        for (index, part) in parts.enumerated() {
            path += "/" + part
            var info = stat()
            guard lstat(path, &info) == 0 else { return errno == ENOENT ? .missing : .other }
            let type = info.st_mode & S_IFMT
            let last = index == parts.count - 1
            // A link on the way to nothing of ours is no concern; `stat` only looks whether something is there.
            if type == S_IFLNK { return last || stat(home + "/" + item.path, &info) == 0 ? .linked : .missing }
            guard type == (last && item.kind == .file ? S_IFREG : S_IFDIR) else { return .other }
        }
        // No links on the way, so this only settles the spelling (the disk ignores upper and lower case).
        return .ready(URL(fileURLWithPath: real(path) ?? path))
    }
    static func real(_ path: String) -> String? {
        guard path.hasPrefix("/"), let found = realpath(path, nil) else { return nil }
        defer { free(found) }
        return String(cString: found)
    }
    static func holds(_ folder: String, _ path: String) -> Bool { path == folder || path.hasPrefix(folder + "/") }
    /// `folder` whole, or in pieces around what is `kept` inside it. A folder that is kept gives nothing.
    static func pieces(_ folder: URL, around kept: [String]) throws -> [URL] {
        if kept.contains(folder.path) { return [] }
        guard kept.contains(where: { holds(folder.path, $0) }) else { return [folder] }
        return try FileManager.default.contentsOfDirectory(atPath: folder.path).sorted().flatMap {
            try pieces(folder.appendingPathComponent($0), around: kept)
        }
    }
    /// Tells a folder that was moved from one made again in its place.
    static func inode(_ url: URL) -> UInt64? {
        var info = stat()
        return lstat(url.path, &info) == 0 ? UInt64(info.st_ino) : nil
    }
}

/// The folders an uninstall moves. The game isn't accepted in one of them.
enum OwnFolder {
    private static let why = "is inside CoD2 Unbound’s own folder, and uninstalling could take the game along."
    private static let elsewhere = "Move or copy the Call of Duty 2 folder somewhere else, such as a Games folder in your home folder."
    static let summary = "Inside CoD2 Unbound’s own folder"
    /// Under a row that shows the refused folder.
    static let message = "This folder \(why) \(elsewhere)"
    /// Beside the folder that stays in use.
    static func message(chosen path: String) -> String { "The folder you chose, \(PathDisplay.short(path)), \(why) \(elsewhere)" }
    static func downloadMessage(chosen path: String) -> String {
        "The folder you chose, \(PathDisplay.short(path)), \(why) Choose another one, such as a Games folder in your home folder."
    }

    /// True when `path` leads to one of `folders` or into it, by a link or in another spelling too. Nothing has to be there yet.
    static func holds(_ path: String, _ folders: [URL]) -> Bool {
        let places = [path, UninstallPath.real(path) ?? UninstallGame.nearest(path)].compactMap { $0 }.map(UninstallGame.plain)
        return folders.contains { folder in
            [folder.path, UninstallPath.real(folder.path)].compactMap { $0 }.map(UninstallGame.plain)
                .contains { own in places.contains { UninstallPath.holds(own, $0) } }
        }
    }
}

/// The Call of Duty 2 game folder, when it lies in a folder that is about to move.
enum UninstallGame {
    /// Where the launcher remembers it.
    static let marker = "data-path.txt"
    private enum Remembered { case never, at(String), unreadable }

    /// What stays when `folder` moves: nothing in most cases, else the game folder and the file that remembers it, so
    /// that the next removal knows about it too. Nil when the game can't be told apart from the player's files: the
    /// file can't be read, or the folder it names can't be followed and may be in here.
    static func kept(in folder: URL, gameFolder: String) -> [String]? {
        var paths = gameFolder.isEmpty ? [] : [gameFolder]
        switch remembered(folder) {
        case .never: break
        case .at(let path): paths.append(path)
        case .unreadable: return nil
        }
        var kept: [String] = []
        for path in paths {
            guard path.hasPrefix("/") else { return nil }
            if let real = UninstallPath.real(path) {
                if real == folder.path { return nil }
                if UninstallPath.holds(folder.path, real) { kept.append(real) }
            } else {
                guard errno == ENOENT || errno == ENOTDIR, let place = nearest(path) else { return nil }
                // The disk ignores upper and lower case, and there is nothing here to give the right spelling.
                if [place, path].contains(where: { UninstallPath.holds(plain(folder.path), plain($0)) }) { return nil }
            }
        }
        if !kept.isEmpty { kept.append(folder.appendingPathComponent(marker).path) }
        // Another copy of the game may lie in here that no setting names any more.
        guard let others = copies(in: folder), !others.contains(folder.path) else { return nil }
        return kept + others.filter { !kept.contains($0) }
    }
    /// Every folder in `folder` whose main folder holds one of the game's own archives. Links are not followed.
    /// Nil when a part of it can't be read, and a game may lie there.
    static func copies(in folder: URL) -> [String]? {
        var readable = true
        guard let walker = FileManager.default.enumerator(at: folder, includingPropertiesForKeys: [.isRegularFileKey], errorHandler: { _, error in
            if (error as? CocoaError)?.code != .fileReadNoSuchFile { readable = false }
            return true
        }) else { return nil }
        var found: Set<String> = []
        for case let url as URL in walker where archives.contains(url.lastPathComponent.lowercased()) {
            let main = url.deletingLastPathComponent()
            guard main.lastPathComponent.lowercased() == "main", (try? url.resourceValues(forKeys: [.isRegularFileKey]))?.isRegularFile == true else { continue }
            let game = main.deletingLastPathComponent().path
            found.insert(UninstallPath.real(game) ?? game)
        }
        return readable ? found.sorted() : nil
    }
    private static let archives = Set((0..<16).map { String(format: "iw_%02d.iwd", $0) })
    static func plain(_ path: String) -> String { path.precomposedStringWithCanonicalMapping.lowercased() }
    /// Only a missing file means that no folder was ever chosen.
    private static func remembered(_ folder: URL) -> Remembered {
        let fd = open(folder.appendingPathComponent(marker).path, O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK)
        guard fd >= 0 else { return errno == ENOENT ? .never : .unreadable }
        let file = FileHandle(fileDescriptor: fd, closeOnDealloc: true)
        var info = stat()
        guard fstat(fd, &info) == 0, info.st_mode & S_IFMT == S_IFREG, info.st_size <= 32_768,
              let data = try? file.readToEnd(), let text = String(data: data, encoding: .utf8) else { return .unreadable }
        let path = text.trimmingCharacters(in: .whitespacesAndNewlines)
        guard path.hasPrefix("/"), !path.unicodeScalars.contains(where: CharacterSet.controlCharacters.contains) else { return .unreadable }
        return .at(path)
    }
    /// Where a path that isn't there would be: its last part that exists, followed, and the rest as written.
    static func nearest(_ path: String) -> String? {
        var parts = path.split(separator: "/").map(String.init), rest: [String] = []
        while let last = parts.popLast() {
            guard last != "..", last != "." else { return nil }
            rest.insert(last, at: 0)
            if let real = UninstallPath.real("/" + parts.joined(separator: "/")) { return (real == "/" ? "" : real) + "/" + rest.joined(separator: "/") }
            guard errno == ENOENT || errno == ENOTDIR else { return nil }
        }
        return nil
    }
}

/// The parts of a removal that reach outside the places above. A check run passes its own, so nothing
/// it does lands in the account's Trash or keychain, and no helper stays behind.
struct UninstallActions: Sendable {
    var trash: @Sendable (URL) throws -> Void = { try FileManager.default.trashItem(at: $0, resultingItemURL: nil) }
    /// How many passwords a keychain service holds, and deleting them; no password is ever read.
    var passwordCount: @Sendable (String) -> Int = UninstallKeychain.count
    var deletePasswords: @Sendable (String) -> Bool = UninstallKeychain.delete
    /// Starts the helper that clears up after the app has quit.
    var cleanUp: @Sendable ([String]) throws -> Void = UninstallCleanup.start
}

enum UninstallKeychain {
    private static func query(_ service: String) -> [String: Any] {
        [kSecClass as String: kSecClassGenericPassword, kSecAttrService as String: service]
    }
    static func count(_ service: String) -> Int {
        var request = query(service)
        request[kSecMatchLimit as String] = kSecMatchLimitAll
        request[kSecReturnAttributes as String] = true
        var found: CFTypeRef?
        guard SecItemCopyMatching(request as CFDictionary, &found) == errSecSuccess else { return 0 }
        return (found as? [Any])?.count ?? 0
    }
    static func delete(_ service: String) -> Bool {
        for _ in 0..<10_000 {
            let status = SecItemDelete(query(service) as CFDictionary)
            if status == errSecItemNotFound { return true }
            if status != errSecSuccess { return false }
        }
        return false
    }
}

/// What the sheet says about size. The lines of the files add up to what is in the folder.
struct UninstallSizes: Equatable, Sendable {
    var app: Int64 = 0
    var caches: Int64 = 0
    var loadouts: Int64 = 0
    var recordings: Int64 = 0
    var hosting: Int64 = 0
    var hostedServers = 0
    var rest: Int64 = 0
    var older: Int64 = 0
    var passwords = 0
    /// The files can't be moved, because the game folder can't be told apart from them.
    var gameUnclear = false
    /// Copies of the game among the files that aren't the one in use. They stay.
    var otherGames: [String] = []
    var files: Int64 { loadouts + recordings + hosting + rest }

    static func read(_ places: UninstallPlaces, downloads: Int64, hostedServers: Int, actions: UninstallActions = .init()) -> UninstallSizes {
        var sizes = UninstallSizes()
        func kept(_ folder: URL) -> [String] { UninstallGame.kept(in: folder, gameFolder: places.gameFolder) ?? [] }
        func size(_ items: [UninstallPlaces.Item]) -> Int64 {
            items.reduce(0) { total, item in
                guard case .ready(let url) = UninstallPath.find(item, in: places.user) else { return total }
                return total + measure(url, except: kept(url))
            }
        }
        sizes.app = measure(places.app)
        sizes.caches = size(places.caches)
        sizes.older = size(places.older)
        sizes.hostedServers = hostedServers
        sizes.gameUnclear = !Uninstaller.unclear(places).isEmpty
        let inUse = UninstallPath.real(places.gameFolder)
        sizes.otherGames = (places.files + places.older).filter { $0.kind == .folder }.flatMap { item -> [String] in
            guard case .ready(let url) = UninstallPath.find(item, in: places.user) else { return [] }
            return (UninstallGame.copies(in: url) ?? []).filter { $0 != inUse && $0 != url.path }
        }
        if case .ready(let home) = UninstallPath.find(places.files[0], in: places.user) {
            let game = kept(home)
            let total = measure(home, except: game)
            sizes.hosting = measure(home.appendingPathComponent("hosting"), except: game)
            let own = ["shaders", "shaders-previous", "logs", "steam", "tmp", "map-artwork-v1", "map-plans-v1", "directory"]
            sizes.rest = downloads + own.reduce(0) { $0 + measure(home.appendingPathComponent($1), except: game) }
            // A mod keeps its own demos and screenshots, beside main.
            for name in (try? FileManager.default.contentsOfDirectory(atPath: home.path)) ?? [] where name != "hosting" && !own.contains(name) {
                for kind in ["demos", "screenshots"] { sizes.recordings += measure(home.appendingPathComponent(name).appendingPathComponent(kind), except: game) }
            }
            sizes.loadouts = max(0, total - sizes.hosting - sizes.rest - sizes.recordings)
        }
        sizes.passwords = ([places.passwordService].compactMap { $0 } + [UninstallPlaces.olderPasswordService]).reduce(0) { $0 + actions.passwordCount($1) }
        return sizes
    }
    /// Links are not followed: a linked file or folder counts for nothing.
    static func measure(_ folder: URL, except kept: [String] = []) -> Int64 {
        let keys: Set<URLResourceKey> = [.totalFileAllocatedSizeKey, .isRegularFileKey, .isDirectoryKey, .isSymbolicLinkKey]
        guard let root = try? folder.resourceValues(forKeys: keys), root.isSymbolicLink != true else { return 0 }
        if root.isRegularFile == true { return Int64(root.totalFileAllocatedSize ?? 0) }
        guard let walker = FileManager.default.enumerator(at: folder, includingPropertiesForKeys: Array(keys)) else { return 0 }
        var total: Int64 = 0
        for case let url as URL in walker {
            guard let values = try? url.resourceValues(forKeys: keys) else { continue }
            if values.isDirectory == true, !kept.isEmpty, let real = UninstallPath.real(url.path), kept.contains(real) { walker.skipDescendants(); continue }
            if values.isRegularFile == true { total += Int64(values.totalFileAllocatedSize ?? 0) }
        }
        return total
    }
}

enum UninstallStep: Int, CaseIterable, Sendable { case files, key, caches, app }

struct Uninstaller: Sendable {
    enum Outcome: Equatable, Sendable {
        case done
        /// These stayed; the app is still installed.
        case failed([UninstallFailure])
        /// Everything else is gone and the app wouldn't move.
        case appStayed
    }
    var places: UninstallPlaces
    var choice: UninstallChoice
    var actions = UninstallActions()

    /// The steps this choice takes, in order.
    var steps: [UninstallStep] { UninstallStep.allCases.filter { $0 == .files ? choice.files : $0 == .key ? choice.cdKey : true } }

    /// A game writes to the folder for as long as it runs, however it was started: it holds `.running` locked.
    static func gameIsRunning(_ places: UninstallPlaces) -> Bool {
        let item = UninstallPlaces.Item(path: UninstallPlaces.supportFolder + "/.running", kind: .file)
        guard case .ready(let url) = UninstallPath.find(item, in: places.user) else { return false }
        let fd = open(url.path, O_RDONLY | O_CLOEXEC | O_NOFOLLOW)
        guard fd >= 0 else { return false }
        defer { close(fd) }
        return flock(fd, LOCK_SH | LOCK_NB) != 0 && errno == EWOULDBLOCK
    }

    /// The folders of the player's files that can't be told apart from the game folder. With one of them, none moves.
    static func unclear(_ places: UninstallPlaces) -> [UninstallFailure] {
        (places.files + places.older).filter { $0.kind == .folder }.compactMap { item in
            guard case .ready(let url) = UninstallPath.find(item, in: places.user),
                  UninstallGame.kept(in: url, gameFolder: places.gameFolder) == nil else { return nil }
            return .init(path: places.user.appendingPathComponent(item.path).path, reason: .gameFolder)
        }
    }

    func run(progress: @Sendable (UninstallStep) -> Void = { _ in }) -> Outcome {
        var failures: [UninstallFailure] = []
        let unclear = choice.files ? Self.unclear(places) : []
        failures += unclear
        if choice.files && unclear.isEmpty {
            progress(.files)
            for item in places.files + places.older { failures += move(item) }
            let services = [places.passwordService].compactMap { $0 } + [UninstallPlaces.olderPasswordService]
            let refused = services.filter { !actions.deletePasswords($0) }
            if !refused.isEmpty {
                failures.append(.init(path: UninstallWords.passwords, reason: .keychain))
            }
        }
        if choice.cdKey {
            progress(.key)
            for item in places.keyItems { failures += move(item) }
            removeEmptyKeyFolder()
        }
        progress(.caches)
        // Caches behind a link somebody made, or near a game folder that can't be told, are left there, and don't
        // keep the app from going.
        for item in places.caches { failures += move(item).filter { ![.linkedFolder, .linkedFile, .gameFolder].contains($0.reason) } }
        guard failures.isEmpty else { return .failed(failures) }
        progress(.app)
        return moveApp() ? .done : .appStayed
    }

    private func move(_ item: UninstallPlaces.Item) -> [UninstallFailure] {
        func failure(_ reason: UninstallFailure.Reason, _ url: URL? = nil) -> UninstallFailure {
            .init(path: url?.path ?? places.user.appendingPathComponent(item.path).path, reason: reason, isKey: item.isKey)
        }
        switch UninstallPath.find(item, in: places.user) {
        case .missing: return []
        case .linked: return [failure(item.kind == .file ? .linkedFile : .linkedFolder)]
        case .other: return [failure(.refused)]
        case .ready(let url):
            // Asked again right before the move.
            guard let kept = item.kind == .file ? [] : UninstallGame.kept(in: url, gameFolder: places.gameFolder) else { return [failure(.gameFolder)] }
            guard let pieces = try? UninstallPath.pieces(url, around: kept) else { return [failure(.refused)] }
            return pieces.compactMap { piece in
                do { try actions.trash(piece) } catch { return failure(.refused, pieces.count == 1 ? nil : piece) }
                return nil
            }
        }
    }
    /// The game makes `~/.cod2` for its one file; anything else in it is somebody's, and it stays.
    private func removeEmptyKeyFolder() {
        if case .ready(let folder) = UninstallPath.find(.init(path: ".cod2", kind: .folder), in: places.user) { rmdir(folder.path) }
    }
    /// Only this app, by its own identifier, and only where it can be moved from. Gone already is as good as moved.
    private func moveApp() -> Bool {
        var info = stat()
        if lstat(places.app.path, &info) != 0, errno == ENOENT { return true }
        guard let path = UninstallPath.real(places.app.path), path.hasSuffix(".app"), !path.contains("/AppTranslocation/"),
              let data = try? Data(contentsOf: URL(fileURLWithPath: path).appendingPathComponent("Contents/Info.plist")),
              let plist = try? PropertyListSerialization.propertyList(from: data, format: nil) as? [String: Any],
              UninstallPlaces.validID(places.bundleID), plist["CFBundleIdentifier"] as? String == places.bundleID else { return false }
        do { try actions.trash(URL(fileURLWithPath: path)) } catch { return false }
        return true
    }
}

/// What macOS and the app write as the app quits: its preferences, the state of its windows and caches.
/// A small helper waits for the app to end, clears the preferences by identifier and moves the rest to the Trash.
enum UninstallCleanup {
    /// Arguments: the process, the `defaults` and `trash` tools, how many identifiers and those, then pairs of
    /// a path and the inode it had. A path that has its old inode was put back by the player and stays.
    /// macOS ends what an app leaves running about a second after it: clear at once, then once more for what macOS writes late.
    static let script = """
    pid=$1; defaults=$2; trash=$3; shift 3
    clear() {
        count=$1; shift
        while [ "$count" -gt 0 ]; do "$defaults" delete "$1" >/dev/null 2>&1; shift; count=$((count - 1)); done
        while [ "$#" -ge 2 ]; do
            if [ -e "$1" ] && [ ! -L "$1" ] && [ "$(/usr/bin/stat -f %i "$1")" != "$2" ]; then "$trash" "$1" >/dev/null 2>&1; fi
            shift 2
        done
    }
    while /bin/kill -0 "$pid" 2>/dev/null; do /bin/sleep 0.05; done
    clear "$@"
    /bin/sleep 1
    clear "$@"
    """
    /// Taken before anything moves: the places that can come back, and which folder each one was.
    static func watched(_ places: UninstallPlaces, choice: UninstallChoice) -> [String] {
        guard let user = UninstallPath.real(places.user.path), user != "/" else { return [] }
        let items = places.caches + places.domains.map(UninstallPlaces.preferences) + (choice.files ? places.files : [])
        return items.flatMap { item -> [String] in
            let url = URL(fileURLWithPath: user).appendingPathComponent(item.path)
            return [url.path, UninstallPath.inode(url).map(String.init) ?? "0"]
        }
    }
    static func arguments(pid: Int32, domains: [String], watched: [String],
                          defaults: String = "/usr/bin/defaults", trash: String = "/usr/bin/trash") -> [String] {
        ["-c", script, "cod2-unbound-uninstall", String(pid), defaults, trash, String(domains.count)] + domains + watched
    }
    static func start(_ arguments: [String]) throws {
        let helper = Process()
        helper.executableURL = URL(fileURLWithPath: "/bin/sh")
        helper.arguments = arguments
        try helper.run()
    }
}

/// The sheet's words that depend on what is there.
enum UninstallWords {
    static let title = "Uninstall CoD2 Unbound?"
    static let passwords = "Saved server passwords"
    static let failedTitle = "Some files couldn’t be moved to the Trash"
    static let appStayedTitle = "CoD2 Unbound couldn’t be moved to the Trash"
    static let doneTitle = "CoD2 Unbound is in the Trash"
    /// In place of moving the files, before the player chooses.
    static let gameUnclear = "These files can’t be moved: CoD2 Unbound couldn’t tell your Call of Duty 2 game folder apart from them."
    static let gameRunning = "The game is running. Quit the game to uninstall."

    static func message(_ sizes: UninstallSizes?) -> String {
        guard let sizes else { return "The app and its caches move to the Trash." }
        return "The app (\(SettingsText.bytes(sizes.app))) and its caches (\(SettingsText.bytes(sizes.caches))) move to the Trash."
    }
    static func lines(_ sizes: UninstallSizes) -> [(name: String, value: String)] {
        var lines = [("Loadouts and settings", SettingsText.bytes(sizes.loadouts)), ("Demos and screenshots", SettingsText.bytes(sizes.recordings))]
        if sizes.hostedServers > 0 || sizes.hosting > 0 {
            lines.append((sizes.hostedServers == 0 ? "Hosted server files" : sizes.hostedServers == 1 ? "1 hosted server" : "\(sizes.hostedServers) hosted servers",
                          SettingsText.bytes(sizes.hosting)))
        }
        lines.append(("Server downloads, shaders and logs", SettingsText.bytes(sizes.rest)))
        if sizes.older > 0 { lines.append(("Files of older versions (CoD2 Silicon, CoD2x Native)", SettingsText.bytes(sizes.older))) }
        if sizes.passwords > 0 { lines.append((passwords, "Deleted from your keychain")) }
        return lines
    }
    static func cdKeyDetail(ending: String, removed: Bool) -> String {
        removed ? "The key ending in \(ending) moves to the Trash. You need it to play online again."
            : "The key ending in \(ending) stays for the next time you install."
    }
    static func step(_ step: UninstallStep) -> String {
        switch step {
        case .files: "Moving your files to the Trash"
        case .key: "Moving your CD key to the Trash"
        case .caches: "Moving the caches to the Trash"
        case .app: "Moving the app to the Trash"
        }
    }
    /// The running servers, for the banner and the question; `players` is nil when a server hasn't said.
    static func serversBanner(_ servers: [(name: String, players: Int?)]) -> String {
        guard servers.count == 1, let server = servers.first else {
            return "\(servers.count) servers are running\(playing(servers).map { " with \($0)" } ?? ""). Uninstalling stops them and disconnects everyone on them."
        }
        return "“\(server.name)” is running\(playing(servers).map { " with \($0)" } ?? ""). Uninstalling stops it and disconnects everyone on it."
    }
    static func serversQuestion(_ servers: [(name: String, players: Int?)]) -> (title: String, message: String) {
        let one = servers.count == 1
        let title = one ? "Stop “\(servers[0].name)” and uninstall?" : "Stop \(servers.count) servers and uninstall?"
        guard servers.allSatisfy({ $0.players != nil }) else { return (title, "Anyone still playing will be disconnected.") }
        let count = servers.compactMap(\.players).reduce(0, +)
        if count == 0 { return (title, "Nobody is playing right now.") }
        return (title, "\(count == 1 ? "1 player is" : "\(count) players are") on \(one ? "it" : "them") and will be disconnected.")
    }
    private static func playing(_ servers: [(name: String, players: Int?)]) -> String? {
        guard servers.allSatisfy({ $0.players != nil }) else { return nil }
        let count = servers.compactMap(\.players).reduce(0, +)
        return count == 0 ? nil : count == 1 ? "1 player" : "\(count) players"
    }
    static func didNotStop(_ names: [String]) -> String {
        let after = "so nothing was removed. Try again, or stop"
        if names.count > 1 { return "Your \(names.count) servers didn’t stop in time, \(after) them in Servers › Hosting first." }
        let name = names.first.flatMap { $0.isEmpty ? nil : "“\($0)”" } ?? "Your server"
        return "\(name) didn’t stop in time, \(after) it in Servers › Hosting first."
    }
    static func stopAction(_ count: Int) -> String { count == 1 ? "Stop Server and Uninstall" : "Stop Servers and Uninstall" }
    static func reason(_ failure: UninstallFailure) -> String {
        let text = switch failure.reason {
        case .linkedFolder: "It’s a link to a folder somewhere else, so it was left alone."
        case .linkedFile: "It’s a link to a file somewhere else, so it was left alone."
        case .refused: "macOS didn’t allow it."
        case .gameFolder: "CoD2 Unbound couldn’t tell your Call of Duty 2 game folder apart from this one, so nothing in it was moved."
        case .keychain: "Your keychain didn’t allow it. You can delete them in Keychain Access."
        }
        return failure.isKey ? text + " This file holds your CD key." : text
    }
    /// The game folders that lie among the files, before and after the files go.
    static func otherGames(_ folders: [String], moved: Bool = false) -> String? {
        guard !folders.isEmpty else { return nil }
        let names = folders.map { PathDisplay.short($0) }.joined(separator: ", ")
        if moved { return folders.count == 1 ? "A Call of Duty 2 folder is still in \(names)." : "Call of Duty 2 folders are still in \(names)." }
        return folders.count == 1 ? "A Call of Duty 2 folder lies among these files and stays: \(names)." : "Call of Duty 2 folders lie among these files and stay: \(names)."
    }
    static func done(_ choice: UninstallChoice, hadKey: Bool, freed: Int64, otherGames folders: [String] = []) -> String {
        let text = done(choice, hadKey: hadKey, freed: freed)
        guard choice.files, let left = otherGames(folders, moved: true) else { return text }
        return text + " " + left
    }
    private static func done(_ choice: UninstallChoice, hadKey: Bool, freed: Int64) -> String {
        let free = "Empty the Trash to free \(SettingsText.bytes(freed))."
        let again = "Install CoD2 Unbound again to pick up where you left off."
        switch (choice.files, hadKey ? choice.cdKey : nil) {
        case (true, true?): return "Your files and your CD key are in the Trash too. \(free)"
        case (true, false?): return "Your files are in the Trash too. Your CD key is still on this Mac. \(free)"
        case (true, nil): return "Your files are in the Trash too. \(free)"
        case (false, true?): return "Your CD key is in the Trash too. Your files are still on this Mac. \(again)"
        case (false, false?): return "Your files and your CD key are still on this Mac. \(again)"
        case (false, nil): return "Your files are still on this Mac. \(again)"
        }
    }
}
