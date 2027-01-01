import AppKit
import SwiftUI

/// The Uninstall sheet while it is open (SetUninstall board).
struct UninstallSheetState: Equatable {
    enum Phase: Equatable {
        case asking
        case working(progress: Double, label: String)
        case failed([UninstallFailure])
        case appStayed
        case done
    }
    var phase = Phase.asking
    var choice = UninstallChoice()
    /// Nil while the sizes are read.
    var sizes: UninstallSizes?
    /// The CD key's last four characters when one is stored, as it was when the sheet opened.
    var keyEnding: String?
    /// Why it couldn't start.
    var problem: String?
    var freed: Int64 {
        guard let sizes else { return 0 }
        return sizes.app + sizes.caches + (choice.files ? sizes.files + sizes.older : 0)
    }
}

// Settings › Advanced › Uninstall…: the question, the servers it stops, and the removal itself (Uninstall.swift).
@MainActor extension LauncherModel {
    /// From the click until the app quits (or the player is asked again): nothing else may start or write.
    var uninstalling: Bool { uninstall.map { $0.phase != .asking } ?? false }
    /// The removal is at work, and quitting would cut it short.
    var uninstallWorking: Bool { if case .working? = uninstall?.phase { true } else { false } }
    /// The app is about to be replaced or removed.
    var appIsLeaving: Bool { installingUpdate || uninstalling }
    var canUninstall: Bool { !campaignRunning && !installingUpdate && !checkingUpdates && !shaderBusy && !onboard }

    private var uninstallPlaces: UninstallPlaces {
        .init(user: URL(fileURLWithPath: NSHomeDirectory()), app: Bundle.main.bundleURL,
              bundleID: Bundle.main.bundleIdentifier ?? "", gameFolder: dataPath)
    }

    func openUninstall() {
        guard canUninstall, uninstall == nil else { return }
        uninstall = .init(keyEnding: snapshot ? "7K2D" : KeyStore.lastFour(at: preferences))
        guard !snapshot else { return }
        let places = uninstallPlaces, home = home, data = dataPath, count = hosting.servers.count, actions = uninstallActions
        Task {
            let sizes = await Task.detached(priority: .userInitiated) {
                let downloads = ServerDownloads.list(home: home, dataPath: data).reduce(0) { $0 + $1.bytes }
                return UninstallSizes.read(places, downloads: downloads, hostedServers: count, actions: actions)
            }.value
            uninstall?.sizes = sizes
            if sizes.gameUnclear, uninstall?.phase == .asking { uninstall?.choice.files = false }
        }
    }
    func cancelUninstall() { if !uninstalling { uninstall = nil } }

    /// The running servers, as the banner and the question name them.
    var uninstallServers: [(name: String, players: Int?)] { updateHostedServers.map { ($0.name, $0.players) } }

    /// Uninstall, or Stop Server and Uninstall…, which asks first.
    func requestUninstall() {
        guard let state = uninstall, state.phase == .asking, !gameRunning, canUninstall else { return }
        uninstall?.problem = nil
        // Also a game this launcher didn't start, or one that is still saving on its way out.
        if !snapshot, Uninstaller.gameIsRunning(uninstallPlaces) { uninstall?.problem = UninstallWords.gameRunning; return }
        let ids = Set(hosting.running.map(\.id)), servers = uninstallServers
        guard !ids.isEmpty else { beginUninstall(stopping: []); return }
        let question = UninstallWords.serversQuestion(servers)
        uninstallConfirmation = ConfirmationRequest(title: question.title, message: question.message,
                                                    actionTitle: UninstallWords.stopAction(servers.count)) { [weak self] in self?.beginUninstall(stopping: ids) }
    }

    private func beginUninstall(stopping ids: Set<String>) {
        guard !snapshot, let state = uninstall, state.phase == .asking, !gameRunning else { return }
        // Another server can have started while the question was open.
        guard hosting.running.allSatisfy({ ids.contains($0.id) }) else { requestUninstall(); return }
        let remover = Uninstaller(places: uninstallPlaces, choice: state.choice, actions: uninstallActions)
        uninstall?.phase = .working(progress: 0, label: ids.isEmpty ? UninstallWords.step(remover.steps[0]) : ids.count == 1 ? "Stopping your server" : "Stopping your servers")
        Task {
            do { try await hosting.stopForUpdate(ids) } catch {
                var names: [String] = []
                if case .serversDidNotStop(let left)? = error as? AppUpdate.Failure { names = left }
                uninstall?.phase = .asking
                uninstall?.problem = UninstallWords.didNotStop(names)
                return
            }
            await remove(remover)
        }
    }

