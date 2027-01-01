import AppKit
import SwiftUI
import UserNotifications

// Owner: ship-shell. Everything outside the window and around the game's lifecycle: links and files
// from Finder and the Dock, the Dock menu, notifications, quitting with the game open, the Game
// Couldn't Start sheet's fixes, File › Launch's target, and the player card's name.

/// Why Launch failed, with the one fix the Game Couldn't Start sheet offers.
enum LaunchProblem: Equatable, Identifiable {
    /// The saved game data folder isn't there (moved, or its drive isn't connected).
    case dataMissing(String)
    /// The folder is there and some of its archives are not.
    case filesMissing(String, [String])
    case dataPathTooLong(String)
    /// This copy of the app is missing the game itself.
    case helperMissing
    /// Anything else, in the error's own words.
    case other(String)
    var id: String { message }
    var message: String {
        switch self {
        case .dataMissing: "The game data folder has moved or its drive isn’t connected."
        case .filesMissing(_, let names): GameFilesWords.problem(GameFilesLook(missing: names)) ?? ""
        case .dataPathTooLong: GameDataFolder.pathTooLongMessage
        case .helperMissing: "This copy of CoD2 Unbound is missing the game itself. Download CoD2 Unbound again to put it back."
        case .other(let text): text
        }
    }
    /// The path to show under the message, when there is one.
    var path: String? {
        switch self {
        case .dataMissing(let path), .filesMissing(let path, _), .dataPathTooLong(let path): PathDisplay.short(path)
        default: nil
        }
    }
    var fixTitle: String {
        switch self {
        case .dataMissing, .dataPathTooLong: "Choose Folder…"
        case .filesMissing: "Check Again"
        case .helperMissing: "Open Releases Page"
        case .other: "Try Again"
        }
    }
    /// Beside Check Again: another copy of the game is the other way out.
    var offersFolder: Bool { if case .filesMissing = self { true } else { false } }
    /// Why the game's folder at `path` can't be used, or nil when nothing is missing.
    static func data(at path: String, complete: Bool) -> LaunchProblem? {
        let gone = GameFilesCheck.gone(path)
        return gone.isEmpty ? complete ? nil : .dataMissing(path) : .filesMissing(path, gone)
    }
}

/// What a name other players see may hold: the config line it is saved in can't carry quotes or separators.
enum PlayerNameRules {
    static func problem(_ name: String) -> String? {
        GameSettings.safeValue(name) ? nil : "A name can’t contain quotes, semicolons, plus signs or backslashes."
    }
    /// The colour codes the game reads in a name (Add Colours…), as the Quake palette names them.
    static let colours: [(code: Int, name: String)] = [(1, "Red"), (2, "Green"), (3, "Yellow"), (4, "Blue"), (5, "Cyan"), (6, "Pink"), (7, "White"), (0, "Black")]
}

