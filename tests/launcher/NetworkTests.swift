import Foundation

@main struct NetworkTests {
    @MainActor static func main() async throws {
        if CommandLine.arguments.contains("--live") {
            var addresses: Set<String> = []
            for await found in ServerQueries.masterAddresses() { addresses.formUnion(found) }
            precondition(!addresses.isEmpty)
            var answered = 0
            for address in addresses.prefix(12) {
                if let server = await ServerQueries.server(address) {
                    precondition(server.ping < 650 && server.maxPlayers > 0)
                    answered += 1
                    if answered == 3 { break }
                }
            }
            precondition(answered > 0)
            // What the page of a public server asks. The address itself is never printed.
            let own = await ServerQueries.ownAddress()
            print("The CoD2x list \(own == nil ? "did not say" : "said") which internet address this Mac has.")
            precondition(own != nil)
            for engine in GameEngine.allCases {
                let (listed, whole) = await ServerQueries.listed(in: ServerQueries.lists(engine), engine: engine)
                print("The lists of \(engine): \(listed.count) servers, \(whole ? "one of them whole" : "none of them whole").")
                precondition(whole && !listed.isEmpty)
            }
            print("PASS: Network.framework live discovery \(addresses.count) endpoints, \(answered) status/info responses, measured first-reply RTT")
            return
        }
        let port = UInt16(CommandLine.arguments[1])!
        guard let server = await ServerQueries.server("127.0.0.1:\(port)") else { fatalError("Local UDP fixture did not answer") }
        precondition(server.map == "mp_trainstation" && server.players.count > 0 && server.ping < 500)
        guard let conflicting = await ServerQueries.server("127.0.0.1:\(port)") else { fatalError("Conflicting peer did not answer") }
        precondition(conflicting.queryConflicts?.contains("g_competitive") == true, "status/info contradiction was discarded")
        guard let rejected = await ServerQueries.server("127.0.0.1:\(port)") else { fatalError("Info fallback did not answer") }
        precondition(rejected.observedAt == nil, "a rejected contradictory status acquired a fresh status timestamp through info fallback")
        precondition((40..<350).contains(rejected.ping), "an info-only answer kept a 0 ms ping (\(rejected.ping) ms)")
        let masters = CommandLine.arguments.dropFirst(2).map { (host: "127.0.0.1", port: UInt16($0)!) }
        func list(_ masters: [(host: String, port: UInt16)]) async -> (addresses: [String], seconds: Double) {
            let start = ContinuousClock.now
            var addresses: Set<String> = []
            for await found in ServerQueries.masterAddresses(from: masters) { addresses.formUnion(found) }
            return (addresses.sorted(), start.duration(to: .now) / .seconds(1))
        }
        let marked = await list([masters[0]]), unmarked = await list([masters[1]])
        precondition(marked.addresses == ["127.0.0.1:28960", "127.0.0.2:28960"] && (0.3..<0.9).contains(marked.seconds),
                     "a list with an end marker ends shortly after it (\(marked))")
        precondition(unmarked.addresses == ["127.0.0.3:28960", "127.0.0.4:28960"] && (0.55..<1.3).contains(unmarked.seconds),
                     "a list without a marker ends after a short silence (\(unmarked))")
        precondition(WireParser.masterEnds(WireParser.marker + Data("getserversResponse\\EOT".utf8)) && !WireParser.masterEnds(WireParser.marker))
        let task = Task { await UDPRequest(host: "127.0.0.1", port: port + 1).exchange("getstatus", seconds: 5) }
        try await Task.sleep(for: .milliseconds(20)); task.cancel()
        let start = ContinuousClock.now
        let packets = await task.value
        precondition(packets.isEmpty && start.duration(to: .now) < .seconds(1))
        print("PASS: real Network.framework UDP exchange, parser integration, RTT, cancellation and contradictory status/info fallback")
    }
}
