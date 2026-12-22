import Foundation

@main struct ServerRefreshTests {
    static func require(_ condition: @autoclosure () -> Bool, _ message: String) {
        guard condition() else { print("FAIL: \(message)"); exit(1) }
    }

    @MainActor static func main() async {
        let timeout = Task {
            try? await Task.sleep(for: .seconds(10))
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
        let firstBatch = AsyncStream<Void>.makeStream()
        let lastBatch = AsyncStream<Void>.makeStream()
        model.refresh(masterAddresses: { addresses }) { address in
            if address == updated || address == late {
                started.continuation.yield(address)
                let reply = address == updated ? firstBatch.stream : lastBatch.stream
                for await _ in reply { return server(address, ping: 30) }
            }
            return nil
        }
        var queries = started.stream.makeAsyncIterator()
        let first = await queries.next()
        require(first == updated && model.refreshing && model.servers.map(\.address) == old.map(\.address),
                "a master reply keeps the warm list while the first status query is pending")
        firstBatch.continuation.yield(())

        let last = await queries.next()
        require(last == late && model.servers.map(\.address) == old.map(\.address) && model.servers.map(\.ping) == [30, 90, 100],
                "a fresh answer replaces its row while the other saved rows stay visible")
        require(model.selectedServer == late, "the selected server stays selected while its query is pending")
        lastBatch.continuation.yield(())
        await model.browserTask?.value
        require(!model.refreshing && model.servers.map(\.address) == [updated, late] && model.library.cache.map(\.address) == [updated, late],
                "a completed refresh replaces the cache with the answering servers")
        let cachedAt = model.library.cachedAt

        model.refresh(masterAddresses: { [late] }) { address in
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
        reopened.refresh(masterAddresses: { addresses + [updated] }) { address in
            asked.append(address)
            return server(address, ping: 30)
        }
        await reopened.browserTask?.value
        require(asked == [updated, late] + addresses[1..<6], "the next refresh asks known silent addresses last, once each")
        require(reopened.library.silentAddresses.isEmpty, "an answering address is no longer deferred")
        print("PASS: warm rows survive partial refresh, silent addresses survive cancellation and relaunch, and answering addresses recover")
        await savedRows(reopened, saved: updated, other: late)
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
        model.refresh(masterAddresses: { [saved, other] }) { address in
            server(address, ping: 31, name: address == saved ? "Lantern Yard" : "Mill Lane")
        }
        await model.browserTask?.value
        model.serverScope = .favorites
        model.selectedServer = saved
        model.refresh(masterAddresses: { [other] }) { address in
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
        reopened.refresh(masterAddresses: { [other] }) { address in
            server(address, ping: 29, name: "Lantern Yard Returns")
        }
        await reopened.browserTask?.value
        check(reopened.selected?.id == saved && reopened.selected?.ping == 29 && reopened.selected?.playerCount == 3,
              "a later reply updates the same address in Favorites")

        reopened.refresh(masterAddresses: { [other] }) { address in
            address == other ? server(other, ping: 32, name: "Mill Lane") : nil
        }
        await reopened.browserTask?.value
        if let row = reopened.selected { reopened.toggleFavorite(row); reopened.confirmation?.action() }
        let afterRemoval = LauncherModel()
        check(afterRemoval.library.favorites == Set([other]) && afterRemoval.favoriteServers.map(\.id) == [other],
              "removing the unanswered favorite survives relaunch and leaves the other favorite")

        afterRemoval.serverScope = .recent
        afterRemoval.selectedServer = saved
        afterRemoval.refresh(masterAddresses: { [other] }) { address in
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
        single.search = "hidden"
        single.serverScope = .all
        single.showServer(silent, fromRecent: true)
        check(single.serverScope == .recent && single.selected?.id == silent, "Home opens a server that didn’t answer in Recent, selected")
        single.showServer(saved, fromRecent: true)
        check(single.selected?.id == saved, "Home still opens a server that answered")
        if failures > 0 { exit(1) }
    }

    @MainActor private static func measureLoopback(_ addresses: [String]) async {
        require(!addresses.isEmpty && addresses.allSatisfy { $0.hasPrefix("127.0.0.1:") }, "loopback addresses required")
        let model = LauncherModel()
        for label in ["Baseline address order", "Remembered silent addresses last"] {
            let start = ContinuousClock.now
            var lastReply = Duration.zero
            model.refresh(masterAddresses: { addresses }) { address in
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
