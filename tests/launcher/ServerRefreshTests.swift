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

    private static func server(_ address: String, ping: Int) -> GameServer {
        GameServer(address: address, fields: [:], ping: ping, players: [])
    }
}
