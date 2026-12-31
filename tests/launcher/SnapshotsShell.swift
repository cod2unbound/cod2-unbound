import AppKit
import SwiftUI

// Review harness, owner ship-shell. Setup, the sidebar, the player card, Jump to…, the shell's sheets
// and alert, and the shell checks.

extension Snapshots {
    /// One screen per Setup board state (Setup, SetupData…, SetupAgain), plus the honest in-between states.
    static let setupScreens = ["setup-welcome", "setup-data", "setup-discs", "setup-data-found", "setup-data-own-folder", "setup-data-bottle", "setup-data-error", "setup-data-missing", "setup-data-damaged", "setup-data-older", "setup-data-path-too-long", "setup-data-unfinished",
                               "setup-steam-unfinished", "setup-steam", "setup-steam-own-folder", "setup-steam-short", "setup-steam-starting", "setup-steam-qr", "setup-steam-not-owned", "setup-steam-downloading",
                               "setup-steam-checking", "setup-steam-stopped", "setup-steam-stopped-details", "setup-steam-sign-in-failed", "setup-steam-done", "setup-key", "setup-key-ok", "setup-key-bad",
                               "setup-key-stored", "setup-shaders", "setup-shaders-starting", "setup-shaders-done", "setup-shaders-failed", "setup-yours", "setup-yours-found", "setup-yours-loaded", "setup-yours-refused", "setup-crash", "setup-usage",
                               "setup-ready", "setup-ready-reports", "setup-ready-approximate", "setup-ready-link", "setup-again", "setup-again-data"]
    /// Every ship-shell screen: setup, the player card (HomePlayer), Jump to… (HomeJump), the sidebar
    /// without favourites, the status toasts, the quit alert and The game couldn't start.
    static var shellScreens: [String] {
        setupScreens + ["home-notice", "home-game-running", "home-loadout-player-card", "home-loadout-player-card-no-key", "home-jump", "home-no-favorites",
                        "home-quit-running", "sheet-game-could-not-start", "sheet-game-could-not-start-file", "sheet-game-could-not-start-other", "sheet-crash-reports-question",
                        "sheet-usage-question", "sheet-usage-preview",
                        "sheet-problem-report", "sheet-problem-report-saving", "sheet-problem-report-saved", "sheet-problem-report-failed",
                        "sheet-problem-report-failed-write", "sheet-problem-report-failed-check"]
    }
    /// Window-driving suites, run by `--suite NAME` (snapshots.py runs every suite `--list-suites` prints).
    static let shellSuites: [Suite] = [Suite(name: "shell-actions", run: ShellPreview.actions), Suite(name: "shell-accessibility", run: ShellPreview.accessibility),
                                      Suite(name: "problem-report", run: ProblemReportChecks.run)]
}

/// Shell and setup checks exercise the shipping views with synthetic data only.
@MainActor enum ShellPreview {
    struct Failure: Error { let message: String }
    static func require(_ condition: Bool, _ message: String) throws {
        if !condition { throw Failure(message: message) }
    }
    static func settle(_ milliseconds: Int = 650) async { try? await Task.sleep(for: .milliseconds(milliseconds)) }
    static func element(_ label: String, role: String = "AXButton", in window: NSWindow) -> AccessibilityTree.Element? {
        AccessibilityTree.elements(of: window).first { $0.role == role && $0.label == label }
    }
    static func click(_ title: String, in window: NSWindow) async throws {
        // A step can expose its new controls while the previous layout is still moving.
        // Wait for a stable target before sending one click. Never repeat an action.
        var previous: CGRect?
        for _ in 0..<20 {
            let button = element(title, in: window)
            if let button, !button.frame.isEmpty, button.frame == previous {
                ConfigsPreview.click(window, element: button)
                await settle(1000)
                return
            }
            previous = button?.frame
            await settle(100)
        }
        let buttons = AccessibilityTree.elements(of: window).filter { $0.role == "AXButton" }.map(\.label)
        throw Failure(message: "No stable button: \(title) (have \(buttons))")
    }
    /// Typing into a field as a person does: click it, select what's there, and insert through the
    /// field editor, so SwiftUI's binding sees the edit.
    static func type(_ text: String, into element: AccessibilityTree.Element, in window: NSWindow) async throws {
        ConfigsPreview.click(window, element: element)
        await settle(300)
        guard let editor = window.firstResponder as? NSTextView else { throw Failure(message: "“\(element.label)” did not take focus") }
        editor.selectAll(nil)
        if text.isEmpty { editor.deleteBackward(nil) } else { editor.insertText(text, replacementRange: editor.selectedRange()) }
        await settle(300)
    }
    /// A key through the event queue, so local monitors (Jump to…) see it as they would a real one.
    static func post(_ window: NSWindow, keyCode: UInt16, characters: String, modifiers: NSEvent.ModifierFlags = []) async {
        for type in [NSEvent.EventType.keyDown, .keyUp] {
            if let event = NSEvent.keyEvent(with: type, location: .zero, modifierFlags: modifiers, timestamp: ProcessInfo.processInfo.systemUptime,
                                            windowNumber: window.windowNumber, context: nil, characters: characters,
                                            charactersIgnoringModifiers: characters, isARepeat: false, keyCode: keyCode) {
                NSApp.postEvent(event, atStart: false)
            }
        }
        await settle(400)
    }

