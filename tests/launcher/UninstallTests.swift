import Foundation

/// The Trash and the keychain of a check run.
final class StandIns: @unchecked Sendable {
    let folder: URL
    var moved: [String] = []
    var refuse: Set<String> = []
    var passwords: [String: Int] = [:]
    var keychainRefuses = false
    init(_ folder: URL) { self.folder = folder; try! FileManager.default.createDirectory(at: folder, withIntermediateDirectories: true) }
    var actions: UninstallActions {
        UninstallActions(trash: { url in
            guard !self.refuse.contains(url.lastPathComponent) else { throw CocoaError(.fileWriteNoPermission) }
            // As the Trash does it: a rename, which moves a link as a link and follows none.
            guard rename(url.path, self.folder.appendingPathComponent("\(self.moved.count) \(url.lastPathComponent)").path) == 0 else {
                throw CocoaError(.fileWriteNoPermission)
            }
            self.moved.append(url.path)
        }, passwordCount: { self.passwords[$0] ?? 0 }, deletePasswords: { service in
            if self.keychainRefuses { return false }
            self.passwords[service] = nil
            return true
        })
    }
}

struct Home {
    let user: URL, app: URL, bin: StandIns
    static let id = "com.cod2unbound.app.test.uninstall"
    init(_ run: URL, _ name: String) throws {
        let base = run.appendingPathComponent(name)
        user = base.appendingPathComponent("home"); app = base.appendingPathComponent("Applications/CoD2 Unbound.app")
        bin = StandIns(base.appendingPathComponent("trash"))
        for (path, text) in [("main/players/loadout.cfg", "bind w +forward"), ("main/demos/one.dm_1", "demo"), ("mod/screenshots/a.jpg", "picture"),
                             ("campaign/window-profile/campaign-local/current.sp", "checkpoint"),
                             ("campaign/window-profile/slot-1/campaign-local/current.sp", "kept checkpoint"),
                             ("hosting/servers/one/main/server.cfg", "server"), ("shaders/manifest.json", "{}"), ("launcher-settings.json", "{}")] {
            try write(text, UninstallPlaces.supportFolder + "/" + path)
        }
        try write("codkey=ABCDEFGHIJKLMNOP1234\n", UninstallPlaces.keyFile)
        try write("cache", "Library/Caches/cod2-d3d9metal/a.bin")
        try write("cache", "Library/Caches/\(Self.id)/a.db")
        try write("cache", "Library/HTTPStorages/\(Self.id)/a.db")
        // Other people's things right beside ours.
        try write("theirs", "Library/Application Support/CoD2 Unbound Server/server.cfg")
        try write("theirs", "Library/Application Support/Another App/data")
        try write("theirs", "Library/LaunchAgents/com.cod2unbound.server.plist")
        try write("game", "Games/CoD2/main/iw_00.iwd")
        try write("ours", "../Applications/CoD2 Unbound.app/Contents/MacOS/CoD2Launcher")
        try PropertyListSerialization.data(fromPropertyList: ["CFBundleIdentifier": Self.id], format: .xml, options: 0)
            .write(to: app.appendingPathComponent("Contents/Info.plist"))
        bin.passwords = [Self.id + ".server-password": 2, UninstallPlaces.olderPasswordService: 1, "someone.else": 1]
    }
    func write(_ text: String, _ path: String) throws {
        let url = user.appendingPathComponent(path)
        try FileManager.default.createDirectory(at: url.deletingLastPathComponent(), withIntermediateDirectories: true)
        try Data(text.utf8).write(to: url)
    }
    func has(_ path: String) -> Bool { var info = stat(); return lstat(user.appendingPathComponent(path).path, &info) == 0 }
    var appThere: Bool { FileManager.default.fileExists(atPath: app.path) }
    var places: UninstallPlaces { .init(user: user, app: app, bundleID: Self.id, gameFolder: user.appendingPathComponent("Games/CoD2").path) }
    func run(files: Bool = false, key: Bool = false, places: UninstallPlaces? = nil) -> Uninstaller.Outcome {
        Uninstaller(places: places ?? self.places, choice: .init(files: files, cdKey: key), actions: bin.actions).run()
    }
    var othersThere: Bool {
        ["Library/Application Support/CoD2 Unbound Server/server.cfg", "Library/Application Support/Another App/data",
         "Library/LaunchAgents/com.cod2unbound.server.plist", "Games/CoD2/main/iw_00.iwd"].allSatisfy(has) && bin.passwords["someone.else"] == 1
    }
}

