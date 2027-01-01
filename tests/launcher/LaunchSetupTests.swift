import AppKit
import Combine
import SwiftUI

/// The launcher comes to the front when a game ends. A test run never does, nor does it get a Dock icon.
final class QuietApplication: NSApplication {
    override func activate(ignoringOtherApps flag: Bool) {}
    override func activate() {}
    override func setActivationPolicy(_ activationPolicy: NSApplication.ActivationPolicy) -> Bool { true }
    override func activationPolicy() -> NSApplication.ActivationPolicy { .regular }
}

@main struct LaunchSetupTests {
    @MainActor static func main() async throws {
        precondition(NSHomeDirectory() == ProcessInfo.processInfo.environment["CFFIXED_USER_HOME"])
        precondition(QuietApplication.shared is QuietApplication)
        let args = CommandLine.arguments.dropFirst()
        // Many games that end at random moments, for the look that must not lose an exit code.
        if args.first == "--game-ends", let count = args.dropFirst().first.flatMap({ Int($0) }) {
            if try await !randomGameEnds(count) { exit(1) }
            return
        }
        if args.first == "--display-defaults", let expected = args.dropFirst().first {
            if try !displayDefaults(expected: expected) { exit(1) }
            return
        }
        try gameDataPathBoundary()
        try await bottleDiscovery()
        try await gameFiles()
        try launchAndJoin()
        let keptGameData = try rememberedSteamData()
        let compatibleJoins = try serverVersions()
        guard keptGameData && compatibleJoins else { exit(1) }
        try profileScope()
        try await setupImport()
        if let standIn = ProcessInfo.processInfo.environment["COD2_TEST_UPDATE_FEED"],
           let fixture = ProcessInfo.processInfo.environment["COD2_TEST_HOSTING_GAME_BUNDLE"] {
            try await foundUpdateAcrossOpenings()
            try await updateWithHostedServer(feed: URL(string: standIn)!, game: URL(fileURLWithPath: fixture))
        }
        try await homeIdle()
        guard try await gameEndsDuringLook() else { exit(1) }
        let bothEndsTold = try await twoGames(), noticesGo = try await noticeGoesWithGame()
        guard bothEndsTold && noticesGo else { exit(1) }
        guard try await joinAgain() else { exit(1) }
        guard try await windowAtStart() else { exit(1) }
        guard try await missingFile() else { exit(1) }
        guard try await recordingWithSpace() else { exit(1) }
        guard try await serverDownloads() else { exit(1) }
        guard try wayBackToRecording() else { exit(1) }
    }

