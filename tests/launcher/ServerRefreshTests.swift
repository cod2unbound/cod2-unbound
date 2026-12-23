import AppKit
import Combine
import SwiftUI

@main struct ServerRefreshTests {
    static func require(_ condition: @autoclosure () -> Bool, _ message: String) {
        guard condition() else { print("FAIL: \(message)"); exit(1) }
    }

    @MainActor static func main() async {
        let timeout = Task {
            try? await Task.sleep(for: .seconds(90))
            if !Task.isCancelled { print("FAIL: refresh did not finish in time"); exit(1) }
        }
        defer { timeout.cancel() }
        require(NSHomeDirectory() == ProcessInfo.processInfo.environment["CFFIXED_USER_HOME"],
                "refresh tests require the isolated test home")
        if CommandLine.arguments.dropFirst().first == "--loopback" {
            await measureLoopback(Array(CommandLine.arguments.dropFirst(2)))
            return
        }
        let model = LauncherModel()
        let addresses = (1...7).map { "192.0.2.\($0):28960" }
        let updated = addresses[0], late = addresses[6], stale = "192.0.2.8:28960"
        let old = [server(updated, ping: 80), server(late, ping: 90), server(stale, ping: 100)]
        model.servers = old
        model.library.cache = old
        model.selectedServer = late

        let started = AsyncStream<String>.makeStream()
        let firstReply = AsyncStream<Void>.makeStream()
        let lateReply = AsyncStream<Void>.makeStream()
        model.refresh(masters: listed(addresses)) { address in
            if address == updated || address == late {
                started.continuation.yield(address)
                let reply = address == updated ? firstReply.stream : lateReply.stream
                for await _ in reply { return server(address, ping: 30) }
            }
            return nil
        }
        var queries = started.stream.makeAsyncIterator()
        let first = await queries.next()
        require(first == updated && model.refreshing && model.servers.map(\.address) == old.map(\.address),
                "a master reply keeps the warm list while the first status query is pending")
        let second = await queries.next()
        require(second == late, "the next saved server is asked without waiting for the first one's answer")
        firstReply.continuation.yield(())
        await settle { model.servers.first?.ping == 30 }
        require(model.refreshing && model.servers.map(\.address) == old.map(\.address) && model.servers.map(\.ping) == [30, 90, 100],
                "a fresh answer replaces its row while the other saved rows stay visible")
        require(model.selectedServer == late, "the selected server stays selected while its query is pending")
        lateReply.continuation.yield(())
        await model.browserTask?.value
        require(!model.refreshing && model.servers.map(\.address) == [updated, late] && model.library.cache.map(\.address) == [updated, late],
                "a completed refresh replaces the cache with the answering servers")
        let cachedAt = model.library.cachedAt

        model.refresh(masters: listed([late])) { address in
            started.continuation.yield(address)
            for await _ in AsyncStream<Void>.makeStream().stream {}
            return nil
        }
        _ = await queries.next()
        model.cancelRefresh()
        await model.browserTask?.value
        require(!model.refreshing && model.servers.map(\.address) == [updated, late] && model.library.cache.map(\.address) == [updated, late]
                && model.library.cachedAt == cachedAt,
                "stopping before any status answers preserves the visible list and the cache")
        let reopened = LauncherModel()
        var asked: [String] = []
        reopened.refresh(masters: listed(addresses + [updated])) { address in
            asked.append(address)
            return server(address, ping: 30)
        }
        await reopened.browserTask?.value
        require(asked == [updated, late] + addresses[1..<6], "the next refresh asks known silent addresses last, once each")
        require(reopened.library.silentAddresses.isEmpty, "an answering address is no longer deferred")
        print("PASS: warm rows survive partial refresh, silent addresses survive cancellation and relaunch, and answering addresses recover")
        await savedRows(reopened, saved: updated, other: late)
        await fastRefresh()
    }

    /// One master that sends these addresses in one packet and is then done.
    private static func listed(_ addresses: [String]) -> AsyncStream<[String]> {
        AsyncStream { $0.yield(addresses); $0.finish() }
    }
    @MainActor private static func settle(_ seconds: Double = 5, until condition: () -> Bool) async {
        let limit = ContinuousClock.now + .seconds(seconds)
        while !condition(), .now < limit { try? await Task.sleep(for: .milliseconds(5)) }
    }