@main struct UninstallTests {
    nonisolated(unsafe) static var failed = 0
    static func check(_ ok: Bool, _ what: String, line: Int = #line) {
        if !ok { failed += 1; print("FAIL line \(line): \(what)") }
    }
    static let support = UninstallPlaces.supportFolder

    static func main() throws {
        let arguments = CommandLine.arguments
        if arguments.count == 3, arguments[1] == "--moves-itself" { try movesItself(URL(fileURLWithPath: arguments[2])) }
        else { try all(URL(fileURLWithPath: arguments[1])) }
        if failed > 0 { print("\(failed) failed"); exit(1) }
    }

    static func all(_ run: URL) throws {
        try keep(run); try removeAll(run); try links(run); try stuck(run); try running(run); try gameInside(run)
        try refusals(run); try sizes(run); try cleanup(run); words()
        if failed == 0 { print("PASS: uninstall keeps, removes, refuses and repeats as it should") }
    }

    static func keep(_ run: URL) throws {
        let home = try Home(run, "keep")
        check(home.run() == .done, "keeping the files finishes")
        check(!home.appThere && !home.has("Library/Caches/cod2-d3d9metal") && !home.has("Library/Caches/\(Home.id)") && !home.has("Library/HTTPStorages/\(Home.id)"), "the app and its caches go")
        check(home.has(support + "/main/players/loadout.cfg") && home.has(".cod2/preferences"), "the files and the key stay")
        check(home.has(support + "/campaign/window-profile/campaign-local/current.sp") &&
              home.has(support + "/campaign/window-profile/slot-1/campaign-local/current.sp"), "campaign saves stay by default")
        check(home.bin.passwords.count == 3 && home.othersThere, "the passwords and everything else stay")
        check(home.bin.moved.last == UninstallPath.real(home.app.deletingLastPathComponent().path)! + "/CoD2 Unbound.app", "the app goes last")
        // The key by itself.
        let key = try Home(run, "key")
        check(key.run(key: true) == .done && !key.has(".cod2") && key.has(support), "the key goes alone, with its folder when that is empty")
        let shared = try Home(run, "key-shared")
        try shared.write("mine", ".cod2/notes.txt")
        check(shared.run(key: true) == .done && !shared.has(".cod2/preferences") && shared.has(".cod2/notes.txt"), "another file in .cod2 stays")
    }

    static func removeAll(_ run: URL) throws {
        let home = try Home(run, "all")
        try home.write("old", "Library/Application Support/CoD2 Silicon/main/a.cfg")
        try home.write("old", "Library/Application Support/CoD2x Native/main/a.cfg")
        try home.write("old", "Library/Preferences/\(UninstallPlaces.olderID).plist")
        check(home.run(files: true, key: true) == .done, "removing everything finishes")
        for path in [support, ".cod2", "Library/Application Support/CoD2 Silicon", "Library/Application Support/CoD2x Native", "Library/Preferences/\(UninstallPlaces.olderID).plist"] {
            check(!home.has(path), "\(path) goes")
        }
        check(home.bin.passwords == ["someone.else": 1] && home.othersThere && !home.appThere, "the passwords go and nothing of anyone else's")
        check(FileManager.default.fileExists(atPath: home.bin.folder.appendingPathComponent("0 CoD2 Unbound/main/players/loadout.cfg").path), "the folder is whole in the Trash")
        let saved = home.bin.folder.appendingPathComponent("0 CoD2 Unbound/campaign/window-profile/slot-1/campaign-local/current.sp")
        let contents = try Data(contentsOf: saved)
        check(contents == Data("kept checkpoint".utf8), "saved games move intact with the player's files")
        // Once more, with nothing left.
        let moved = home.bin.moved.count
        check(home.run(files: true, key: true) == .done && home.bin.moved.count == moved, "a second run finds nothing to do")
    }