    static func actions(output: URL) async -> Bool {
        let model = LauncherModel(snapshot: true)
        var opened: [LauncherWindowID] = []
        model.openWindowHandler = { opened.append($0) }
        model.preview("setup-welcome")
        let window = await Snapshots.show(model: model, dark: true, glass: true)
        defer { window.orderOut(nil); window.close() }
        AccessibilityTree.wake(window)
        do {
            // Welcome → Game data → CD key (stored) → Shaders → Make it yours → Ready, with real clicks.
            try await click("Get Started", in: window)
            try require(model.setupStep == .data && model.setupCanContinue, "Get Started opens Game data with the found folder")
            try await click("Continue", in: window)
            try require(model.setupStep == .key && model.keyReady, "A stored key needs no typing")
            try require(element("Replace…", in: window) != nil, "A stored key offers Replace…")
            try await click("Continue", in: window)
            try require(model.setupStep == .shaders && !model.shaderFailed, "Stored-key Continue reaches ready shaders")
            try await click("Back", in: window)
            try require(model.setupStep == .key && model.keyReady && model.keyInput.isEmpty, "Back keeps the stored key and asks for nothing")
            try await click("Continue", in: window)
            try await click("Continue", in: window)
            try require(model.setupStep == .yours, "Shaders › Continue reaches Make it yours")
            guard let name = AccessibilityTree.elements(of: window).first(where: { $0.role == "AXTextField" && $0.label == "In-game name" }) else {
                throw Failure(message: "Make it yours has no name field")
            }
            try await type("^1Red ^7Fox", into: name, in: window)
            guard let windowed = AccessibilityTree.elements(of: window).first(where: { $0.label.hasPrefix("Window. ") }) else { throw Failure(message: "No Window display choice") }
            ConfigsPreview.click(window, element: windowed)
            await settle()
            try require(model.setupName == "^1Red ^7Fox" && model.setupDisplayMode == "windowed", "Name and display choice are held until Continue (\(model.setupName), \(model.setupDisplayMode))")
            try require(model.settings.fullscreen != "windowed", "Make it yours changes nothing before Continue")
            try await click("Continue", in: window)
            try require(model.setupStep == .crash && model.playerName == "^1Red ^7Fox" && model.settings.fullscreen == "windowed", "Continue applies the name and the display mode, then asks about crash reports")
            ConfigsPreview.press(window, keyCode: 36, characters: "\r")
            await settle()
            try require(model.setupStep == .crash && !model.settings.crashReportsAsked, "Return answers nothing: the question has no default")
            try await click("Don’t Send", in: window)
            try require(model.setupStep == .ready && !model.settings.sendCrashReports && model.settings.crashReportsAsked, "Don’t Send is an answer and moves on")
            try await click("Back", in: window)
            try await click("Send Crash Reports", in: window)
            try require(model.setupStep == .ready && model.settings.sendCrashReports, "Send Crash Reports turns reports on")
            try require(AccessibilityTree.elements(of: window).contains { ($0.label + " " + $0.value).contains("Sent to the project if the game crashes") }, "Ready shows the answer")
            let summary = AccessibilityTree.elements(of: window).filter { ($0.label + " " + $0.value).contains("Fox") }
            try require(summary.contains { ($0.label + " " + $0.value).contains("Red Fox · Window at") }, "Ready summarises the real name and display: \(summary.map(\.line))")
            ConfigsPreview.press(window, keyCode: 36, characters: "\r")
            await settle()
            try require(!model.onboard && model.page == .home, "Return on Ready opens the launcher without starting a game")
            print("PASS: seven setup steps with real clicks; a stored key is kept across Back; Make it yours applies only on Continue; the crash reports question has no default")

            // Game data › Download from Steam… and back out again (nothing is fetched in the harness).
            model.preview("setup-data")
            await settle()
            try await click("Download from Steam…", in: window)
            try require(model.setupStep == .data && model.steam.phase == .offer && model.setupCanContinue, "Download from Steam… opens the offer")
            try await click("Continue", in: window)
            try require(model.steam.phase == .starting && !model.setupCanContinue, "Continue goes to the sign-in, where Continue waits for the phone")
            try await click("Back", in: window)
            try require(model.steam.phase == .offer, "Back from the sign-in is the offer")
            try await click("Back", in: window)
            try require(model.steam.phase == .off && model.setupStep == .data && element("Download from Steam…", in: window) != nil, "Back from the offer is the game data step")
            model.preview("setup-steam-downloading")
            await settle()
            try require(element("Stop", in: window) != nil && !model.setupCanContinue, "While downloading there is Stop, and Continue waits")
            model.preview("setup-steam-done")
            await settle()
            try await click("Continue", in: window)
            try require(model.setupStep == .key && !model.steamActive, "Continue after a download goes on to the CD key")
            print("PASS: the Steam download opens from Game data, backs out step by step, and ends at the CD key")

            // CD key entry: checksum as you type, Skip for Now.
            model.preview("setup-key")
            await settle()
            guard let key = AccessibilityTree.elements(of: window).first(where: { $0.role == "AXTextField" && $0.label == "CD key, twenty characters" }) else {
                throw Failure(message: "The CD key step has no key field")
            }
            try await type("0000-0000-0000-0000-86D0", into: key, in: window)
            try require(model.keyCheck == .mismatch && !model.setupCanContinue, "A full key that fails the checksum blocks Continue")
            try require(AccessibilityTree.elements(of: window).contains { $0.label.contains("checksum doesn’t match") || $0.value.contains("checksum doesn’t match") }, "The mismatch is explained beside the field")
            try await type(LauncherModel.previewKey, into: key, in: window)
            try require(model.keyCheck == .verified && model.setupCanContinue && element("Skip for Now", in: window) == nil, "A verified checksum enables Continue in place of Skip")
            try await type("", into: key, in: window)
            try await click("Skip for Now", in: window)
            try require(model.setupStep == .shaders && !model.keyVerified && model.keyInput.isEmpty, "Skip for Now moves on without storing anything")
            print("PASS: the CD key checksum verifies as you type; Skip for Now stores nothing")

            // Set Up Again: Cancel at every step restores the folder and the page it came from.
            model.onboard = false; model.navigate(to: .library); model.restartSetup()
            await settle()
            try require(model.canCancelSetup && element("Cancel", in: window) != nil, "Set Up Again shows Cancel")
            let original = model.dataPath
            let folder = output.appendingPathComponent("synthetic-game")
            try FileManager.default.createDirectory(at: folder.appendingPathComponent("main"), withIntermediateDirectories: true)
            defer { try? FileManager.default.removeItem(at: folder) }
            for index in 0..<16 { try Data().write(to: folder.appendingPathComponent(String(format: "main/iw_%02d.iwd", index))) }
            try require(model.chooseData(folder), "Complete dropped/selected folders are accepted")
            await settle()
            ConfigsPreview.press(window, keyCode: 53, characters: "\u{1b}")
            await settle()
            try require(!model.onboard && model.page == .library && model.dataPath == original, "Escape cancels and restores the unconfirmed folder and originating page")
            model.restartSetup()
            try FileManager.default.removeItem(at: folder.appendingPathComponent("main/iw_04.iwd"))
            try require(!model.chooseData(folder) && model.dataError.hasPrefix("This file is missing: main/iw_04.iwd. ") && !model.setupCanContinue,
                        "A folder missing one archive names it and blocks Continue: \(model.dataError)")
            try require(model.dataArchivesFound == 15, "The refused folder's archives are counted")
            try require(model.notice.isEmpty, "Folder validation does not use the toast")
            var panel: NSOpenPanel?
            model.makeSetupPanel = { let value = NSOpenPanel(); panel = value; return value }
            await settle()
            try await click("Choose Folder…", in: window)
            try require(window.attachedSheet != nil && panel?.sheetParent === window, "Choose Folder must attach its native panel to the launcher")
            panel?.cancel(nil)
            for _ in 0..<20 where window.attachedSheet != nil { await settle(100) }
            await settle()
            try require(window.attachedSheet == nil, "Cancel closes only the folder sheet")
            // A click on a window that isn't key only activates it, so give the window key back first.
            window.makeKeyAndOrderFront(nil)
            await settle(300)
            try require(window.isKeyWindow, "The launcher window is key again after the folder sheet")
            // The setup bar's Cancel: the lowest one on screen (a closing panel can still list its own).
            let cancels = AccessibilityTree.elements(of: window).filter({ $0.role == "AXButton" && $0.label == "Cancel" })
            guard let cancel = cancels.max(by: { $0.frame.minY < $1.frame.minY }) else {
                throw Failure(message: "Set Up Again has no Cancel")
            }
            ConfigsPreview.click(window, element: cancel)
            await settle()
            // AppKit can drop the first posted click after the system's folder panel closes, although the
            // window is key and only this Cancel is listed (about half the runs; a click 0.7 s later
            // always lands). The check is that Cancel leaves setup, so a dropped click is posted again.
            if model.onboard {
                await settle(700)
                ConfigsPreview.click(window, element: cancel)
                await settle()
            }
            try require(!model.onboard && model.page == .library, "Cancel leaves Set Up Again for the page it came from (onboard \(model.onboard), page \(model.page), sheet \(window.attachedSheet != nil))")
            print("PASS: Set Up Again cancels from any step with nothing changed; a wrong folder names what's missing; Choose Folder attaches its panel")

            // Ready › Find a Server; a join link during setup waits for setup to finish.
            model.preview("setup-ready")
            model.receiveLink("cod2x://203.0.113.24:28960")
            try require(model.sheet == nil && model.pendingJoinAddress == "203.0.113.24:28960", "A link during setup waits")
            await settle()
            try await click("Find a Server", in: window)
            try require(!model.onboard && model.page == .servers, "Find a Server completes setup into Servers")
            if case .connect(let address) = model.sheet { try require(address == "203.0.113.24:28960", "The waiting link fills Connect to Address") }
            else { throw Failure(message: "Setup's end opens Connect to Address for the waiting link") }
            model.dismissSheet()
            await settle()
            print("PASS: Find a Server completes into Servers; a link that arrived during setup opens Connect to Address afterwards")

            // Links never start the game: each opens Connect to Address with the address filled in.
            for (link, address) in [("cod2x://203.0.113.24:28960", "203.0.113.24:28960"), ("cod2://198.51.100.7:28960/", "198.51.100.7:28960"),
                                    ("cod2x://connect/127.0.0.1:28961", "127.0.0.1:28961"), ("cod2x://connect%20localhost%3A28963%20password%20%22p%22", "localhost:28963")] {
                try require(LauncherModel.joinAddress(link) == address, "\(link) reads as \(address), not \(LauncherModel.joinAddress(link) ?? "nil")")
            }
            try require(LauncherModel.joinAddress("cod2x://evil;quit") == nil && LauncherModel.joinAddress("https://example.com") == nil, "Other links are refused")
            model.receiveLink("cod2x://203.0.113.24:28960")
            await settle()
            if case .connect(let address) = model.sheet { try require(address == "203.0.113.24:28960" && !model.gameRunning, "A link opens Connect to Address and starts nothing") }
            else { throw Failure(message: "A join link must open Connect to Address") }
            model.dismissSheet()
            await settle()
            let passwordLink = "cod2x://connect%20localhost%3A28960%20password%20%22fixture%22"
            model.receiveLink(passwordLink)
            if case .connect(let input) = model.sheet {
                try require(input.flatMap(ServerAddressInput.parse)?.password == "fixture", "A join link keeps its password for Connect to Address")
            } else { throw Failure(message: "A passworded link must open Connect to Address") }
            model.dismissSheet()
            print("PASS: cod2x and cod2 links open Connect to Address with the address filled in and never start the game")

            // Sidebar: labelled pages, starred servers with player counts, the Settings row, the plate.
            model.preview("home")
            await settle()
            let sidebar = AccessibilityTree.elements(of: window)
            for label in ["Home, Command 1", "Servers, Command 2", "Library, Command 3", "Configs, Command 4", "Settings, Command comma",
                          "Favorite server Northern Lights, 18 of 24 players"] {
                try require(sidebar.contains { $0.label == label || $0.value == label }, "The sidebar names “\(label)”")
            }
            opened.removeAll()
            try await click("Settings, Command comma", in: window)
            try require(opened.contains(.settings), "The Settings row opens the Settings window")
            guard let star = sidebar.first(where: { $0.label.hasPrefix("Favorite server Desert Fox") }) else { throw Failure(message: "Desert Fox is starred in the preview") }
            ConfigsPreview.click(window, element: star)
            await settle()
            try require(model.page == .servers && model.selectedServer == "203.0.113.90:28962", "A starred server opens Servers with it selected")
            print("PASS: sidebar rows are named with their shortcuts; Settings opens its window; a starred server opens in Servers")

            // Player card: opened from the plate, saved as you type into the synthetic Main loadout.
            let loadouts = try ConfigsPreview.seed(model, screen: "home-loadout-player-card")
            defer { try? FileManager.default.removeItem(at: loadouts) }
            try await ConfigsPreview.prepare(model, screen: "home-loadout-player-card", home: loadouts)
            model.navigate(to: .home)
            await settle()
            guard let plate = AccessibilityTree.elements(of: window).first(where: { $0.role == "AXButton" && $0.label.hasSuffix("Open your player card") }) else {
                throw Failure(message: "The player plate is not a button")
            }
            ConfigsPreview.click(window, element: plate)
            await settle(900)
            try require(model.playerCardPresented, "The plate opens the player card")
            guard let card = NSApp.windows.first(where: { $0 !== window && $0.isVisible && String(describing: Swift.type(of: $0)).contains("Popover") }) else {
                throw Failure(message: "The player card is not a visible popover")
            }
            AccessibilityTree.wake(card)
            guard let field = AccessibilityTree.elements(of: card).first(where: { $0.role == "AXTextField" && $0.label == "In-game name" }) else {
                throw Failure(message: "The player card has no name field")
            }
            try await type("^2Moss", into: field, in: card)
            await settle(900)
            try require(model.playerName == "^2Moss" && model.playerCardStatus == "Saved to your Main loadout.", "The name saves after a pause: \(model.playerName) / \(model.playerCardStatus ?? "nil")")
            let active = ((try? String(contentsOf: loadouts.appendingPathComponent("main/players/active.txt"), encoding: .isoLatin1)) ?? "Main")
                .trimmingCharacters(in: .whitespacesAndNewlines)
            let saved = (try? String(contentsOf: loadouts.appendingPathComponent("main/players/\(active)/config_mp.cfg"), encoding: .isoLatin1)) ?? ""
            let names = saved.split(separator: "\n").filter { $0.lowercased().contains(" name ") }
            try require(names.contains { $0.contains("\"^2Moss\"") }, "The name is written to the \(active) loadout's config_mp.cfg: \(names)")
            try await type("bad\"name", into: field, in: card)
            try require(model.playerCardError != nil && model.playerName == "^2Moss", "A name with a quote is refused and nothing is saved")
            try await type("^2Moss", into: field, in: card)
            if let done = AccessibilityTree.elements(of: card).first(where: { $0.role == "AXButton" && $0.label == "Done" }) { AccessibilityTree.press(done) }
            await settle()
            try require(!model.playerCardPresented, "Done closes the player card")
            print("PASS: the player card saves the name as you type, refuses quotes, and Done closes it")

            // Jump to…: finds servers in memory, moves with ↓, Return opens, Escape closes.
            // Skip for Now left this preview without a key. Restore the seeded state so
            // the missing-key question does not come before the server password.
            model.keyVerified = true
            model.showJump()
            await settle(900)
            try require(model.jumpPresented, "⌘K's action opens Jump to…")
            guard let jump = AccessibilityTree.elements(of: window).first(where: { $0.role == "AXTextField" && $0.label == "Jump to" }) else {
                throw Failure(message: "Jump to… has no search field")
            }
            try await type("north", into: jump, in: window)
            let found = JumpIndex.items(model, query: "north")
            try require(found.first?.title == "Northern Lights | Public" && found.first?.section == .servers, "“north” finds Northern Lights first: \(found.map(\.title))")
            let settingsRows = JumpIndex.items(model, query: "vertical")
            try require(settingsRows.contains { $0.title == "Vertical sync" && $0.detail == "Settings › Display" }, "Settings rows are found by their visible names")
            await post(window, keyCode: 53, characters: "\u{1b}")
            try require(!model.jumpPresented, "Escape closes Jump to…")
            model.showJump()
            await settle(900)
            guard let again = AccessibilityTree.elements(of: window).first(where: { $0.role == "AXTextField" && $0.label == "Jump to" }) else {
                throw Failure(message: "Jump to… has no search field the second time")
            }
            try await type("sessions", into: again, in: window)
            await post(window, keyCode: 36, characters: "\r")
            let lockedAddress = model.servers.first { $0.password }?.address
            if case .password(let address, _)? = model.sheet {
                try require(!model.jumpPresented && lockedAddress == address, "Return on a locked server asks for its password")
            } else {
                throw Failure(message: "Return on a locked server did not open its password sheet")
            }
            model.dismissSheet()
            await settle()
            print("PASS: Jump to… finds servers, settings and actions. Return joins a server and Escape closes the palette.")

            model.page = .servers; model.selectedServer = "198.51.100.7:28960"
            try require(model.selected?.address == "198.51.100.7:28960", "Servers shows a selection")
            let launch = JumpIndex.items(model, query: "Launch").first { $0.keys == "⌘↩" }
            try require(launch?.title == "Launch", "Jump’s Launch opens the game menu even with a selected server")
            let rejoin = JumpIndex.items(model, query: "Rejoin").first { $0.keys == "⇧⌘↩" }
            try require(rejoin?.title == "Rejoin Last Server", "Jump offers Rejoin Last Server as its own action")
            model.page = .home

            // Sheets and the quit alert.
            model.preview("sheet-game-could-not-start")
            await settle()
            let sheetWindow = window.attachedSheet ?? window
            AccessibilityTree.wake(sheetWindow)
            let failed = AccessibilityTree.elements(of: sheetWindow)
            for label in ["Show Log", "Cancel", "Choose Folder…"] { try require(failed.contains { $0.role == "AXButton" && $0.label == label }, "The game couldn’t start offers \(label)") }
            try require(failed.contains { $0.label.contains("/Volumes/Games/CoD2") || $0.value.contains("/Volumes/Games/CoD2") }, "The sheet shows the missing folder")
            if let cancel = failed.first(where: { $0.role == "AXButton" && $0.label == "Cancel" }) { AccessibilityTree.press(cancel) }
            await settle()
            try require(model.sheet == nil && model.launchProblem == nil, "Cancel closes The game couldn’t start")
            model.gameRunning = true
            model.confirmQuitWithGame()
            await settle()
            try require(model.confirmation?.actionTitle == "Quit Launcher Only" && model.confirmation?.others.map(\.title) == ["Quit Both"] && model.confirmation?.destructive == false,
                        "Quitting with the game open asks Quit Launcher Only, Quit Both or Cancel")
            try require(window.attachedSheet != nil, "The quit question is an alert attached to the window")
            model.confirmation = nil
            await settle()
            print("PASS: The game couldn’t start names the folder and offers Choose Folder…, Show Log and Cancel; quitting with the game open asks first")

            // Dock menu: recent servers, Launch, Rejoin Last Server, Connect to Address…; dimmed while the game runs.
            let target = DockMenuTarget()
            let running = model.dockMenu(target: target)
            try require(running.items.first { $0.title == "Launch" }?.isEnabled == false, "Launch is dimmed while the game runs")
            model.gameRunning = false
            let menu = model.dockMenu(target: target)
            let titles = menu.items.filter { !$0.isSeparatorItem }.map(\.title)
            try require(titles == ["Recent servers", "Northern Lights | Public", "Sunday Rifles · EU", "Eastern Front", "Launch", "Rejoin Last Server", "Connect to Address…"],
                        "The Dock menu matches the Surfaces board: \(titles)")
            try require(menu.items.first { $0.title == "Connect to Address…" }?.isEnabled == true, "Connect to Address… is available from the Dock")
            print("PASS: the Dock menu lists recent servers and the three actions, dimmed while the game runs")

            // Toasts.
            model.preview("home-notice")
            await settle()
            let elements = AccessibilityTree.elements(of: window)
            let dismiss = elements.first { $0.label == "Dismiss message" && $0.role == "AXButton" }
            try require(dismiss != nil, "The status must have a Dismiss message button")
            let oldNotice = model.notice
            model.notice = "The game closed. You can launch again."
            await settle()
            let updatedStatus = AccessibilityTree.elements(of: window)
            try require(updatedStatus.contains { $0.label == model.notice || $0.value == model.notice }, "Updated status is available to VoiceOver")
            try require(!updatedStatus.contains { $0.label == oldNotice || $0.value == oldNotice }, "Status must not retain a stale accessible label")
            try await click("Dismiss message", in: window)
            try require(model.notice.isEmpty, "Dismiss clears the status")
            model.gameRunning = true
            try require(!model.canNavigate && !model.canImport, "Game-running command guards")
            model.preview("home-game-running")
            await settle()
            let runningButtons = AccessibilityTree.elements(of: window).filter { $0.role == "AXButton" }.map(\.label)
            try require(runningButtons.contains("Return to Game") && !runningButtons.contains("Dismiss message"), "The running-game explanation must keep its way back to the game")
            model.gameRunning = false; model.onboard = true
            try require(!model.canNavigate && !model.canImport, "Setup command guards")
            print("PASS: the status toast updates for VoiceOver and dismisses; setup and game-running command guards hold")

            // Both ways into Connect to Address use Join even when other pages are unavailable.
            model.onboard = false
            model.preview("home-game-running")
            await settle()
            model.receiveLink("cod2://127.0.0.1:28961")
            await settle()
            try await click("Join", in: window.attachedSheet ?? window)
            try require(model.sheet == nil && model.pendingLink?.address == "127.0.0.1:28961" && model.gameRunning,
                        "Join in a server link's sheet submits the address while a game runs")
            model.connectToAddress()
            await settle()
            let addressSheet = window.attachedSheet ?? window
            guard let field = element("Server address", role: "AXTextField", in: addressSheet) else {
                throw Failure(message: "Connect to Address is missing the address field")
            }
            try await type("127.0.0.1:28962", into: field, in: addressSheet)
            try await click("Join", in: addressSheet)
            try require(model.sheet == nil && model.pendingLink?.address == "127.0.0.1:28962" && model.gameRunning,
                        "Join submits a typed address while a game runs")
            guard let locked = model.servers.first(where: { $0.password }) else {
                throw Failure(message: "Missing passworded server fixture")
            }
            model.rememberPassword("fixture", for: locked.address)
            model.receiveLink("cod2://\(locked.address)")
            await settle()
            try await click("Join", in: window.attachedSheet ?? window)
            guard case .password = model.sheet else { throw Failure(message: "Join asks for the password of a locked server") }
            try await click("Join", in: window.attachedSheet ?? window)
            try require(model.sheet == nil && model.pendingLink?.password == "fixture" && model.gameRunning,
                        "Join submits the password while a game runs")
            print("PASS: Connect to Address submits a link, typed address or password while a game runs")

            return true
        } catch {
            print("FAIL: shell actions: \((error as? Failure)?.message ?? error.localizedDescription)")
            return false
        }
    }