@MainActor extension LauncherModel {
    // MARK: While the game runs
    /// Settings › General › Hide CoD2 Unbound while the game is running.
    var hidesLauncherWhilePlaying: Bool { settings.hideWhilePlaying }
    /// The game has the screen: the launcher keeps its Dock icon (clicking it brings the launcher
    /// back), and its windows step aside if the player wants that.
    func gameTookOver() {
        jumpPresented = false; playerCardPresented = false
        page = .home
        guard hidesLauncherWhilePlaying else { return }
        NSApp.windows.forEach { $0.orderOut(nil) }
        // Reconnecting at launch: the window doesn't exist yet, so it hides when it appears.
        if launcherWindow == nil { hideLauncherWindowOnAppear = true }
    }
    /// A launcher that ended while the game had the screen left macOS with "no window", and macOS gives the next
    /// start none either. Without a game its window always shows; one that is about to start a game waits for it.
    var needsWindowAtStart: Bool {
        guard !gameRunning, onboard || (pendingLink == nil && !fastPlay) else { return false }
        return launcherWindow.map { !$0.isVisible && !$0.isMiniaturized } ?? true
    }
    func showWindowAtStart() {
        guard !snapshot else { return }
        Task { [weak self] in
            // The window's scene can take a moment to say how it is opened.
            for _ in 0..<50 {
                guard let self, self.needsWindowAtStart else { return }
                self.bringBackWindow()
                try? await Task.sleep(for: .milliseconds(100))
            }
        }
    }
    /// The main window in front, also when macOS never made it or something took it off the screen.
    func bringBackWindow() {
        if launcherWindow?.isVisible != true { openWindowHandler?(.main) }
        (launcherWindow ?? NSApp.windows.first)?.makeKeyAndOrderFront(nil)
        NSApp.activate(ignoringOtherApps: true)
    }
    /// Watch, in Library: once the game has ended, the launcher goes back to where the recording was started.
    func watch(_ recording: URL, at time: Int? = nil) {
        if !gameRunning { recordings.watched = .init(url: recording, page: recordings.page) }
        play(demo: recording, at: time)
    }
    /// Only after a normal end, since after another one Home says what happened, and only while the launcher
    /// still stands where the game's start left it.
    func returnToRecording(endedNormally: Bool) {
        guard let watched = recordings.watched else { return }
        recordings.watched = nil
        guard endedNormally, page == .home, canNavigate else { return }
        libraryTab = .demos
        navigate(to: .library)
        selectedMedia = media.first { $0.url.path == watched.url.path }?.url
        if let left = watched.page, recordings.reopen(left) { return }
        recordings.cameBack = true
    }
    /// Home's Return to Game and the notice's button: the game in front, the launcher out of its way.
    func returnToGame() {
        guard let pid = activeGamePID, let game = NSRunningApplication(processIdentifier: pid) else { return }
        if hidesLauncherWhilePlaying { launcherWindow?.orderOut(nil); settingsWindow?.orderOut(nil) }
        if #available(macOS 14.0, *) {
            NSApp.yieldActivation(to: game)
            game.activate(from: NSRunningApplication.current, options: [.activateAllWindows])
        } else {
            game.activate(options: .activateAllWindows)
        }
    }
    /// Home's Quit Game and Quit Both: asks the game to quit the way its own Quit does (so it saves its
    /// settings); if it hasn't gone after ten seconds it is stopped. `completion` runs once it has gone.
    /// Home shows Quitting… meanwhile.
    func quitGame(then completion: (@MainActor () -> Void)? = nil) {
        guard let pid = activeGamePID, let game = NSRunningApplication(processIdentifier: pid) else { completion?(); return }
        quitGameTask?.cancel()
        quittingGame = true; gameQuitHere = true
        notice = "Quitting Call of Duty 2…"
        if !game.terminate() { engine?.terminate() }
        quitGameTask = Task { [weak self] in
            for tick in 0..<80 {
                // A later Quit Both takes over; this wait stops here rather than racing to the forced stop.
                if Task.isCancelled { return }
                if game.isTerminated || self?.activeGamePID != pid { break }
                if tick == 40 { _ = game.forceTerminate() }
                try? await Task.sleep(for: .milliseconds(250))
            }
            guard let self, !Task.isCancelled else { return }
            self.quittingGame = false
            if self.notice == "Quitting Call of Duty 2…" { self.notice = "" }
            if !game.isTerminated && self.activeGamePID == pid {
                self.noticeAboutGame("The game didn’t quit. Switch to it and quit from its own menu.")
            }
            completion?()
        }
    }
    /// The controller owns the campaign through every mission handoff.
    func confirmQuitAfterCampaign() {
        confirm(ConfirmationRequest(title: "Single-player is still running",
                                    message: "Quit CoD2 Unbound when you close the game?",
                                    actionTitle: "Quit after game", destructive: false) { [weak self] in
            guard let self else { return }
            if self.campaignRunning { self.quitAfterCampaign = true }
            else { NSApp.terminate(nil) }
        })
    }

    /// Quitting with the game open asks first (AllSheets › Quit while the game runs).
    func confirmQuitWithGame() {
        confirm(ConfirmationRequest(title: "Call of Duty 2 is still running",
                                    message: "Quitting CoD2 Unbound leaves the game open. Match summaries for this session won’t be saved.",
                                    actionTitle: "Quit Launcher Only", destructive: false,
                                    others: [(title: "Quit Both", action: { [weak self] in
                                        self?.quitConfirmed = true
                                        self?.quitGame { NSApp.terminate(nil) }
                                    })]) { [weak self] in
            self?.quitConfirmed = true
            NSApp.terminate(nil)
        })
    }

    // MARK: Launch and its failures
    /// A launch that failed before the game started: the sheet says why and offers the fix.
    func launchFailed(_ error: Error, demo: URL? = nil, at time: Int? = nil, atMenu: Bool = false) {
        failedDemo = demo; failedDemoTime = time; failedMenuLaunch = atMenu
        let problem: LaunchProblem
        if GameDataFolder.pathProblem(dataPath) != nil { problem = .dataPathTooLong(dataPath) }
        else if !dataPath.isEmpty, let missing = LaunchProblem.data(at: dataPath, complete: currentGameData() != nil) { problem = missing }
        else if !FileManager.default.isExecutableFile(atPath: chosenEngine.executable(in: gameBundle).path) { problem = .helperMissing }
        else { problem = .other(error.localizedDescription) }
        launchProblem = problem
        showMainWindow()
        present(.gameCouldNotStart(reason: problem.message))
        recordUsage(.errorShown(.gameCouldNotStart))
    }
    /// The Game Couldn't Start sheet's default action.
    func fixLaunchProblem(choosingFolder: Bool = false) {
        let problem = launchProblem, demo = failedDemo, time = failedDemoTime, atMenu = failedMenuLaunch
        dismissSheet(); launchProblem = nil; failedDemo = nil; failedDemoTime = nil; failedMenuLaunch = false
        switch problem {
        case .filesMissing where choosingFolder: chooseGameFolderAndLaunch(atMenu: atMenu)
        case .dataMissing, .dataPathTooLong: chooseGameFolderAndLaunch(atMenu: atMenu)
        case .helperMissing: NSWorkspace.shared.open(AppUpdate.releases)
        // Try Again and Check Again repeat what failed: the recording, when one was starting, not the game's menu.
        case .filesMissing, .other, nil: play(demo: demo, at: time, atMenu: atMenu)
        }
    }
    /// Choose Folder… from the sheet: a valid folder is remembered and the game starts; a wrong one says what's missing.
    func chooseGameFolderAndLaunch(atMenu: Bool = false) {
        guard let window = launcherWindow ?? NSApp.keyWindow else { return }
        let panel = makeSetupPanel()
        panel.canChooseDirectories = true; panel.canChooseFiles = false; panel.treatsFilePackagesAsDirectories = true
        panel.prompt = "Choose Folder"
        panel.message = "Choose your Call of Duty 2 folder: the one that contains “main” with iw_00.iwd through iw_15.iwd."
        let present = { [weak self] (response: NSApplication.ModalResponse) in
            guard let self, response == .OK, let url = panel.url else { return }
            guard let valid = LauncherFindData(url.path) else {
                if Self.steamDownloadUnfinished(url.path) {
                    self.notice = Self.steamUnfinishedMessage
                    return
                }
                let survey = GameArchives.survey(url.path)
                self.notice = "That folder has \(survey.found) of the 16 game archives. Choose the Call of Duty 2 folder that contains “main” with iw_00.iwd through iw_15.iwd."
                return
            }
            if let problem = self.gameFolderProblem(valid, inUse: true) {
                self.notice = problem
                return
            }
            let previous = self.dataPath
            self.dataPath = valid
            do { try self.rememberData() } catch { self.dataPath = previous; self.notice = error.localizedDescription; return }
            self.confirmedDataPath = valid
            self.gameFolderAccepted()
            self.loadArtwork()
            self.play(atMenu: atMenu)
        }
        // The sheet is closing; wait for it before attaching the panel.
        Task { try? await Task.sleep(for: .milliseconds(350)); panel.beginSheetModal(for: window, completionHandler: present) }
    }

    // MARK: Links and files from outside
    /// Links, demos and configs opened from Finder, a browser or the Dock icon.
    func open(_ urls: [URL]) {
        for url in urls {
            if url.isFileURL {
                switch url.pathExtension.lowercased() {
                case "dm_1": openDemo(url)
                case "cfg": openConfigFile(url)
                default: break
                }
            } else if Self.isSetupLinkScheme(url) {
                // Website setup links go before the server-link handler: none is a server address.
                receiveSetupLink(url)
            } else { receiveLink(url.absoluteString) }
        }
    }
    /// A join link (`cod2x://host:port`, CoD2x's command links, or a pasted `cod2://` one) opens Connect to
    /// Address with the address filled in. It never starts the game by itself.
    func receiveLink(_ text: String) {
        if PrivateInvitation(text) != nil {
            showMainWindow()
            if onboard { pendingJoinAddress = text; return }
            dismissSheet()
            connectToAddress(text, source: .link)
            return
        }
        // Unattended runs (the hand-off tests) keep the direct join they automate.
        if ProcessInfo.processInfo.environment["COD2_SETUP_NONINTERACTIVE"] == "1" { openLink(text); return }
        showMainWindow()
        guard let address = Self.joinAddress(text) else {
            notice = "This link isn’t a server address CoD2 Unbound can open."
            recordUsage(.errorShown(.serverAddress))
            return
        }
        print("CoD2 Unbound: join link opened Connect to Address (\(address)).")
        fflush(stdout)
        let input = ServerAddressInput.parse(text)?.password == nil ? address : text
        if onboard { pendingJoinAddress = input; return }
        dismissSheet()
        connectToAddress(input, source: .link)
    }
    /// The server address in a join link, or nil.
    nonisolated static func joinAddress(_ text: String) -> String? {
        if let link = try? LaunchLink(text) { return link.address }
        for scheme in ["cod2x://", "cod2://"] where text.lowercased().hasPrefix(scheme) {
            var rest = String(text.dropFirst(scheme.count))
            if rest.hasSuffix("/") { rest.removeLast() }
            if rest.lowercased().hasPrefix("connect/") { rest = String(rest.dropFirst(8)) }
            rest = rest.removingPercentEncoding ?? rest
            guard !rest.isEmpty, !rest.contains(" "), (try? LaunchLink.canonicalAddress(rest)) != nil else { return nil }
            return rest
        }
        return nil
    }
    /// A demo double-clicked in Finder: it joins the demos folder (if it isn't there already) and plays.
    func openDemo(_ url: URL) {
        showMainWindow()
        guard !onboard else { notice = "Finish setup, then open the recording again."; return }
        guard !gameRunning else { noticeAboutGame("Close the game before watching a recording."); return }
        recordings.watched = nil
        let folder = home.appendingPathComponent("main/demos")
        if url.standardizedFileURL.deletingLastPathComponent().path == folder.standardizedFileURL.path {
            navigate(to: .library)
            play(demo: folder.appendingPathComponent(url.lastPathComponent))
            return
        }
        // The copy gets a name the game can play (a browser's “round (1).dm_1” becomes “round__1_.dm_1”).
        let base = DemoName.playableName(url.deletingPathExtension().lastPathComponent)
        var target = folder.appendingPathComponent(base + ".dm_1")
        do {
            try FileManager.default.createDirectory(at: folder, withIntermediateDirectories: true)
            var index = 2
            while FileManager.default.fileExists(atPath: target.path) {
                if FileManager.default.contentsEqual(atPath: target.path, andPath: url.path) { break }
                target = folder.appendingPathComponent("\(base)-\(index).dm_1"); index += 1
            }
            if !FileManager.default.fileExists(atPath: target.path) { try FileManager.default.copyItem(at: url, to: target) }
        } catch { notice = "“\(url.lastPathComponent)” couldn’t be added to your demos. \(error.localizedDescription)"; return }
        navigate(to: .library)
        play(demo: target)
    }
    /// A config opened or dropped on the Dock icon or the window: import review opens. Nothing changes until it is applied.
    func openConfigFile(_ url: URL) {
        showMainWindow()
        guard canImport else {
            if gameRunning && !onboard { noticeAboutGame("Close the game, then open the config again.") }
            else { notice = onboard ? "Finish setup, then open the config again." : "Finish the import that is open, then open this config." }
            return
        }
        navigate(to: .configs)
        discover.importFile(url)
    }

    // MARK: Dock menu
    func dockMenu(target: DockMenuTarget) -> NSMenu {
        let menu = NSMenu()
        let recent = recentServers.prefix(5)
        if !recent.isEmpty {
            menu.addItem(NSMenuItem.sectionHeader(title: "Recent servers"))
            for server in recent {
                menu.addItem(target.item(QuakeColors.plain(server.name), enabled: canNavigate) { [weak self] in self?.connect(server, source: .list) })
            }
            menu.addItem(.separator())
        }
        menu.addItem(target.item("Launch", enabled: canNavigate) { [weak self] in self?.launch() })
        menu.addItem(target.item("Rejoin Last Server", enabled: canRejoinLastServer) { [weak self] in self?.rejoinLastServer() })
        menu.addItem(target.item("Connect to Address…", enabled: !onboard) { [weak self] in self?.showMainWindow(); self?.connectToAddress() })
        return menu
    }

    // MARK: Notifications
    /// Setup built the shaders while the launcher was in the background.
    func notifyShadersReady() {
        ShellNotifications.post(id: "shaders-ready", title: "Original shaders are ready", body: "Setup can continue.", kind: .shaders)
    }
    /// An automatic update check found a newer release (ship-settings calls this). Never while the game runs.
    func notifyUpdateReady(version: String, installsOnQuit: Bool) {
        guard !gameRunning, !snapshot else { return }
        ShellNotifications.post(id: "update-\(version)", title: "CoD2 Unbound \(version) is ready",
                                body: installsOnQuit ? "Installs the next time you quit. Click to see what’s new." : "Click to see what’s new.", kind: .update)
    }
    /// A notification was clicked.
    func openNotification(_ kind: ShellNotifications.Kind) {
        showMainWindow()
        if kind == .update { showWhatsNew() }
    }

    // MARK: Player card
    /// The loadout the name is saved in: the one the next game uses.
    var playerLoadoutName: String? { nextGameLoadout?.displayName }
    /// The sidebar plate's second line: the next game's loadout.
    var playerPlateDetail: String {
        if let name = nextGameLoadoutName ?? playerLoadoutName { return "\(name) loadout" }
        return keyVerified ? "CD key looks right" : "CD key needed"
    }
    /// Saves as the person types, after a short pause (one History entry per pause, not per key).
    func schedulePlayerNameSave(_ name: String) {
        playerNameSave?.cancel()
        if let problem = PlayerNameRules.problem(name) { playerCardStatus = nil; playerCardError = problem; return }
        playerCardError = nil
        // The saved name itself (the card opening, or typing back to it) keeps the last status.
        guard name != playerName else { playerNameSave = nil; return }
        playerCardStatus = nil
        guard !name.trimmingCharacters(in: .whitespaces).isEmpty else { playerNameSave = nil; return }
        playerNameSave = Task { [weak self] in
            try? await Task.sleep(for: .milliseconds(700))
            guard let self, !Task.isCancelled else { return }
            self.commitPlayerName(name)
        }
    }
    /// The card closes: anything still waiting is saved now.
    func flushPlayerName(_ name: String) {
        guard playerNameSave != nil else { return }
        playerNameSave?.cancel(); playerNameSave = nil
        guard PlayerNameRules.problem(name) == nil, !name.trimmingCharacters(in: .whitespaces).isEmpty else { return }
        commitPlayerName(name)
    }
    private func commitPlayerName(_ name: String) {
        playerNameSave = nil
        guard name != playerName else { return }
        // Review screens without loadouts keep the name in memory; with the harness's loadouts it saves for real.
        if snapshot && studio.session == nil { playerName = name; playerCardStatus = "Saved to your \(playerLoadoutName ?? "Main") loadout."; return }
        if let error = savePlayerNameNow(name) { playerCardError = error; return }
        playerCardStatus = "Saved to your \(playerLoadoutName ?? "Main") loadout."
        studio.announce(playerCardStatus ?? "")
    }
    /// Writes `name` into the loadout the next game uses, through Config Studio (so History has it
    /// and it can be undone there). Returns what went wrong, or nil.
    func savePlayerNameNow(_ name: String) -> String? {
        guard studio.session != nil else { return "Your name can’t be saved until your loadouts are ready. Try again after the first game." }
        if studio.isReadOnly { return "The game is running. Change your name after you quit it." }
        if studio.catalog == nil { studio.loadCatalogNow() }
        guard let spec = studio.spec(named: "name"), let active = studio.activeProfile else {
            return "Your name can’t be saved until your loadouts are ready. Try again after the first game."
        }
        let focus = studio.current?.profile.id
        let other = focus.map { $0.caseInsensitiveCompare(active.id) != .orderedSame } ?? true
        if other { studio.select(active.id) }
        let before = studio.failure?.title
        studio.set(spec, to: name, summary: "Changed your name")
        let failed = studio.failure.flatMap { $0.title != before ? $0.message : nil }
        if other, let focus { studio.select(focus) }
        if let failed { return failed }
        // The active loadout is the one the game reads (players/active.txt), so this is its name now.
        playerName = name
        return nil
    }
}