    static func links(_ run: URL) throws {
        let home = try Home(run, "links"), manager = FileManager.default
        // Inside the folder: the link goes, what it points at stays.
        try home.write("mine", "Movies/clips/a.mov")
        try manager.createSymbolicLink(at: home.user.appendingPathComponent(support + "/main/clips"), withDestinationURL: home.user.appendingPathComponent("Movies/clips"))
        check(home.run(files: true) == .done && home.has("Movies/clips/a.mov") && !home.has(support), "a link inside moves as a link")
        var info = stat()
        check(lstat(home.bin.folder.appendingPathComponent("0 CoD2 Unbound/main/clips").path, &info) == 0 && info.st_mode & S_IFMT == S_IFLNK, "it is still a link in the Trash")

        // In the place of the folder, of the key file, and of a folder on the way.
        let place = try Home(run, "links-place")
        for (path, target) in [(support, "Elsewhere/files"), (".cod2/preferences", "Elsewhere/key"), ("Library/Caches", "Elsewhere/Caches")] {
            try manager.createDirectory(at: place.user.appendingPathComponent("Elsewhere"), withIntermediateDirectories: true)
            try manager.moveItem(at: place.user.appendingPathComponent(path), to: place.user.appendingPathComponent(target))
            try manager.createSymbolicLink(at: place.user.appendingPathComponent(path), withDestinationURL: place.user.appendingPathComponent(target))
        }
        guard case .failed(let failures) = place.run(files: true, key: true) else { check(false, "links are reported"); return }
        check(Set(failures.map(\.reason)) == [.linkedFolder, .linkedFile] && failures.count == 2, "each link is named: \(failures)")
        check(failures.contains { $0.isKey && $0.path.hasSuffix("/.cod2/preferences") }, "the key's file is marked as the key")
        check(place.has("Elsewhere/files/main/players/loadout.cfg") && place.has("Elsewhere/key") && place.has("Elsewhere/Caches/cod2-d3d9metal/a.bin"), "nothing behind a link is touched")
        check(place.has(support) && place.appThere, "the links and the app stay")
        let caches = try Home(run, "links-caches")
        try manager.moveItem(at: caches.user.appendingPathComponent("Library/Caches"), to: caches.user.appendingPathComponent("Fast"))
        try manager.createSymbolicLink(at: caches.user.appendingPathComponent("Library/Caches"), withDestinationURL: caches.user.appendingPathComponent("Fast"))
        check(caches.run() == .done && caches.has("Fast/cod2-d3d9metal/a.bin"), "caches behind a link stay and don't hold up the app")
    }

    static func stuck(_ run: URL) throws {
        let home = try Home(run, "stuck")
        let folder = home.user.appendingPathComponent(support)
        check(chflags(folder.path, UInt32(UF_IMMUTABLE)) == 0, "the folder can be locked")
        let real = UninstallPath.real(folder.path)!
        check(home.run(files: true, key: true) == .failed([.init(path: home.user.appendingPathComponent(support).path, reason: .refused)]), "a locked folder is reported")
        check(home.has(support + "/launcher-settings.json") && !home.has(".cod2/preferences") && home.appThere, "the rest goes, the app stays")
        chflags(folder.path, 0)
        check(home.run(files: true, key: true) == .done && home.bin.moved.contains(real) && !home.appThere, "trying again finishes it")

        let app = try Home(run, "stuck-app")
        app.bin.refuse = ["CoD2 Unbound.app"]
        check(app.run() == .appStayed && app.appThere && !app.has("Library/Caches/cod2-d3d9metal"), "an app that can't be moved is said so")

        let keychain = try Home(run, "stuck-keychain")
        keychain.bin.keychainRefuses = true
        check(keychain.run(files: true) == .failed([.init(path: UninstallWords.passwords, reason: .keychain)]) && keychain.appThere, "passwords that stay are named")
        check(keychain.run() == .done, "and don't matter when the files are kept")
    }

    static func running(_ run: URL) throws {
        let home = try Home(run, "running")
        check(!Uninstaller.gameIsRunning(home.places), "no game, no lock")
        try home.write("", support + "/.running")
        check(!Uninstaller.gameIsRunning(home.places), "a file left by a crash is not a running game")
        let fd = open(home.user.appendingPathComponent(support + "/.running").path, O_RDWR)
        check(flock(fd, LOCK_EX | LOCK_NB) == 0, "the stand-in game holds its session file")
        check(Uninstaller.gameIsRunning(home.places), "a game that holds it is seen")
        close(fd)
        check(!Uninstaller.gameIsRunning(home.places), "and is gone when it ends")
    }

