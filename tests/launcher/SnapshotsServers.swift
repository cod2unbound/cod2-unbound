import AppKit
import SwiftUI

// Review harness, owner ship-servers. Servers screens (one per state on the Servers boards and the
// server sheets) and the servers part of the page actions.

extension Snapshots {
    static let serversScreens = ["servers", "servers-filters", "servers-connect", "servers-connect-error", "servers-password", "servers-version",
                                 "servers-remove-favorite", "servers-punkbuster-join", "servers-join-key"]
    /// Also rendered in the `--group pages` runs and read by `--accessibility`.
    static let serversPageScreens = ["servers-refreshing", "servers-many", "servers-refreshing-empty", "servers-never", "servers-filtered", "servers-no-reply",
                                     "servers-favorites", "servers-favorites-empty", "servers-recent", "servers-inspector-empty",
                                     "servers-favorites-silent", "servers-recent-silent", "servers-favorites-not-refreshed",
                                     "servers-hosting", "servers-hosting-new", "servers-hosting-add-map", "servers-hosting-zpam-missing", "servers-hosting-zpam-getting",
                                     "servers-hosting-zpam-ready", "servers-hosting-port-busy", "servers-hosting-running", "servers-hosting-running-wifi", "servers-hosting-internet-looking", "servers-hosting-internet-seen",
                                     "servers-hosting-internet-unseen", "servers-hosting-internet-silent", "servers-hosting-full", "servers-hosting-players",
                                     "servers-hosting-export", "servers-hosting-custom", "servers-hosting-custom-add-map", "servers-hosting-custom-bad-address",
                                     "servers-hosting-custom-downloads-off", "servers-hosting-custom-room", "servers-hosting-custom-mod-missing", "servers-hosting-custom-running",
                                     "servers-hosting-custom-address", "servers-hosting-custom-zpam", "servers-hosting-custom-zpam-running",
                                     "servers-hosting-files", "servers-hosting-files-empty", "servers-hosting-files-bad", "servers-hosting-files-no-iwd",
                                     "servers-hosting-files-room", "servers-hosting-files-replace", "servers-custom",
                                     "servers-punkbuster", "servers-connect-punkbuster", "servers-connect-empty", "servers-connect-code", "servers-connect-code-wrong",
                                     "servers-connect-code-silent", "servers-connect-code-network"]
    static let serversAccessibilityScreens = ["servers", "servers-filters", "servers-connect", "servers-password", "servers-version", "servers-remove-favorite",
                                              "servers-punkbuster-join", "servers-join-key"]
    static let serversLabels: [String: [String]] = [
        "servers": ["Which servers", "Search servers, maps or mods", "Filters", "Connect to Address…", "Refresh server list", "Sorted by ping",
                    "Join Northern Lights | Public", "Copy address", "Remove from favorites", "Roster, 18 of 24 players"],
        "servers-filters": ["Filters, 2 on", "Game version", "Game mode", "Ping", "Hide empty servers", "Hide full servers",
                            "Hide servers that need a password", "Hide servers that need PunkBuster", "Reset"],
        "servers-punkbuster": ["Old Guard · Veterans, Burgundy, Team Deathmatch, Original 1.3, 7 of 22 players, 20 milliseconds, needs PunkBuster", "Needs PunkBuster", "Join Old Guard · Veterans"],
        "servers-punkbuster-join": ["“Old Guard · Veterans” needs PunkBuster", "Try Anyway", "Back to Servers"],
        "servers-connect-punkbuster": ["Old Guard · Veterans answered · Burgundy · 7 of 22 players · 20 ms · needs PunkBuster"],
        "servers-join-key": ["Add your CD key to join", "CD key, twenty characters", "Cancel", "Save and Join"],
        "servers-connect": ["Connect to an address", "Server address", "Server password", "Add to Favorites", "Recent addresses", "Join", "Cancel"],
        "servers-connect-error": ["Use a host name or IP address"],
        "servers-connect-code": ["Northern Lights | Public answered · Toujane · 18 of 24 players · 18 ms, This code stands for 203.0.113.24:28960."],
        "servers-connect-code-wrong": ["This join code can’t be right."],
        "servers-connect-code-silent": ["Nothing answered at 198.51.100.77:28960., The code itself is right."],
        "servers-connect-code-network": ["Nothing answered at 192.168.1.20:28960., This code is for people on the host’s own network."],
        "servers-password": ["“Night Sessions” needs a password", "Password for Night Sessions", "Remember for this server, on this Mac only", "Join"],
        "servers-version": ["“Northern Lights | Public” runs CoD2x 1.4.6.8", "Don’t ask again; always join CoD2x servers with CoD2x", "Join with CoD2x"],
        "servers-remove-favorite": ["Remove “Desert Fox SD” from Favorites?", "Remove", "Cancel"],
        "servers-refreshing": ["Stop refreshing", "86 of 212 answered"],
        "servers-many": ["1200 servers · 23 min ago", "Refresh server list"],
        "servers-refreshing-empty": ["Stop refreshing", "FINDING SERVERS"],
        "servers-never": ["NO CONTACT YET", "Refresh Server List", "Not refreshed yet"],
        "servers-filtered": ["NO MATCH", "Clear Search and Filters", "Filters, 2 on"],
        "servers-no-reply": ["Problem: The master servers didn’t answer", "Try Again"],
        "servers-favorites": ["Join Northern Lights | Public"],
        "servers-favorites-silent": ["Sunday Rifles · EU, Didn’t answer, favorite", "Refresh This Server", "Join Sunday Rifles · EU"],
        "servers-recent-silent": ["Sunday Rifles · EU, Didn’t answer", "192.0.2.51:28960, Didn’t answer"],
        "servers-favorites-not-refreshed": ["192.0.2.51:28960, Not refreshed yet, favorite", "Refresh This Server", "Copy address"],
        "servers-favorites-empty": ["NO FAVORITES YET", "Show All Servers"],
        "servers-hosting": ["HOST YOUR OWN SERVER", "New Server", "Write a server.cfg…", "Which servers"],
        "servers-hosting-new": ["New server, Not saved yet", "Server name", "Game version", "Who can join", "Password to join", "Admin password", "Rules",
                                "Game type", "Friendly fire", "Toujane, map 1, the server starts here", "Remove Carentan", "Add Map", "Cancel", "Start Server"],
        "servers-hosting-add-map": ["Add a map", "Add Breakout, Normandy", "Done"],
        "servers-hosting-internet-looking": ["Looking in the public list…", "Copy the join code for the internet", "Copy the address on the internet"],
        "servers-hosting-internet-seen": ["Seen in the public list at", "Look Again", "Copy the join code for the internet"],
        "servers-hosting-internet-unseen": ["Not seen in the public list at", "Look Again", "Copy the join code for the internet", "How To"],
        "servers-hosting-internet-silent": ["The public list didn’t answer at", "Look Again"],
        "servers-hosting-running-wifi": ["This Mac is on Wi-Fi", "Why", "Copy Link"],
        "servers-hosting-zpam-missing": ["zPAM isn’t on this Mac yet", "Get zPAM 4.12", "Delete Server…"],
        "servers-hosting-zpam-getting": ["Downloading zPAM", "Cancel"],
        "servers-hosting-zpam-ready": ["Match mode", "Players get maps from"],
        "servers-hosting-port-busy": ["Use 28962 and Start"],
        "servers-hosting-running": ["Friday Night Rifles, Running · 3 of 12 · Toujane", "Edit…", "Next Map", "Join", "Stop Server", "Copy the join code for your network", "Copy the address on your network", "Copy Link",
                                    "How to join", "Only on your network", "Edit who can join",
                                    "Remove Sample Player from the server", "Server log", "Show in Finder"],
        "servers-hosting-full": ["Friday Night Rifles, Running · 12 of 12 · Toujane", "All 12 Players…"],
        "servers-hosting-players": ["Players on Friday Night Rifles", "Remove Third Sample 12 from the server", "Done"],
        "servers-hosting-export": ["Include zPAM match settings", "Include passwords", "Export…"],
        "servers-hosting-custom": ["Custom files", "Edit…", "Mod", "Let players download these files", "Web address for faster downloads", "Show Files in Finder",
                                   "Saltmarsh, map 2, custom"],
        "servers-hosting-custom-add-map": ["Add Kestrel Ridge, coastal_pack.iwd", "Add Old Mill, old_mill.iwd"],
        "servers-hosting-files": ["Maps and mods on this server", "Remove Northwind Realism from this server", "Add…", "Done"],
        "servers-hosting-files-bad": ["Problem: “quarry_v2.zip” isn’t a game archive. Open it in Finder and add the .iwd files inside it. Nothing was copied."],
        "servers-recent": ["Join Northern Lights | Public"],
        "servers-inspector-empty": ["Select a server to see its map, rules and who’s playing."],
    ]
}