    /// Servers that answer when the test says so, and what they saw.
    @MainActor private final class StandIns {
        var asked: [String] = [], startedAt: [ContinuousClock.Instant] = []
        var waiting = 0, most = 0, held = true
        var silent: Set<String> = []
        var releases = 0
        func query(_ address: String) async -> GameServer? {
            asked.append(address); startedAt.append(.now)
            waiting += 1; most = max(most, waiting)
            while held, releases == 0, !Task.isCancelled { try? await Task.sleep(for: .milliseconds(2)) }
            if held, releases > 0 { releases -= 1 }
            waiting -= 1
            return silent.contains(address) || Task.isCancelled ? nil : ServerRefreshTests.server(address, ping: 30, name: "Fresh")
        }
    }

    @MainActor private static func fastRefresh() async {
        var failures = 0
        func check(_ condition: Bool, _ message: String) {
            if condition { print("PASS: \(message)") }
            else { print("FAIL: \(message)"); failures += 1 }
        }
        func address(_ index: Int) -> String { "198.51.100.\(index):28960" }
        func model(_ addresses: [String], cachedAt: Date? = nil, silent: Set<String> = []) -> LauncherModel {
            let model = LauncherModel()
            model.library = LauncherLibrary()
            model.library.cache = addresses.map { server($0, ping: 80, name: "Saved") }
            model.library.cachedAt = cachedAt
            model.library.silentAddresses = silent
            model.servers = model.library.cache
            model.saveLibrary()
            return model
        }

        // The saved list after a relaunch, when no refresh is due.
        _ = model([address(1), address(2)], cachedAt: Date().addingTimeInterval(-60))
        let opened = LauncherModel()
        opened.settings.refreshServersOnOpen = true
        opened.serversAppeared()
        check(!opened.refreshing && opened.visibleServers.map(\.id) == [address(1), address(2)]
              && opened.serverStatusLine() == "2 servers · 1 min ago", "the saved list and its age show after a relaunch with no refresh due")

        // Saved servers are asked while no master has answered; a packet's servers join before the masters finish.
        let old = Date().addingTimeInterval(-600)
        let early = model([address(3), address(1), address(9)], cachedAt: old, silent: [address(9)])
        early.library.favorites = [address(8)]
        early.library.silentAddresses.insert(address(8))
        let masters = AsyncStream<[String]>.makeStream(), first = StandIns()
        first.silent = [address(9)]
        first.held = false
        early.refresh(masters: masters.stream, query: first.query)
        await settle(1) { early.refreshAnswered == 2 }
        check(first.asked == [address(1), address(3)] && early.servers.map(\.ping) == [30, 30, 80] && early.refreshing,
              "saved servers are asked and shown while the masters are still silent, and the silent ones wait")
        masters.continuation.yield([address(4), address(1), address(9)])
        masters.continuation.yield([address(5), address(4), address(3)])
        await settle(1) { first.asked.count == 6 }
        check(Array(first.asked.prefix(4)) == [address(1), address(3), address(4), address(5)]
              && Set(first.asked.suffix(2)) == [address(8), address(9)] && first.asked.count == 6,
              "one master's servers are asked before the other master finishes, last time's silent ones last, each once")
        check(early.refreshing && early.servers.contains { $0.id == address(9) }, "a row stays until the refresh is complete")
        masters.continuation.finish()
        await early.browserTask?.value
        check(Set(early.servers.map(\.id)) == [address(1), address(3), address(4), address(5), address(8)]
              && early.library.silentAddresses == [address(9)], "the complete refresh drops the server that stayed silent")

        // A window of 32: one more starts when one finishes, and no two start together.
        let many = (1...80).map(address)
        let wide = model([]), window = StandIns()
        wide.refresh(masters: listed(many), query: window.query)
        await settle { window.waiting == 32 }
        try? await Task.sleep(for: .milliseconds(100))
        check(window.asked.count == 32, "32 servers are asked at once and no more (\(window.asked.count))")
        window.releases = 1
        await settle(1) { window.asked.count == 33 }
        try? await Task.sleep(for: .milliseconds(60))
        check(window.asked.count == 33, "one answer lets one more start, without waiting for the others (\(window.asked.count))")
        var updates = 0
        let watch = wide.$servers.dropFirst().sink { _ in updates += 1 }
        let released = ContinuousClock.now
        window.held = false
        await wide.browserTask?.value
        let took = released.duration(to: .now)
        watch.cancel()
        check(window.most == 32 && window.asked.count == 80 && Set(window.asked).count == 80 && wide.servers.count == 80,
              "every server is asked once and shown")
        check(zip(window.startedAt, window.startedAt.dropFirst()).allSatisfy { $0.duration(to: $1) >= .milliseconds(14) },
              "two servers are never asked less than 15 ms apart")
        check(updates <= Int(took / .milliseconds(100)) + 3, "the list changes at most about ten times a second (\(updates) in \(took))")

        // What has arrived is on disk before the end, and Stop keeps it beside the rows not asked yet.
        let saved = model([address(1), address(2)], cachedAt: old), slow = StandIns()
        slow.releases = 1
        saved.refresh(masters: listed([address(1), address(2), address(3)]), query: slow.query)
        await settle(4) { LauncherModel().library.cache.contains { $0.ping == 30 } }
        let afterCrash = LauncherModel()
        check(saved.refreshing && afterCrash.servers.map(\.id) == [address(1), address(2)] && afterCrash.servers.map(\.ping) == [30, 80]
              && afterCrash.library.cachedAt.map { abs($0.timeIntervalSince(old)) < 1 } == true,
              "a quit in the middle of a refresh keeps what had arrived, with the list's old age")
        saved.cancelRefresh()
        await saved.browserTask?.value
        let afterStop = LauncherModel()
        check(!saved.refreshing && saved.servers.map(\.ping) == [30, 80] && afterStop.servers.map(\.ping) == [30, 80]
              && saved.library.silentAddresses.isEmpty && afterStop.library.cachedAt.map { abs($0.timeIntervalSince(old)) < 1 } == true,
              "Stop keeps what arrived and the saved rows it had not reached")

        // Quitting between two saves: what arrived since the last one is written once more, without waiting for anybody.
        let quitting = model((1...1200).map { "203.0.113.\($0 % 250 + 1):\(20000 + $0)" }, cachedAt: old), replies = StandIns()
        quitting.refresh(masters: AsyncStream { _ in }, query: replies.query)
        replies.releases = 3
        await settle(1) { replies.asked.count >= 3 && replies.releases == 0 }
        try? await Task.sleep(for: .milliseconds(20))
        check(quitting.refreshing && !LauncherModel().servers.contains { $0.ping == 30 }, "nothing is saved yet shortly after the first answers")
        let quit = ContinuousClock.now
        NotificationCenter.default.post(name: NSApplication.willTerminateNotification, object: nil)
        let waited = quit.duration(to: .now)
        let afterQuit = LauncherModel()
        check(afterQuit.servers.count == 1200 && afterQuit.servers.filter { $0.ping == 30 }.count == 3
              && afterQuit.library.cachedAt.map { abs($0.timeIntervalSince(old)) < 1 } == true,
              "quitting during a refresh keeps every answer that had arrived, with the list's old age")
        check(waited < .milliseconds(500), "the last save does not hold up quitting (\(waited) for 1,200 servers)")
        quitting.cancelRefresh()
        await quitting.browserTask?.value

        // No master answers: the saved servers are refreshed all the same, and nobody is dropped.
        let offline = model([address(1), address(2)], cachedAt: old), some = StandIns()
        some.held = false; some.silent = [address(2)]
        offline.refresh(masters: AsyncStream { $0.finish() }, query: some.query)
        await offline.browserTask?.value
        check(offline.mastersDidNotAnswer && offline.servers.map(\.ping) == [30, 80] && LauncherModel().servers.map(\.ping) == [30, 80],
              "without the masters the saved servers are refreshed and none is dropped")

        // The visible list is worked out once per change, so every input has to renew it.
        let list = model([address(1), address(2)])
        _ = list.visibleServers
        list.servers[1].fields["sv_hostname"] = "^1Apple"
        list.sortServers(by: .name)
        check(list.visibleServers.map(\.id) == [address(2), address(1)], "the visible list follows the servers and the sort")
        list.sortServers(by: .name)
        check(list.visibleServers.map(\.id) == [address(1), address(2)], "the visible list follows the direction")
        list.search = "apple"
        check(list.visibleServers.map(\.id) == [address(2)] && list.selected == nil, "the visible list follows the search")
        list.search = ""; list.serverFilters.maxPing = 50
        check(list.visibleServers.isEmpty, "the visible list follows the filters")
        list.clearServerFilters(); list.serverScope = .favorites
        check(list.visibleServers.isEmpty, "the visible list follows the scope")
        list.favorite(address(1))
        check(list.visibleServers.map(\.id) == [address(1)], "the visible list follows the favorites")
        if failures > 0 { exit(1) }
    }

