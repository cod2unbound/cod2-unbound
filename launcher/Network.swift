import Foundation
import Network

@MainActor final class UDPRequest {
    private let connection: NWConnection
    private var continuation: CheckedContinuation<[Data], Never>?
    private var packets: [Data] = []
    private var timeout: Task<Void, Never>?
    private var cancelled = false
    private var quiet: (@MainActor (Data) -> Double)?
    private var sentAt: ContinuousClock.Instant?
    private var deadline: ContinuousClock.Instant?
    /// From sending the request to the first reply: the query round trip, without the name lookup or the
    /// connection set-up before it.
    private(set) var roundTrip: Duration?
    /// The most a host name lookup and connection set-up may take before `seconds` starts counting.
    static let setupLimit = 2.0
    init(host: String, port: UInt16) {
        connection = NWConnection(host: NWEndpoint.Host(host), port: NWEndpoint.Port(rawValue: port)!, using: .udp)
    }
    /// One question and its reply. With `quiet`, a reply can be several packets: each goes to `quiet` as it
    /// arrives, which says how many more seconds without another packet mean the reply is complete.
    func exchange(_ command: String, seconds: Double = 1.0, quiet: (@MainActor (Data) -> Double)? = nil) async -> [Data] {
        await withTaskCancellationHandler {
            await withCheckedContinuation { continuation in
                if cancelled || Task.isCancelled { continuation.resume(returning: []); return }
                self.continuation = continuation
                self.quiet = quiet
                connection.stateUpdateHandler = { [weak self] state in
                    Task { @MainActor in
                        guard let self else { return }
                        switch state {
                        case .ready:
                            // The reply's time starts now: a slow name lookup doesn't use it up.
                            self.startTimeout(seconds)
                            let sent = ContinuousClock.now
                            self.sentAt = sent; self.deadline = sent + .seconds(seconds)
                            self.receive()
                            self.connection.send(content: WireParser.marker + Data(command.utf8), completion: .contentProcessed { [weak self] error in
                                if error != nil { Task { @MainActor in self?.finish() } }
                            })
                        case .failed, .cancelled: self.finish()
                        default: break
                        }
                    }
                }
                connection.start(queue: .global(qos: .utility))
                startTimeout(Self.setupLimit + seconds)
            }
        } onCancel: {
            Task { @MainActor [weak self] in self?.cancelled = true; self?.finish() }
        }
    }
    private func startTimeout(_ seconds: Double) {
        timeout?.cancel()
        timeout = Task { [weak self] in
            try? await Task.sleep(for: .seconds(seconds))
            guard !Task.isCancelled else { return }; self?.finish()
        }
    }
    private func receive() {
        connection.receiveMessage { [weak self] data, _, _, error in
            // Taken here: with many servers answering at once, the main thread may get to this one later.
            let arrived = ContinuousClock.now
            Task { @MainActor in
                guard let self, self.continuation != nil else { return }
                if let data, data.count <= 65535, self.packets.count < 64 {
                    if self.packets.isEmpty, let sent = self.sentAt { self.roundTrip = sent.duration(to: arrived) }
                    self.packets.append(data)
                    if let quiet = self.quiet {
                        let left = self.deadline.map { ContinuousClock.now.duration(to: $0) / .seconds(1) } ?? 0
                        self.startTimeout(max(0, min(quiet(data), left)))
                    }
                }
                if error != nil || (self.quiet == nil && !self.packets.isEmpty) || self.packets.count >= 64 { self.finish() } else { self.receive() }
            }
        }
    }
    private func finish() {
        guard let continuation else { return }
        self.continuation = nil
        timeout?.cancel(); connection.stateUpdateHandler = nil; connection.cancel()
        continuation.resume(returning: packets)
    }
}