/// Page actions, servers part: scope, search, filters, sorting, keyboard selection and ⌘F in the real
/// window; the join flow's password and version questions on a review model. Nothing is sent to the network.
@MainActor enum ServersChecks {
    static func pageActions(_ model: LauncherModel, window: NSWindow) async throws -> Bool {
        let sample = LauncherModel(snapshot: true)
        model.servers = sample.servers; model.library = sample.library
        model.selectedServer = model.servers.first?.address
        model.search = "no server matches this"
        guard model.selected == nil else { print("FAIL: a server hidden by the search stayed selected"); return false }
        model.navigate(to: .servers)
        try await Task.sleep(for: .milliseconds(500))
        print("PAGE: read the filtered server list")
        guard let clear = AccessibilityTree.elements(of: window).first(where: { $0.role == "AXButton" && $0.label == "Clear Search" }) else {
            print("FAIL: Clear Search is not accessible in the empty list"); return false
        }
        ConfigsPreview.click(window, element: clear)
        try await Task.sleep(for: .milliseconds(300))
        guard model.search.isEmpty, model.selected != nil else { print("FAIL: Clear Search did not restore the list and selection"); return false }

        // Sorting: the active column reverses.
        let ascending = model.visibleServers.map(\.address)
        model.sortServers(by: .ping)
        guard model.visibleServers.map(\.address) == ascending.reversed() else { print("FAIL: active sort did not reverse"); return false }
        model.sortServers(by: .ping)

        // Arrow keys move the selection once a row is chosen.
        try await Task.sleep(for: .milliseconds(300))
        print("PAGE: read the sorted server list")
        guard let serverRow = AccessibilityTree.elements(of: window).first(where: { $0.role == "AXButton" && $0.label.hasPrefix(QuakeColors.plain(model.visibleServers[0].name) + ",") }),
              AccessibilityTree.press(serverRow) else { print("FAIL: server row has no selection action"); return false }
        try await Task.sleep(for: .milliseconds(200))
        ConfigsPreview.pressArrow(window, keyCode: 125)
        try await Task.sleep(for: .milliseconds(200))
        guard model.selected?.address == model.visibleServers[1].address else { print("FAIL: the server Down arrow did not move selection"); return false }

        // ⌘F focuses the search field: typing then searches.
        ConfigsPreview.press(window, keyCode: 3, characters: "f", modifiers: .command)
        try await Task.sleep(for: .milliseconds(400))
        ConfigsPreview.press(window, keyCode: 6, characters: "z")
        try await Task.sleep(for: .milliseconds(300))
        guard model.search == "z" else { print("FAIL: ⌘F did not put typing into the server search (search is “\(model.search)”)"); return false }
        model.search = ""
        print("PASS: Clear Search restores rows; a hidden server is never selected; the active sort reverses; Down moves the selection; ⌘F focuses search")

        // Scope and filters.
        model.serverScope = .favorites
        guard Set(model.visibleServers.map(\.address)) == model.library.favorites else { print("FAIL: Favorites shows other servers"); return false }
        model.serverScope = .recent
        guard model.visibleServers.allSatisfy({ model.library.recent.contains($0.address) }) else { print("FAIL: Recent shows other servers"); return false }
        // Home › All Recent: the Recent scope with nothing hiding a recent server.
        model.serverScope = .all; model.search = "zzz"; model.serverFilters.version = .stock
        model.showRecentServers()
        guard model.page == .servers, model.serverScope == .recent, model.search.isEmpty, model.serverFilters.count == 0,
              model.visibleServers.count == model.scopedServers.count, !model.visibleServers.isEmpty else {
            print("FAIL: All Recent did not show every recent server"); return false
        }
        model.serverScope = .all
        model.serverFilters.hidePassworded = true; model.serverFilters.version = .codx
        guard model.serverFilters.count == 2, !model.visibleServers.isEmpty,
              model.visibleServers.allSatisfy({ !$0.password && ServerFacts($0).isCoD2x }) else { print("FAIL: filters did not hide locked and Original 1.3 servers"); return false }
        let saved = try? JSONDecoder().decode(ServerBrowserPrefs.self, from: Data(contentsOf: model.home.appendingPathComponent("launcher-servers.json")))
        guard saved?.filters == model.serverFilters else { print("FAIL: filters were not saved"); return false }
        model.serverFilters = ServerFilters()
        print("PASS: Favorites and Recent scopes, and All Recent from Home; filters hide what they say, count themselves and are saved")

        // Connect to Address input and the join link.
        let inputs: [(String, String?)] = [("203.0.113.24:28960", "203.0.113.24:28960"), ("game.example", "game.example:28960"),
                                           ("cod2://203.0.113.24:28962", "203.0.113.24:28962"), ("cod2x://%2Bconnect+203.0.113.90:28962/", "203.0.113.90:28962"),
                                           ("cod2x://connect/198.51.100.7:28960", "198.51.100.7:28960"), ("bad address;quit", nil), ("", nil)]
        for (input, expected) in inputs where ServerAddressInput.parse(input)?.address != expected {
            print("FAIL: Connect to Address read “\(input)” as \(ServerAddressInput.parse(input)?.address ?? "nothing")"); return false
        }
        guard let link = ServerAddressInput.joinLink("203.0.113.24:28960"), link == "cod2x://%2Bconnect+203.0.113.24:28960/",
              (try? LaunchLink(link))?.address == "203.0.113.24:28960" else { print("FAIL: Copy Join Link does not round-trip"); return false }
        print("PASS: Connect to Address reads addresses, host names and cod2:// and cod2x:// links; join links open in the app")

        // A locked server asks for its password. Only Original 1.3 asks to switch for a match on CoD2x.
        let review = LauncherModel(snapshot: true)
        let locked = review.servers.first { $0.password }!
        review.join(locked.address)
        guard case .password(let address, _)? = review.sheet, address == locked.address else { print("FAIL: a locked server did not ask for its password"); return false }
        review.dismissSheet()
        review.library.recent = [locked.address]
        review.page = .home
        review.launch()
        guard review.sheet == nil, review.pendingLink == nil else {
            print("FAIL: Launch tried to join the last server"); return false
        }
        review.rejoinLastServer()
        guard case .password(let address, _)? = review.sheet, address == locked.address else {
            print("FAIL: Rejoin Last Server bypassed the last server's password prompt"); return false
        }
        review.dismissSheet()
        let original = review.servers.first { !ServerFacts($0).isCoD2x && !$0.password }!
        let originalLink = try LaunchLink.direct(original.address)
        review.page = .servers; review.selectedServer = original.address
        review.joinSelectedServer()
        guard review.pendingLink?.address == original.address, review.sheet == nil else {
            print("FAIL: Join Selected Server did not use the visible Servers selection"); return false
        }
        review.matchEngine = (original.address, .original)
        review.fastPlay = true
        review.launch()
        guard review.pendingLink == nil, !review.fastPlay, review.serverConnection.address == nil, review.matchEngine == nil else {
            print("FAIL: Launch kept a pending server connection or one-match game version"); return false
        }
        print("PASS: Rejoin asks for the last server's password, Join uses the Servers selection, and Launch clears a pending join")
        guard review.admit(originalLink), review.sheet == nil, review.chosenEngine == .cod2x, review.matchEngine == nil else {
            print("FAIL: joining Original 1.3 from CoD2x did not keep CoD2x"); return false
        }
        let cod2x = review.servers.first { ServerFacts($0).isCoD2x && !$0.password }!
        let cod2xLink = try LaunchLink.direct(cod2x.address)
        review.settings.engine = .original
        guard !review.admit(cod2xLink), case .switchVersion? = review.sheet, review.matchEngine == nil else {
            print("FAIL: joining CoD2x from Original 1.3 did not ask to switch versions"); return false
        }
        review.dismissSheet()
        review.alwaysUseServerVersion = true
        guard review.admit(cod2xLink), review.chosenEngine == .cod2x, review.normalEngine == .original, review.sheet == nil else {
            print("FAIL: with Don’t ask again on, the match did not use CoD2x"); return false
        }
        guard review.admit(originalLink), review.chosenEngine == .original, review.matchEngine == nil else {
            print("FAIL: the next server did not go back to Original 1.3"); return false
        }
        print("PASS: a locked server asks for its password; an Original 1.3 player can switch to CoD2x for one match")
        return try await fittingLoadout()
    }