    @MainActor private static func savedRows(_ model: LauncherModel, saved: String, other: String) async {
        var failures = 0
        func check(_ condition: Bool, _ message: String) {
            if condition { print("PASS: \(message)") }
            else { print("FAIL: \(message)"); failures += 1 }
        }
        model.favorite(saved)
        model.favorite(other)
        model.library.joined(saved)
        model.library.joined(other)
        model.refresh(masters: listed([saved, other])) { address in
            server(address, ping: 31, name: address == saved ? "Lantern Yard" : "Mill Lane")
        }
        await model.browserTask?.value
        model.serverScope = .favorites
        model.selectedServer = saved
        model.refresh(masters: listed([other])) { address in
            address == other ? server(other, ping: 34) : nil
        }
        await model.browserTask?.value
        check(model.selected?.id == saved && model.selected?.ping == -1 && model.selected?.fields["mapname"] == nil
              && model.selected?.fields["clients"] == nil && model.servers.map(\.id) == [other],
              "Favorites keeps the selected saved address after a complete refresh without live figures")
        model.serverScope = .recent
        let homeRow = model.homeRecent.first { $0.id == saved }
        check(model.selected?.id == saved && model.selected?.name == "Lantern Yard"
              && model.selected?.ping == -1 && homeRow.flatMap { model.savedServerStatus($0) } == "Didn’t answer",
              "Recent keeps the last name and reports the missing reply after a complete refresh")

        let reopened = LauncherModel()
        reopened.serverScope = .favorites
        reopened.selectedServer = saved
        check(Set(reopened.visibleServers.map(\.id)) == Set([saved, other]) && reopened.selected?.ping == -1,
              "Favorites retains the unanswered row after relaunch")
        reopened.search = saved
        check(reopened.visibleServers.map(\.id) == [saved], "Favorites finds an unanswered row by address")
        reopened.search = ""
        reopened.serverFilters.maxPing = 50
        check(reopened.visibleServers.map(\.id) == [other], "a ping filter requires a reply")
        reopened.clearServerFilters()

        reopened.onboard = false
        reopened.serverScope = .all
        reopened.search = "Lantern"
        reopened.serverFilters.maxPing = 50
        reopened.showRecentServers()
        check(reopened.serverScope == .recent && reopened.search.isEmpty && reopened.serverFilters.count == 0
              && Set(reopened.visibleServers.map(\.id)) == Set([saved, other])
              && reopened.homeRecent.first { $0.id == saved }?.name == "Lantern Yard"
              && reopened.selected?.name == "Lantern Yard"
              && reopened.serverStatusLine().hasPrefix("2 servers"),
              "All Recent and Home share the saved row and its last known name after relaunch")
        reopened.serverScope = .favorites
        reopened.refresh(masters: listed([other])) { address in
            server(address, ping: 29, name: "Lantern Yard Returns")
        }
        await reopened.browserTask?.value
        check(reopened.selected?.id == saved && reopened.selected?.ping == 29 && reopened.selected?.playerCount == 3,
              "a later reply updates the same address in Favorites")

        reopened.refresh(masters: listed([other])) { address in
            address == other ? server(other, ping: 32, name: "Mill Lane") : nil
        }
        await reopened.browserTask?.value
        if let row = reopened.selected { reopened.toggleFavorite(row); reopened.confirmation?.action() }
        let afterRemoval = LauncherModel()
        check(afterRemoval.library.favorites == Set([other]) && afterRemoval.favoriteServers.map(\.id) == [other],
              "removing the unanswered favorite survives relaunch and leaves the other favorite")

        afterRemoval.serverScope = .recent
        afterRemoval.selectedServer = saved
        afterRemoval.refresh(masters: listed([other])) { address in
            server(address, ping: 29, name: "Lantern Yard Returns")
        }
        await afterRemoval.browserTask?.value
        check(afterRemoval.selected?.id == saved && afterRemoval.selected?.name == "Lantern Yard Returns"
              && afterRemoval.selected?.ping == 29 && afterRemoval.selected?.playerCount == 3
              && afterRemoval.selected?.map == "mp_toujane", "a later reply updates the selected Recent row")
        afterRemoval.clearRecentServers()
        let afterClear = LauncherModel()
        afterClear.serverScope = .recent
        check(afterClear.visibleServers.isEmpty && afterClear.homeRecent.isEmpty
              && afterClear.library.favorites == Set([other]), "Clear Recent survives relaunch and leaves Favorites")

        // Rows without a reply have no players or ping to compare, so they come last whichever way the list is sorted.
        let silent = "192.0.2.21:28960", unasked = "192.0.2.22:28960"
        let single = LauncherModel()
        single.onboard = false
        single.servers = [server(saved, ping: 80, name: "Lantern Yard"), server(other, ping: 20)]
        single.library.cache = single.servers
        single.library.favorites = [saved, other, silent, unasked]
        single.library.recent = [silent, saved]
        single.library.silentAddresses = [silent]
        single.serverScope = .favorites
        for (sort, ascending, replies) in [(ServerSort.ping, true, [other, saved]), (.ping, false, [saved, other]),
                                           (.players, true, [other, saved]), (.players, false, [saved, other])] {
            single.sort = sort; single.sortAscending = ascending
            check(Array(single.visibleServers.map(\.id).prefix(2)) == replies && Set(single.visibleServers.map(\.id).suffix(2)) == [silent, unasked],
                  "rows without a reply come last by \(sort) \(ascending ? "ascending" : "descending")")
        }

        // Refresh This Server records what came of it.
        func row() -> GameServer { single.favoriteServers.first { $0.id == unasked }! }
        check(single.savedServerStatus(row()) == "Not refreshed yet"
              && single.library.savedServerHelp(row()) == "Its name, map and players show here once it answers.",
              "a favorite no refresh has reached says so")
        await single.refreshServer(row()) { _ in nil }
        check(single.savedServerStatus(row()) == "Didn’t answer" && LauncherModel().library.silentAddresses == [silent, unasked]
              && single.library.savedServerHelp(row()) == "It may be offline or busy. Join still tries to connect.",
              "a single refresh without a reply is recorded and survives relaunch")
        await single.refreshServer(row()) { server($0, ping: 44, name: "Quarry Row") }
        let answered = LauncherModel()
        check(single.savedServerStatus(row()) == nil && answered.library.silentAddresses == [silent]
              && answered.favoriteServers.first { $0.id == unasked }?.name == "Quarry Row",
              "a single refresh with a reply clears the missing one, and the favorite keeps it after relaunch")
        single.library.silentAddresses.formUnion(["192.168.1.20:28960", "172.32.0.1:28960"])
        let unanswered = "It may be offline or busy. Join still tries to connect."
        func help(_ address: String) -> String? { single.savedServerHelp(GameServer(address: address, fields: [:], ping: -1, players: [])) }
        check(help("192.168.1.20:28960") == unanswered
              + " If Local Network access is off, turn on CoD2 Unbound in System Settings › Privacy & Security › Local Network."
              && help("172.32.0.1:28960") == unanswered && help(silent) == unanswered,
              "only a silent server on the local network names the Local Network switch")
        single.library.silentAddresses.subtract(["192.168.1.20:28960", "172.32.0.1:28960"])
        single.search = "hidden"
        single.serverScope = .all
        single.showServer(silent, fromRecent: true)
        check(single.serverScope == .recent && single.selected?.id == silent, "Home opens a server that didn’t answer in Recent, selected")
        single.showServer(saved, fromRecent: true)
        check(single.selected?.id == saved, "Home still opens a server that answered")
        failures += await rowsStayWhereTheyAre()
        failures += filtersFit()
        if failures > 0 { exit(1) }
    }