    private func remove(_ remover: Uninstaller) async {
        let places = remover.places, choice = remover.choice, steps = remover.steps
        // What is unsaved is saved while the folder is there; after that the launcher makes nothing in it.
        automaticUpdateTask?.cancel(); cancelRefresh(); steamShutdown(); flushSettings()
        if choice.files { PrivateFile.seal(below: places.support) }
        let watched = UninstallCleanup.watched(places, choice: choice)
        let outcome = await Task.detached(priority: .userInitiated) { [weak self] in
            remover.run { step in
                let position = Double(steps.firstIndex(of: step) ?? 0) + 0.5
                Task { @MainActor in
                    guard let self, self.uninstallWorking else { return }
                    self.uninstall?.phase = .working(progress: position / Double(steps.count), label: UninstallWords.step(step))
                }
            }
        }.value
        switch outcome {
        case .failed(let failures):
            // The folder is still here, so the launcher that stays may go on using it.
            if FileManager.default.fileExists(atPath: places.support.path) { PrivateFile.unseal() }
            uninstall?.phase = .failed(failures)
            letQuit()
            studio.announce(UninstallWords.failedTitle)
        case .appStayed, .done:
            uninstall?.phase = outcome == .done ? .done : .appStayed
            letQuit()
            studio.announce(outcome == .done ? UninstallWords.doneTitle : UninstallWords.appStayedTitle)
            // A home of its own (a check run) has no preferences by identifier: those would be the account's.
            let domains = NSHomeDirectory() == PathDisplay.accountHome ? places.domains : []
            try? remover.actions.cleanUp(UninstallCleanup.arguments(pid: getpid(), domains: domains, watched: watched))
        }
    }
    func retryUninstall() {
        guard case .failed? = uninstall?.phase else { return }
        uninstall?.phase = .asking
        requestUninstall()
    }
    /// While a sheet is up macOS drops every quit without a word, unless the sheet allows it. Once the removal has
    /// ended, Quit is what the sheet is there for; until then `applicationShouldTerminate` refuses.
    private func letQuit() { NSApp?.windows.forEach { $0.preventsApplicationTerminationWhenModal = false } }
    func quitUninstalled() { letQuit(); NSApp.terminate(nil) }
    /// The app wouldn't move: shows it in Finder, for the player to drag, and gets out of its way.
    func quitAndShowApp() {
        NSWorkspace.shared.activateFileViewerSelecting([Bundle.main.bundleURL])
        quitUninstalled()
    }
    func showUninstallFailure(_ failure: UninstallFailure) {
        NSWorkspace.shared.activateFileViewerSelecting([URL(fileURLWithPath: failure.path)])
    }

    #if COD2_LAUNCHER_SNAPSHOTS
    /// The review harness's states, as the board draws them.
    func previewUninstall(_ screen: String) {
        settingsPane = .advanced
        var state = UninstallSheetState(sizes: UninstallSizes(app: 64_000_000, caches: 38_000_000, loadouts: 3_000_000, recordings: 148_000_000,
                                                              hosting: 22_000_000, hostedServers: 2, rest: 41_000_000, passwords: 1), keyEnding: "7K2D")
        switch screen {
        case "settings-uninstall-all": state.choice = .init(files: true, cdKey: true)
        case "settings-uninstall-copy", "settings-uninstall-copy-done":
            state.choice.files = true
            state.sizes?.otherGames = [NSHomeDirectory() + "/" + UninstallPlaces.supportFolder + "/Games/Call of Duty 2"]
            if screen.hasSuffix("-done") { state.phase = .done }
        case "settings-uninstall-older": state.choice.files = true; state.sizes?.older = 12_000_000
        case "settings-uninstall-reading": state.sizes = nil
        case "settings-uninstall-unclear": state.sizes?.gameUnclear = true
        case "settings-uninstall-game": gameRunning = true
        case "settings-uninstall-server", "settings-uninstall-server-confirm":
            let scrim = HostedServer.new(id: "scrim", name: "Sunday Rifles · Scrim")
            let players = ["Juniper", "Linden", "Alder", "Rowan", "Hazel"].enumerated().map { HostedStatus.Player(id: $0.offset, name: $0.element, score: 0, ping: 8) }
            hosting.preview(servers: [scrim], selection: nil, phases: [scrim.id: .running(since: Date())],
                            statuses: [scrim.id: .init(map: "mp_toujane", gameType: "sd", maxPlayers: 12, players: players)])
        case "settings-uninstall-working": state.choice.files = true; state.phase = .working(progress: 0.5, label: UninstallWords.step(.files))
        case "settings-uninstall-failed":
            state.choice = .init(files: true, cdKey: true)
            state.phase = .failed([.init(path: "~/" + UninstallPlaces.supportFolder, reason: .linkedFolder),
                                   .init(path: "~/" + UninstallPlaces.keyFile, reason: .refused, isKey: true)])
        case "settings-uninstall-app-stayed": state.phase = .appStayed
        case "settings-uninstall-done": state.phase = .done
        case "settings-uninstall-done-all": state.choice = .init(files: true, cdKey: true); state.phase = .done
        default: break
        }
        uninstall = state
        if screen.hasSuffix("-confirm") { requestUninstall() }
    }
    #endif
}