    /// What would stop a join is asked before the game starts: PunkBuster first, then a missing CD key, the game version and the password.
    /// The suite `join-questions`; it needs no window.
    static func joinQuestions(_: URL) async -> Bool {
        do { return try joinQuestions() } catch { print("FAIL: \(error)"); return false }
    }
    private static func joinQuestions() throws -> Bool {
        let review = LauncherModel(snapshot: true)
        review.settings.engine = .cod2x
        review.servers[4].fields["pb"] = "12962305"
        let guarded = review.servers[4].address, open = review.servers[1].address
        review.keyVerified = false
        review.join(guarded, source: .favorite)
        guard case .punkbuster(let request)? = review.sheet, request.address == guarded, request.source == .favorite else {
            print("FAIL: a server that needs PunkBuster was joined without a word"); return false
        }
        review.goOn(request, anyway: true)
        guard case .joinKey(let waiting)? = review.sheet, waiting.address == guarded, waiting.anyway else { print("FAIL: Try Anyway did not go on to the missing CD key"); return false }
        guard review.saveKeyAndJoin("0000000000000000 86D0", waiting) != nil, !review.keyVerified else { print("FAIL: a wrong CD key was taken"); return false }
        guard review.saveKeyAndJoin(LauncherModel.previewKey, waiting) == nil, case .password(guarded, true)? = review.sheet else {
            print("FAIL: Save and Join did not go on to the password"); return false
        }
        review.dismissSheet()
        // The game version comes before the password.
        review.settings.engine = .original
        review.join(guarded, anyway: true)
        guard case .switchVersion(let version)? = review.sheet else { print("FAIL: the password was asked before the game version"); return false }
        review.joinWithServerVersion(version, dontAskAgain: false)
        guard case .password(guarded, true)? = review.sheet, review.pendingLink == nil, review.chosenEngine == .cod2x else {
            print("FAIL: the game version's answer did not go on to the password"); return false
        }
        review.dismissSheet()
        review.join(guarded, password: "scrimnight", anyway: true)
        guard review.pendingLink?.password == "scrimnight", let ready = review.pendingLink, review.admit(ready), review.sheet == nil else {
            print("FAIL: the password's answer did not go on to the game"); return false
        }
        review.launch()
        review.settings.engine = .cod2x
        // A link from outside, and the link of a finished setup, reach the game through the same questions.
        review.keyVerified = false
        let link = try LaunchLink.direct(open)
        review.pendingLink = link
        guard !review.admit(link), review.pendingLink == nil, case .joinKey(let linked)? = review.sheet, linked.source == .link else {
            print("FAIL: a join link went on without a CD key"); return false
        }
        review.dismissSheet()
        review.launch()
        guard review.sheet == nil else { print("FAIL: Launch asked for a CD key"); return false }
        review.keyVerified = true
        guard !review.admit(try LaunchLink.direct(guarded)), case .punkbuster? = review.sheet else { print("FAIL: a link to a server that needs PunkBuster went on"); return false }
        review.dismissSheet()
        review.servers[4].fields["pb"] = "12962304"
        review.serverFilters.hidePunkbuster = true
        guard review.visibleServers.contains(where: { $0.address == guarded }) else { print("FAIL: a server without PunkBuster was hidden"); return false }
        review.servers[4].fields["pb"] = "12962305"
        guard !review.visibleServers.contains(where: { $0.address == guarded }) else { print("FAIL: the PunkBuster filter hid nothing"); return false }
        print("PASS: PunkBuster, a missing CD key, the game version and the password are asked for in this order, by a link too, and Launch asks for none")
        return true
    }