    private struct ListHost: View {
        @ObservedObject var model: LauncherModel
        var compact: Bool
        @FocusState private var focus: Bool
        var body: some View { ServerList(model: model, rows: model.servers, compact: compact, focus: $focus) }
    }
    @MainActor private static func picture(_ view: NSView) -> [[UInt32]] {
        let image = view.bitmapImageRepForCachingDisplay(in: view.bounds)!
        view.cacheDisplay(in: view.bounds, to: image)
        let scale = image.pixelsHigh / Int(view.bounds.height)
        return (0..<image.pixelsHigh / scale).map { y in (0..<image.pixelsWide / scale).map { x in
            var pixel = [0, 0, 0, 0]
            image.getPixel(&pixel, atX: x * scale, y: y * scale)
            return UInt32(pixel[0]) << 16 | UInt32(pixel[1]) << 8 | UInt32(pixel[2])
        } }
    }
    @MainActor private static func scrollView(in view: NSView) -> NSScrollView? {
        (view as? NSScrollView) ?? view.subviews.lazy.compactMap { scrollView(in: $0) }.first
    }

    /// A server that answers changes its own row only: every row has one height, answered or not.
    @MainActor private static func rowsStayWhereTheyAre() async -> Int {
        var failures = 0
        func expect(_ condition: Bool, _ result: String) { if !condition { failures += 1 }; print("\(condition ? "PASS" : "FAIL"): \(result)") }
        func row(_ name: String, map: String = "mp_toujane", mode: String = "sd", mod: String = "", locked: Bool = false, silent: Bool = false) -> GameServer {
            GameServer(address: "192.0.2.1:28960", fields: ["sv_hostname": name, "mapname": map, "g_gametype": mode, "fs_game": mod, "pswrd": locked ? "1" : "0",
                                                            "clients": "64", "sv_maxclients": "64", "shortversion": "1.4.6.8"], ping: silent ? -1 : 999, players: [])
        }
        func view(_ server: GameServer, status: String?, compact: Bool) -> NSView {
            let width: CGFloat = compact ? 443 : 760
            let view = NSHostingView(rootView: ServerRow(server: server, image: nil, selected: false, favorite: false, status: status, compact: compact,
                                                         select: {}, toggleFavorite: {}, launch: {}).frame(width: width))
            view.frame = NSRect(origin: .zero, size: view.fittingSize)
            view.layoutSubtreeIfNeeded()
            return view
        }
        let long = String(repeating: "Lantern Yard ", count: 8), tall = "\u{0E1B}\u{0E39}\u{0E48} \u{1F525} \u{0F62}\u{0F92}\u{0FB1}"
        let longMap = "mp_" + Array(repeating: "harbour", count: 8).joined(separator: "_")
        for compact in [true, false] {
            let answered = [row("Short"), row(long, locked: true), row(tall), row("Long map", map: longMap), row("Long mode", mode: "scrimmagecup"),
                            row(long, map: longMap, mode: "scrimmagecup", mod: "northwind_realism", locked: true)].map { ($0, nil as String?) }
            let silent = [row("Short", silent: true), row(long, silent: true), row(tall, silent: true)].flatMap { server in
                ["Didn’t answer", "Joined by address", nil].map { (server, $0) }
            }
            let heights = (answered + silent).map { view($0.0, status: $0.1, compact: compact).frame.height }
            expect(Set(heights).count == 1, "\(compact ? "Small-window" : "Wide") rows have one height, answered or silent: \(heights)")
            let before = picture(view(row("Lantern Yard", silent: true), status: "Didn’t answer", compact: compact)), after = picture(view(row("Lantern Yard"), status: nil, compact: compact))
            func nameStart(_ picture: [[UInt32]]) -> Int? {
                // Beside the plate in a wide row; on the first line, above it, in the small window.
                let lines = compact ? 12..<30 : 16..<36, from = compact ? 0 : 92
                return (from..<300).first { x in lines.contains { y in picture[y][x] != picture[2][picture[2].count / 2] } }
            }
            let starts = (nameStart(before), nameStart(after))
            expect(starts.0 != nil && starts.0 == starts.1, "\(compact ? "Small-window" : "Wide") names start in the same place: \(starts)")

            let height = view(row("Short"), status: nil, compact: compact).frame.height
            for (place, top) in [("in view", 150.0), ("at the top edge", -40), ("above the view", -height - 5)] {
                let model = LauncherModel(), changing = 10
                func server(_ index: Int, silent: Bool) -> GameServer {
                    var server = row("Lantern Yard \(index)", silent: silent)
                    server.address = "192.0.2.\(index + 1):28960"; server.fields["clients"] = "\(index)"
                    return server
                }
                model.servers = (0..<40).map { server($0, silent: $0 == changing) }
                let window = NSWindow(contentRect: NSRect(x: 0, y: 0, width: compact ? 443 : 760, height: 520), styleMask: .borderless, backing: .buffered, defer: false)
                window.isReleasedWhenClosed = false
                let list = NSHostingView(rootView: ListHost(model: model, compact: compact).frame(width: window.frame.width, height: 520))
                window.contentView = list
                list.layoutSubtreeIfNeeded()
                defer { window.contentView = nil; window.close() }
                try? await Task.sleep(for: .milliseconds(300))
                guard let scroll = scrollView(in: list) else { expect(false, "the list has no scroll view"); continue }
                let rowTop = Double(changing) * (height + 4), offset = rowTop - top
                for y in Array(stride(from: 0.0, to: offset, by: 100)) + [offset] {
                    scroll.contentView.scroll(to: NSPoint(x: 0, y: y)); scroll.reflectScrolledClipView(scroll.contentView)
                    try? await Task.sleep(for: .milliseconds(20))
                }
                try? await Task.sleep(for: .milliseconds(300))
                let before = picture(list)
                model.servers[changing] = server(changing, silent: false)
                try? await Task.sleep(for: .milliseconds(400))
                let after = picture(list), headers = 520 - Int(scroll.frame.height)
                let below = max(0, headers + Int(top + height) + 2)..<470
                expect(before != after || top < -height, "\(compact ? "Small window" : "Wide"): the answer shows \(place)")
                expect(below.allSatisfy { before[$0] == after[$0] }, "\(compact ? "Small window" : "Wide"): nothing below moves when a silent server \(place) answers")
            }
        }
        return failures
    }