    /// Every setup and shell screen: no unnamed control, no roleless text, the step's default action
    /// present by its title, and setup's progress read as one “Step N of 7, …” element.
    static func accessibility(output: URL) async -> Bool {
        var passed = true
        for screen in Snapshots.shellScreens {
            let model = LauncherModel(snapshot: true); model.preview(screen)
            // The player card's screens use the harness's synthetic loadouts, as their captures do.
            var home: URL?
            if screen.hasPrefix("home-loadout") {
                do { home = try ConfigsPreview.seed(model, screen: screen); try await ConfigsPreview.prepare(model, screen: screen, home: home!) }
                catch { print("FAIL: loadouts for \(screen): \(error)"); passed = false; continue }
            }
            defer { if let home { try? FileManager.default.removeItem(at: home) } }
            let window = await Snapshots.show(model: model, dark: true, glass: true, screen: screen)
            await settle()
            let popover = NSApp.windows.first { $0 !== window && $0.isVisible && String(describing: Swift.type(of: $0)).contains("Popover") }
            let target = window.attachedSheet ?? popover ?? window
            AccessibilityTree.wake(target)
            let tree = AccessibilityTree.read(target)
            let unnamed = AccessibilityTree.unnamed(tree.elements)
            let roleless = AccessibilityTree.roleless(tree.elements)
            var ok = unnamed.isEmpty && roleless.isEmpty && tree.problems.isEmpty
            var detail = ""
            if model.onboard {
                let primary = tree.elements.contains { $0.role == "AXButton" && $0.label == model.setupPrimaryTitle }
                let step = model.setupStep
                let words = "Step \(model.setupStepNumber) of \(model.setupStepCount), \(step.title)"
                let indicators = tree.elements.filter { $0.label == words || $0.value == words }
                ok = ok && primary && indicators.count == 1
                detail = ", primary “\(model.setupPrimaryTitle)” \(primary), step indicator \(indicators.count)"
            }
            if screen == "sheet-usage-question" {
                let label = AccessibilityTree.focusedLabel()
                ok = ok && label == UsageDataQuestion.send
                detail += ", initial focus “\(label)” (expected “\(UsageDataQuestion.send)”)"
            }
            let expected = labels[screen] ?? []
            // Rows read as one element ("path, 4 of 16 game archives found"), so a label may be part of one.
            let missing = expected.filter { label in !tree.elements.contains { $0.label.contains(label) || $0.fullValue.contains(label) } }
            ok = ok && missing.isEmpty
            passed = passed && ok
            print("A11Y \(screen): \(unnamed.count) unnamed controls, \(roleless.count) roleless elements\(detail)\(missing.isEmpty ? "" : ", missing \(missing)")")
            for item in roleless { print("A11Y roleless: \(item.line)") }
            for (item, why) in unnamed { print("A11Y unnamed: \(item.line) \(why)") }
            try? tree.elements.map(\.line).joined(separator: "\n").write(to: output.appendingPathComponent(screen + ".txt"), atomically: true, encoding: .utf8)
            popover?.orderOut(nil)
            window.attachedSheet.map { window.endSheet($0) }
            window.orderOut(nil); window.close()
        }
        print(passed ? "PASS: every setup and shell control is named, nothing is roleless, each step's action and progress are read" : "FAIL: shell accessibility")
        return passed
    }
    /// Labels a screen must expose, so an empty or unbuilt tree can't pass.
    static let labels: [String: [String]] = [
        "setup-welcome": ["Welcome to CoD2 Unbound", "Get Started"],
        "setup-data": ["Choose Folder…", "Install from Discs…", "Download from Steam…", "Other ways to get the files"],
        "setup-discs": ["Install from discs", "Add Disc…", "Choose Folder…", "Cancel", "Install"],
        "setup-data-unfinished": ["Choose Folder…", "An unfinished Steam download", "Finish the Download…"],
        "setup-steam-unfinished": ["Your Steam download isn’t finished", "Finish the Download…", "Choose Folder…"],
        "setup-steam": ["Download your copy from Steam", "Language", "Change…", "Signed out when it ends", "~/Games/CoD2, 212 GB free on this Mac"],
        "setup-steam-short": ["The download needs about 4 GB", "Change…"],
        "setup-steam-starting": ["Getting the download tool…", "Open the Steam app on your phone."],
        "setup-steam-qr": ["QR code for the Steam app", "Waiting for you to approve on your phone…", "Open the Steam app on your phone."],
        "setup-steam-not-owned": ["Use Another Account", "Choose Folder…", "Call of Duty 2 on Steam"],
        "setup-steam-downloading": ["Stop", "1.42 of 3.70 GB · about 6 minutes left", "Approved on your phone", "Check every file"],
        "setup-steam-checking": ["Checking the files…", "Downloaded"],
        "setup-steam-stopped": ["Resume", "Choose Folder Instead…", "The download stopped at 1.42 of 3.70 GB"],
        "setup-steam-stopped-details": ["Hide Details", "What the download tool said"],
        "setup-steam-sign-in-failed": ["Try Again", "The sign-in didn’t go through"],
        "setup-steam-done": ["Downloaded and checked", "3.70 GB from Steam", "Signed out of Steam."],
        "setup-crash": ["Send crash reports?", "Don’t Send", "See What’s Sent…", "What is removed"],
        "setup-ready-reports": ["Crash reports", "On"],
        "setup-usage": ["Send usage data?", "Step 7 of 8, Usage data", "Don’t Send", "Send Usage Data", "See What’s Sent…", "What never is"],
        "sheet-usage-question": ["Send usage data to CoD2 Unbound?", "Don’t Send", "Send Usage Data", "See What’s Sent…", "Where it goes"],
        "sheet-usage-preview": ["What is sent", "Screens", "This Mac, your country", "The exact text of one event", "Copy", "Done"],
        "sheet-crash-reports-question": ["Send crash reports to CoD2 Unbound?", "Don’t Send", "Send Crash Reports", "See What’s Sent…"],
        "setup-data-found": ["Choose a Different Folder…", "Game data found", "Check this Mac"],
        "setup-data-bottle": ["Choose a Different Folder…", "Game data found", "Juniper"],
        "setup-data-error": ["Choose Folder…", "4 of 16 game archives found"],
        "setup-data-missing": ["Choose Folder…", "13 of 16 game archives found", "Check Again"],
        "setup-data-damaged": ["Choose Folder…", "All 16 game archives present, one of them incomplete", "Check Again"],
        "setup-data-older": ["Choose Folder…", "15 of 16 game archives found", "Check Again"],
        "setup-data-own-folder": ["Choose Folder…", "Inside CoD2 Unbound’s own folder", "This folder is inside CoD2 Unbound’s own folder"],
        "setup-steam-own-folder": ["The folder you chose, ", "Change…"],
        "setup-data-path-too-long": ["Choose Folder…", "Path too long", "This folder’s path is too long for the game."],
        "setup-key": ["CD key, twenty characters", "Paste", "Skip for Now"],
        "setup-key-bad": ["CD key, twenty characters", "Skip for Now"],
        "setup-key-stored": ["Replace…", "Key looks right"],
        "setup-shaders": ["Building shaders"],
        "setup-shaders-failed": ["Try Again", "Choose Mac Copy…"],
        "setup-yours": ["Your config", "The game’s defaults", "My own config", "In-game name", "Skip for Now"],
        "setup-yours-found": ["A player profile is in your game folder", "Use This Profile", "In-game name"],
        "setup-yours-loaded": ["config_mp.cfg", "Review…", "Choose Another…", "From your config. Shows as"],
        "setup-yours-refused": ["Couldn’t read it", "Choose Another…"],
        "setup-ready": ["Find a Server", "Open CoD2 Unbound"],
        "setup-again": ["Cancel", "Back", "Replace…"],
        "home-loadout-player-card": ["In-game name", "Replace…", "Loadout for your next game", "Done", "Add colours…"],
        "home-loadout-player-card-no-key": ["Enter Key…", "Not entered"],
        "home-jump": ["Jump to"],
        "home-quit-running": ["Quit Launcher Only", "Quit Both", "Cancel"],
        "sheet-game-could-not-start": ["Choose Folder…", "Show Log", "Save Problem Report…", "Cancel"],
        "sheet-game-could-not-start-file": ["Check Again", "Choose Folder…", "Save Problem Report…", "Cancel"],
        "sheet-game-could-not-start-other": ["Try Again", "Show Log", "Save Problem Report…", "Cancel"],
        "sheet-problem-report": ["Save a problem report", "What goes in", "Left out or blanked", "Cancel", "Save…"],
        "sheet-problem-report-saving": ["Saving the problem report…", "Blanking passwords and names in the logs · 3 of 5", "Cancel"],
        "sheet-problem-report-saved": ["Problem report saved", "CoD2 Unbound problem report 2026-12-19 14.02.zip", "Show in Finder", "Done"],
        "sheet-problem-report-failed": ["The problem report couldn’t be saved", "Cancel", "Try Again…"],
        "sheet-problem-report-failed-write": ["CoD2 Unbound can’t save in “Shared”.", "Try Again…"],
        "sheet-problem-report-failed-check": ["The saved file didn’t read back correctly", "Try Again…"],
    ]
}