@MainActor enum ServerQueries {
    static let masters: [(host: String, port: UInt16)] = [("cod2master.activision.com", 20710), ("master.cod2x.me", 20710)]
    /// A master sends its list as a burst of packets. After the one with the end marker only a late one can
    /// still come; without a marker a longer silence ends the list. 1.5 s after the question it ends anyway.
    private static func queryMaster(_ master: (host: String, port: UInt16), _ protocolNumber: Int, found: @escaping @MainActor ([String]) -> Void) async {
        _ = await UDPRequest(host: master.host, port: master.port).exchange("getservers \(protocolNumber) full empty", seconds: 1.5) { packet in
            found(WireParser.master(packet))
            return WireParser.masterEnds(packet) ? 0.25 : 0.5
        }
    }
    /// Each packet's servers as it arrives from any master. The stream ends when every master's list has.
    static func masterAddresses(from masters: [(host: String, port: UInt16)] = masters) -> AsyncStream<[String]> {
        AsyncStream { continuation in
            let work = Task {
                await withTaskGroup(of: Void.self) { group in
                    for master in masters {
                        for protocolNumber in [118, 120] {
                            group.addTask { await queryMaster(master, protocolNumber) { continuation.yield($0) } }
                        }
                    }
                }
                continuation.finish()
            }
            continuation.onTermination = { _ in work.cancel() }
        }
    }
    /// The lists a public server of this edition reports to. The original game knows Activision's alone.
    static func lists(_ engine: GameEngine) -> [(host: String, port: UInt16)] { engine == .cod2x ? masters : [masters[0]] }
    /// This computer's address on the internet as the CoD2x list sees it: the question a public CoD2x server asks it.
    static func ownAddress(from list: (host: String, port: UInt16) = masters[1]) async -> String? {
        await UDPRequest(host: list.host, port: list.port).exchange("getIp", seconds: 1.5).lazy.compactMap(HostingLookup.ownAddress).first
    }
    /// Everything in the lists now, and whether one of them came whole: only then a missing server is missing.
    static func listed(in lists: [(host: String, port: UInt16)], engine: GameEngine) async -> (addresses: [String], answered: Bool) {
        await withTaskGroup(of: (list: Int, packets: [Data]).self) { group in
            let protocols = engine == .cod2x ? [118, 120] : [118]
            for (index, list) in lists.enumerated() {
                for number in protocols {
                    group.addTask {
                        (index, await UDPRequest(host: list.host, port: list.port).exchange("getservers \(number) full empty", seconds: 1.5) { WireParser.masterEnds($0) ? 0.25 : 0.5 })
                    }
                }
            }
            var addresses: Set<String> = [], whole: [Int: Int] = [:]
            for await answer in group {
                addresses.formUnion(answer.packets.flatMap(WireParser.master))
                if answer.packets.contains(where: WireParser.masterEnds) { whole[answer.list, default: 0] += 1 }
            }
            return (addresses.sorted(), whole.values.contains(protocols.count))
        }
    }
    /// One server's status and info. Both questions go out together and wait equally long for their answers.
    static func server(_ address: String) async -> GameServer? {
        guard let link = try? LaunchLink.direct(address) else { return nil }
        let parts = link.address.split(separator: ":")
        let host = String(parts[0]), port = parts.count == 2 ? UInt16(parts[1]) ?? 28960 : 28960
        let challenge = String(UUID().uuidString.prefix(12))
        func milliseconds(_ request: UDPRequest) -> Int {
            guard let time = request.roundTrip else { return 0 }
            return Int(time.components.seconds * 1000 + time.components.attoseconds / 1_000_000_000_000_000)
        }
        let statusRequest = UDPRequest(host: host, port: port)
        let infoRequest = UDPRequest(host: host, port: port)
        async let statusPackets = statusRequest.exchange("getstatus \(challenge)", seconds: 0.65)
        async let infoPackets = infoRequest.exchange("getinfo \(challenge)", seconds: 0.65)
        var status = await statusPackets.compactMap { try? WireParser.status($0, address: address, ping: milliseconds(statusRequest)) }.first
        // A server that answers only getinfo gets that answer's round trip, not 0 ms (which sorted it first).
        if let info = await infoPackets.compactMap({ try? WireParser.status($0, address: address, ping: milliseconds(infoRequest)) }).first {
            if status == nil { status = info; status?.observedAt = nil }
            else { status?.mergeInfo(info) }
        }
        return status
    }
}