    static func gameInside(_ run: URL) throws {
        let home = try Home(run, "game-inside")
        try home.write("game", support + "/games/CoD2/main/iw_00.iwd")
        try home.write("mine", support + "/games/other.txt")
        var places = home.places
        places.gameFolder = home.user.appendingPathComponent(support + "/games/cod2").path
        check(home.run(files: true, places: places) == .done, "a game folder inside ours doesn't stop it")
        check(home.has(support + "/games/CoD2/main/iw_00.iwd") && !home.has(support + "/games/other.txt") && !home.has(support + "/main"), "everything around it goes, and the game stays")
        // Later, with nothing but the file in the folder to say so.
        let again = try Home(run, "game-again")
        try again.write("game", support + "/games/CoD2/main/iw_00.iwd")
        try again.write(again.user.appendingPathComponent(support + "/games/CoD2").path + "\n", support + "/data-path.txt")
        places = again.places; places.gameFolder = ""
        for _ in 0..<2 {
            check(again.run(files: true, places: places) == .done && again.has(support + "/games/CoD2/main/iw_00.iwd") && !again.has(support + "/main"), "the remembered game folder stays, every time")
        }
        // By a link from outside.
        let link = try Home(run, "game-link")
        try link.write("game", support + "/games/CoD2/main/iw_00.iwd")
        try FileManager.default.createSymbolicLink(at: link.user.appendingPathComponent("Shortcut"), withDestinationURL: link.user.appendingPathComponent(support + "/games"))
        places = link.places; places.gameFolder = link.user.appendingPathComponent("Shortcut/CoD2").path
        check(link.run(files: true, places: places) == .done && link.has(support + "/games/CoD2/main/iw_00.iwd") && !link.has(support + "/main"), "a game folder named by a link stays")
        try gameForgotten(run)
        try gameUnclear(run)
    }

    /// A copy of the game among the files that no setting names any more.
    static func gameForgotten(_ run: URL) throws {
        let old = "Library/Application Support/CoD2 Silicon"
        for (name, places) in [("in use elsewhere", [support + "/Games/CoD2"]), ("in an older folder", [old + "/CoD2"]), ("two", [support + "/a/One", support + "/a/b/Two"])] {
            let home = try Home(run, "forgotten " + name)
            // Downloaded files of a server and a mod's folder are no game, whatever they are called.
            try home.write("map", support + "/main/mp_map.iwd"); try home.write("mod", support + "/mod/iw_00.iwd")
            for place in places { try home.write("game", place + "/Main/IW_07.iwd"); try home.write("game", place + "/miles/a.asi") }
            try home.write("mine", old + "/main/a.cfg")
            let folders = places.map { UninstallPath.real(home.user.appendingPathComponent($0).path)! }
            let sizes = UninstallSizes.read(home.places, downloads: 0, hostedServers: 0, actions: home.bin.actions)
            check(sizes.otherGames == folders && !sizes.gameUnclear, "\(name): named before the choice")
            for _ in 0..<2 {
                check(home.run(files: true) == .done, "\(name): finishes")
                check(places.allSatisfy { home.has($0 + "/Main/IW_07.iwd") && home.has($0 + "/miles/a.asi") }, "\(name): the game stays whole")
                check(!home.has(support + "/main") && !home.has(support + "/mod") && !home.has(old + "/main"), "\(name): everything around it goes")
            }
        }
        let home = try Home(run, "own folder")
        try home.write("game", support + "/Games/CoD2/main/iw_00.iwd")
        try FileManager.default.createSymbolicLink(at: home.user.appendingPathComponent("Shortcut"), withDestinationURL: home.places.support)
        for path in [support, support + "/Games/CoD2", support.uppercased() + "/games", "Shortcut/Games/CoD2", "Shortcut/not/there"] {
            check(OwnFolder.holds(home.user.appendingPathComponent(path).path, [home.places.support]), "\(path) is in our own folder")
        }
        for path in ["Games/CoD2", support + " Server/CoD2", "Library/Application Support", "Games/not there"] {
            check(!OwnFolder.holds(home.user.appendingPathComponent(path).path, [home.places.support]), "\(path) is not in our own folder")
        }
    }

