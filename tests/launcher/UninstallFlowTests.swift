import AppKit
import SwiftUI

/// Settings › Advanced › Uninstall…, through the launcher's own model, inside a bundle and a home made up for it.
@main struct UninstallFlowTests {
    nonisolated(unsafe) static var failed = 0
    static func check(_ ok: Bool, _ what: String, line: Int = #line) {
        if !ok { failed += 1; print("FAIL line \(line): \(what)") }
    }
    final class StandIns: @unchecked Sendable {
        var refuse = "", moved: [String] = [], helpers: [[String]] = []
        let folder: URL
        init(_ folder: URL) { self.folder = folder }
    }
    /// Under the app's own run loop: an async `main` ends the process with 0 once a key event has been fetched.
    @MainActor static func main() {
        Task { do { try await checks() } catch { print("FAIL: \(error)"); exit(1) } }
        NSApplication.shared.run()
    }
    /// Notes that macOS asked whether the app may quit, and stays.
    final class QuitAsked: NSObject, NSApplicationDelegate {
        var times = 0
        func applicationShouldTerminate(_ sender: NSApplication) -> NSApplication.TerminateReply { times += 1; return .terminateCancel }
    }
    /// Nothing of it is seen, nor of its sheet.
    final class Unseen: NSWindow {
        override func beginSheet(_ sheet: NSWindow, completionHandler: ((NSApplication.ModalResponse) -> Void)? = nil) {
            sheet.alphaValue = 0
            super.beginSheet(sheet, completionHandler: completionHandler)
        }
    }
    @MainActor static func checks() async throws {
        let environment = ProcessInfo.processInfo.environment
        precondition(NSHomeDirectory() == environment["CFFIXED_USER_HOME"] && Bundle.main.bundleIdentifier == "com.cod2unbound.app.test.uninstall")
        NSApplication.shared.setActivationPolicy(.prohibited)
        let files = FileManager.default, user = URL(fileURLWithPath: NSHomeDirectory())
        let support = user.appendingPathComponent(UninstallPlaces.supportFolder), key = user.appendingPathComponent(UninstallPlaces.keyFile)
        let game = user.appendingPathComponent("Games/CoD2")
        func write(_ text: String, _ url: URL) throws {
            try files.createDirectory(at: url.deletingLastPathComponent(), withIntermediateDirectories: true)
            try Data(text.utf8).write(to: url)
        }
        try write("", game.appendingPathComponent("main/iw_00.iwd"))
        try write(game.path + "\n", support.appendingPathComponent("data-path.txt"))
        try write("codkey=ABCDEFGHIJKLMNOP1234\n", key)
        let trash = StandIns(user.appendingPathComponent("trash"))
        try files.createDirectory(at: trash.folder, withIntermediateDirectories: true)

        let model = LauncherModel()
        precondition(model.home.path == support.path)
        model.onboard = false
        model.dataPath = game.path
        model.uninstallActions = UninstallActions(trash: { url in
            guard url.lastPathComponent != trash.refuse, rename(url.path, trash.folder.appendingPathComponent("\(trash.moved.count) \(url.lastPathComponent)").path) == 0 else {
                throw CocoaError(.fileWriteNoPermission)
            }
            trash.moved.append(url.lastPathComponent)
        }, passwordCount: { _ in 0 }, deletePasswords: { _ in true }, cleanUp: { trash.helpers.append($0) })
        func until(_ what: String, line: Int = #line, _ done: () -> Bool) async throws {
            for _ in 0..<100 { if done() { return }; try await Task.sleep(for: .milliseconds(100)) }
            check(false, "waited for: " + what, line: line)
        }
        // The keyboard reaches the row: the options box above it takes the focus first and must let Tab go on.
        model.settings.advanced = "+set com_hunkMegs 256"
        let window = Unseen(contentRect: .init(x: 0, y: 0, width: 900, height: 700), styleMask: [.titled], backing: .buffered, defer: false)
        window.isReleasedWhenClosed = false
        window.contentView = NSHostingView(rootView: AdvancedPane(model: model))
        window.layoutIfNeeded()
        func textBox(_ view: NSView) -> NSTextView? { view as? NSTextView ?? view.subviews.lazy.compactMap(textBox).first }
        try await until("the options box") { textBox(window.contentView!) != nil }
        let box = textBox(window.contentView!)!
        for shift in [false, true] {
            check(window.makeFirstResponder(box), "the options box takes the focus")
            try await Task.sleep(for: .milliseconds(200))
            let typed = shift ? "\u{19}" : "\t"
            NSApp.postEvent(NSEvent.keyEvent(with: .keyDown, location: .zero, modifierFlags: shift ? .shift : [], timestamp: 0, windowNumber: window.windowNumber,
                                             context: nil, characters: typed, charactersIgnoringModifiers: typed, isARepeat: false, keyCode: 48)!, atStart: true)
            window.sendEvent(NSApp.nextEvent(matching: .keyDown, until: .distantPast, inMode: .default, dequeue: true)!)
            try await Task.sleep(for: .milliseconds(200))
            check(window.firstResponder !== box && box.string == "+set com_hunkMegs 256", "\(shift ? "Shift-Tab" : "Tab") leaves the options box and types nothing")
        }
        window.contentView = nil
        model.settings.advanced = ""

        func open() async throws { model.openUninstall(); try await until("sizes") { model.uninstall?.sizes != nil } }

        // What it opens with, and Cancel.
        try await open()
        check(model.uninstall?.choice == UninstallChoice() && model.uninstall?.phase == .asking && !model.uninstalling, "it opens with everything kept")
        check(model.uninstall?.keyEnding == KeyStore.lastFour(at: key), "it names the key by its ending only")
        model.cancelUninstall()
        check(model.uninstall == nil && trash.moved.isEmpty, "Cancel changes nothing")

        // The file that remembers the game folder can't be read: said at once, and the files can't be chosen.
        try write("\n", support.appendingPathComponent("data-path.txt"))
        try await open()
        check(model.uninstall?.sizes?.gameUnclear == true && model.uninstall?.choice.files == false, "an unclear game folder is known before the choice")
        model.cancelUninstall()
        try write(game.path + "\n", support.appendingPathComponent("data-path.txt"))

        // A game this launcher didn't start holds `.running`.
        try write("", support.appendingPathComponent(".running"))
        let lock = Darwin.open(support.appendingPathComponent(".running").path, O_RDWR)
        check(flock(lock, LOCK_EX | LOCK_NB) == 0, "the stand-in game holds its file")
        try await open()
        model.requestUninstall()
        check(model.uninstall?.problem == UninstallWords.gameRunning && !model.uninstalling, "a running game blocks it")
        Darwin.close(lock)

        // A server that doesn't stop: nothing is removed. One that does is stopped first.
        model.hosting.gameBundle = URL(fileURLWithPath: environment["COD2_TEST_HOSTING_GAME_BUNDLE"]!)
        func startServer(_ name: String) async throws {
            var server = HostedServer.new(name: name, engine: .original)
            server.port = (40000...40100).first { HostingModel.portFree($0) }!
            model.hosting.draft = server
            guard let saved = model.hosting.saveDraft() else { fatalError("the stand-in server did not save") }
            model.hosting.start(saved)
            try await until(name) { model.hosting.statuses[saved.id] != nil }
        }
        try await startServer("Birch Holdouts")
        model.requestUninstall()
        check(model.uninstallConfirmation?.title == "Stop “Birch Holdouts” and uninstall?" && !model.uninstalling, "a running server is asked about")
        model.uninstallConfirmation?.action(); model.uninstallConfirmation = nil
        check(model.uninstallWorking && !model.canNavigate, "nothing else can start meanwhile")
        model.cancelUninstall()
        check(model.uninstall != nil, "and it can't be closed")
        try await until("the refusal") { !model.uninstalling }
        check(model.uninstall?.problem == UninstallWords.didNotStop(["Birch Holdouts"]) && trash.moved.isEmpty, "a server that stays up stops the removal")
        model.hosting.stopAllAndWait()
        try await until("it to end") { model.hosting.running.isEmpty }
        try await startServer("Juniper Rifles")

        // Files and key, with the key's file refused at first.
        model.uninstall?.choice = .init(files: true, cdKey: true)
        trash.refuse = key.lastPathComponent
        model.requestUninstall()
        check(model.uninstallConfirmation?.message == "2 players are on it and will be disconnected.", "the question counts the players")
        model.uninstallConfirmation?.action(); model.uninstallConfirmation = nil
        try await until("the failure") { !model.uninstallWorking }
        check(model.uninstall?.phase == .failed([.init(path: key.path, reason: .refused, isKey: true)]), "the file that stayed is named")
        check(model.hosting.running.isEmpty && files.fileExists(atPath: Bundle.main.bundlePath) && trash.helpers.isEmpty, "the server stopped and the app stays")
        check(!files.fileExists(atPath: support.path), "the files went")
        model.flushSettings()
        check((try? PrivateFile.write(Data(), to: support.appendingPathComponent("launcher-settings.json"))) == nil && !files.fileExists(atPath: support.path),
              "the launcher makes nothing where its folder was")
        check((try? PrivateFile.write(Data(), to: user.appendingPathComponent("elsewhere/a.txt"))) != nil, "other places can still be written")
        // With the real sheet up: macOS drops a quit under a sheet unless the sheet allows it.
        let quit = QuitAsked()
        NSApp.delegate = quit
        window.alphaValue = 0
        window.orderFrontRegardless()
        window.contentView = NSHostingView(rootView: AdvancedPane(model: model))
        try await until("the sheet") { window.attachedSheet != nil }
        check(window.alphaValue == 0 && window.attachedSheet?.alphaValue == 0, "neither is seen")
        trash.refuse = ""
        model.retryUninstall()
        try await until("the end") { !model.uninstallWorking }
        NSApp.terminate(nil)
        check(quit.times == 1, "Command-Q reaches the app once the removal has ended")
        model.quitUninstalled()
        check(quit.times == 2, "so does the sheet's Quit")
        check(model.uninstall?.phase == .done && !files.fileExists(atPath: key.path) && !files.fileExists(atPath: Bundle.main.bundlePath), "Try Again finishes it")
        check(trash.moved.last == Bundle.main.bundleURL.lastPathComponent && files.fileExists(atPath: game.appendingPathComponent("main/iw_00.iwd").path), "the app goes last and the game stays")
        // Argument 6 counts the preferences to clear: none, for they would be the account's and not this home's.
        check(trash.helpers.count == 1 && trash.helpers.first?[6] == "0" && trash.helpers.first?.contains(support.path) == true, "one helper, and it leaves the account's preferences alone")
        if failed == 0 { print("PASS: the Uninstall sheet asks, stops servers, refuses, tries again and finishes") }
        exit(failed == 0 ? 0 : 1)
    }
}