/// Dock menu items call back into the model through this target.
@MainActor final class DockMenuTarget: NSObject {
    private final class Action: NSObject { let run: @MainActor () -> Void; init(_ run: @escaping @MainActor () -> Void) { self.run = run } }
    func item(_ title: String, enabled: Bool, _ run: @escaping @MainActor () -> Void) -> NSMenuItem {
        let item = NSMenuItem(title: title, action: enabled ? #selector(runItem(_:)) : nil, keyEquivalent: "")
        item.target = self
        item.representedObject = Action(run)
        item.isEnabled = enabled
        return item
    }
    @objc func runItem(_ sender: NSMenuItem) { (sender.representedObject as? Action)?.run() }
}

/// The two notifications the launcher posts (Surfaces board). Permission is asked the first time
/// one would be useful, never at launch. A process without an app bundle posts nothing.
@MainActor enum ShellNotifications {
    enum Kind: String { case update, shaders }
    static var available: Bool { Bundle.main.bundleURL.pathExtension == "app" && Bundle.main.bundleIdentifier != nil }
    static func post(id: String, title: String, body: String, kind: Kind) {
        guard available else { return }
        let center = UNUserNotificationCenter.current()
        Task { @MainActor in
            guard (try? await center.requestAuthorization(options: [.alert, .sound])) == true else { return }
            let content = UNMutableNotificationContent()
            content.title = title; content.body = body; content.userInfo = ["kind": kind.rawValue]
            try? await center.add(UNNotificationRequest(identifier: id, content: content, trigger: nil))
        }
    }
}