    /// The game folder may be in ours and nothing says where: no file moves, and the folder is named.
    static func gameUnclear(_ run: URL) throws {
        // “~” in a game folder is the made-up home.
        func stops(_ name: String, gameFolder: String? = nil, _ make: (Home, URL) throws -> Void = { _, _ in }) throws {
            let home = try Home(run, "unclear " + name)
            try make(home, home.user.appendingPathComponent(support + "/data-path.txt"))
            var places = home.places; if let gameFolder { places.gameFolder = gameFolder.replacingOccurrences(of: "~", with: home.user.path) }
            check(UninstallSizes.read(places, downloads: 0, hostedServers: 0, actions: home.bin.actions).gameUnclear, "\(name): known before the choice")
            check(home.run(files: true, places: places) == .failed([.init(path: home.user.appendingPathComponent(support).path, reason: .gameFolder)]), "\(name): stops and is named")
            check(home.has(support + "/main/players/loadout.cfg") && home.bin.passwords.count == 3 && home.appThere && home.othersThere, "\(name): nothing moved")
            check(home.run(places: places) == .done, "\(name): keeping the files still works")
        }
        try stops("gone, inside", gameFolder: "~/" + support + "/games/gone")
        try stops("gone, inside, another spelling", gameFolder: "~/" + support.uppercased() + "/gone")
        try stops("gone, inside by a link", gameFolder: "~/Shortcut/gone/CoD2") { home, _ in
            try FileManager.default.createSymbolicLink(at: home.user.appendingPathComponent("Shortcut"), withDestinationURL: home.user.appendingPathComponent(support))
        }
        try stops("the folder itself", gameFolder: "~/" + support)
        try stops("the game's archives among the player's own") { home, _ in try home.write("game", support + "/main/iw_03.iwd") }
        try stops("a closed folder inside") { home, _ in
            try FileManager.default.createDirectory(at: home.places.support.appendingPathComponent("closed"), withIntermediateDirectories: true, attributes: [.posixPermissions: 0])
        }
        try stops("no whole path", gameFolder: "Games/CoD2")
        try stops("closed folder", gameFolder: "~/Closed/CoD2") { home, _ in
            try FileManager.default.createDirectory(at: home.user.appendingPathComponent("Closed"), withIntermediateDirectories: true, attributes: [.posixPermissions: 0])
        }
        try stops("empty file") { _, file in try Data("\n".utf8).write(to: file) }
        try stops("long file") { _, file in try Data(("/" + String(repeating: "a", count: 40_000)).utf8).write(to: file) }
        try stops("no text") { _, file in try Data([0x2f, 0xff, 0xfe, 0x80]).write(to: file) }
        try stops("two lines") { _, file in try Data("/Games\n/CoD2\n".utf8).write(to: file) }
        try stops("file is a link") { home, file in try FileManager.default.createSymbolicLink(at: file, withDestinationURL: home.user.appendingPathComponent("Games/CoD2/main/iw_00.iwd")) }
        try stops("file is a folder") { _, file in try FileManager.default.createDirectory(at: file, withIntermediateDirectories: false) }
        try stops("closed file") { _, file in try Data("/Games\n".utf8).write(to: file); chmod(file.path, 0) }
        // An older version's folder counts too, and then none of the files moves.
        let older = try Home(run, "unclear older")
        try older.write("\n", "Library/Application Support/CoD2 Silicon/data-path.txt")
        check(older.run(files: true) == .failed([.init(path: older.user.appendingPathComponent("Library/Application Support/CoD2 Silicon").path, reason: .gameFolder)]) && older.has(support), "an older folder stops it too")
        // A game on a drive that isn't there, and no game folder at all, stop nothing.
        for (name, game) in [("away", "/Volumes/cod2-unbound-not-there/CoD2"), ("never", "")] {
            let home = try Home(run, "unclear " + name)
            var places = home.places; places.gameFolder = game
            check(home.run(files: true, places: places) == .done && !home.has(support), "\(name): the files move")
        }
    }

    static func refusals(_ run: URL) throws {
        for path in ["", "/", "a//b", "../x", "a/../b", "./a", "a/", "/a"] {
            check(UninstallPath.find(.init(path: path, kind: .folder), in: run) == .other, "“\(path)” is refused")
        }
        for user in ["/", "", "relative"] {
            check(UninstallPath.find(.init(path: "tmp", kind: .folder), in: URL(fileURLWithPath: user.isEmpty ? "/nowhere-\(getpid())" : user == "relative" ? "/dev/null" : user)) == .other, "a home of “\(user)” is refused")
        }
        for id in ["", "com", "com.app", "com..app", "com.a/b.app", "com.a b.app", ".com.app", "com.app."] { check(!UninstallPlaces.validID(id), "“\(id)” is no identifier") }
        check(UninstallPlaces.validID("com.cod2unbound.app") && UninstallPlaces.validID(UninstallPlaces.olderID), "ours are")
        // Another app where this one should be, or no app at all.
        let home = try Home(run, "other-app")
        try PropertyListSerialization.data(fromPropertyList: ["CFBundleIdentifier": "com.someone.else"], format: .xml, options: 0)
            .write(to: home.app.appendingPathComponent("Contents/Info.plist"))
        check(home.run() == .appStayed && home.appThere, "another app is left alone")
        var places = home.places; places.app = home.user
        check(home.run(places: places) == .appStayed && home.has(support), "a folder that is no app is left alone")
        // A file where a folder should be.
        let odd = try Home(run, "odd")
        try odd.write("not a folder", "Library/Application Support/CoD2 Silicon")
        check(odd.run(files: true) == .failed([.init(path: odd.user.appendingPathComponent("Library/Application Support/CoD2 Silicon").path, reason: .refused)]), "a file in a folder's place is left alone")
    }

