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