/// Save Problem Report… with real clicks and real files in a private home. macOS draws its save panel in
/// another process, so a stand-in answers for it here.
@MainActor enum ProblemReportChecks {
    final class Panel: NSSavePanel {
        static var answer: NSApplication.ModalResponse = .OK
        static var folder: URL!
        static var asked: [(folder: URL?, name: String)] = []
        override var url: URL? { Self.folder.appendingPathComponent(nameFieldStringValue) }
        override func beginSheetModal(for window: NSWindow, completionHandler handler: @escaping (NSApplication.ModalResponse) -> Void) {
            Self.asked.append((directoryURL, nameFieldStringValue))
            handler(Self.answer)
        }
    }
    static func run(output: URL) async -> Bool {
        let files = FileManager.default
        guard let home = ProcessInfo.processInfo.environment["CFFIXED_USER_HOME"], home != "/Users/" + NSUserName(),
              URL(fileURLWithPath: NSHomeDirectory()).resolvingSymlinksInPath() == URL(fileURLWithPath: home).resolvingSymlinksInPath() else {
            print("FAIL: the problem report's checks need a private home"); return false
        }
        let folder = output.appendingPathComponent("saved-reports")
        let model = LauncherModel()
        model.onboard = false
        model.makeExportPanel = { Panel() }
        func saved() -> [String] { ((try? files.contentsOfDirectory(atPath: folder.path)) ?? []).sorted() }
        do {
            try? files.removeItem(at: folder)
            try files.createDirectory(at: folder, withIntermediateDirectories: true)
            let logs = model.home.appendingPathComponent("logs"), player = model.home.appendingPathComponent("main/players/scrim")
            for path in [logs, player] { try files.createDirectory(at: path, withIntermediateDirectories: true) }
            try Data("seta name \"kestrel\"\n".utf8).write(to: player.appendingPathComponent("config_mp.cfg"))
            try Data("kestrel joined from 192.0.2.10:28960\n".utf8).write(to: logs.appendingPathComponent("game-2026-12-19T12-00-00.000Z-AAAAAAAA.log"))
            Panel.folder = folder
            let window = await Snapshots.show(model: model, dark: true, glass: true)
            defer { window.orderOut(nil); window.close() }
            // From The game couldn't start: the report rises over it, and closing it comes back there.
            model.launchProblem = .dataMissing("/Volumes/Games/CoD2")
            model.sheet = .gameCouldNotStart(reason: "The game data folder has moved or its drive isn’t connected.")
            await ShellPreview.settle(900)
            func front() -> NSWindow { window.attachedSheet?.attachedSheet ?? window.attachedSheet ?? window }
            func click(_ title: String) async throws { AccessibilityTree.wake(front()); try await ShellPreview.click(title, in: front()); await ShellPreview.settle() }
            func says(_ words: String) -> Bool { AccessibilityTree.elements(of: front()).contains { $0.label.contains(words) || $0.fullValue.contains(words) } }
            try await click(ProblemReportWords.action)
            try ShellPreview.require(window.attachedSheet?.attachedSheet != nil && says(ProblemReportWords.title), "Save Problem Report… opens its sheet over the first one")
            Panel.answer = .cancel
            try await click(ProblemReportWords.save)
            try ShellPreview.require(saved().isEmpty && says(ProblemReportWords.title), "Cancel in the save panel saves nothing and keeps the sheet")
            Panel.answer = .OK
            try await click(ProblemReportWords.save)
            await ShellPreview.settle(1500)
            let desktop = files.urls(for: .desktopDirectory, in: .userDomainMask).first
            try ShellPreview.require(Panel.asked.last?.folder?.standardizedFileURL.path == desktop?.standardizedFileURL.path
                                     && Panel.asked.last?.name.range(of: #"^CoD2 Unbound problem report \d{4}-\d\d-\d\d \d\d\.\d\d\.zip$"#, options: .regularExpression) != nil,
                                     "the save panel starts at the Desktop with the dated name (\(Panel.asked.last.map { "\($0)" } ?? "never asked"))")
            try ShellPreview.require(saved().count == 1 && says(ProblemReportWords.savedTitle) && says("It’s in “saved-reports”") && says(saved()[0]), "the sheet says where the report is (\(saved()))")
            let entries = try ProblemReportZip.entries(Data(contentsOf: folder.appendingPathComponent(saved()[0])))
            let text = entries.map { $0.name + String(decoding: $0.data, as: UTF8.self) }.joined()
            try ShellPreview.require(entries.contains { $0.name.hasPrefix("logs/game/") } && !text.contains("kestrel") && !text.contains("192.0.2.10"), "the saved report holds the log without the name and the address")
            try await click(ProblemReportWords.done)
            try ShellPreview.require(window.attachedSheet != nil && window.attachedSheet?.attachedSheet == nil && says("Choose Folder…"), "Done goes back to The game couldn't start")

            // A folder that can't be written, then Try Again… somewhere else.
            try await click(ProblemReportWords.action)
            let closed = output.appendingPathComponent("Shared")
            try files.createDirectory(at: closed, withIntermediateDirectories: true)
            chmod(closed.path, 0o500)
            Panel.folder = closed
            try await click(ProblemReportWords.save)
            await ShellPreview.settle(1500)
            try ShellPreview.require(says(ProblemReportWords.cannotWrite(folder: "Shared")), "a folder that can't be written is named in the sheet")
            Panel.folder = folder
            let before = saved().count
            try await click(ProblemReportWords.tryAgain)
            await ShellPreview.settle(1500)
            chmod(closed.path, 0o700)
            try ShellPreview.require(Panel.asked.last?.folder?.lastPathComponent == "Shared" && says(ProblemReportWords.savedTitle) && saved().count >= before, "Try Again… asks at the same place and saves")
            try await click(ProblemReportWords.done)

            // Enough logs to take longer than a second: the sheet says so, and Cancel leaves nothing behind.
            for file in saved() { try files.removeItem(at: folder.appendingPathComponent(file)) }
            let slow = Data(String(repeating: "^2kestrel^7: hello [all] from 192.0.2.10\n", count: 95_000).utf8)
            for index in 0..<5 { try slow.write(to: logs.appendingPathComponent("game-2026-12-2\(index)T12-00-00.000Z-SLOW000\(index).log")) }
            try await click(ProblemReportWords.action)
            try await click(ProblemReportWords.save)
            await ShellPreview.settle(1200)
            try ShellPreview.require(says(ProblemReportWords.savingTitle) && says(ProblemReportWords.step(2)), "a save that takes longer says which step it is at")
            try await click("Cancel")
            await ShellPreview.settle(1500)
            try ShellPreview.require(saved().isEmpty && window.attachedSheet?.attachedSheet == nil, "Cancel closes the sheet and leaves no file (\(saved()))")
            print("PASS: Save Problem Report… opens over another sheet, asks once, saves, says where, fails in words, tries again and cancels cleanly")
            model.dismissSheet()
            return true
        } catch {
            print("FAIL: problem report: \((error as? ShellPreview.Failure)?.message ?? error.localizedDescription)")
            return false
        }
    }
}