    static func sizes(_ run: URL) throws {
        let home = try Home(run, "sizes")
        func read(_ places: UninstallPlaces? = nil) -> UninstallSizes { .read(places ?? home.places, downloads: 0, hostedServers: 1, actions: home.bin.actions) }
        let sizes = read()
        check(sizes.app > 0 && sizes.caches > 0 && sizes.loadouts > 0 && sizes.recordings > 0 && sizes.hosting > 0 && sizes.rest > 0, "every line has a size: \(sizes)")
        check(sizes.files == UninstallSizes.measure(home.user.appendingPathComponent(support)), "the lines add up to the folder")
        check(sizes.older == 0 && sizes.passwords == 3, "no older files; passwords are counted, not read")
        try home.write(String(repeating: "x", count: 100_000), "Library/Application Support/CoD2 Silicon/main/a.cfg")
        check(read().older >= 100_000, "an older version's files have their own size")
        try home.write(String(repeating: "x", count: 100_000), "Elsewhere/big")
        try FileManager.default.createSymbolicLink(at: home.user.appendingPathComponent(support + "/linked"), withDestinationURL: home.user.appendingPathComponent("Elsewhere"))
        check(read().files == sizes.files, "what a link points at isn't counted")
        try home.write(String(repeating: "x", count: 100_000), support + "/games/CoD2/main/iw_00.iwd")
        var places = home.places; places.gameFolder = home.user.appendingPathComponent(support + "/games/CoD2").path
        check(read(places).files == sizes.files, "the game folder isn't counted")
    }

    /// The helper that runs after the app has quit, with stand-ins for `defaults` and `trash`.
    static func cleanup(_ run: URL) throws {
        let home = try Home(run, "cleanup")
        func tool(_ name: String, _ body: String) throws -> String {
            try home.write("#!/bin/sh\n" + body, "bin/" + name)
            let path = home.user.appendingPathComponent("bin/" + name).path
            chmod(path, 0o700)
            return path
        }
        let log = home.user.appendingPathComponent("log.txt").path
        let defaults = try tool("defaults", "echo \"$*\" >> \"\(log)\"\n")
        let trash = try tool("trash", "echo \"trash ${1##*/}\" >> \"\(log)\"\n/bin/mv \"$1\" \"\(home.bin.folder.path)/late ${1##*/}\"\n")
        let watched = UninstallCleanup.watched(home.places, choice: .init(files: true))
        check(watched.count % 2 == 0 && watched.contains { $0.hasSuffix("/" + support) }, "the folder is watched when it was moved")
        check(!UninstallCleanup.watched(home.places, choice: .init()).contains { $0.hasSuffix("/" + support) }, "and never when the files are kept")
        let app = Process()
        app.executableURL = URL(fileURLWithPath: "/bin/sleep"); app.arguments = ["2"]
        try app.run()
        check(home.run(files: true) == .done, "the removal before it finishes")
        // The player puts the shader cache back; the app writes its folder and a cache again on its way out.
        let kept = home.bin.moved.firstIndex { $0.hasSuffix("cod2-d3d9metal") }!
        try FileManager.default.moveItem(at: home.bin.folder.appendingPathComponent("\(kept) cod2-d3d9metal"), to: home.user.appendingPathComponent("Library/Caches/cod2-d3d9metal"))
        try home.write("{}", support + "/launcher-library.json")
        try home.write("late", "Library/Saved Application State/\(Home.id).savedState/window.plist")
        let helper = Process()
        helper.executableURL = URL(fileURLWithPath: "/bin/sh")
        helper.arguments = UninstallCleanup.arguments(pid: app.processIdentifier, domains: home.places.domains, watched: watched, defaults: defaults, trash: trash)
        try helper.run()
        usleep(700_000)
        check(home.has(support), "nothing happens while the app is open")
        // macOS ends the helper about a second after the app: what is there then goes at once.
        app.waitUntilExit()
        while helper.isRunning, home.has(support) { usleep(20_000) }
        check(helper.isRunning, "the folder goes before the helper waits for what comes late")
        try home.write("later", "Library/Saved Application State/\(Home.id).savedState/window.plist")
        helper.waitUntilExit()
        let lines = ((try? String(contentsOfFile: log, encoding: .utf8)) ?? "").split(separator: "\n").map(String.init)
        check(lines.prefix(2) == ["delete \(Home.id)", "delete \(Home.id).game"], "the preferences are cleared by identifier: \(lines)")
        check(!home.has(support) && !home.has("Library/Saved Application State/\(Home.id).savedState"), "what the app wrote on its way out goes")
        check(home.has("Library/Caches/cod2-d3d9metal/a.bin"), "what the player put back stays")
        check(home.othersThere, "nothing else is touched")
    }