    /// The Filters popover gives “Game version” one line beside its three choices.
    @MainActor private static func filtersFit() -> Int {
        let model = LauncherModel()
        func size(_ view: some View) -> CGSize { NSHostingView(rootView: view.environment(\.formContext, .inset)).fittingSize }
        let needed = size(FormRow("Game version") {
            ScopeSwitch("Game version", selection: .constant(ServerFilter.all), options: [(.all, "Any"), (.codx, "CoD2x"), (.stock, "Original 1.3")])
        }.fixedSize()).width
        let width = size(ServerFiltersPopover(model: model)).width - 28
        let good = needed <= width
        print("\(good ? "PASS" : "FAIL"): Filters has room for “Game version” on one line (needs \(needed), has \(width))")
        return good ? 0 : 1
    }

    @MainActor private static func measureLoopback(_ addresses: [String]) async {
        require(!addresses.isEmpty && addresses.allSatisfy { $0.hasPrefix("127.0.0.1:") }, "loopback addresses required")
        let model = LauncherModel()
        for label in ["Baseline address order", "Remembered silent addresses last"] {
            let start = ContinuousClock.now
            var lastReply = Duration.zero
            model.refresh(masters: listed(addresses)) { address in
                let result = await ServerQueries.server(address)
                if result != nil { lastReply = start.duration(to: .now) }
                return result
            }
            await model.browserTask?.value
            print("\(label): \(model.refreshAnswered)/\(model.refreshAsked) replied, last usable reply at \(lastReply), completed in \(start.duration(to: .now))")
            require(model.refreshAnswered == addresses.count / 2, "the loopback fixture must answer for half of the addresses")
        }
    }

    private static func server(_ address: String, ping: Int, name: String? = nil) -> GameServer {
        let fields = name.map { ["sv_hostname": $0, "mapname": "mp_toujane", "clients": "3", "sv_maxclients": "12"] } ?? [:]
        return GameServer(address: address, fields: fields, ping: ping, players: [])
    }
}