    @MainActor private static func displayDefaults(expected: String) throws -> Bool {
        let files = FileManager.default
        let model = LauncherModel()
        let settings = model.home.appendingPathComponent("launcher-settings.json")
        let marker = model.setupCompletionFile
        var failures = 0

        func expect(_ condition: Bool, _ result: String) {
            if !condition { failures += 1 }
            print("\(condition ? "PASS" : "FAIL"): \(result)")
        }

        expect(model.settings.fullscreen == expected && model.defaultSettings.fullscreen == expected,
               "Fresh setup and Display defaults use \(expected) (startup: \(model.settings.fullscreen), defaults: \(model.defaultSettings.fullscreen)).")
        if expected != "spaces" { return failures == 0 }

        let game = URL(fileURLWithPath: NSHomeDirectory()).appendingPathComponent("display-game")
        try ArchiveFixture.folder(game)
        model.dataPath = game.path
        model.setupStep = .shaders
        model.nextSetup()
        expect(model.setupStep == .yours && model.setupDisplayMode == expected,
               "Make it yours selects the fresh Mac display mode.")
        expect(ScreenChoice.allCases.map(\.title) == ["macOS Full Screen", "Full Screen", "Borderless", "Window"]
               && ScreenChoice.setup.first?.rawValue == expected && !ScreenChoice.setup.contains(.exclusive),
               "The screen choices keep one order, and setup offers three, starting with the fresh Mac's.")
        model.alternateSetup()
        expect(!files.fileExists(atPath: settings.path), "The setup fixture has no earlier settings save.")

        try files.createDirectory(at: settings, withIntermediateDirectories: false)
        model.finishSetup()
        expect(!files.fileExists(atPath: marker.path), "Setup stays incomplete when settings cannot be saved.")
        try files.removeItem(at: settings)
        if files.fileExists(atPath: marker.path) { try files.removeItem(at: marker) }
        model.finishSetup()
        let stored = (try? Data(contentsOf: settings)).flatMap { try? JSONDecoder().decode(GameSettings.self, from: $0) }
        expect(stored?.fullscreen == expected && files.fileExists(atPath: marker.path)
               && LauncherModel().settings.fullscreen == expected,
               "Finishing setup persists the selected default before marking setup complete.")

        let returning = LauncherModel()
        returning.dataPath = game.path
        returning.setupStep = .shaders
        returning.nextSetup()
        returning.setupDisplayMode = "windowed"
        returning.nextSetup()
        returning.finishSetup()
        expect(LauncherModel().settings.fullscreen == "windowed", "A different choice in Make it yours survives completion.")

        for mode in ["windowed", "borderless", "exclusive", "spaces"] {
            try Data("{\"fullscreen\":\"\(mode)\"}".utf8).write(to: settings, options: .atomic)
            let model = LauncherModel(), title = ScreenChoice.saved(mode).title
            expect(model.settings.fullscreen == mode, "An existing \(mode) choice survives launcher startup.")
            expect(model.setupPlayerSummary.contains(" · \(title) at ") && model.reportDetails.display.hasSuffix(", \(title)"),
                   "Ready and the problem report name the \(mode) choice as Settings does.")
        }
        try Data(#"{"crashReportsAsked":true}"#.utf8).write(to: settings, options: .atomic)
        expect(LauncherModel().settings.fullscreen == "borderless", "Existing settings without fullscreen keep Borderless.")
        try files.removeItem(at: settings)
        expect(LauncherModel().settings.fullscreen == "borderless", "A legacy completion marker alone keeps Borderless.")
        return failures == 0
    }

    /// After a recording that was watched from Library the launcher goes back there, and nowhere else.
    @MainActor private static func wayBackToRecording() throws -> Bool {
        let model = LauncherModel(), files = FileManager.default
        let folder = model.home.appendingPathComponent("main/demos"), file = folder.appendingPathComponent("way-back.dm_1")
        try files.createDirectory(at: folder, withIntermediateDirectories: true)
        try Data("recording".utf8).write(to: file)
        defer { try? files.removeItem(at: file) }
        let answer = #"{"format":1,"readable":true,"stopped":"end","edition":"original","version":"1.3","length":9000,"players":[],"parts":[{"map":"mp_toujane","mode":"sd","server":"","start":0,"end":9000,"recorder":null,"rounds":[{"number":1,"start":0,"end":8000,"until":9000,"allies":1,"axis":0}],"kills":[],"killCams":[],"scoreboard":null}]}"#
        let reading = RecordingReading(.init(output: Data(answer.utf8), status: 0))
        var failures = 0
        func expect(_ good: Bool, _ result: String) {
            if !good { failures += 1 }
            print("\(good ? "PASS" : "FAIL"): \(result)")
        }
        /// What a watched recording leaves behind while its game runs: Home, and the page closed.
        func started(fromPage: Bool, kill: Int? = 4) {
            model.onboard = false; model.gameRunning = false; model.libraryTab = .demos; model.page = .library; model.loadMedia()
            var page = RecordingsModel.Page(file: RecordingFile(url: file))
            page.reading = reading; page.content = RecordingPage(reading, weapons: .bundled); page.round = .init(part: 0, number: 1); page.kill = kill; page.side = .players
            model.recordings.watched = .init(url: file, page: fromPage ? page : nil)
            model.recordings.close(); model.selectedMedia = nil; model.page = .home; model.recordings.cameBack = false
        }
        expect(RecordingPage(reading, weapons: .bundled) != nil, "The made-up recording has a page.")
        started(fromPage: true); model.returnToRecording(endedNormally: true)
        let back = model.recordings.page
        expect(model.page == .library && back?.round == .init(part: 0, number: 1) && back?.kill == 4 && back?.side == .players && back?.reading == reading,
               "After watching from its page, the page is back with the same round, kill and side, not read again.")
        started(fromPage: false); model.returnToRecording(endedNormally: true)
        expect(model.page == .library && model.recordings.page == nil && model.selectedMedia?.lastPathComponent == "way-back.dm_1" && model.recordings.cameBack,
               "After Watch in the Demos list, the list is back with the recording selected.")
        model.page = .home; model.returnToRecording(endedNormally: true)
        expect(model.page == .home, "A game that no recording started leaves the launcher at Home.")
        started(fromPage: true); model.returnToRecording(endedNormally: false)
        let stayed = model.page == .home && model.recordings.page == nil
        model.returnToRecording(endedNormally: true)
        expect(stayed && model.page == .home, "After a crash Home stays, also after the next game.")
        started(fromPage: true); model.page = .configs; model.returnToRecording(endedNormally: true)
        expect(model.page == .configs && model.recordings.page == nil, "A player who went elsewhere isn't moved.")
        started(fromPage: true); try Data("another recording".utf8).write(to: file); model.returnToRecording(endedNormally: true)
        expect(model.recordings.page?.reading == .loading && model.recordings.page?.round == nil, "A recording that changed is read again.")
        started(fromPage: true); try files.removeItem(at: file); model.returnToRecording(endedNormally: true)
        expect(model.page == .library && model.recordings.page == nil && model.selectedMedia == nil, "A recording that is gone leaves the Demos list.")
        model.recordings.close()
        return failures == 0
    }

    /// A launcher that is set up, with a script in the game's place: it notes what it was started with and the
    /// demos folder, then ends with the code in `end`, or by itself after the seconds in there.
    @MainActor private final class StandInGame {
        let model: LauncherModel, demos: URL, end: URL, seen: URL
        private let folders: [URL], endsItself: Bool
        init(endsItself: Bool = false) throws {
            self.endsItself = endsItself
            let files = FileManager.default, home = URL(fileURLWithPath: LauncherHome())
            let data = URL(fileURLWithPath: NSHomeDirectory()).appendingPathComponent("stand-in-data")
            demos = home.appendingPathComponent("main/demos"); end = home.appendingPathComponent("stand-in-end"); seen = home.appendingPathComponent("stand-in-seen")
            try files.createDirectory(at: demos, withIntermediateDirectories: true)
            try files.createDirectory(at: data.appendingPathComponent("main"), withIntermediateDirectories: true)
            for archive in GameArchives.names { try Data().write(to: data.appendingPathComponent("main/" + archive)) }
            model = LauncherModel()
            model.onboard = false; model.dataPath = data.path; model.installedEngines = [.original]; model.settings.engine = .original
            model.settings.checkUpdatesAutomatically = false; model.settings.introFilmsPlayed = true
            let bundle = model.gameBundle, game = GameEngine.original.executable(in: bundle)
            folders = [data, bundle, demos, end, seen]
            try files.createDirectory(at: game.deletingLastPathComponent(), withIntermediateDirectories: true)
            let ending = endsItself ? "exec /bin/sleep \"$(/bin/cat stand-in-end)\"" : "while [ ! -e stand-in-end ]; do /bin/sleep 0.02; done\nexit \"$(/bin/cat stand-in-end)\""
            try Data("#!/bin/sh\n{ printf '%s\\n' \"$@\"; /bin/ls -A main/demos; /bin/cat main/demos/.unbound-watching/*; } > stand-in-seen 2>/dev/null\n\(ending)\n".utf8).write(to: game)
            try files.setAttributes([.posixPermissions: 0o755], ofItemAtPath: game.path)
        }
        func remove() {
            model.attachmentTask?.cancel()
            for folder in folders { try? FileManager.default.removeItem(at: folder) }
        }
        /// Watches `file` from its page, and leaves the launcher as the game's start does.
        func watch(_ file: URL, at time: Int? = nil, reading: RecordingReading) throws {
            if !endsItself { try? FileManager.default.removeItem(at: end) }
            try? FileManager.default.removeItem(at: seen)
            model.libraryTab = .demos; model.page = .library; model.loadMedia()
            var page = RecordingsModel.Page(file: RecordingFile(url: file))
            page.reading = reading; page.content = RecordingPage(reading, weapons: .bundled); page.round = .init(part: 0, number: 1)
            model.recordings.page = page
            model.watch(file, at: time)
            model.recordings.close(); model.selectedMedia = nil; model.page = .home
        }
        func waitForEnd() async throws {
            for _ in 0..<1000 where model.gameRunning { try await Task.sleep(for: .milliseconds(10)) }
        }
        func waitUntilSeen() async throws {
            for _ in 0..<500 where !FileManager.default.fileExists(atPath: seen.path) { try await Task.sleep(for: .milliseconds(10)) }
            try await Task.sleep(for: .milliseconds(150))
        }
        /// The game ends between the launcher's two questions of one look.
        func endInsideNextLook(code: Int) {
            model.findApplications = { [weak self] _ in
                guard let self, let engine = self.model.engine else { return [] }
                try? Data("\(code)".utf8).write(to: self.end)
                for _ in 0..<500 where engine.isRunning { usleep(10_000) }
                return []
            }
        }
    }
    private static let madeUpReading = RecordingReading(.init(output: Data(#"{"format":1,"readable":true,"stopped":"end","edition":"original","version":"1.3","length":9000,"players":[],"parts":[{"map":"mp_toujane","mode":"sd","server":"","start":0,"end":9000,"recorder":null,"rounds":[{"number":1,"start":0,"end":8000,"until":9000,"allies":1,"axis":0}],"kills":[],"killCams":[],"scoreboard":null}]}"#.utf8), status: 0))

    @MainActor private static func gameEndsDuringLook() async throws -> Bool {
        let game = try StandInGame(), model = game.model, file = game.demos.appendingPathComponent("look.dm_1")
        defer { game.remove() }
        try Data("recording".utf8).write(to: file)
        var failures = 0
        func expect(_ good: Bool, _ result: String) {
            if !good { failures += 1 }
            print("\(good ? "PASS" : "FAIL"): \(result)")
        }
        for code in [0, 1] {
            game.endInsideNextLook(code: code)
            try game.watch(file, reading: madeUpReading)
            expect(model.gameRunning, "The stand-in game runs (\(model.launchProblem?.message ?? "started"), \(model.mediaMessage ?? "no message")).")
            try await game.waitForEnd()
            expect(!model.gameRunning && model.page == .library && model.recordings.page?.file.url == file && model.notice.isEmpty,
                   "A game that ends with \(code) while the launcher looks counts as a normal end, and the recording's page is back.")
        }
        game.endInsideNextLook(code: 9)
        try game.watch(file, reading: madeUpReading)
        try await game.waitForEnd()
        expect(!model.gameRunning && model.page == .home && model.notice.hasPrefix("The game closed unexpectedly"), "One that ends with 9 there is still told as a crash.")
        return failures == 0
    }

    /// A game the launcher only finds running, as the system would tell of it.
    private final class FoundGame: NSRunningApplication, @unchecked Sendable {
        let pid: pid_t, executable: URL
        nonisolated(unsafe) var ended = false
        init(pid: pid_t, executable: URL) { self.pid = pid; self.executable = executable; super.init() }
        override var processIdentifier: pid_t { pid }
        override var executableURL: URL? { executable }
        override var isTerminated: Bool { ended }
    }

    /// The launcher's own game and one started by hand, ending in both orders. Only the first has an exit code.
    @MainActor private static func twoGames() async throws -> Bool {
        let game = try StandInGame(), model = game.model, files = FileManager.default, file = game.demos.appendingPathComponent("two.dm_1")
        let report = model.home.appendingPathComponent("cod2_crash_987654.txt")
        defer { game.remove(); try? files.removeItem(at: report) }
        try Data("recording".utf8).write(to: file)
        var failures = 0
        func expect(_ good: Bool, _ result: String) {
            if !good { failures += 1 }
            print("\(good ? "PASS" : "FAIL"): \(result)")
        }
        func crash() throws { try Data("made-up report".utf8).write(to: report) }
        for (own, ownFirst, other) in [(0, true, "crash"), (0, false, "crash"), (1, true, "crash"), (0, true, "end"), (0, false, "end"), (9, true, "end"), (9, false, "end")] {
            try? files.removeItem(at: report)
            model.notice = ""; model.crashReport = nil
            let found = FoundGame(pid: 987_654, executable: GameEngine.original.executable(in: model.gameBundle))
            try game.watch(file, reading: madeUpReading)
            model.findApplications = { _ in [found] }
            try await Task.sleep(for: .milliseconds(600))
            func endOwn() async throws {
                try Data("\(own)".utf8).write(to: game.end)
                for _ in 0..<500 where model.engine != nil { try await Task.sleep(for: .milliseconds(10)) }
            }
            func endOther() throws { if other == "crash" { try crash() }; found.ended = true }
            if ownFirst { try await endOwn() } else { try endOther() }
            try await Task.sleep(for: .milliseconds(600))
            let waited = model.gameRunning
            if ownFirst { try endOther() } else { try await endOwn() }
            try await game.waitForEnd()
            let order = ownFirst ? "the launcher's game ends with \(own), then the other one" : "the other game ends first, then the launcher's with \(own)"
            if other == "crash" || own == 9 {
                expect(waited && !model.gameRunning && model.notice.hasPrefix("The game closed unexpectedly") && (own == 9 || model.crashReport?.lastPathComponent == report.lastPathComponent) && model.page == .home,
                       "Two games, \(order)\(other == "crash" ? " crashes" : ""): told as a crash (\(model.notice)).")
            } else {
                expect(waited && !model.gameRunning && model.notice.isEmpty && model.recordings.page?.file.url == file, "Two games, \(order): a normal end (\(model.notice)).")
            }
            model.recordings.close()
        }
        // An old report says nothing about a later game that ran alone.
        model.findApplications = { _ in [] }; model.notice = ""; model.crashReport = nil
        try game.watch(file, reading: madeUpReading); try crash()
        try Data("0".utf8).write(to: game.end); try await game.waitForEnd()
        expect(!model.gameRunning && model.notice.isEmpty, "A game that ran alone and ended normally is a normal end again.")
        return failures == 0
    }

    /// What the launcher says about a running game goes when that game has closed.
    @MainActor private static func noticeGoesWithGame() async throws -> Bool {
        let game = try StandInGame(), model = game.model, file = game.demos.appendingPathComponent("notice.dm_1")
        defer { game.remove() }
        try Data("recording".utf8).write(to: file)
        var failures = 0
        func expect(_ good: Bool, _ result: String) {
            if !good { failures += 1 }
            print("\(good ? "PASS" : "FAIL"): \(result)")
        }
        func end() async throws { try Data("0".utf8).write(to: game.end); try await game.waitForEnd() }
        model.linkAttempts = 2
        try game.watch(file, reading: madeUpReading)
        try model.openLink(LaunchLink.direct("127.0.0.1:28960", password: ""))
        for _ in 0..<4500 where model.notice.isEmpty { try await Task.sleep(for: .milliseconds(10)) }
        let said = model.notice
        try await end()
        expect(said.hasPrefix("The game hasn't finished starting") && model.notice.isEmpty, "A link the game couldn't take yet: the notice goes with the game (\(said) | \(model.notice)).")
        try game.watch(file, reading: madeUpReading)
        model.openDemo(file)
        let blocked = model.notice
        try await end()
        expect(blocked == "Close the game before watching a recording." && model.notice.isEmpty, "So does the one about a recording that has to wait (\(model.notice)).")
        try game.watch(file, reading: madeUpReading)
        model.notice = "Could not save your server library."
        try await end()
        expect(model.notice == "Could not save your server library.", "A notice about something else stays.")
        model.notice = ""
        return failures == 0
    }

    /// A game that closes right after a join offers the join again; a crash, Quit Game and a longer game don't.
    @MainActor private static func joinAgain() async throws -> Bool {
        let game = try StandInGame(), model = game.model, address = "127.0.0.1:28960"
        defer { game.remove() }
        model.library.cache = [GameServer(address: address, fields: ["sv_hostname": "^1Northern ^7Lights"], ping: 9, players: [])]
        var failures = 0
        func expect(_ good: Bool, _ result: String) {
            if !good { failures += 1 }
            print("\(good ? "PASS" : "FAIL"): \(result)")
        }
        func start(_ how: () -> Void) async throws {
            how()
            for _ in 0..<500 where !model.gameRunning { try await Task.sleep(for: .milliseconds(10)) }
        }
        func end(_ code: Int) async throws { try Data("\(code)".utf8).write(to: game.end); try await game.waitForEnd() }
        try await start { model.join(address, source: .list) }
        let offeredWhilePlaying = model.joinAgainAddress != nil
        try await end(0)
        expect(!offeredWhilePlaying && model.notice == "The game closed a few seconds after it joined “Northern Lights”." && model.joinAgainAddress == address, "A game that closed right after a join offers Join Again (\(model.notice)).")
        try await start { model.join(model.joinAgainAddress ?? "", source: .list) }
        expect(model.gameRunning && model.notice.isEmpty && model.joinAgainAddress == nil, "Join Again joins, and the notice goes.")
        try await end(9)
        expect(model.notice.hasPrefix("The game closed unexpectedly") && model.joinAgainAddress == nil, "A crash after a join keeps its own notice.")
        try await start { model.join(address, source: .list) }
        model.gameQuitHere = true
        try await end(0)
        expect(model.notice.isEmpty && model.joinAgainAddress == nil, "Quit Game in the launcher offers nothing (\(model.notice)).")
        try await start { model.launch() }
        try await end(0)
        expect(model.notice.isEmpty, "Neither does a game that joined nothing (\(model.notice)).")
        return failures == 0
    }

    /// One file gone from the folder, the folder gone, and the file back again.
    @MainActor private static func missingFile() async throws -> Bool {
        let game = try StandInGame(), model = game.model, files = FileManager.default
        defer { game.remove() }
        let folder = URL(fileURLWithPath: model.dataPath), file = folder.appendingPathComponent("main/iw_04.iwd"), aside = folder.appendingPathExtension("aside")
        defer { try? files.removeItem(at: aside) }
        var failures = 0
        func expect(_ good: Bool, _ result: String) {
            if !good { failures += 1 }
            print("\(good ? "PASS" : "FAIL"): \(result)")
        }
        try files.removeItem(at: file)
        model.launch()
        let named = "This file is missing: main/iw_04.iwd. Copy it from your disc or let Steam verify the game, then check again."
        expect(!model.gameRunning && model.launchProblem == .filesMissing(folder.path, ["main/iw_04.iwd"]) && model.launchProblem?.message == named,
               "Launch names the file that is gone (\(model.launchProblem?.message ?? "no problem")).")
        try Data().write(to: file)
        model.fixLaunchProblem()
        expect(model.gameRunning && model.launchProblem == nil, "Check Again starts the game once the file is back.")
        try Data("0".utf8).write(to: game.end); try await game.waitForEnd()
        try files.moveItem(at: folder, to: aside)
        model.launch()
        expect(model.launchProblem == .dataMissing(folder.path), "A folder that is gone is still told as moved (\(model.launchProblem?.message ?? "no problem")).")
        try files.createDirectory(at: folder.appendingPathComponent("main"), withIntermediateDirectories: true)
        model.dismissSheet(); model.launchProblem = nil
        model.launch()
        expect(model.launchProblem == .dataMissing(folder.path), "So is an empty one left in its place.")
        try files.removeItem(at: folder); try files.moveItem(at: aside, to: folder)
        model.dismissSheet(); model.launchProblem = nil
        return failures == 0
    }

    /// The start after a launcher that ended during a game: macOS makes no window, so the launcher asks for it.
    /// The stand-in window is see-through and off the screen.
    @MainActor private static func windowAtStart() async throws -> Bool {
        let game = try StandInGame(), model = game.model, file = game.demos.appendingPathComponent("window.dm_1")
        defer { game.remove() }
        try Data("recording".utf8).write(to: file)
        let window = NSWindow(contentRect: .init(x: -20_000, y: -20_000, width: 10, height: 10), styleMask: .borderless, backing: .buffered, defer: true)
        window.alphaValue = 0; window.isReleasedWhenClosed = false
        defer { window.orderOut(nil) }
        var opened = 0, failures = 0
        func expect(_ good: Bool, _ result: String) {
            if !good { failures += 1 }
            print("\(good ? "PASS" : "FAIL"): \(result)")
        }
        func start(_ prepare: () -> Void) async throws -> Int {
            window.orderOut(nil); model.launcherWindow = nil; opened = 0
            model.openWindowHandler = { _ in opened += 1; model.launcherWindow = window; window.orderFront(nil) }
            prepare()
            model.showWindowAtStart()
            try await Task.sleep(for: .milliseconds(350))
            return opened
        }
        var times = try await start {}
        expect(times == 1 && window.isVisible, "Without a window at the start the launcher opens it once (\(times)).")
        times = try await start { model.launcherWindow = window; window.orderFront(nil) }
        expect(times == 0, "A window that is there is left alone (\(times)).")
        times = try await start { model.launcherWindow = window }
        expect(times == 1 && window.isVisible, "One that is off the screen comes back (\(times)).")
        times = try await start { model.fastPlay = true }
        model.fastPlay = false
        expect(times == 0, "A start that goes straight to a game shows none first (\(times)).")
        try game.watch(file, reading: madeUpReading)
        times = try await start {}
        expect(model.gameRunning && times == 0 && !window.isVisible, "While a game runs the window stays hidden (\(times)).")
        try Data("0".utf8).write(to: game.end); try await game.waitForEnd()
        expect(!model.gameRunning && opened == 1 && window.isVisible, "When that game closes the window comes, also if macOS never made one (\(opened)).")
        return failures == 0
    }

    /// The game takes a recording's name as one word. One with a space is watched from a copy that Library never
    /// shows and that goes with the game; the player's own files stay as they are.
    @MainActor private static func recordingWithSpace() async throws -> Bool {
        let game = try StandInGame(), model = game.model, files = FileManager.default
        defer { game.remove() }
        let night = game.demos.appendingPathComponent("harbor night.dm_1"), own = game.demos.appendingPathComponent("harbor_night.dm_1")
        try Data("the night".utf8).write(to: night)
        try Data("another match".utf8).write(to: own)
        try files.setAttributes([.modificationDate: Date(timeIntervalSince1970: 1_790_000_000)], ofItemAtPath: night.path)
        let copy = game.demos.appendingPathComponent(".unbound-watching/recording.dm_1")
        var failures = 0
        func expect(_ good: Bool, _ result: String) {
            if !good { failures += 1 }
            print("\(good ? "PASS" : "FAIL"): \(result)")
        }
        func names() -> [String] { ((try? files.contentsOfDirectory(atPath: game.demos.path)) ?? []).sorted() }
        func whole() -> Bool {
            (try? String(contentsOf: night, encoding: .utf8)) == "the night" && (try? String(contentsOf: own, encoding: .utf8)) == "another match"
        }
        func end(_ code: Int) async throws { try Data("\(code)".utf8).write(to: game.end); try await game.waitForEnd() }

        for (code, words) in [(0, "a normal end"), (139, "a crash")] {
            try game.watch(night, at: 73_000, reading: madeUpReading)
            try await game.waitUntilSeen()
            let seen = (try? String(contentsOf: game.seen, encoding: .utf8)) ?? ""
            expect(model.gameRunning && seen.contains("+demo\n.unbound-watching/recording\n73000\n") && seen.hasSuffix("the night"),
                   "The game plays the recording with a space, from the time asked for (\(model.launchProblem?.message ?? "started")).")
            model.libraryTab = .demos; model.loadMedia()
            expect(model.media.map(\.url.lastPathComponent).sorted() == ["harbor night.dm_1", "harbor_night.dm_1"], "Library lists only the player's recordings meanwhile.")
            try await end(code)
            expect(!model.gameRunning && names() == ["harbor night.dm_1", "harbor_night.dm_1"] && whole(), "After \(words) the copy is gone, and both recordings are whole.")
            if code == 0 {
                expect(model.page == .library && model.recordings.page?.file.url == night && model.recordings.page?.round == .init(part: 0, number: 1),
                       "The page that comes back is the player's recording's.")
            }
            model.dismissSheet(); model.notice = ""
        }

        // The launcher was closed or crashed meanwhile. Its next start clears the copy and nothing else.
        func left() throws {
            try files.createDirectory(at: copy.deletingLastPathComponent(), withIntermediateDirectories: true)
            try Data("the night".utf8).write(to: copy)
        }
        try left()
        let next = LauncherModel()
        next.settings.checkUpdatesAutomatically = false
        next.boot(); next.attachmentTask?.cancel()
        expect(names() == ["harbor night.dm_1", "harbor_night.dm_1"] && whole(), "The next start clears a copy that was left.")

        // A start that fails leaves none either, and Finder's Open With on a recording in the folder plays that one.
        model.settings.advanced = "com_hunkMegs"
        try game.watch(night, reading: madeUpReading)
        expect(!model.gameRunning && names() == ["harbor night.dm_1", "harbor_night.dm_1"], "A start that fails leaves no copy.")
        model.settings.advanced = ""; model.dismissSheet(); model.launchProblem = nil
        try? files.removeItem(at: game.seen)
        model.openDemo(night)
        try await game.waitUntilSeen()
        expect(((try? String(contentsOf: game.seen, encoding: .utf8)) ?? "").hasSuffix("the night"), "Opening the recording from Finder plays it (\(model.mediaMessage ?? "started")).")
        try await end(0)
        expect(names() == ["harbor night.dm_1", "harbor_night.dm_1"] && whole(), "And leaves no copy.")
        return failures == 0
    }

    @MainActor private static func randomGameEnds(_ count: Int) async throws -> Bool {
        let game = try StandInGame(endsItself: true), model = game.model, file = game.demos.appendingPathComponent("many.dm_1")
        defer { game.remove() }
        try Data("recording".utf8).write(to: file)
        var ends = 0, stayed = 0
        // The look asks the system for the running programs; with the real game's look that took a few milliseconds.
        let slow = UInt32(ProcessInfo.processInfo.environment["COD2_TEST_LOOK_MICROSECONDS"] ?? "0") ?? 0
        let find = model.findApplications
        model.findApplications = { if slow > 0 { usleep(slow) }; return find($0) }
        for _ in 0..<count {
            try Data(String(format: "%.4f", Double.random(in: 0.05...0.55)).utf8).write(to: game.end)
            try game.watch(file, reading: madeUpReading)
            guard model.gameRunning else { print("FAIL: the stand-in game did not start (\(model.notice))"); return false }
            try await game.waitForEnd()
            guard !model.gameRunning else { print("FAIL: the stand-in game did not end"); return false }
            ends += 1
            if model.page != .library || model.recordings.page?.file.url != file { stayed += 1 }
        }
        print("\(stayed == 0 ? "PASS" : "FAIL"): \(ends) games ended at random moments, look slowed by \(slow) µs: \(ends - stayed) came back to the recording's page, \(stayed) stayed on Home.")
        return stayed == 0
    }

    /// Settings › Game Data stands open while the game downloads: its list is read again when the game
    /// ends and when the launcher comes to the front.
    @MainActor private static func serverDownloads() async throws -> Bool {
        let model = LauncherModel(), window = NSWindow(contentRect: .init(x: 0, y: 0, width: 700, height: 700), styleMask: .borderless, backing: .buffered, defer: true)
        window.isReleasedWhenClosed = false
        window.contentView = NSHostingView(rootView: GameDataPane(model: model))
        window.contentView?.layoutSubtreeIfNeeded()
        defer { window.contentView = nil; window.close() }
        var record = "cod2-unbound-downloads 1\n", failures = 0
        func download(_ name: String) throws {
            let folder = model.home.appendingPathComponent("main")
            try FileManager.default.createDirectory(at: folder, withIntermediateDirectories: true)
            try Data(name.utf8).write(to: folder.appendingPathComponent(name))
            record += "\(name.utf8.count) main/\(name)\n"
            try Data(record.utf8).write(to: model.home.appendingPathComponent("server-downloads.txt"))
        }
        func expect(_ count: Int, _ result: String) async throws {
            for _ in 0..<40 where model.serverDownloads.count != count { try await Task.sleep(for: .milliseconds(50)) }
            let good = model.serverDownloads.count == count
            if !good { failures += 1 }
            print("\(good ? "PASS" : "FAIL"): \(result) (\(model.serverDownloads.count) of \(count) listed)")
        }
        try download("first_map.iwd")
        model.refreshServerDownloads()
        try await expect(1, "Server downloads lists a downloaded map.")
        model.gameRunning = true
        try await Task.sleep(for: .milliseconds(100))
        try download("second_map.iwd")
        model.gameRunning = false
        try await expect(2, "Server downloads is read again when the game ends.")
        try download("third_map.iwd")
        NotificationCenter.default.post(name: NSApplication.didBecomeActiveNotification, object: NSApplication.shared)
        try await expect(3, "Server downloads is read again when the launcher comes to the front.")
        return failures == 0
    }

    @MainActor private static func homeIdle() async throws {
        let model = LauncherModel()
        model.settings.checkUpdatesAutomatically = false
        model.installedEngines = Set(GameEngine.allCases)
        model.boot()
        defer { model.attachmentTask?.cancel() }
        guard let session = model.configStudio, let main = try session.readActive() else {
            fatalError("Home requires a migrated test loadout")
        }
        var runningPublications = 0
        let subscription = model.$gameRunning.dropFirst().sink { _ in runningPublications += 1 }
        try await Task.sleep(for: .milliseconds(850))
        subscription.cancel()
        let pollIsQuiet = runningPublications == 0
        print(pollIsQuiet ? "PASS: the idle game monitor does not publish an unchanged running state."
                          : "FAIL: the idle game monitor published an unchanged running state \(runningPublications) times.")

        func document(_ size: String, player: String = "Practice Player") -> ConfigDocument {
            ConfigDocument(data: Data("seta r_mode \"\(size)\"\nseta r_monitor 2\nseta name \"\(player)\"\n".utf8), dialect: session.configDialect)
        }
        func expect(_ name: String, _ size: String, _ id: String) {
            precondition(model.nextGameLoadoutName == name && model.playerPlateDetail == "\(name) loadout"
                         && model.nextGameResolution.value == size
                         && model.loadoutChoices.contains { $0.id == id && $0.inUse && $0.resolution == size })
        }
        let practice = try session.createProfile(id: "Practice", displayName: "Practice", document: document("1280x720"))
        model.useLoadoutForNextGame(practice.profile.id)
        expect("Practice", "1280x720", practice.profile.id)
        for _ in 0..<20 where model.playerName != "Practice Player" { await Task.yield() }
        precondition(model.playerName == "Practice Player")
        print("PASS: choosing a loadout updates Home's menu, next-game resolution and player plate.")

        model.studio.loadCatalogNow()
        guard let mode = model.studio.spec(named: "r_mode") else { fatalError("Display resolution missing from the test catalog") }
        model.studio.set(mode, to: "1600x900")
        expect("Practice", "1600x900", practice.profile.id)
        print("PASS: a saved Config Studio edit updates Home's active loadout resolution.")

        // Browsing another loadout in Studio must not change Home's idea of the active one.
        try session.focus(main.profile.id)
        let target = try session.readImportTarget(id: practice.profile.id)
        _ = try session.commitReviewedImport(id: target.profile.id, displayName: "Imported Practice",
            document: document("1920x1080", player: "Imported Player"), expected: target.version,
            metadata: ConfigStudioMetadata(displayName: "Imported Practice"))
        expect("Imported Practice", "1920x1080", practice.profile.id)
        for _ in 0..<20 where model.playerName != "Imported Player" { await Task.yield() }
        precondition(model.playerName == "Imported Player")
        print("PASS: a reviewed import updates Home even while Studio is showing another loadout.")

        try session.reconcileGames([42])
        let cfg = model.home.appendingPathComponent("main/players/Practice/config_mp.cfg")
        try document("2560x1440", player: "Returning Player").serialized().write(to: cfg, options: .atomic)
        let readsPublishedValue = model.nextGameResolution.value == "1920x1080"
            && model.loadoutChoices.first(where: { $0.id == practice.profile.id })?.resolution == "1920x1080"
        print(readsPublishedValue ? "PASS: Home getters use the last published values until session reconciliation."
                                  : "FAIL: Home getters re-read a config that the session has not reconciled.")
        var homePublications = 0
        let homeSubscription = model.objectWillChange.sink { _ in homePublications += 1 }
        try session.reconcileGames([])
        homeSubscription.cancel()
        let publishedGameChange = homePublications > 0
        expect("Imported Practice", "2560x1440", practice.profile.id)
        for _ in 0..<20 where model.playerName != "Returning Player" { await Task.yield() }
        precondition(model.playerName == "Returning Player")
        print(publishedGameChange ? "PASS: the game-exit reconciliation publishes the updated values to Home."
                                  : "FAIL: the game-exit reconciliation did not notify Home.")

        model.settings.fullscreen = "exclusive"
        precondition(model.gameMonitor == 2)
        model.settings.fullscreen = "windowed"
        model.mainDisplay = MainDisplay(name: "Fixture", nativeWidth: 1920, nativeHeight: 1080)
        precondition(model.settings.fullscreen == "windowed" && model.nextGameResolution.value == "2560x1440"
                     && model.nextGameResolution.used == "1920x1080" && model.gameMonitor == 0)
        model.mainDisplay = MainDisplay(name: "Fixture", nativeWidth: 2560, nativeHeight: 1440)
        precondition(model.nextGameResolution.used == nil)
        print("PASS: Home follows the chosen screen mode and the display's available resolutions.")

        model.settings.engine = .original
        precondition(model.chosenEngine == .original && session.configDialect == .stock)
        expect("Imported Practice", "2560x1440", practice.profile.id)
        print("PASS: Settings' game version and Home's loadout presentation follow the same dialect.")

        let server = GameServer(address: "127.0.0.1:28962", fields: ["shortversion": "1.4.6.8"], ping: 20, players: [])
        model.servers = [server]
        model.alwaysUseServerVersion = true
        let link = try LaunchLink.direct(server.address)
        // Without a stored key the launcher asks for one; Save and Join stores it and the same join goes on.
        precondition(!model.admit(link))
        guard case .joinKey(let request)? = model.sheet else { fatalError("A join without a CD key must ask for it") }
        precondition(model.saveKeyAndJoin("0000 0000 0000 0000 86D0", request) != nil && !KeyStore.hasValidKey(at: model.preferences))
        model.dismissSheet()
        try KeyStore.save("000000000000000086D3", at: model.preferences)
        precondition(model.admit(link))
        precondition(model.chosenEngine == .cod2x && session.configDialect == .cod2x)
        expect("Imported Practice", "2560x1440", practice.profile.id)
        model.gameRunning = true
        model.gameRunning = false
        for _ in 0..<20 where model.matchEngine != nil { await Task.yield() }
        precondition(model.chosenEngine == .original && session.configDialect == .stock)
        expect("Imported Practice", "2560x1440", practice.profile.id)
        print("PASS: Home follows the one-match server version and returns to the Settings version on exit.")
        if !pollIsQuiet || !readsPublishedValue || !publishedGameChange { exit(1) }
    }

    @MainActor private static func rememberedSteamData() throws -> Bool {
        let files = FileManager.default
        let home = LauncherHome()
        let folder = URL(fileURLWithPath: NSHomeDirectory()).appendingPathComponent("saved-game")
        let main = folder.appendingPathComponent("main")
        let marker = folder.appendingPathComponent(".DepotDownloader")
        let saved = URL(fileURLWithPath: home).appendingPathComponent("data-path.txt")
        let complete = saved.deletingLastPathComponent().appendingPathComponent(".launcher-setup-complete")
        let downloadNote = saved.deletingLastPathComponent().appendingPathComponent("steam-download.json")
        defer {
            try? files.removeItem(at: folder)
            try? files.removeItem(at: saved)
            try? files.removeItem(at: complete)
            try? files.removeItem(at: downloadNote)
        }
        try files.createDirectory(at: main, withIntermediateDirectories: true)
        try files.createDirectory(at: marker, withIntermediateDirectories: true)
        for archive in GameArchives.names { try Data().write(to: main.appendingPathComponent(archive)) }
        let savedPath = Data((folder.path + "\n").utf8)
        try savedPath.write(to: saved)

        let first = LauncherModel()
        precondition(first.onboard && first.dataPath.isEmpty && first.attemptedDataPath == folder.path
                     && first.dataError == LauncherModel.steamUnfinishedMessage && first.dataIsUnfinishedSteam)
        precondition(!first.chooseData(folder) && first.dataIsUnfinishedSteam)
        first.useGameData(folder)
        precondition(first.dataChangeError == LauncherModel.steamUnfinishedMessage && first.dataPath.isEmpty)
        print("PASS: a new folder with a download marker still needs Finish the Download in Setup and is rejected in Settings.")

        try Data().write(to: complete)
        try JSONEncoder().encode(SteamUnfinished(folder: folder.path, language: "english")).write(to: downloadNote)
        let installed = LauncherModel()
        installed.refreshAttention()
        installed.refreshGameData()
        let storedPath = try Data(contentsOf: saved)
        let kept = !installed.onboard && installed.page == .home && installed.dataPath == folder.path
            && !installed.dataMissing && installed.dataError.isEmpty && installed.notice.isEmpty
            && installed.gameData.found && installed.steamUnfinished == nil
            && storedPath == savedPath && files.fileExists(atPath: marker.path) && files.fileExists(atPath: downloadNote.path)
        print(kept ? "PASS: a complete remembered Steam folder stays on Home with its download marker in place."
                   : "FAIL: a complete remembered Steam folder did not stay ready on Home.")

        try files.removeItem(at: main.appendingPathComponent(GameArchives.names.last!))
        let damaged = LauncherModel()
        precondition(damaged.onboard && damaged.dataPath.isEmpty && damaged.attemptedDataPath == folder.path
                     && damaged.dataIsUnfinishedSteam)
        print("PASS: a remembered Steam folder missing an archive still needs Setup.")
        return kept
    }

    @MainActor private static func serverVersions() throws -> Bool {
        let model = LauncherModel(snapshot: true)
        model.onboard = false
        model.keyVerified = true
        let original = GameServer(address: "127.0.0.1:28961", fields: ["shortversion": "1.3"], ping: 20, players: [])
        let cod2x = GameServer(address: "127.0.0.1:28962", fields: ["shortversion": "1.4.6.8"], ping: 20, players: [])
        model.servers = [original, cod2x]
        model.settings.engine = .cod2x
        let originalLink = try LaunchLink.direct(original.address)
        let cod2xLink = try LaunchLink.direct(cod2x.address)

        var compatible = true
        for always in [false, true] {
            model.alwaysUseServerVersion = always
            let admitted = model.admit(originalLink)
            let kept = admitted && model.sheet == nil && model.matchEngine == nil
                && model.chosenEngine == .cod2x && model.launchEngine(for: original) == .cod2x
            print(kept ? "PASS: CoD2x joins Original 1.3 without a switch (saved preference: \(always))."
                       : "FAIL: CoD2x did not keep its version on Original 1.3 (saved preference: \(always)).")
            compatible = compatible && kept
            model.dismissSheet()
        }

        model.settings.engine = .original
        model.alwaysUseServerVersion = false
        precondition(!model.admit(cod2xLink) && model.launchEngine(for: cod2x) == .cod2x)
        guard case .switchVersion(let request)? = model.sheet else { fatalError("An Original 1.3 player must be asked to switch to CoD2x") }
        model.joinWithServerVersion(request, dontAskAgain: true)
        precondition(model.chosenEngine == .cod2x && model.alwaysUseServerVersion && model.normalEngine == .original)
        precondition(model.admit(originalLink) && model.matchEngine == nil && model.chosenEngine == .original)
        precondition(model.admit(cod2xLink) && model.sheet == nil && model.chosenEngine == .cod2x)
        print("PASS: Original 1.3 asks before switching to CoD2x, remembers the preference, and clears the switch on another server.")

        // A server can restart with another edition at the same address before launch.
        model.servers = [original, GameServer(address: cod2x.address, fields: original.fields, ping: 20, players: [])]
        let cleared = model.admit(cod2xLink) && model.matchEngine == nil && model.chosenEngine == .original
        print(cleared ? "PASS: a stale one-match switch is cleared when its server changes edition."
                      : "FAIL: a stale one-match switch survived a server edition change.")

        model.launch()
        model.servers = [original, cod2x]
        model.installedEngines = [.original]
        let missing = !model.admit(cod2xLink) && model.sheet == nil && model.launchEngine(for: cod2x) == .original
            && model.notice == "This server runs CoD2x, which this copy of CoD2 Unbound doesn’t include. Reinstall the app to get it."
        print(missing ? "PASS: a build without CoD2x keeps the existing missing-edition message."
                      : "FAIL: a build without CoD2x did not show the existing missing-edition message.")
        return compatible && cleared && missing
    }

    /// A list with one release for this Mac, as GitHub gives it.
    private static func releaseList(_ version: String) -> Data {
        let files = [AppUpdate.archiveName(version), "SHA256SUMS"].map { #"{"name":"\#($0)","size":9,"browser_download_url":"\#(AppUpdate.downloads)v\#(version)/\#($0)"}"# }
        return Data(##"[{"tag_name":"v\##(version)","body":"Maps.\n### New\n- A longer list of maps.","html_url":"https://github.com/cod2unbound/cod2-unbound/releases/tag/v\##(version)","assets":[\##(files.joined(separator: ","))]}]"##.utf8)
    }
    private static func answering(_ list: Data) -> AppUpdate.FeedFetch {
        { request in
            (request.url == ReleaseNotes.url ? list : Data("{}".utf8),
             HTTPURLResponse(url: request.url!, statusCode: 200, httpVersion: nil, headerFields: nil)!)
        }
    }
    @MainActor private static func foundUpdateAcrossOpenings() async throws {
        let first = LauncherModel()
        var notices: [String] = []
        first.onUpdateReady = { version, _ in notices.append(version) }
        first.checkUpdates(automatic: true, using: answering(releaseList("9.0.0")))
        await first.updateTask?.value
        precondition(first.updateOffer?.version == "9.0.0" && notices == ["9.0.0"], "the first opening finds 9.0.0")
        let checked = first.lastUpdateCheck

        let second = LauncherModel()
        precondition(second.updateState == .ready(version: "9.0.0", installable: true) && second.updateOffer == first.updateOffer
                     && second.updateNotes == first.updateNotes && !second.updateNotes.isEmpty && second.releaseURL == first.releaseURL,
                     "the next opening must offer it again: \(second.updateState)")
        precondition(second.updateTask == nil && abs(second.lastUpdateCheck!.timeIntervalSince(checked!)) < 0.001, "without asking for the list")
        print("PASS: a found update is offered again by the next opening, which asks nobody")
        second.onUpdateReady = { version, _ in notices.append(version) }
        second.checkUpdates(automatic: true, using: answering(releaseList("9.0.0")))
        await second.updateTask?.value
        precondition(notices == ["9.0.0"], "the notice for one version comes once: \(notices)")

        // Install asks first. A list that can't be had, and one without the version, install nothing.
        let unwanted: AppUpdate.AssetFetch = { _, _ in fatalError("nothing may be downloaded") }
        second.updateList = { _ in throw URLError(.notConnectedToInternet) }
        second.requestUpdateInstallation(fetch: unwanted)
        await second.updateTask?.value
        precondition(second.updateError && second.updateFailedStage == .install && second.updateOffer?.version == "9.0.0"
                     && second.updateMessage == AppUpdate.message(AppUpdate.Failure.download), second.updateMessage)
        second.updateList = answering(Data("[]".utf8))
        second.requestUpdateInstallation(fetch: unwanted)
        await second.updateTask?.value
        precondition(second.updateError && second.updateFailedStage == .install && second.updateOffer == nil && second.library.foundUpdate == nil
                     && second.updateMessage == "Version 9.0.0 is no longer offered, so nothing was installed. Your current version keeps working.",
                     second.updateMessage)
        let third = LauncherModel()
        precondition(third.updateState == .notChecked && third.updateOffer == nil, "a release that was taken back is forgotten: \(third.updateState)")
        print("PASS: Install asks for the list first: nothing is fetched without it or for a release that was taken back")

        // A newer one since: that is the one Install fetches.
        third.checkUpdates(automatic: false, using: answering(releaseList("9.0.0")))
        await third.updateTask?.value
        third.updateList = answering(releaseList("9.0.1"))
        third.requestUpdateInstallation(fetch: { _, request in
            precondition(request.url!.absoluteString.contains("9.0.1"), "Install must fetch what the list offers now: \(request.url!)")
            throw URLError(.cannotConnectToHost)
        })
        await third.updateTask?.value
        precondition(third.updateError && third.updateOffer?.version == "9.0.1" && third.library.foundUpdate?.version == "9.0.1")
        // The installed version has caught up.
        third.library.foundUpdate?.version = third.version
        third.saveLibrary()
        let caughtUp = LauncherModel()
        precondition(caughtUp.updateState == .notChecked && caughtUp.library.foundUpdate == nil && caughtUp.updateOffer == nil, "\(caughtUp.updateState)")
        let stored = try String(contentsOf: caughtUp.home.appendingPathComponent("launcher-library.json"), encoding: .utf8)
        precondition(!stored.contains("foundUpdate"), "and nothing of it stays on the disk")
        print("PASS: Install takes the newest release listed, and an update is forgotten once it is installed")
    }

    @MainActor private static func updateWithHostedServer(feed: URL, game: URL) async throws {
        precondition(feed.scheme == "http" && feed.host == "127.0.0.1")
        let model = LauncherModel()
        // Ten newer releases without a file for a Mac: no update and no error.
        let others = (0..<10).map { #"{"tag_name":"v9.1.\#($0)","assets":[{"name":"CoD2-Unbound-9.1.\#($0)-windows-x64-setup.exe"}]}"# }
        let list = Data(("[" + others.joined(separator: ",") + "]").utf8)
        model.checkUpdates(automatic: false, using: { request in
            (request.url == ReleaseNotes.url ? list : Data("{}".utf8),
             HTTPURLResponse(url: request.url!, statusCode: 200, httpVersion: nil, headerFields: nil)!)
        })
        await model.updateTask?.value
        precondition(model.updateWasChecked && !model.updateError && model.updateOffer == nil && model.availableVersion == nil
            && model.lastUpdateCheck != nil && model.updateMessage.hasPrefix("You’re up to date"), model.updateMessage)
        print("PASS: ten releases without a file for a Mac: no update, no error.")
        model.hosting.gameBundle = game
        let fixtureData = ProcessInfo.processInfo.environment["COD2_TEST_HOSTING_GAME_DATA"]
        let data = URL(fileURLWithPath: fixtureData ?? NSHomeDirectory() + "/hosting-test")
        if fixtureData == nil {
            try FileManager.default.createDirectory(at: data.appendingPathComponent("main"), withIntermediateDirectories: true)
            try Data().write(to: data.appendingPathComponent("main/iw_00.iwd"))
        }
        model.dataPath = data.path
        defer { model.hosting.stopAllAndWait() }
        func startServer(_ name: String) async throws -> HostedServer {
            var fixture = HostedServer.new(name: name, engine: .original)
            guard let available = (40000...40100).first(where: { HostingModel.portFree($0) }) else {
                fatalError("No loopback fixture port available")
            }
            fixture.port = available
            model.hosting.draft = fixture
            guard let saved = model.hosting.saveDraft() else { fatalError("Fixture server did not save") }
            model.hosting.start(saved)
            for _ in 0..<80 {
                if model.hosting.statuses[saved.id] != nil { return saved }
                try await Task.sleep(for: .milliseconds(100))
            }
            fatalError("Fixture server did not report its player count")
        }
        let saved = try await startServer("Juniper Rifles")
        let players = fixtureData == nil ? 2 : 0
        precondition(model.updateHostedServers.first?.summary == "“Juniper Rifles” · \(players) players")
        model.checkUpdates(automatic: false, using: { request in
            let path = request.url == ReleaseNotes.url ? "releases.json" : "news.json"
            return try await AppUpdate.fetchFeed(URLRequest(url: feed.appendingPathComponent(path)))
        })
        await model.updateTask?.value
        model.updateList = { request in
            try await AppUpdate.fetchFeed(URLRequest(url: feed.appendingPathComponent(request.url == ReleaseNotes.url ? "releases.json" : "none")))
        }
        precondition(model.updateOffer?.version == "9.0.0", "the loopback feed must offer an installable update")
        let port = saved.port
        let asset: AppUpdate.AssetFetch = { session, _ in
            let stopped = await MainActor.run { HostingModel.portFree(port) }
            precondition(stopped, "the first update request must follow server shutdown")
            return try await session.download(from: feed.appendingPathComponent("unavailable"))
        }
        model.gameRunning = true
        model.requestUpdateInstallation(fetch: asset)
        precondition(model.confirmation == nil && !model.installingUpdate && !HostingModel.portFree(port))
        model.gameRunning = false
        model.requestUpdateInstallation(fetch: asset)
        guard let warning = model.confirmation else { fatalError("Install Update did not ask") }
        let playerMessage = players == 0 ? "Nobody is playing right now." : "2 players will be disconnected."
        precondition(warning.title == "Stop “Juniper Rifles” and install the update?"
                     && warning.message.hasPrefix(playerMessage) && !model.installingUpdate)
        print("PASS: loopback feed offered 9.0.0; \(warning.title) \(warning.message)")
        model.confirmation = nil  // Cancel.
        precondition(!HostingModel.portFree(port))
        model.requestUpdateInstallation(fetch: asset)
        model.confirmation?.action()
        model.confirmation = nil
        await model.updateTask?.value
        precondition(model.updateError && HostingModel.portFree(port) && model.hosting.running.isEmpty)
        print("PASS: a running game blocked the request; Cancel kept the server running; confirmation stopped it before the asset request and it stayed stopped after the local feed refused the download")

        _ = try await startServer("Juniper Practice")
        model.requestUpdateInstallation(fetch: asset)
        precondition(model.confirmation?.message.hasPrefix("Nobody is playing right now. The launcher will reopen and your server will stay stopped.") == true,
                     "A single server with a known empty player list must say nobody is playing")
        model.confirmation = nil
        _ = try await startServer("Linden Practice")
        model.requestUpdateInstallation(fetch: asset)
        guard let emptyWarning = model.confirmation else { fatalError("Install Update did not ask") }
        precondition(emptyWarning.title == "Stop 2 servers and install the update?"
                     && emptyWarning.message.contains("“Juniper Practice” · 0 players")
                     && emptyWarning.message.contains("“Linden Practice” · 0 players")
                     && emptyWarning.message.hasSuffix("Nobody is playing right now. The launcher will reopen and your servers will stay stopped."),
                     "Multiple known empty servers must say nobody is playing")
        print("PASS: the confirmation says nobody is playing for one or two known empty servers")
        model.confirmation = nil

        // Only the stand-in server can refuse: a real one given to this test stops when asked.
        guard fixtureData == nil else { return }
        let holdout = try await startServer("Birch Holdouts")
        let unwanted: AppUpdate.AssetFetch = { _, _ in fatalError("nothing may be downloaded while a server still runs") }
        model.requestUpdateInstallation(fetch: unwanted)
        guard let last = model.confirmation else { fatalError("Install Update did not ask") }
        last.action()
        model.confirmation = nil
        precondition(model.installingUpdate && model.updateMessage == "Checking for updates…")
        for _ in 0..<200 where model.updateMessage != "Stopping your servers…" { try await Task.sleep(for: .milliseconds(10)) }
        precondition(model.installingUpdate && model.updateMessage == "Stopping your servers…", model.updateMessage)
        await model.updateTask?.value
        precondition(model.updateError && !model.installingUpdate && model.updateFailedStage == .install
                     && model.updateMessage == AppUpdate.message(AppUpdate.Failure.serversDidNotStop(["Birch Holdouts"]))
                     && model.updateMessage.hasPrefix("“Birch Holdouts” didn’t stop in time, so nothing was installed."),
                     "a refused stop must name only the server that still runs: \(model.updateMessage)")
        precondition(model.hosting.isRunning(holdout.id) && !HostingModel.portFree(holdout.port) && model.updateOffer?.version == "9.0.0",
                     "the server that refused keeps running and the update is still offered")
        print("PASS: a hosted server that refuses to stop holds the update: nothing is fetched and the message names that server")
    }

    @MainActor private static func gameDataPathBoundary() throws {
        let home = URL(fileURLWithPath: NSHomeDirectory())
        let message = "This folder’s path is too long for the game. Move or copy the Call of Duty 2 folder to a shorter path, such as your home folder."
        let prefix = home.appendingPathComponent("Library/Application Support/CrossOver/Bottles")
        let suffix = "drive_c/Program Files/Call of Duty 2"
        let longer = prefix.appendingPathComponent(String(repeating: "b", count: 218 - prefix.path.utf8.count - suffix.utf8.count - 2))
            .appendingPathComponent(suffix)
        let paths = home.appendingPathComponent("path-lengths")
        func atLength(_ length: Int, ending: String) -> URL {
            var folder = paths.appendingPathComponent(String(length))
            while length - folder.path.utf8.count > 180 {
                folder.appendPathComponent(String(repeating: "x", count: 150))
            }
            let count = length - folder.path.utf8.count - ending.utf8.count - 1
            let result = folder.appendingPathComponent(String(repeating: "x", count: count) + ending)
            precondition(result.path.utf8.count == length)
            return result
        }
        let accepted = [160, 200, 255, 400, 900].map { atLength($0, ending: "a") }
        let limit = atLength(928, ending: "a")
        let over = atLength(929, ending: "界")
        precondition(over.path.count < 929)
        let files = FileManager.default
        for folder in accepted + [limit, over, longer] {
            let main = folder.appendingPathComponent("main")
            try files.createDirectory(at: main, withIntermediateDirectories: true)
            for archive in GameArchives.names { try ArchiveFixture.archive().write(to: main.appendingPathComponent(archive)) }
        }
        defer { for folder in [paths, prefix] { try? files.removeItem(at: folder) } }
        let model = LauncherModel()
        let saved = model.home.appendingPathComponent("data-path.txt")
        let complete = model.home.appendingPathComponent(".launcher-setup-complete")
        defer { try? files.removeItem(at: saved); try? files.removeItem(at: complete) }
        model.setupStep = .data
        precondition(model.dataPath == longer.path && model.dataError.isEmpty,
                     "Setup must accept an automatic match at 218 bytes")
        precondition(!files.fileExists(atPath: saved.path) && !files.fileExists(atPath: complete.path))
        for folder in accepted + [limit] {
            precondition(model.chooseData(folder) && model.setupCanContinue,
                         "Setup must accept a complete folder at \(folder.path.utf8.count) bytes")
        }
        precondition(!model.chooseData(over) && model.dataError == message && !model.setupCanContinue,
                     "Setup must refuse 929 UTF-8 bytes even when the path has fewer characters")
        precondition(model.chooseData(limit))
        model.nextSetup()
        let expected = try Data(contentsOf: saved)
        precondition(expected == Data((limit.path + "\n").utf8))
        model.useGameData(over)
        precondition(model.dataChangeError == message && model.dataPath == limit.path)
        let afterRefusal = try Data(contentsOf: saved)
        precondition(afterRefusal == expected, "Settings must keep the previous folder on disk")

        // Inside the launcher's own folder: refused with the reason in Setup and Settings, for a download too.
        let inside = model.home.appendingPathComponent("Games/CoD2")
        try files.createDirectory(at: inside.appendingPathComponent("main"), withIntermediateDirectories: true)
        defer { try? files.removeItem(at: model.home.appendingPathComponent("Games")) }
        for archive in GameArchives.names { try ArchiveFixture.archive().write(to: inside.appendingPathComponent("main/" + archive)) }
        model.useGameData(inside)
        precondition(model.dataChangeError == OwnFolder.message(chosen: inside.path) && model.dataPath == limit.path)
        model.setupStep = .data
        precondition(!model.chooseData(inside) && model.dataError == OwnFolder.message && model.dataProblemSummary == OwnFolder.summary && !model.setupCanContinue && model.dataPath == limit.path)
        precondition(model.chooseData(limit))

        model.setupStep = .data
        model.offerSteam()
        let destination = model.steam.folder
        model.chooseSteamFolder(model.home.appendingPathComponent("Games/New"))
        precondition(model.steam.folder == destination && model.setupError == OwnFolder.downloadMessage(chosen: model.home.appendingPathComponent("Games/New").path))
        model.chooseSteamFolder(over)
        precondition(model.steam.folder == destination && model.setupError == message)

        try Data((over.path + "\n").utf8).write(to: saved)
        try Data().write(to: complete)
        let installed = LauncherModel()
        precondition(!installed.onboard && installed.dataPath == over.path)
        installed.launch()
        precondition(installed.launchProblem?.message == message && installed.launchProblem?.fixTitle == "Choose Folder…"
                     && installed.engine == nil, "Launch must offer to replace a legacy long path before starting the game")
        installed.useGameData(limit)
        precondition(installed.dataPath == limit.path && installed.dataChangeError == nil)
        // A game that was put there with an older version goes on working.
        try Data((inside.path + "\n").utf8).write(to: saved)
        let older = LauncherModel()
        precondition(older.dataPath == inside.path && older.gameFolderProblem(inside.path) == nil && older.currentGameData() == inside.path)
        print("PASS: Setup and Settings enforce the 928-byte game folder limit and Launch offers to replace an older long path.")
    }

    /// Setup's quick look with Check Again, the check in the background, Settings' row and Home's chip.
    @MainActor private static func gameFiles() async throws {
        let files = FileManager.default, home = URL(fileURLWithPath: NSHomeDirectory())
        let folder = home.appendingPathComponent("files-test"), nine = folder.appendingPathComponent("main/iw_09.iwd")
        try ArchiveFixture.folder(folder)
        let model = LauncherModel()
        let saved = model.home.appendingPathComponent("data-path.txt"), complete = model.home.appendingPathComponent(".launcher-setup-complete")
        let record = model.home.appendingPathComponent(GameFilesRecord.name)
        defer { for file in [folder, saved, complete, record, model.setupPendingFile] { try? files.removeItem(at: file) } }
        func wait(_ what: String, _ ready: () -> Bool) async {
            for _ in 0..<500 where !ready() { try? await Task.sleep(for: .milliseconds(10)) }
            precondition(ready(), "never happened: \(what)")
        }
        model.startGameFiles()
        model.onboard = true; model.setupStep = .data
        for index in [4, 11, 13] { try files.removeItem(at: folder.appendingPathComponent("main/iw_\(String(format: "%02d", index)).iwd")) }
        precondition(!model.chooseData(folder) && model.dataLook != nil && !model.setupCanContinue && model.dataProblemSummary == "13 of 16 game archives found"
                     && model.dataError.hasPrefix("These files are missing: main/iw_04.iwd, main/iw_11.iwd and main/iw_13.iwd. "), "a gap is named: \(model.dataError)")
        try ArchiveFixture.folder(folder)
        try ArchiveFixture.archive().dropLast(30).write(to: nine)
        model.checkDataAgain()
        precondition(model.dataError.hasPrefix("main/iw_09.iwd is damaged or wasn’t copied completely, so parts of the game are missing. Copy it again ") && !model.setupCanContinue
                     && model.dataProblemSummary == "All 16 game archives present, one of them incomplete", "a copy that stopped is named: \(model.dataError)")
        var inside = ArchiveFixture.archive(); inside[200] ^= 1
        try inside.write(to: nine)
        model.checkDataAgain()
        precondition(model.dataError.isEmpty && model.dataLook == nil && model.dataPath == folder.path && model.setupCanContinue, "Check Again goes on once the folder is complete")
        // A folder setup already shows as found is looked at once more on Continue.
        try Data().write(to: nine)
        model.nextSetup()
        precondition(model.setupStep == .data && model.dataLook?.damaged == ["main/iw_09.iwd"] && !files.fileExists(atPath: saved.path), "Continue looks again")
        model.restartSetup(at: .shaders)
        precondition(model.setupStep == .data && model.setupCheck?.problem != nil && !model.shaderBusy,
                     "Repair cannot prepare shaders before the game folder passes")
        model.finishSetup()
        precondition(model.setupStep == .data && !files.fileExists(atPath: complete.path), "Completion checks the live game too")
        model.chooseData(folder)
        try inside.write(to: nine)
        model.checkDataAgain()
        precondition(model.gameFiles.result == nil && !model.gameFiles.isChecking, "nothing is checked before the folder is accepted")
        model.nextSetup()
        precondition(model.setupStep == .key && model.gameFiles.isChecking, "accepting the folder starts the check and holds nobody up")
        let resumed = LauncherModel()
        precondition(resumed.onboard && resumed.setupStep == .key && resumed.dataPath == folder.path &&
                     SetupProgress.read(model.setupPendingFile)?.through == .game, "restart resumes the accepted folder")
        try resumed.saveSetupCompletion()
        precondition(!files.fileExists(atPath: model.setupPendingFile.path) && SetupProgress.completed(complete),
                     "finishing replaces the saved step with one completion record")
        await wait("the damage") { !model.gameFiles.isChecking }
        model.onboard = false
        precondition(model.gameFiles.result?.damaged == ["main/iw_09.iwd"] && model.homeAttention.contains(.files(damaged: 1)),
                     "the damage is on Home: \(model.gameFiles.result?.damaged as Any), \(model.damagedGameFiles), data missing \(model.dataMissing), \(model.homeAttention)")
        precondition(HomeAttention.files(damaged: 2).title == "2 game files are damaged" && HomeAttention.files(damaged: 1).title == "1 game file is damaged"
                     && HomeAttention.files(damaged: 1).fix == "Open Game Data settings" && HomeAttention.files(damaged: 1).action == "Show…" && HomeAttention.shaders.action == "Fix…", "the chip's words")

        // The next start knows the answer without reading the files again, and checks nothing by itself.
        try Data().write(to: complete)
        let next = LauncherModel()
        next.startGameFiles()
        await wait("the remembered answer") { next.gameFiles.result != nil }
        precondition(next.gameFiles.result == model.gameFiles.result && next.damagedGameFiles == 1 && !next.gameFiles.isChecking, "remembered")
        // While the game runs the check waits; Cancel brings back what the row said.
        let before = next.gameFiles.detail
        precondition(before.hasPrefix("Checked on "), before)
        next.gameRunning = true
        next.gameFiles.verify()
        try await Task.sleep(for: .milliseconds(300))
        precondition(next.gameFiles.isChecking && next.gameFiles.gameRuns, "it waits for the game")
        next.gameFiles.cancel()
        precondition(!next.gameFiles.isChecking && next.gameFiles.detail == before, "Cancel: \(next.gameFiles.detail)")
        next.gameRunning = false
        // A file put right: the old answer is forgotten, then the new check says all is well.
        try ArchiveFixture.archive().write(to: nine)
        next.refreshAttention()
        await wait("the old answer to go") { next.gameFiles.result == nil }
        precondition(next.damagedGameFiles == 0 && next.gameFiles.detail.hasPrefix("Not checked yet. The check reads every file, about "), next.gameFiles.detail)
        next.gameFiles.verify()
        await wait("a clean check") { next.gameFiles.result != nil && !next.gameFiles.isChecking }
        precondition(next.gameFiles.result?.damaged == [] && next.gameFiles.detail.hasPrefix("Every file is complete. Checked on "), next.gameFiles.detail)
        // The drive goes away: the row says so, nothing is called damaged and the earlier result stands.
        let kept = next.gameFiles.detail, away = home.appendingPathComponent("files-away")
        try files.moveItem(at: folder, to: away)
        next.gameFiles.verify()
        await wait("the check to stop") { !next.gameFiles.isChecking }
        let gone = "The check stopped: the game folder couldn’t be read. Connect its drive, then verify again."
        precondition(next.gameFiles.detail == gone && next.damagedGameFiles == 0 && next.gameFiles.result?.damaged == [], next.gameFiles.detail)
        try files.moveItem(at: away, to: folder)
        // The window coming forward keeps the line; the next check takes it away, and Cancel puts none in its place.
        next.refreshAttention()
        try await Task.sleep(for: .milliseconds(300))
        precondition(next.gameFiles.detail == gone, "kept: \(next.gameFiles.detail)")
        next.gameRunning = true
        next.gameFiles.verify()
        next.gameFiles.cancel()
        try await Task.sleep(for: .milliseconds(300))
        precondition(next.gameFiles.detail == kept, "Cancel says nothing: \(next.gameFiles.detail)")
        next.gameRunning = false
        // One file that can't be read is named, not called damaged, and forgotten with another folder or a restart.
        try files.setAttributes([.posixPermissions: 0], ofItemAtPath: nine.path)
        next.gameFiles.verify()
        await wait("the check to stop at a file") { !next.gameFiles.isChecking }
        precondition(next.gameFiles.detail == "The check stopped: main/iw_09.iwd couldn’t be read. Verify again; if it stops there again, copy that file again."
                     && next.damagedGameFiles == 0 && next.gameFiles.result?.damaged == [], next.gameFiles.detail)
        let restarted = LauncherModel()
        restarted.startGameFiles()
        await wait("the answer after a restart") { restarted.gameFiles.result != nil }
        precondition(restarted.gameFiles.detail == kept, "not saved: \(restarted.gameFiles.detail)")
        let used = next.gameFiles.folder
        next.gameFiles.refresh(home.path)
        precondition(next.gameFiles.detail == "Not checked yet.", "another folder: \(next.gameFiles.detail)")
        next.gameFiles.refresh(used)
        try files.setAttributes([.posixPermissions: 0o644], ofItemAtPath: nine.path)
        // Set Up Again opens on a folder that has lost a file since.
        try files.removeItem(at: folder.appendingPathComponent("main/iw_15.iwd"))
        precondition(!next.chooseData(folder) && next.dataError.hasPrefix("This is an older version of the game: main/iw_15.iwd "), next.dataError)
        print("PASS: Setup names missing and incomplete game files, and the full check is remembered, waits for the game and can be cancelled.")
    }

    @MainActor private static func bottleDiscovery() async throws {
        let home = URL(fileURLWithPath: NSHomeDirectory())
        let whisky = home.appendingPathComponent("Library/Containers/com.isaacmarovitz.Whisky/Bottles/Juniper/drive_c/Program Files/Activision/Call of Duty 2")
        let copies = [
            home.appendingPathComponent("Library/Application Support/CrossOver/Bottles/Juniper/drive_c/Program Files (x86)/Activision/Call of Duty 2"),
            home.appendingPathComponent(".wine/drive_c/Program Files/Steam/steamapps/common/Call of Duty 2"),
            home.appendingPathComponent("Whisky/Bottles/Juniper/drive_c/Games/Call of Duty 2"),
            home.appendingPathComponent("Games/Heroic/Prefixes/default/Juniper/pfx/drive_c/Call of Duty 2"),
            home.appendingPathComponent("Games/Heroic/Juniper"),
            home.appendingPathComponent("Games/Lutris/Juniper/drive_c/Activision/Call of Duty 2"),
            home.appendingPathComponent("Library/Application Support/Steam/steamapps/compatdata/2630/pfx/drive_c/Call of Duty 2"),
        ]
        func makeCopy(_ copy: URL) throws {
            let main = copy.appendingPathComponent("main")
            try FileManager.default.createDirectory(at: main, withIntermediateDirectories: true)
            for index in 0..<16 {
                try ArchiveFixture.archive().write(to: main.appendingPathComponent(String(format: "iw_%02d.iwd", index)))
            }
            let profiles = main.appendingPathComponent("players/Juniper")
            try FileManager.default.createDirectory(at: profiles, withIntermediateDirectories: true)
            try Data().write(to: profiles.appendingPathComponent("config_mp.cfg"))
        }
        // A Windows Steam client inside a bottle can rename the game just like the Mac one.
        let prefix = home.appendingPathComponent(".wine")
        let apps = prefix.appendingPathComponent("drive_c/Program Files (x86)/Steam/steamapps")
        let renamed = apps.appendingPathComponent("common/Juniper")
        let manifest = apps.appendingPathComponent("appmanifest_2630.acf")
        let record = Data(#""installdir" "Juniper""#.utf8)
        let files = FileManager.default
        try makeCopy(renamed)
        try record.write(to: manifest)
        guard LauncherDataInPrefix(prefix.path) == renamed.path, LauncherFindData(nil) == renamed.path else {
            print("FAIL: Setup missed the game in Steam’s recorded folder in Wine")
            exit(1)
        }
        try Data(#""installdir" "../common/Juniper""#.utf8).write(to: manifest)
        precondition(LauncherDataInPrefix(prefix.path) == nil, "Ignore a path in a bottle manifest")
        try (record + Data(repeating: 32, count: 65536)).write(to: manifest)
        precondition(LauncherDataInPrefix(prefix.path) == nil, "Ignore an oversized bottle manifest")
        try files.removeItem(at: manifest)
        let elsewhere = home.appendingPathComponent("linked.acf")
        try record.write(to: elsewhere)
        try files.createSymbolicLink(at: manifest, withDestinationURL: elsewhere)
        precondition(LauncherDataInPrefix(prefix.path) == nil, "Do not follow a linked manifest")
        let usual = apps.appendingPathComponent("common/Call of Duty 2")
        try makeCopy(usual)
        precondition(LauncherDataInPrefix(prefix.path) == usual.path, "Keep looking in the usual folder")
        try files.removeItem(at: elsewhere)
        try files.removeItem(at: apps)
        print("PASS: Setup followed a renamed Steam install in Wine and skipped unsafe records")
        try makeCopy(whisky)
        precondition(LauncherFindData(nil) != whisky.path, "Setup must skip the protected Whisky location")
        let picked = LauncherModel()
        let bottle = home.appendingPathComponent("Library/Containers/com.isaacmarovitz.Whisky/Bottles/Juniper")
        precondition(LauncherDataInPrefix(bottle.path) == whisky.path)
        precondition(picked.chooseData(bottle) && picked.dataPath == whisky.path, picked.dataError)
        picked.setupStep = .yours
        await picked.scanSetupProfiles()
        precondition(picked.setupSuggestedProfile == nil && !picked.keyVerified)
        for copy in copies {
            try makeCopy(copy)
            precondition(LauncherFindData(nil) == copy.path, "Setup must find the bottle copy")
            let model = LauncherModel()
            precondition(model.onboard)
            if GameDataFolder.pathProblem(copy.path) == nil {
                precondition(model.dataPath == copy.path)
            } else {
                precondition(model.attemptedDataPath == copy.path && model.dataArchivesFound == 16 && model.dataPath.isEmpty)
            }
            model.setupStep = .yours
            await model.scanSetupProfiles()
            precondition(model.setupSuggestedProfile == nil && !model.keyVerified)
            print("PASS: Setup offered \(copy.path.replacingOccurrences(of: home.path, with: "~"))")
            let archive = copy.appendingPathComponent("main/iw_15.iwd")
            try FileManager.default.removeItem(at: archive)
            precondition(LauncherFindData(nil) == nil)
            try FileManager.default.createSymbolicLink(at: archive, withDestinationURL: whisky.appendingPathComponent("main/iw_15.iwd"))
            precondition(LauncherFindData(nil) == nil, "Setup must skip linked archives")
            try FileManager.default.removeItem(at: archive)
            try ArchiveFixture.archive().write(to: archive)
            // A linked install must not be followed by the automatic scan.
            let moved = home.appendingPathComponent("Documents/Juniper")
            try FileManager.default.createDirectory(at: moved.deletingLastPathComponent(), withIntermediateDirectories: true)
            try FileManager.default.moveItem(at: copy, to: moved)
            try FileManager.default.createSymbolicLink(at: copy, withDestinationURL: moved)
            precondition(LauncherFindData(nil) != copy.path, "Setup must skip linked installs")
            try FileManager.default.removeItem(at: copy)
            try FileManager.default.removeItem(at: moved)
        }
    }

    private static func profileScope() throws {
        let root = URL(fileURLWithPath: NSHomeDirectory())
        let game = root.appendingPathComponent("install")
        let players = game.appendingPathComponent("main/players")
        for name in ["Alice", "Bob"] {
            let profile = players.appendingPathComponent(name)
            try FileManager.default.createDirectory(at: profile, withIntermediateDirectories: true)
            try Data([0, 1, 2]).write(to: profile.appendingPathComponent("config_mp.cfg"))
        }
        try Data("Bob".utf8).write(to: players.appendingPathComponent("active.txt"))
        let source = WindowsProfiles().gameFolderProfile(dataFolder: game, selectedFolder: game)
        precondition(source?.profileName == "Bob", "Discovery offers the active profile before its config is read")
        let unrelated = root.appendingPathComponent("other")
        try FileManager.default.createDirectory(at: unrelated, withIntermediateDirectories: true)
        precondition(WindowsProfiles().gameFolderProfile(dataFolder: game, selectedFolder: unrelated) == nil)
        print("PASS: Setup finds the active profile within the selected game folder without parsing config contents.")
    }

    @MainActor private static func launchAndJoin() throws {
        let model = LauncherModel(snapshot: true)
        let server = GameServer(address: "192.0.2.10:28960", fields: [:], ping: 20, players: [])
        model.onboard = false
        model.keyVerified = true
        model.servers = [server]
        model.page = .servers
        model.selectedServer = server.address
        precondition(model.selected?.address == server.address && !model.canRejoinLastServer)

        model.library.recent = ["203.0.113.77:28960"]
        model.joinSelectedServer()
        precondition(model.pendingLink?.address == server.address)
        model.matchEngine = (server.address, .original)
        model.fastPlay = true
        model.launch()
        precondition(model.pendingLink == nil && model.matchEngine == nil && !model.fastPlay && model.serverConnection.address == nil)
        let jumpLaunch = JumpIndex.items(model, query: "Launch").first { $0.keys == "⌘↩" }
        precondition(jumpLaunch?.title == "Launch")
        model.rejoinLastServer()
        precondition(model.pendingLink?.address == model.library.recent.first && model.pendingLink?.usageSource == .list)
        print("PASS: Launch opens the menu despite a selection, pending connection or history. Rejoin also works for an uncached address.")
    }

    @MainActor private static func setupImport() async throws {
        let root = URL(fileURLWithPath: NSHomeDirectory())
        let live = try ConfigStudioSession(home: root.appendingPathComponent("loadouts"), dialect: .cod2x)
        try live.initialize(settings: GameSettings())
        let model = LauncherModel(snapshot: true)
        model.studio.attach(live)
        model.onboard = true
        model.dataPath = root.appendingPathComponent("game").path
        model.setupStep = .yours
        let source = root.appendingPathComponent("my.cfg")
        try Data("seta name \"^3Morrow\"\nseta sensitivity \"2.35\"\nseta r_mode \"999x999\"\nquit\n".utf8).write(to: source)
        let original = try live.readImportTarget(id: "Main").version

        await model.readSetupConfig(source)
        precondition(!model.setupCanContinue, "A loaded file must be accepted in the review")
        acceptName(in: model)
        precondition(model.setupCanContinue && model.setupName == "^3Morrow")
        model.nextSetup()
        let beforeDefaults = try live.readImportTarget(id: "Main").version
        precondition(beforeDefaults == original)
        model.backSetup()
        precondition(model.setupStep == .yours)
        model.useSetupDefaults()
        precondition(model.setupName != "^3Morrow" && model.setupConfig.accepted == nil)
        let afterDefaults = try live.readImportTarget(id: "Main").version
        precondition(afterDefaults == original)

        await model.readSetupConfig(source)
        acceptName(in: model)
        model.alternateSetup()
        precondition(model.setupConfig.accepted == nil)
        let afterSkip = try live.readImportTarget(id: "Main").version
        precondition(afterSkip == original)

        model.setupStep = .yours
        await model.readSetupConfig(source)
        acceptName(in: model)
        model.setupName = "^2Edited"
        model.nextSetup()
        if model.setupStep == .crash { model.alternateSetup() }
        precondition(model.setupStep == .ready)
        precondition(model.setupPlayerSummary.contains("Edited"))
        model.nextSetup()
        precondition(!model.onboard && model.page == .home)
        let imported = try live.readImportTarget(id: "Main")
        precondition(imported.document.effectiveSetting(named: "name") == "^2Edited")
        precondition(imported.document.effectiveSetting(named: "sensitivity") == "2.35")
        precondition(imported.document.effectiveSetting(named: "r_mode") != "999x999")
        precondition(!imported.document.commands.contains { $0.tokens.first?.text == "quit" })

        let refused = root.appendingPathComponent("notes.cfg")
        try Data("// no changes\nseta password \"fixture\"\n".utf8).write(to: refused)
        model.restartSetup(at: .yours)
        await model.readSetupConfig(refused)
        precondition(model.setupConfig.error != nil && model.setupConfig.accepted == nil && model.setupCanContinue)
        let afterRefusal = try live.readImportTarget(id: "Main").version
        precondition(afterRefusal == imported.version)
        print("PASS: Setup reviews before accepting, fills and edits the name, saves Main on completion, and preserves defaults on Skip or refusal.")
    }

    @MainActor private static func acceptName(in model: LauncherModel) {
        guard let review = model.setupConfig.review,
              let name = review.session?.rows.first(where: { $0.candidate.command.tokens.dropFirst().first?.text == "name" }) else {
            preconditionFailure("The local config should offer its name in the review")
        }
        precondition(name.canSelect && !review.session!.selectedIDs.contains(name.id), "Name changes require the player's OK")
        review.toggle(name.id)
        model.acceptSetupConfig()
    }
}