    static func words() {
        var sizes = UninstallSizes(app: 64_000_000, caches: 38_000_000, loadouts: 3_000_000, recordings: 148_000_000, hosting: 22_000_000, hostedServers: 2, rest: 41_000_000, passwords: 1)
        check(UninstallWords.message(sizes) == "The app (64 MB) and its caches (38 MB) move to the Trash.", "the message has both sizes")
        check(UninstallWords.lines(sizes).map(\.name) == ["Loadouts and settings", "Demos and screenshots", "2 hosted servers", "Server downloads, shaders and logs", "Saved server passwords"], "the lines as drawn")
        sizes.older = 5_000_000; sizes.passwords = 0
        check(UninstallWords.lines(sizes).last?.name == "Files of older versions (CoD2 Silicon, CoD2x Native)", "older files have a line")
        check(UninstallWords.serversBanner([("A", 5)]) == "“A” is running with 5 players. Uninstalling stops it and disconnects everyone on it.", "one server")
        check(UninstallWords.serversBanner([("A", 1), ("B", 2)]) == "2 servers are running with 3 players. Uninstalling stops them and disconnects everyone on them.", "two servers")
        check(UninstallWords.serversQuestion([("A", 5)]).message == "5 players are on it and will be disconnected.", "the question counts players")
        check(UninstallWords.serversQuestion([("A", nil)]).message == "Anyone still playing will be disconnected.", "a server that hasn't said")
        check(UninstallWords.serversQuestion([("A", 0), ("B", 0)]).message == "Nobody is playing right now.", "empty servers")
        check(UninstallWords.done(.init(files: true, cdKey: true), hadKey: true, freed: 316_000_000) == "Your files and your CD key are in the Trash too. Empty the Trash to free 316 MB.", "all removed")
        check(UninstallWords.done(.init(), hadKey: true, freed: 0) == "Your files and your CD key are still on this Mac. Install CoD2 Unbound again to pick up where you left off.", "all kept")
        check(UninstallWords.reason(.init(path: "", reason: .refused, isKey: true)) == "macOS didn’t allow it. This file holds your CD key.", "the key's file is named as such")
    }

    /// Run from inside its bundle: the program moves its own app away and goes on working.
    static func movesItself(_ run: URL) throws {
        let home = try Home(run, "itself")
        let own = Bundle.main.bundleURL
        check(own.pathExtension == "app" && Bundle.main.bundleIdentifier == Home.id, "this runs from its own bundle")
        let fonts = Bundle.main.resourceURL!.appendingPathComponent("late.txt")
        var places = home.places; places.app = own
        check(home.run(files: true, key: true, places: places) == .done && !FileManager.default.fileExists(atPath: own.path), "the running app moves itself")
        check(!FileManager.default.fileExists(atPath: fonts.path), "its resources went with it, so nothing may be read late")
        // Code not used until now still runs, and a helper still starts.
        check(try JSONEncoder().encode(["a": 1]).count > 0, "the program goes on")
        let helper = Process(); helper.executableURL = URL(fileURLWithPath: "/usr/bin/true")
        try helper.run(); helper.waitUntilExit()
        check(helper.terminationStatus == 0, "and can start its helper")
        if failed == 0 { print("PASS: a running app moves itself and goes on working") }
    }
}