    /// The ready check offers another saved loadout that already suits the server, and using it lasts for this game only.
    static func fittingLoadout() async throws -> Bool {
        let review = LauncherModel(snapshot: true)
        review.preview("servers-ready")
        let home = try ConfigsPreview.seed(review, screen: "servers-fitting")
        defer { try? FileManager.default.removeItem(at: home) }
        try await ConfigsPreview.prepare(review, screen: "servers-ready", home: home)
        guard let server = review.selected else { print("FAIL: the ready-check server is not selected"); return false }
        let store = try ConfigProfileStore(homeURL: home, dialect: .cod2x)
        let scrim = try store.read(id: "Scrim")
        var document = scrim.document
        // MARK: - ship-integrate: the board fixture now fits; first make it break the cap.
        try document.setSetting(named: "com_maxfps", value: "333")
        try store.update(id: "Scrim", document: document, expected: scrim.version, summary: "Changed frame cap")
        try review.studio.session?.refresh()
        guard review.fittingLoadout(for: server.address, except: "Main") == nil else { print("FAIL: a loadout that breaks the rules was offered"); return false }
        let mismatched = try store.read(id: "Scrim")
        document = mismatched.document
        try document.setSetting(named: "com_maxfps", value: "250")
        try store.update(id: "Scrim", document: document, expected: mismatched.version, summary: "Restored frame cap")
        try review.studio.session?.refresh()
        guard review.fittingLoadout(for: server.address, except: "Main")?.id == "Scrim" else {
            let profile = try review.readySession?.readProfile("Scrim")
            let report = profile.flatMap { review.readyChecker?.evaluate(server: server, profile: $0, mode: .cod2x) }
            print("FAIL: Scrim suits the server but wasn't offered (\(report.map { "\($0.status) " } ?? "")\(report?.details.filter { $0.status != .ok }.map { "\($0.setting) \($0.status)\($0.serverOwned ? " (server)" : "")" } ?? []))"); return false
        }
        let main = try store.read(id: "Main").version, active = review.studio.activeProfile?.id
        let check = ServerReadyCheckModel()
        check.useLoadout("Scrim", model: review, address: server.address)
        guard review.serverConnection.profileID == "Scrim", ReadyCheckCard.joinTitle(review, server) == "Join with Scrim",
              try store.read(id: "Main").version == main, review.studio.activeProfile?.id == active else {
            print("FAIL: Use “Scrim” did not choose it for this game only"); return false
        }
        print("PASS: the ready check offers only a loadout that suits the server; Use “Scrim” chooses it for this game only")
        return true
    }
}
