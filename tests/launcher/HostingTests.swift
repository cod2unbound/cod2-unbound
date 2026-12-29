import Foundation
import AppKit
import Network

@main struct HostingTests {
    /// Run before a failing test exits, so no server it started is left behind.
    nonisolated(unsafe) static var cleanup: () -> Void = {}
    static func require(_ condition: @autoclosure () -> Bool, _ message: String) {
        if !condition() { FileHandle.standardError.write(Data("FAIL: \(message)\n".utf8)); cleanup(); exit(1) }
    }
    /// A stored (uncompressed) ZIP with these entries, as small game archives are made for the tests.
    static func zip(_ entries: [String: Data]) -> Data {
        func crc(_ data: Data) -> UInt32 {
            var value: UInt32 = 0xffff_ffff
            for byte in data { value ^= UInt32(byte); for _ in 0..<8 { value = value & 1 == 1 ? (value >> 1) ^ 0xedb8_8320 : value >> 1 } }
            return ~value
        }
        func le(_ value: Int, _ count: Int) -> [UInt8] { (0..<count).map { UInt8((value >> ($0 * 8)) & 0xff) } }
        var body = Data(), directory = Data()
        for (name, data) in entries.sorted(by: { $0.key < $1.key }) {
            let nameBytes = Array(name.utf8), sum = Int(crc(data)), offset = body.count
            body.append(contentsOf: le(0x04034b50, 4) + le(20, 2) + le(0, 2) + le(0, 2) + le(0, 4) + le(sum, 4) + le(data.count, 4) + le(data.count, 4) + le(nameBytes.count, 2) + le(0, 2) + nameBytes)
            body.append(data)
            directory.append(contentsOf: le(0x02014b50, 4) + le(20, 2) + le(20, 2) + le(0, 2) + le(0, 2) + le(0, 4) + le(sum, 4) + le(data.count, 4) + le(data.count, 4)
                             + le(nameBytes.count, 2) + le(0, 2) + le(0, 2) + le(0, 2) + le(0, 2) + le(0, 4) + le(offset, 4) + nameBytes)
        }
        let end = le(0x06054b50, 4) + le(0, 2) + le(0, 2) + le(entries.count, 2) + le(entries.count, 2) + le(directory.count, 4) + le(body.count, 4) + le(0, 2)
        return body + directory + Data(end)
    }
    /// The first line that leaves a quote open or has a semicolon outside quotes. The game ends a command at one,
    /// in a comment as well, and runs what follows.
    static func secondCommand(_ config: String) -> String? {
        config.components(separatedBy: "\n").first { line in
            let parts = line.components(separatedBy: "\"")
            return parts.count % 2 == 0 || parts.enumerated().contains { $0.offset % 2 == 0 && $0.element.contains(";") }
        }
    }
    /// A public list on 127.0.0.1 that keeps what it is asked and answers as told: `own` to “getIp”, `packets` to
    /// “getservers”, nothing where there is none.
    final class ListStandIn: @unchecked Sendable {
        let port: UInt16
        private let socket: Int32, lock = NSLock()
        private var heard: [String] = [], own: String?, packets: [Data] = []
        init() {
            socket = Darwin.socket(AF_INET, SOCK_DGRAM, 0)
            var address = sockaddr_in(), size = socklen_t(MemoryLayout<sockaddr_in>.size)
            address.sin_family = sa_family_t(AF_INET); address.sin_addr.s_addr = inet_addr("127.0.0.1")
            let handle = socket
            port = withUnsafeMutablePointer(to: &address) {
                $0.withMemoryRebound(to: sockaddr.self, capacity: 1) { _ = Darwin.bind(handle, $0, size); _ = getsockname(handle, $0, &size) }
                return UInt16(bigEndian: $0.pointee.sin_port)
            }
            Thread.detachNewThread { [self] in
                var buffer = [UInt8](repeating: 0, count: 2048), from = sockaddr(), length = socklen_t(MemoryLayout<sockaddr>.size)
                while true {
                    let count = recvfrom(handle, &buffer, buffer.count, 0, &from, &length)
                    guard count > 4 else { return }
                    for reply in answer(String(decoding: buffer[4..<count], as: UTF8.self)) {
                        _ = reply.withUnsafeBytes { sendto(handle, $0.baseAddress, reply.count, 0, &from, length) }
                    }
                }
            }
        }
        private func answer(_ question: String) -> [Data] {
            lock.withLock {
                heard.append(question)
                return question == "getIp" ? own.map { [WireParser.marker + Data("getIpResponse \"\($0):41000\"".utf8)] } ?? [] : packets
            }
        }
        func answers(own: String?, listed: [(String, Int)]?, whole: Bool = true) {
            let entries = (listed ?? []).map { Data([92]) + Data($0.0.split(separator: ".").map { UInt8($0)! }) + Data([UInt8($0.1 >> 8), UInt8($0.1 & 255)]) }
            let packet = WireParser.marker + Data("getserversResponse\n\0".utf8) + entries.reduce(Data(), +) + (whole ? Data("\\EOT\0\0\0".utf8) : Data())
            lock.withLock { self.own = own; packets = listed == nil ? [] : [packet] }
        }
        func questions() -> [String] { lock.withLock { defer { heard = [] }; return heard.sorted() } }
    }
    /// The page of a running server: which of the list's words it shows, and what went out for them.
    @MainActor static func publicList(_ scratch: URL) async throws {
        let list = ListStandIn(), here = [(host: "127.0.0.1", port: list.port)]
        let model = HostingModel(folder: scratch.appendingPathComponent("listed"), gameBundle: scratch.appendingPathComponent("Game.app"))
        model.publicList = .init(ownAddress: { await ServerQueries.ownAddress(from: here[0]) }, listed: { await ServerQueries.listed(in: here, engine: $0) })
        var server = HostedServer.new(id: "one", name: "Listed"); server.reach = .listed; server.port = 28960
        var second = HostedServer.new(id: "two", name: "Second"); second.reach = .listed; second.port = 28961
        func run(_ server: HostedServer, minutes: Double, phase: HostingModel.Phase? = nil) {
            model.preview(servers: [server, second], selection: server.id, phases: [server.id: phase ?? .running(since: Date().addingTimeInterval(-minutes * 60))])
        }
        /// Opens the page until the look is through, and closes it.
        func look(for seconds: Double = 6) async throws -> HostingLookup? {
            let page = Task { await model.followPublicList(server) }
            for _ in 0..<Int(seconds * 20) where model.lookups[server.id]?.at == nil { try await Task.sleep(for: .milliseconds(50)) }
            page.cancel(); await page.value
            return model.lookups[server.id]
        }
        let asked = ["getIp", "getservers 118 full empty", "getservers 120 full empty"]
        list.answers(own: "203.0.113.24", listed: [("198.51.100.7", 28960), ("203.0.113.24", 28960)])
        run(server, minutes: 9)
        var seen = try await look()
        require(seen?.state == .seen && seen?.address == "203.0.113.24:28960" && list.questions() == asked, "a listed server is seen: \(String(describing: seen))")
        require(model.joinAddress(server) == "203.0.113.24:28960" && model.joinCode(server) == "SC07-266Z", "the menu copies the internet code while there is one")
        _ = try await look(for: 0.5)
        require(list.questions().isEmpty, "the page opened again within three minutes asks nothing")
        model.lookAgain(server)
        seen = try await look()
        require(seen?.state == .seen && list.questions() == asked, "Look Again asks at once")

        list.answers(own: "203.0.113.24:41000", listed: [("203.0.113.24", 28961), ("203.0.113.24", 40123)])
        run(server, minutes: 9); seen = try await look()
        require(seen?.state == .seen && seen?.address == "203.0.113.24:40123", "a router's other port is the server's; the other server's isn't: \(String(describing: seen))")
        list.answers(own: "203.0.113.24", listed: [("203.0.113.24", 40123), ("203.0.113.24", 40124)])
        run(server, minutes: 9); seen = try await look()
        require(seen?.state == .notSeen && seen?.address == "203.0.113.24:28960", "two unknown ports say nothing about this server")
        list.answers(own: "203.0.113.24", listed: [("198.51.100.7", 28960)])
        run(server, minutes: 1); seen = try await look()
        require(seen?.state == .looking && seen?.address == "203.0.113.24:28960", "a server that has just started is still being looked for")
        run(server, minutes: 9); seen = try await look()
        require(seen?.state == .notSeen, "a whole list without the server")
        list.answers(own: "203.0.113.24", listed: [("198.51.100.7", 28960)], whole: false)
        run(server, minutes: 9); seen = try await look()
        require(seen?.state == .noAnswer && seen?.address == nil && model.joinAddress(server).hasPrefix("192.168.1.20:"), "a list cut short proves nothing")
        _ = list.questions()
        for own in [nil, "192.168.1.20", "nonsense"] {
            list.answers(own: own, listed: [("203.0.113.24", 28960)])
            run(server, minutes: 9); seen = try await look()
            require(seen?.state == .noAnswer && seen?.address == nil && list.questions() == ["getIp"], "without an internet address nothing is looked for: \(own ?? "no answer")")
        }
        // What isn't public, isn't running or isn't up yet asks nothing at all.
        list.answers(own: "203.0.113.24", listed: [("203.0.113.24", 28960)])
        run(server, minutes: 9, phase: .starting); _ = try await look(for: 0.7)
        run(server, minutes: 9, phase: .stopped); _ = try await look(for: 0.7)
        server.reach = .network
        run(server, minutes: 9); seen = try await look(for: 2)
        require(seen == nil && list.questions().isEmpty, "nothing goes out for a server on the network only")
        // The original edition reports to one list, under one number.
        server.reach = .listed; server.engine = .original
        run(server, minutes: 9); seen = try await look()
        require(seen?.state == .seen && list.questions() == ["getIp", "getservers 118 full empty"], "the original edition's list")
        require(ServerQueries.lists(.original).map(\.host) == ["cod2master.activision.com"] && ServerQueries.lists(.cod2x).count == 2, "the lists of each edition")
        print("PASS: the public list is asked only for a running public server, and its words follow what it proves")
    }
    static func main() async throws {
        // MARK: server.cfg for public rules
        var server = HostedServer.new(id: "one", name: "Friday \"Rifles\"; quit // night")
        server.joinPassword = "let me in"; server.adminPassword = "admin\";quit"
        server.maps = ["mp_toujane", "../etc", "mp_carentan; quit", "mp_burgundy"]
        server.players = 500; server.friendlyFire = true
        let config = HostingConfig.serverConfig(server)
        require(config.contains("set sv_hostname \"Friday Rifles quit / night\"\n"), "the name loses quotes, semicolons and comment starts: \(config)")
        require(config.contains("set g_password \"letmein\"\n") && config.contains("set rcon_password \"adminquit\"\n"), "passwords lose spaces and quotes")
        require(config.contains("set sv_maxclients \"64\"\n"), "players are capped at 64")
        require(config.contains("set sv_maprotation \"gametype tdm map mp_toujane gametype tdm map mp_burgundy\"\n"), "only real map names reach the rotation")
        require(config.contains("set scr_friendlyfire \"1\"\n") && config.hasSuffix("map_rotate\n"), "friendly fire, and the rotation starts the first map")
        require(config.split(separator: "\n").allSatisfy { $0.hasPrefix("//") || $0.hasPrefix("set ") || $0.hasPrefix("sets ") || $0 == "map_rotate" }, "every line is a comment, a set (sets for the download switch, which players see) or the start of the rotation")
        require(secondCommand(config) == nil, "no line carries a second command, comments included: \(secondCommand(config) ?? "")")
        require(secondCommand("// Password; quit") != nil && secondCommand("set a \"b;c\"  // d") == nil, "a comment's semicolon counts, a quoted one does not")
        let handed = HostingConfig.serverConfig(server, passwords: false)
        require(handed.contains("set g_password \"CHANGE_ME\"") && handed.contains("set rcon_password \"CHANGE_ME\"") && !handed.contains("letmein") && !handed.contains("adminquit"),
                "a file for someone else holds no password")
        server.joinPassword = ""
        require(HostingConfig.serverConfig(server, passwords: false).contains("set g_password \"\"\n"), "an open server stays open in the export")

        // MARK: zPAM's own template, with this server's values on its lines
        let template = ["// zPAM", "set g_gametype \"sd\"  // sd, dm", "set pam_mode \"comp\"", "set sv_hostname \"Awesome zPAM server\"", "set g_password \"\"",
                        "set rcon_password \"\"", "seta sv_wwwBaseURL \"http://cod2x.me/zpam\"  // enter a valid URL", "seta sv_wwwDownload \"1\"",
                        "set scr_sd_timelimit 0", "set sv_maprotation \"map mp_toujane map mp_burgundy\"", "", "map mp_toujane_fix", ""].joined(separator: "\r\n")
        var match = HostedServer.new(id: "two", name: "Scrim Room")
        match.rules = .zpam; match.matchMode = "sd:comp_mr15"; match.maps = ["mp_dawnville", "mp_matmata"]; match.adminPassword = "secretword"
        let merged = HostingConfig.serverConfig(match, zpamTemplate: template)
        let lines = merged.components(separatedBy: "\n")
        require(secondCommand(merged) == nil, "nor does a line with a comment beside its value: \(secondCommand(merged) ?? "")")
        require(lines.contains { $0.hasPrefix("set pam_mode \"comp_mr15\"") } && lines.contains { $0.hasPrefix("set g_gametype \"sd\"") }, "match mode and game type: \(merged)")
        require(lines.contains { $0.hasPrefix("set sv_hostname \"Scrim Room\"") } && lines.contains { $0.hasPrefix("set rcon_password \"secretword\"") }, "name and admin password")
        require(lines.contains { $0.hasPrefix("seta sv_wwwBaseURL \"http://cod2x.me/zpam\"") } && lines.contains("set scr_sd_timelimit 0"), "zPAM's own lines stay")
        require(lines.contains { $0.hasPrefix("set sv_maprotation \"map mp_dawnville map mp_matmata\"") }, "the rotation is this server's")
        require(lines.filter { $0.hasPrefix("map") } == ["map_rotate"], "the template's starting map is replaced by the start of the rotation")
        let maxIndex = lines.firstIndex { $0.hasPrefix("set sv_maxclients") }, mapIndex = lines.firstIndex(of: "map_rotate")
        require(maxIndex != nil && mapIndex != nil && maxIndex! < mapIndex!, "settings the template lacks are set before the map starts")
        require(!merged.contains("scr_friendlyfire") && !merged.contains("sv_pure"), "public-only settings stay out of a zPAM config")

        // MARK: Launch arguments
        let arguments = try HostingConfig.arguments(server, dataPath: "/Games/Call of Duty 2", home: "/Users/sample/Library/Application Support/CoD2 Unbound/hosting/servers/one")
        require(arguments == ["+set", "fs_basepath", "\"/Games/Call of Duty 2\"", "+set", "fs_homepath", "\"/Users/sample/Library/Application Support/CoD2 Unbound/hosting/servers/one\"",
                              "+set", "net_ip", "0.0.0.0", "+set", "net_port", "28960", "+set", "dedicated", "1", "+exec", "unbound_server.cfg"], "arguments: \(arguments)")
        // A CoD2x server is the released CoD2x as it is: no version setting on the command line or in the export.
        var original = server; original.engine = .original
        let cod2xExport = HostingConfig.export(server, zpamTemplate: nil, zpam: nil, passwords: false, matchSettings: false)
        require(!arguments.contains("sv_cod2xRevision") && !cod2xExport.values.contains { $0.contains("sv_cod2xRevision") }
                    && cod2xExport["README.txt"]!.contains("takes players on its own version or a newer one"),
                "another machine's CoD2x decides who can join; the export only says so")
        require(!HostingConfig.export(original, zpamTemplate: nil, zpam: nil, passwords: false, matchSettings: false)["README.txt"]!.contains("its own version"),
                "the original 1.3 export says nothing about CoD2x versions")
        // A list saved by 0.3.0 loads whole, and a key this version doesn't know is ignored.
        let saved030 = Data(#"[{"adminPassword":"abcdefgh23456789","engine":"cod2x","friendlyFire":false,"gameType":"tdm","id":"one","joinPassword":"","maps":["mp_toujane"],"matchMode":"sd:comp","name":"Old Server","players":12,"port":28960,"reach":"network","rules":"public"},{"adminPassword":"x","engine":"original","friendlyFire":true,"gameType":"dm","id":"two","joinPassword":"pw","maps":["mp_carentan"],"matchMode":"sd:comp","name":"Second","players":8,"port":28961,"reach":"listed","rules":"zpam"}]"#.utf8)
        let old = try JSONDecoder().decode([HostedServer].self, from: saved030)
        require(old.count == 2 && old[0].name == "Old Server" && old[1].reach == .listed && old[1].rules == .zpam, "a list saved by 0.3.0 loads whole")
        require(!old[0].voiceChat, "existing servers keep voice off")
        var voice = HostedServer.new(engine: .original)
        require(HostingConfig.serverConfig(voice).contains("set sv_voice \"0\""), "voice is opt-in")
        voice.voiceChat = true
        let savedVoice = try JSONDecoder().decode(HostedServer.self, from: JSONEncoder().encode(voice))
        require(savedVoice.voiceChat && HostingConfig.serverConfig(savedVoice).contains("set sv_voice \"1\""), "voice survives a restart")
        voice.rules = .zpam
        let templateVoice = "set sv_voice 0\nseta SV_VOICE 0\nmap mp_toujane\n"
        let enabled = HostingConfig.serverConfig(voice, zpamTemplate: templateVoice)
        require(enabled.hasPrefix("set sv_voice \"1\"") && !enabled.contains("SV_VOICE"), "the template cannot undo the host choice")
        voice.engine = .cod2x
        require(HostingConfig.serverConfig(voice, zpamTemplate: templateVoice).hasPrefix("set sv_voice \"0\""), "switching to CoD2x keeps voice off")
        var object = try JSONSerialization.jsonObject(with: JSONEncoder().encode(old[0])) as! [String: Any]
        object["releasedCoD2x"] = true
        let extra = try JSONDecoder().decode(HostedServer.self, from: JSONSerialization.data(withJSONObject: object))
        require(extra == old[0], "a key this version doesn't have is ignored")
        // MARK: Ports the game's own local list asks, and Wi-Fi
        var ported = HostedServer.new(id: "p", name: "Ports")
        require(ported.listedPorts == 28960...28991 && ported.inLocalList, "CoD2x's local list asks 28960 to 28991")
        ported.engine = .original
        require(ported.listedPorts == 28960...28963, "the original 1.3's local list asks 28960 to 28963")
        require(HostingConfig.otherPort(for: ported) { $0 != 28961 } == 28962, "a busy port is replaced by the next free one the game lists")
        require(HostingConfig.otherPort(for: ported) { $0 > 28963 } == 28964, "with every listed port busy, the first free port above")
        ported.port = 28963
        require(HostingConfig.otherPort(for: ported) { _ in true } == 28960, "a listed port below is preferred to an unlisted one above")
        ported.port = 28970
        require(!ported.inLocalList && HostingConfig.otherPort(for: ported) { _ in false } == 28971, "nothing free still names a port")
        ported.engine = .cod2x
        require(ported.inLocalList, "28970 is in CoD2x's local list")
        require(HostingNetwork.isWiFi(satisfied: true, preferred: .wifi), "Wi-Fi in front is Wi-Fi")
        for other in [NWInterface.InterfaceType.wiredEthernet, .loopback, .cellular, .other] {
            require(!HostingNetwork.isWiFi(satisfied: true, preferred: other), "\(other) in front is not Wi-Fi")
        }
        require(!HostingNetwork.isWiFi(satisfied: false, preferred: .wifi) && !HostingNetwork.isWiFi(satisfied: true, preferred: nil), "no working path, or no interface, is not Wi-Fi")
        server.reach = .listed
        let listed = try HostingConfig.arguments(server, dataPath: "/Games/CoD2", home: "/tmp/one")
        require(listed.contains("2") && !listed.contains("1"), "a listed server is dedicated 2")
        for bad in ["/Games/Co+D2", "/Games/\"x\"", "/Games/a;b", "relative/path"] {
            require((try? HostingConfig.arguments(server, dataPath: bad, home: "/tmp/one")) == nil, "a path the engine can't read is refused: \(bad)")
        }

        // MARK: zPAM's release listing
        let digest = String(repeating: "ab", count: 32)
        func asset(_ name: String, _ url: String, digest: String?, size: Int = 1000) -> [String: Any] {
            var asset: [String: Any] = ["name": name, "browser_download_url": url, "size": size]
            if let digest { asset["digest"] = digest }
            return asset
        }
        let base = "https://github.com/eyza-cod2/zpam3/releases/download"
        let listing = try JSONSerialization.data(withJSONObject: [
            ["draft": true, "assets": [asset("zpam499.zip", "\(base)/4.99/zpam499.zip", digest: "sha256:\(digest)")]],
            ["prerelease": true, "assets": [asset("zpam498.zip", "\(base)/4.98/zpam498.zip", digest: "sha256:\(digest)")]],
            ["assets": [asset("zpam413.zip", "https://example.com/zpam413.zip", digest: "sha256:\(digest)"), asset("zpam413_test.zip", "\(base)/4.13/zpam413_test.zip", digest: "sha256:\(digest)")]],
            ["assets": [asset("zpam412.zip", "\(base)/4.12/zpam412.zip", digest: nil)]],
            ["assets": [asset("source.zip", "\(base)/4.11/source.zip", digest: "sha256:\(digest)"), asset("zpam411.zip", "\(base)/4.11/zpam411.zip", digest: "sha256:\(digest.uppercased())", size: 183_607_173)]],
            ["assets": [asset("zpam336.zip", "\(base)/3.36/zpam336.zip", digest: "sha256:\(digest)", size: 171_561_731)]],
        ])
        let four = ZPAMRelease.newest(.four, in: listing), three = ZPAMRelease.newest(.three, in: listing)
        require(four?.version == "4.11" && four?.asset == "zpam411.zip" && four?.bytes == 183_607_173 && four?.sha256 == digest,
                "drafts, pre-releases, other hosts and downloads without a checksum are skipped: \(String(describing: four))")
        require(three?.version == "3.36" && three?.bytes == 171_561_731, "the 1.3 line finds 3.36")
        require(ZPAMRelease.newest(.four, in: Data("not json".utf8)) == nil, "a broken listing finds nothing")
        require(ZPAMLine.version(asset: "zpam412.zip") == "4.12" && ZPAMLine.version(asset: "other.zip") == nil, "version from the file name")

        // MARK: What the server answers
        let status = HostedStatus.parse("statusResponse\n\\g_gametype\\tdm\\mapname\\mp_toujane\\sv_maxclients\\12\\sv_hostname\\Friday\n14 4 \"Sample Player\"\n9 21 \"Second \"Sample\"\n")
        require(status == HostedStatus(map: "mp_toujane", gameType: "tdm", maxPlayers: 12,
                                       players: [.init(id: 0, name: "Sample Player", score: 14, ping: 4), .init(id: 1, name: "Second \"Sample", score: 9, ping: 21)]),
                "status: \(String(describing: status))")
        require(HostedStatus.parse("statusResponse\n\\_match_info\\Round 0 | MR15 Ready-up\\mapname\\mp_toujane_fix\n")?.matchInfo == "Round 0 | MR15 Ready-up", "zPAM's match line")
        require(HostedStatus.parse("statusResponse\n\\_match_round\\^2Ready-up\\mapname\\mp_toujane_fix\n")?.matchInfo == "Ready-up", "zPAM 3's match line, without colour codes")
        require(HostedStatus.parse("print\nBad rcon") == nil && HostedStatus.parse("") == nil, "other answers are not a status")

        // MARK: Export
        match.joinPassword = "scrimnight"
        let export = HostingConfig.export(match, zpamTemplate: template, zpam: four, passwords: false, matchSettings: true)
        require(Set(export.keys) == ["unbound_server.cfg", "start-linux.sh", "start-windows.bat", "README.txt"], "the export's files: \(export.keys.sorted())")
        require(export.values.allSatisfy { !$0.contains("scrimnight") && !$0.contains("secretword") }, "no password anywhere in an export without passwords")
        require(export["unbound_server.cfg"]!.contains("set pam_mode \"comp_mr15\"") && export["README.txt"]!.contains("zpam411.zip") && export["README.txt"]!.contains("CHANGE_ME"),
                "the zPAM export names the mode, the download and the passwords to set")
        require(export["start-linux.sh"]!.contains("+set net_port 28960 +set dedicated 1 +exec unbound_server.cfg") && export["start-windows.bat"]!.contains("CoD2MP_s.exe"), "start commands")
        // The Linux server lists itself whatever it is told: a My Network export says so and how to stop it.
        require(export["README.txt"]!.contains("127.0.0.1 cod2master.activision.com") && export["README.txt"]!.contains("On Windows this server stays unlisted")
                && export["start-linux.sh"]!.contains("lists itself on the public master servers") && !export["start-windows.bat"]!.contains("lists itself"),
                "a My Network export warns that a Linux server is listed anyway")
        var listedMatch = match; listedMatch.reach = .listed
        let listedExport = HostingConfig.export(listedMatch, zpamTemplate: template, zpam: four, passwords: false, matchSettings: true)
        require(listedExport["README.txt"]!.contains("change dedicated to 1 in start-windows.bat") && !listedExport["start-linux.sh"]!.contains("#  The Linux")
                && listedExport["start-linux.sh"]!.contains("+set dedicated 2") && !listedExport["start-linux.sh"]!.contains("whatever"),
                "a listed export only tells Windows hosts how to unlist")
        let plain = HostingConfig.export(match, zpamTemplate: template, zpam: four, passwords: true, matchSettings: false)
        require(!plain["unbound_server.cfg"]!.contains("pam_mode") && plain["unbound_server.cfg"]!.contains("set g_gametype \"sd\"") && plain["unbound_server.cfg"]!.contains("scrimnight")
                && !plain["README.txt"]!.contains("zPAM"), "without match settings the export is a public server of the same game type")
        require(HostingConfig.fileName(match) == "scrim-room" && HostingConfig.fileName(HostedServer.new(name: "…")) == "cod2-server", "folder names")

        // MARK: Custom maps and mods: what a saved 0.5.1 server becomes
        require(old[0].mod == "" && old[0].allowDownload && old[0].downloadAddress == "", "a server saved by 0.5.1 has no mod, downloads on and no web address")
        let plainConfig = HostingConfig.serverConfig(old[0])
        require(plainConfig == HostingConfig.serverConfig(old[0], content: .none) && plainConfig.contains("sets sv_allowDownload \"0\"\n") && !plainConfig.contains("sv_wwwDownload"),
                "without custom files the config is the one 0.5.1 wrote: \(plainConfig)")
        let oldArguments = try HostingConfig.arguments(old[0], dataPath: "/Games/CoD2", home: "/tmp/one")
        require(oldArguments == ["+set", "fs_basepath", "\"/Games/CoD2\"", "+set", "fs_homepath", "\"/tmp/one\"", "+set", "net_ip", "0.0.0.0", "+set", "net_port", "28960",
                                 "+set", "dedicated", "1", "+exec", "unbound_server.cfg"], "without a mod the command line is the one 0.5.1 used, with the launcher's own config name: \(oldArguments)")

        // MARK: Reading an archive's maps and game types
        let lab = URL(fileURLWithPath: CommandLine.arguments[1]).appendingPathComponent("custom")
        try FileManager.default.createDirectory(at: lab, withIntermediateDirectories: true)
        let pack = lab.appendingPathComponent("coastal_pack.iwd"), mill = lab.appendingPathComponent("old_mill.iwd")
        try zip(["maps/mp/mp_saltmarsh.d3dbsp": Data(count: 300), "maps/mp/mp_kestrel_ridge.d3dbsp": Data(count: 200), "maps/mp/mp_saltmarsh.gsc": Data("x".utf8),
                 "images/loadscreen_mp_saltmarsh.iwi": Data(count: 10),
                 "mp/coastal.arena": Data("{\n\tmap\t\t\"mp_saltmarsh\"\n\tlongname\t\"Saltmarsh, Coast\"\n\tgametype\t\"dm tdm\"\n}\n{ map \"mp_kestrel_ridge\" longname \"MPUI_KESTREL\" }\n".utf8)]).write(to: pack)
        try zip(["maps/mp/mp_old_mill.d3dbsp": Data(count: 100), "MAPS/MP/MP_OLD_MILL.D3DBSP": Data(count: 1)]).write(to: mill)
        let packNames = try IWDDirectory.names(pack)
        require(packNames.sorted() == ["images/loadscreen_mp_saltmarsh.iwi", "maps/mp/mp_kestrel_ridge.d3dbsp", "maps/mp/mp_saltmarsh.d3dbsp", "maps/mp/mp_saltmarsh.gsc", "mp/coastal.arena"],
                "an archive's names come from its directory")
        let notZip = lab.appendingPathComponent("quarry_v2.zip"), brokenIwd = lab.appendingPathComponent("broken.iwd")
        try Data("not a zip at all, just words that are long enough to look".utf8).write(to: notZip)
        try Data(count: 100).write(to: brokenIwd)
        require((try? IWDDirectory.names(brokenIwd)) == nil, "a file that isn't a ZIP has no names")
        require(HostingCustom.maps(["maps/mp/mp_a.d3dbsp", "maps/mp/../x.d3dbsp", "maps/mp/sub/mp_b.d3dbsp", "maps/mp/mp_a.d3dbsp", "maps/mp/mp c.d3dbsp"]) == ["mp_a"],
                "map names: from maps/mp, once each, only names the rotation can carry")
        require(HostingCustom.gameTypes(["maps/mp/gametypes/hold_the_line.gsc", "maps/mp/gametypes/_utility.gsc", "maps/mp/gametypes/tdm.gsc",
                                         "maps/mp/gametypes/FIRETEAM.GSC", "maps/mp/gametypes/sub/x.gsc"]) == ["fireteam", "hold_the_line"],
                "a mod's game types: no helpers, not the stock five")
        require(HostingCatalog.gameTypeTitle("hold_the_line") == "Hold The Line" && HostingCatalog.gameTypeTitle("lts") == "LTS" && HostingCatalog.gameTypeTitle("tdm") == "Team Deathmatch",
                "a mod's game type is its script's name made readable")

        // MARK: What a chosen file or folder becomes, and why one is refused
        let packFile = try HostingCustom.inspect(pack), millFile = try HostingCustom.inspect(mill)
        require(packFile.kind == .map && packFile.maps == ["mp_kestrel_ridge", "mp_saltmarsh"] && packFile.badge == "Map pack" && packFile.detail == "Kestrel Ridge, Saltmarsh"
                && packFile.names == ["mp_saltmarsh": "Saltmarsh"]
                && packFile.archives == ["coastal_pack.iwd"], "a map pack: \(packFile)")
        require(millFile.maps == ["mp_old_mill"] && millFile.badge == "Map", "one map: \(millFile)")
        func problem(_ url: URL) -> HostingCustom.Problem? { do { _ = try HostingCustom.inspect(url); return nil } catch { return error as? HostingCustom.Problem } }
        require(problem(notZip) == .notArchive("quarry_v2.zip") && problem(notZip)!.title == "“quarry_v2.zip” isn’t a game archive."
                && problem(notZip)!.message == "Open it in Finder and add the .iwd files inside it. Nothing was copied.", "a .zip is not a game archive, in the board's words")
        require(problem(brokenIwd) == .notArchive("broken.iwd"), "an .iwd that isn't a ZIP is refused")
        let spaced = lab.appendingPathComponent("my map.iwd"), stock = lab.appendingPathComponent("iw_07.iwd")
        try FileManager.default.copyItem(at: mill, to: spaced); try FileManager.default.copyItem(at: mill, to: stock)
        require(problem(spaced) == .badName("my map.iwd") && problem(stock) == .stock("iw_07.iwd"), "a name players can't download, or a stock archive, is refused")
        let empty = lab.appendingPathComponent("realism_beta")
        try FileManager.default.createDirectory(at: empty, withIntermediateDirectories: true)
        try Data("readme".utf8).write(to: empty.appendingPathComponent("readme.txt"))
        require(problem(empty) == .noArchives("realism_beta") && problem(empty)!.title == "The folder “realism_beta” has no .iwd files in it."
                && problem(empty)!.message == "The game only loads a mod folder that holds at least one .iwd file. Nothing was copied.", "a mod folder without archives")
        let mainFolder = lab.appendingPathComponent("main"), launcherName = lab.appendingPathComponent("hosting")
        for folder in [mainFolder, launcherName] {
            try FileManager.default.createDirectory(at: folder, withIntermediateDirectories: true)
            try FileManager.default.copyItem(at: mill, to: folder.appendingPathComponent("old_mill.iwd"))
        }
        require(problem(mainFolder) == .badFolder("main") && problem(launcherName) == .badFolder("hosting"), "main, and the launcher's own folder names, are not mods")
        let crowded = lab.appendingPathComponent("everything")
        try FileManager.default.createDirectory(at: crowded.appendingPathComponent("deep"), withIntermediateDirectories: true)
        try FileManager.default.copyItem(at: mill, to: crowded.appendingPathComponent("a.iwd"))
        for index in 0...HostingCustom.modFileLimit { FileManager.default.createFile(atPath: crowded.appendingPathComponent("deep/\(index)").path, contents: nil) }
        require(problem(crowded) == .tooMuch("everything"), "a folder chosen by mistake, holding far more than a mod, is refused")
        let northwind = lab.appendingPathComponent("northwind")
        try FileManager.default.createDirectory(at: northwind.appendingPathComponent("sounds"), withIntermediateDirectories: true)
        try zip(["maps/mp/gametypes/hold_the_line.gsc": Data("x".utf8), "maps/mp/gametypes/fireteam.gsc": Data("x".utf8), "maps/mp/gametypes/_helpers.gsc": Data("x".utf8),
                 "maps/mp/gametypes/fireteam.txt": Data("\"MPUI_FIRETEAM\"\nteam".utf8),
                 "maps/mp/mp_frostbite.d3dbsp": Data(count: 50)]).write(to: northwind.appendingPathComponent("z_northwind.iwd"))
        // A deflated entry, as most tools write archives: the game type's own name comes from it.
        let deflated = lab.appendingPathComponent("deflate")
        try FileManager.default.createDirectory(at: deflated.appendingPathComponent("maps/mp/gametypes"), withIntermediateDirectories: true)
        try Data(("\"Hold the Line\" team\n" + String(repeating: " ", count: 400)).utf8).write(to: deflated.appendingPathComponent("maps/mp/gametypes/hold_the_line.txt"))
        let zipTool = Process(); zipTool.executableURL = URL(fileURLWithPath: "/usr/bin/zip"); zipTool.currentDirectoryURL = deflated
        zipTool.arguments = ["-q", "-X", "-9", northwind.appendingPathComponent("z_northwind_names.iwd").path, "maps/mp/gametypes/hold_the_line.txt"]
        try zipTool.run(); zipTool.waitUntilExit()
        require(zipTool.terminationStatus == 0 && IWDDirectory.read(northwind.appendingPathComponent("z_northwind_names.iwd"), "maps/mp/gametypes/hold_the_line.txt")?.count == 421,
                "a deflated entry is read whole")
        try Data("^1Northwind Realism\nsecond line".utf8).write(to: northwind.appendingPathComponent("description.txt"))
        try Data("loose".utf8).write(to: northwind.appendingPathComponent("sounds/loose.txt"))
        try Data("hidden".utf8).write(to: northwind.appendingPathComponent(".DS_Store"))
        let modFile = try HostingCustom.inspect(northwind)
        require(modFile.kind == .mod && modFile.name == "northwind" && modFile.title == "Northwind Realism" && modFile.displayName == "Northwind Realism"
                && modFile.gameTypes == ["fireteam", "hold_the_line"] && modFile.maps == ["mp_frostbite"] && modFile.archives == ["z_northwind.iwd", "z_northwind_names.iwd"]
                && modFile.copied == ["description.txt", "sounds/loose.txt", "z_northwind.iwd", "z_northwind_names.iwd"] && modFile.badge == "Mod"
                && modFile.detail == "Folder northwind · game types Fireteam, Hold the Line · maps Frostbite", "a mod folder, its own names read from inside, keys left out: \(modFile)")

        // MARK: The config, the command line and the export with custom files
        let content = HostedContent(files: [packFile, millFile, modFile])
        var custom = HostedServer.new(id: "custom", name: "Northwind Customs")
        custom.mod = "northwind"; custom.gameType = "hold_the_line"; custom.maps = ["mp_toujane", "mp_saltmarsh", "mp_carentan", "mp_gone", "mp_frostbite"]
        let customConfig = HostingConfig.serverConfig(custom, content: content)
        require(customConfig.contains("set g_gametype \"hold_the_line\"\n") && customConfig.contains("set sv_maprotation \"gametype hold_the_line map mp_toujane gametype hold_the_line map mp_saltmarsh gametype hold_the_line map mp_carentan gametype hold_the_line map mp_frostbite\"\n"),
                "the mod's game type, and only maps the server has, reach the rotation: \(customConfig)")
        require(customConfig.contains("sets sv_allowDownload \"1\"\n") && customConfig.contains("set sv_wwwDownload \"0\"\n") && !customConfig.contains("sv_wwwBaseURL"),
                "custom files: players download them from the server by default")
        custom.downloadAddress = "  https://maps.example.net/cod2//  "
        let web = HostingConfig.serverConfig(custom, content: content)
        require(web.contains("set sv_wwwDownload \"1\"\n") && web.contains("set sv_wwwBaseURL \"https://maps.example.net/cod2\"\n"), "a web address is written without its slash: \(web)")
        custom.downloadAddress = "maps.example.net/cod2"
        let badWeb = HostingConfig.serverConfig(custom, content: content)
        require(badWeb.contains("set sv_wwwDownload \"0\"\n") && !badWeb.contains("sv_wwwBaseURL"), "an address that isn't http or https is never written")
        custom.downloadAddress = "https://maps.example.net/cod2"; custom.allowDownload = false
        let off = HostingConfig.serverConfig(custom, content: content)
        require(off.contains("sets sv_allowDownload \"0\"\n") && off.contains("set sv_wwwDownload \"0\"\n") && !off.contains("sv_wwwBaseURL"), "with the switch off both are off")
        custom.allowDownload = true
        for written in [customConfig, web, badWeb, off] {
            require(secondCommand(written) == nil, "no line for custom files carries a second command: \(secondCommand(written) ?? "")")
        }
        let customArguments = try HostingConfig.arguments(custom, dataPath: "/Games/CoD2", home: "/tmp/custom", content: content)
        require(Array(customArguments.suffix(5)) == ["+set", "fs_game", "northwind", "+exec", "unbound_server.cfg"] && customArguments.filter { $0.hasPrefix("+") }.count == 7,
                "the mod is on the command line before the config runs: \(customArguments)")
        let noMod = HostedContent(files: [packFile, millFile])
        let missingArguments = try HostingConfig.arguments(custom, dataPath: "/G", home: "/h", content: noMod)
        require(HostingConfig.modMissing(custom, noMod) && !HostingConfig.modMissing(custom, content) && !missingArguments.contains("fs_game"),
                "a chosen mod that is gone is missing, and never on the command line")
        require(HostingConfig.serverConfig(custom, content: noMod).contains("set g_gametype \"tdm\"\n"), "without its mod, a mod's game type falls back to Team Deathmatch")
        var zpamCustom = match; zpamCustom.mod = "northwind"
        let zpamArguments = try HostingConfig.arguments(zpamCustom, dataPath: "/G", home: "/h", content: content)
        require(!zpamArguments.contains("fs_game") && !HostingConfig.modMissing(zpamCustom, .none),
                "zPAM rules decide the mod themselves")
        let zpamCustomConfig = HostingConfig.serverConfig(zpamCustom, zpamTemplate: template, content: content)
        require(zpamCustomConfig.contains("seta sv_wwwBaseURL \"http://cod2x.me/zpam\"") && zpamCustomConfig.contains("sets sv_allowDownload \"1\""),
                "zPAM keeps its own web address; the host's files come from the server: \(zpamCustomConfig)")
        require(!HostingConfig.serverConfig(match, zpamTemplate: template).contains("sv_allowDownload"), "a zPAM server without custom files is written as before")
        let customExport = HostingConfig.export(custom, zpamTemplate: nil, zpam: nil, passwords: false, matchSettings: false, content: content)
        require(customExport["start-linux.sh"]!.contains("+set dedicated 1 +set fs_game northwind +exec unbound_server.cfg") && customExport["start-windows.bat"]!.contains("+set fs_game northwind +exec unbound_server.cfg")
                && customExport["README.txt"]!.contains("copy coastal_pack.iwd, old_mill.iwd into main/") && customExport["README.txt"]!.contains("its folder northwind beside main/"),
                "the export's start commands carry the mod and its read-me names the files: \(customExport["README.txt"]!)")
        require(HostingConfig.customMaps(custom, content).map(\.map) == ["mp_kestrel_ridge", "mp_saltmarsh", "mp_old_mill", "mp_frostbite"]
                && HostingConfig.customMaps(custom, noMod).map(\.file) == ["coastal_pack.iwd", "coastal_pack.iwd", "old_mill.iwd"], "Add Map's custom group")

        // MARK: The web address
        for (typed, address) in [("", nil), ("https://maps.example.net/cod2", "https://maps.example.net/cod2"), ("HTTP://a.example/", "HTTP://a.example"),
                                 ("http://192.168.1.20:8080/cod2/", "http://192.168.1.20:8080/cod2")] as [(String, String?)] {
            require(HostingDownloads.check(typed) == .init(address: address, problem: nil), "address \(typed)")
        }
        require(HostingDownloads.check("maps.example.net/cod2").problem == "Start the address with http:// or https://, for example https://maps.example.net/cod2"
                && HostingDownloads.check("ftp://a.example").problem != nil && HostingDownloads.check("https://").problem != nil
                && HostingDownloads.check("https://a.example/x y").problem != nil && HostingDownloads.check("https://a.example/\";quit").problem != nil, "addresses the server can't use")

        // MARK: The words on the boards
        require(HostingCustom.summary(content).hasPrefix("4 files · ") && HostingCustom.summary(.none) == "None", "the Custom files row")
        let customLine = HostingCustom.downloadsLine(custom, content)
        require(customLine.hasPrefix("Players who don’t have them download 4 files, "), "the switch's line counts the mod's archives and every map archive: \(customLine)")
        var noDownloads = custom; noDownloads.allowDownload = false
        require(HostingCustom.downloadsLine(noDownloads, content) == "Players need these files already to join.", "the switch off")
        require(HostingCustom.runningLine(custom, content)!.hasPrefix("Runs the mod Northwind Realism with 4 custom files, ") && HostingCustom.runningLine(custom, .none) == nil, "the running page's line")
        require(HostingCustom.runningLine(custom, content)!.hasSuffix(" Players who don’t have them download them from your web address.")
                && HostingCustom.addressDetail(custom, content).hasPrefix("Players download from here, as fast as this address sends."), "no waiting time with a web address")
        var fromServer = custom; fromServer.downloadAddress = ""
        require(HostingCustom.runningLine(fromServer, content)!.hasSuffix(" Players who don’t have them download them from this server, less than a minute each."), "how long players wait")
        require(HostingCustom.addressDetail(fromServer, content).hasPrefix("Without one, each player waits less than a minute: a game server sends no more than 25 KB a second."), "why a web address helps")
        require(HostingCustom.serverLine(mod: "northwind", map: "mp_saltmarsh", allowsDownload: true) == "Runs the mod northwind and the custom map Saltmarsh. The game downloads what you don’t have when you join."
                && HostingCustom.serverLine(mod: "", map: "mp_toujane") == nil && HostingCustom.serverLine(mod: "northwind", map: "mp_toujane", allowsDownload: true) == "Runs the mod northwind. The game downloads what you don’t have when you join."
                && HostingCustom.serverLine(mod: "", map: "mp_old_mill", allowsDownload: true) == "Runs the custom map Old Mill. The game downloads what you don’t have when you join.",
                "server details: a mod, or a map the catalogue doesn't know")

        // MARK: Settings › Game Data › Server downloads
        let sameNames = lab.appendingPathComponent("same-names")
        for id in ["main/map.iwd", "mods/league/map.iwd"] {
            let file = sameNames.appendingPathComponent(id)
            try FileManager.default.createDirectory(at: file.deletingLastPathComponent(), withIntermediateDirectories: true)
            try Data([1]).write(to: file)
        }
        try Data("cod2-unbound-downloads 1\n1 main/map.iwd\n1 mods/league/map.iwd\n".utf8)
            .write(to: sameNames.appendingPathComponent("server-downloads.txt"))
        let sameNamed = ServerDownloads.list(home: sameNames, dataPath: "")
        require(sameNamed.map(\.removeLabel) == ["Move main/map.iwd to the Trash", "Move mods/league/map.iwd to the Trash"],
                "Remove names identify both same-named downloads by relative path: \(sameNamed.map(\.removeLabel))")
        try ServerDownloads.remove(sameNamed[0], home: sameNames, dataPath: "") { try FileManager.default.removeItem(at: $0) }
        require(ServerDownloads.list(home: sameNames, dataPath: "").map(\.id) == ["mods/league/map.iwd"],
                "removing a download leaves the same-named download in the other folder")
        print("PASS: same-named server downloads have distinct Remove labels and remove only the chosen file")

        let gameHome = lab.appendingPathComponent("game-home"), gameData = gameHome.appendingPathComponent("steam/Call of Duty 2")
        for (path, bytes) in [("main/coastal_pack.iwd", 96), ("main/old_mill.iwd", 21), ("main/old_mill.1a2b3c4d.iwd", 22), ("main/iw_00.iwd", 9), ("main/localized_english_iw01.iwd", 9),
                              ("main/iw_CoD2x_01.iwd", 9), ("main/players/me/config_mp.cfg", 3), ("main/old_mill.iwd.tmp", 5), ("northwind/z_northwind.iwd", 31),
                              ("mods/ironlarks/ironlarks_maps.iwd", 164), ("hosting/servers/x/main/hosted.iwd", 7), ("cod2x/iw_CoD2x_01.iwd", 9), ("shaders/x.iwd", 1),
                              ("steam/Call of Duty 2/main/zzz.iwd", 1), ("loose.iwd", 1)] {
            let url = gameHome.appendingPathComponent(path)
            try FileManager.default.createDirectory(at: url.deletingLastPathComponent(), withIntermediateDirectories: true)
            try Data(count: bytes).write(to: url)
        }
        // The game's record of what it installed from downloads: a hand-installed archive (main/old_mill.iwd) is
        // not on it, northwind's file no longer has the recorded size, and the game's own files never count.
        require(ServerDownloads.list(home: gameHome, dataPath: gameData.path).isEmpty, "without the game's record nothing is listed")
        let receipt = gameHome.appendingPathComponent("server-downloads.txt")
        try Data("cod2-unbound-downloads 1\n96 MAIN/Coastal_Pack.iwd\n22 main/old_mill.1a2b3c4d.iwd\n31 northwind/z_northwind.iwd\n32 NORTHWIND/Z_NORTHWIND.iwd\n164 mods/ironlarks/ironlarks_maps.iwd\n9 main/iw_00.iwd\n1 steam/Call of Duty 2/main/zzz.iwd\n7 hosting/servers/x/main/hosted.iwd\n1 loose.iwd\n".utf8).write(to: receipt)
        let downloads = ServerDownloads.list(home: gameHome, dataPath: gameData.path)
        require(downloads.map(\.id) == ["main/coastal_pack.iwd", "main/old_mill.1a2b3c4d.iwd", "mods/ironlarks/ironlarks_maps.iwd"],
                "only what the game recorded from servers, at its recorded size: \(downloads.map(\.id))")
        require(ServerDownloads.summary(downloads).hasPrefix("3 files · ") && ServerDownloads.summary([]).hasPrefix("None yet."), "the Game Data row")
        var stale = downloads[0]; stale.url = gameHome.appendingPathComponent("main/iw_00.iwd")
        require((try? ServerDownloads.remove(stale, home: gameHome, dataPath: gameData.path)) == nil && FileManager.default.fileExists(atPath: stale.url.path),
                "Remove refuses a file that isn't a server download")
        var trashed: [URL] = []
        try ServerDownloads.remove(downloads[1], home: gameHome, dataPath: gameData.path) { trashed.append($0); try FileManager.default.removeItem(at: $0) }
        require(trashed == [downloads[1].url] && ServerDownloads.list(home: gameHome, dataPath: gameData.path).count == 2, "Remove takes one download away, through the Trash move")
        var hand = downloads[0]; hand.name = "old_mill.iwd"; hand.bytes = 21; hand.url = gameHome.appendingPathComponent("main/old_mill.iwd")
        require((try? ServerDownloads.remove(hand, home: gameHome, dataPath: gameData.path) { _ in }) == nil, "Remove refuses an archive the game didn't record")
        let validRecord = try Data(contentsOf: receipt)
        for (record, what) in [("cod2-unbound-downloads 2\n96 main/coastal_pack.iwd\n", "another version"), ("96 main/coastal_pack.iwd\n", "no first line"),
                               ("cod2-unbound-downloads 1\r\n96 main/coastal_pack.iwd\r\n", "Windows line ends")] {
            try Data(record.utf8).write(to: receipt)
            require(ServerDownloads.list(home: gameHome, dataPath: gameData.path).isEmpty, "a record with \(what) lists nothing")
        }
        try FileManager.default.removeItem(at: receipt)
        try validRecord.write(to: lab.appendingPathComponent("elsewhere-record.txt"))
        try FileManager.default.createSymbolicLink(at: receipt, withDestinationURL: lab.appendingPathComponent("elsewhere-record.txt"))
        require(ServerDownloads.list(home: gameHome, dataPath: gameData.path).isEmpty, "a record that is a link to another file is not read")
        try FileManager.default.removeItem(at: receipt)
        try validRecord.write(to: receipt)

        // MARK: The model: saved servers, and the files it writes
        let scratch = URL(fileURLWithPath: CommandLine.arguments[1])
        try await MainActor.run {
            let model = HostingModel(folder: scratch.appendingPathComponent("hosting"), gameBundle: scratch.appendingPathComponent("Game.app"))
            model.newServer(engine: .cod2x)
            require(model.showingDraft && model.servers.isEmpty, "a new server is a draft until it is kept")
            model.draft?.name = "  "; model.draft?.adminPassword = ""
            let saved = model.saveDraft()
            require(saved?.name == "My Server" && saved?.adminPassword.count == 16 && model.selection == saved?.id, "an empty name and admin password get defaults")
            var edited = saved!
            edited.name = "Edited"; model.update(edited)
            let list = scratch.appendingPathComponent("hosting/servers.json")
            let mode = (try FileManager.default.attributesOfItem(atPath: list.path)[.posixPermissions] as? NSNumber)?.intValue
            require(mode == 0o600, "the saved list, which holds passwords, is readable by its owner only")
            let again = HostingModel(folder: scratch.appendingPathComponent("hosting"), gameBundle: scratch.appendingPathComponent("Game.app"))
            require(again.servers.map(\.name) == ["Edited"], "servers are read back")
            model.newServer(engine: .original)
            require(model.draft?.port == 28961, "a second server gets the next port")
            model.cancelDraft()
            model.start(edited)
            if case .failed(let message) = model.phase(edited.id) { require(message.contains("doesn’t include"), "a missing server program is said plainly: \(message)") }
            else { require(false, "starting without the server program fails") }
            require(!FileManager.default.fileExists(atPath: model.home(edited.id).path), "a start that fails early writes nothing")
            model.delete(edited)
            require(model.servers.isEmpty, "deleted")
        }
        try await publicList(scratch)
        // MARK: The model: adding, replacing and removing a server's files, and adopting what a host put there
        let hostingFolder = scratch.appendingPathComponent("hosting-custom")
        let customModel = await MainActor.run { HostingModel(folder: hostingFolder, gameBundle: scratch.appendingPathComponent("Game.app")) }
        let hosted = await MainActor.run { () -> HostedServer in
            customModel.newServer(engine: .cod2x)
            return customModel.saveDraft()!
        }
        await customModel.addFiles([pack, mill, northwind], to: hosted)
        try await MainActor.run {
            let home = customModel.home(hosted.id)
            require(customModel.filesProblem == nil && customModel.content(hosted.id).files.map(\.name).sorted() == ["coastal_pack.iwd", "northwind", "old_mill.iwd"],
                    "three items added: \(customModel.content(hosted.id).files.map(\.name)) \(String(describing: customModel.filesProblem))")
            require(FileManager.default.fileExists(atPath: home.appendingPathComponent("main/coastal_pack.iwd").path)
                    && FileManager.default.fileExists(atPath: home.appendingPathComponent("northwind/z_northwind.iwd").path)
                    && FileManager.default.fileExists(atPath: home.appendingPathComponent("northwind/sounds/loose.txt").path)
                    && !FileManager.default.fileExists(atPath: home.appendingPathComponent("northwind/.DS_Store").path), "copied into the server's own folder")
            require(customModel.servers[0].mod == "northwind", "the first mod added is the one the server starts with")
            require(HostingCustom.readRecord(home: home).files.count == 3, "the record lists what was added")
            let left = try FileManager.default.contentsOfDirectory(atPath: home.path)
            require(left.allSatisfy { !$0.hasPrefix(".incoming") }, "no copy is left half way")
        }
        // A name the server has asks first.
        let newer = lab.appendingPathComponent("again/old_mill.iwd")
        try FileManager.default.createDirectory(at: newer.deletingLastPathComponent(), withIntermediateDirectories: true)
        try zip(["maps/mp/mp_old_mill.d3dbsp": Data(count: 900), "maps/mp/mp_old_mill_night.d3dbsp": Data(count: 1)]).write(to: newer)
        await customModel.addFiles([newer], to: hosted)
        let replacement = await MainActor.run { customModel.replacing }
        require(replacement?.file.name == "old_mill.iwd" && replacement!.message.hasPrefix("This server already has a file with that name. The one you chose is "),
                "the Replace alert: \(String(describing: replacement?.message))")
        await customModel.replace(replacement!)
        await MainActor.run {
            require(customModel.content(hosted.id).files.first { $0.name == "old_mill.iwd" }?.maps == ["mp_old_mill", "mp_old_mill_night"], "Replace puts the chosen file in place")
            customModel.update({ var s = customModel.servers[0]; s.maps = ["mp_toujane", "mp_old_mill", "mp_saltmarsh"]; s.gameType = "fireteam"; return s }())
        }
        // Not enough room: nothing is copied.
        await MainActor.run { customModel.freeSpace = { _ in 10 } }
        let roomy = lab.appendingPathComponent("again/quarry.iwd")
        try FileManager.default.copyItem(at: mill, to: roomy)
        await customModel.addFiles([roomy], to: hosted)
        try await MainActor.run {
            guard case .room(let name, _, let free) = customModel.filesProblem else { require(false, "not enough room is said: \(String(describing: customModel.filesProblem))"); return }
            require(name == "quarry.iwd" && free == 10 && !FileManager.default.fileExists(atPath: customModel.home(hosted.id).appendingPathComponent("main/quarry.iwd").path), "nothing copied without room")
            customModel.freeSpace = { _ in nil }
            // A file the host put in by hand, a server log inside the mod, and zPAM's leftovers from 0.5.1.
            let home = customModel.home(hosted.id)
            try FileManager.default.copyItem(at: stock, to: home.appendingPathComponent("main/zpam412.iwd"))
            try FileManager.default.copyItem(at: pack, to: home.appendingPathComponent("main/by_hand.iwd"))
            try Data("log".utf8).write(to: home.appendingPathComponent("northwind/games_mp.log"))
        }
        // Removing a mod takes only what was copied, unchooses it, and its game type goes with it.
        await customModel.removeFile(customModel.content(hosted.id).mod("northwind")!, from: customModel.servers[0])
        await MainActor.run {
            let home = customModel.home(hosted.id)
            require(customModel.servers[0].mod == "" && customModel.servers[0].gameType == "tdm", "a removed mod is no longer chosen")
            require(!FileManager.default.fileExists(atPath: home.appendingPathComponent("northwind/z_northwind.iwd").path)
                    && FileManager.default.fileExists(atPath: home.appendingPathComponent("northwind/games_mp.log").path), "only the copied files go")
            require(customModel.content(hosted.id).files.contains { $0.name == "by_hand.iwd" } && !customModel.content(hosted.id).files.contains { $0.name == "zpam412.iwd" },
                    "a hand-placed archive is adopted, zPAM's is not")
        }
        await customModel.removeFile(customModel.content(hosted.id).files.first { $0.name == "old_mill.iwd" }!, from: customModel.servers[0])
        let reread = try await MainActor.run {
            let home = customModel.home(hosted.id)
            require(customModel.servers[0].maps == ["mp_toujane", "mp_saltmarsh"], "a removed archive's maps leave the rotation: \(customModel.servers[0].maps)")
            // A list read again adopts files put there by hand since.
            try FileManager.default.copyItem(at: mill, to: home.appendingPathComponent("main/later.iwd"))
            let reread = HostingModel(folder: hostingFolder, gameBundle: scratch.appendingPathComponent("Game.app"))
            require(reread.content(hosted.id).files.map(\.name).sorted() == ["by_hand.iwd", "coastal_pack.iwd"], "what the record lists is there at once")
            return reread
        }
        await reread.refreshContent(hosted.id)
        await MainActor.run {
            require(reread.content(hosted.id).files.map(\.name).sorted() == ["by_hand.iwd", "coastal_pack.iwd", "later.iwd"], "adopted on load: \(reread.content(hosted.id).files.map(\.name))")
            // A missing mod stops the start with the board's reason, before anything is written.
            var missing = reread.servers[0]; missing.mod = "northwind"; reread.update(missing)
            reread.dataPath = { "/nonexistent" }
            require(HostingConfig.modMissing(reread.servers[0], reread.content(hosted.id)), "the mod is missing")
            customModel.delete(customModel.servers[0])
        }

        require(HostingNetwork.portFree(1) == false && HostingNetwork.exchange(port: 9, command: "getstatus", timeout: 1) == nil, "ports below 1025 are refused; no answer is nil")
        var regressions: [String] = []
        func check(_ condition: Bool, _ message: String) { if !condition { regressions.append(message) } }
        do {
            // A server's folder whose main, or mod folder, is a link to another place: nothing is changed there.
            let manager = FileManager.default
            let root = scratch.appendingPathComponent("file-guards"), outside = scratch.appendingPathComponent("outside")
            func exists(_ url: URL) -> Bool { manager.fileExists(atPath: url.path) }
            func incoming() -> [String] { ((try? manager.contentsOfDirectory(atPath: root.path)) ?? []).filter { $0.hasPrefix(".incoming-") } }
            try manager.createDirectory(at: outside, withIntermediateDirectories: true)
            try manager.createDirectory(at: root, withIntermediateDirectories: true)
            try manager.copyItem(at: mill, to: outside.appendingPathComponent("old_mill.iwd"))
            try manager.createSymbolicLink(at: root.appendingPathComponent("main"), withDestinationURL: outside)
            check(HostingCustom.reconcile(home: root, zpam: []).record.files.isEmpty, "a linked main folder is not adopted")
            try HostingCustom.writeRecord(HostingCustom.Record(files: [millFile]), home: root)
            check((try? HostingFilesCopy.remove(millFile, home: root)) == nil && exists(outside.appendingPathComponent("old_mill.iwd")),
                  "removing through a linked main is refused and the file there stays")
            check((try? HostingFilesCopy.place(packFile, from: pack, home: root, replacing: nil)) == nil && !exists(outside.appendingPathComponent("coastal_pack.iwd")),
                  "adding through a linked main is refused")
            try manager.removeItem(at: root.appendingPathComponent("main"))
            try manager.copyItem(at: northwind, to: outside.appendingPathComponent("northwind"))
            try manager.createSymbolicLink(at: root.appendingPathComponent("northwind"), withDestinationURL: outside.appendingPathComponent("northwind"))
            try HostingCustom.writeRecord(HostingCustom.Record(files: [modFile]), home: root)
            check((try? HostingFilesCopy.remove(modFile, home: root)) == nil && exists(outside.appendingPathComponent("northwind/z_northwind.iwd")),
                  "removing a mod whose folder is a link is refused")
            check((try? HostingFilesCopy.place(modFile, from: northwind, home: root, replacing: modFile)) == nil
                  && (try? manager.contentsOfDirectory(atPath: outside.appendingPathComponent("northwind").path))?.sorted() == [".DS_Store", "description.txt", "sounds", "z_northwind.iwd", "z_northwind_names.iwd"],
                  "replacing a mod whose folder is a link is refused")
            check(HostingCustom.reconcile(home: root, zpam: []).record.files.isEmpty, "a linked mod folder is not adopted")
            try manager.removeItem(at: root.appendingPathComponent("northwind"))
            // A record naming files outside the mod's folder is not trusted.
            try Data(#"{"version":1,"files":[{"kind":"mod","name":"northwind","copied":["../outside/old_mill.iwd"],"maps":[],"gameTypes":[],"title":"","names":{},"archives":["z.iwd"],"bytes":1,"archiveBytes":1}]}"#.utf8)
                .write(to: root.appendingPathComponent(HostingCustom.recordName))
            check(HostingCustom.readRecord(home: root).files.isEmpty, "a record entry that leaves the mod's folder is dropped")
            var crafted = modFile; crafted.copied = ["../outside/old_mill.iwd"]
            _ = try? HostingFilesCopy.remove(crafted, home: root)
            check(exists(outside.appendingPathComponent("old_mill.iwd")), "removal never follows a crafted record outside the folder")
            var invalid = HostingCustom.Record(); invalid.version = 100; invalid.files = [millFile]
            try HostingCustom.writeRecord(invalid, home: root)
            check(HostingCustom.readRecord(home: root).files.isEmpty, "an unsupported ownership record is ignored")
            try HostingCustom.writeRecord(HostingCustom.Record(), home: root)
            // A file of the same name the launcher didn't put there is not replaced, even when asked to.
            try manager.createDirectory(at: root.appendingPathComponent("main"), withIntermediateDirectories: true)
            try Data("mine".utf8).write(to: root.appendingPathComponent("main/coastal_pack.iwd"))
            check((try? HostingFilesCopy.place(packFile, from: pack, home: root, replacing: nil)) == nil
                  && (try? HostingFilesCopy.place(packFile, from: pack, home: root, replacing: packFile)) == nil
                  && (try? Data(contentsOf: root.appendingPathComponent("main/coastal_pack.iwd"))) == Data("mine".utf8), "a file the launcher didn't copy is never replaced")
            try manager.removeItem(at: root.appendingPathComponent("main/coastal_pack.iwd"))
            try HostingFilesCopy.place(packFile, from: pack, home: root, replacing: nil)
            check(HostingCustom.readRecord(home: root).files.map(\.id) == [packFile.id] && incoming().isEmpty, "an added file is in the record, with no copy left aside")
            // A failed replacement keeps the old copy and the record as they were.
            let before = try Data(contentsOf: root.appendingPathComponent("main/coastal_pack.iwd"))
            let newer = lab.appendingPathComponent("newer/coastal_pack.iwd")
            try manager.createDirectory(at: newer.deletingLastPathComponent(), withIntermediateDirectories: true)
            try zip(["maps/mp/mp_saltmarsh.d3dbsp": Data(count: 301)]).write(to: newer)
            let newerFile = try HostingCustom.inspect(newer)
            struct Refused: Error {}
            check((try? HostingFilesCopy.place(newerFile, from: newer, home: root, replacing: packFile, saveRecord: { _, _ in throw Refused() })) == nil
                  && (try? Data(contentsOf: root.appendingPathComponent("main/coastal_pack.iwd"))) == before
                  && HostingCustom.readRecord(home: root).files == [packFile] && incoming().isEmpty, "a replacement that fails puts the old copy back")
            try HostingFilesCopy.place(newerFile, from: newer, home: root, replacing: packFile)
            check((try? Data(contentsOf: root.appendingPathComponent("main/coastal_pack.iwd"))) == (try? Data(contentsOf: newer))
                  && HostingCustom.readRecord(home: root).files.map(\.bytes) == [newerFile.bytes] && incoming().isEmpty, "a replacement that succeeds")
            // A mod: its own files only, and its folder once it is empty.
            try HostingFilesCopy.place(modFile, from: northwind, home: root, replacing: nil)
            try Data("server log".utf8).write(to: root.appendingPathComponent("northwind/games_mp.log"))
            try HostingFilesCopy.remove(modFile, home: root)
            check((try? manager.contentsOfDirectory(atPath: root.appendingPathComponent("northwind").path)) == ["games_mp.log"],
                  "removing a mod takes only what was copied, and leaves its folder while something else is in it")
            try manager.removeItem(at: root.appendingPathComponent("northwind/games_mp.log"))
            try HostingFilesCopy.place(modFile, from: northwind, home: root, replacing: nil)
            try HostingFilesCopy.remove(modFile, home: root)
            check(!exists(root.appendingPathComponent("northwind")), "an emptied mod folder goes")
        }
        do {
            // A folder swapped for a link between the launcher's check and the step it guards (the test build's
            // hook, no race): the step still acts on the folder it checked and holds open, nothing outside the
            // server's folder changes, and the edit is refused with the words for a linked folder.
            let manager = FileManager.default
            let root = scratch.appendingPathComponent("swap-guards")
            func exists(_ url: URL) -> Bool { manager.fileExists(atPath: url.path) }
            func incoming() -> [String] { ((try? manager.contentsOfDirectory(atPath: root.path)) ?? []).filter { $0.hasPrefix(".incoming-") } }
            func message(_ error: Error?) -> String { (error as? LauncherError)?.message ?? String(describing: error) }
            func snapshot(_ url: URL) -> [String: Data] {
                Dictionary(uniqueKeysWithValues: ((try? manager.subpathsOfDirectory(atPath: url.path)) ?? []).map {
                    ($0, (try? Data(contentsOf: url.appendingPathComponent($0))) ?? Data("folder".utf8))
                })
            }
            func outside(_ name: String) throws -> URL {
                let url = scratch.appendingPathComponent("swap-outside/\(name)")
                try manager.createDirectory(at: url, withIntermediateDirectories: true)
                return url
            }
            /// Runs `edit`, swapping the folder `name` in the server's folder for a link to `target` at the first
            /// `step`; the real folder waits beside it as `<name>-held` and is put back afterwards.
            func swapping(_ step: String, _ name: String, to target: URL, _ edit: () throws -> Void) -> Error? {
                let folder = root.appendingPathComponent(name), held = root.appendingPathComponent("\(name)-held")
                var swapped = false
                HostingFileSteps.between = { current in
                    guard current == step, !swapped else { return }
                    swapped = Darwin.rename(folder.path, held.path) == 0 && Darwin.symlink(target.path, folder.path) == 0
                }
                defer {
                    HostingFileSteps.between = nil
                    if swapped { _ = unlink(folder.path); _ = Darwin.rename(held.path, folder.path) }
                }
                var failure: Error?
                do { try edit() } catch { failure = error }
                check(swapped, "\(step) on \(name): the swap happened")
                return failure
            }
            /// Each case starts from a server folder holding only `files`, so none depends on another's outcome.
            func reset(_ files: [(HostedFile, URL)]) throws {
                for name in ["main", "northwind", "main-held", "northwind-held"] { try? manager.removeItem(at: root.appendingPathComponent(name)) }
                try manager.createDirectory(at: root.appendingPathComponent("main"), withIntermediateDirectories: true)
                try HostingCustom.writeRecord(HostingCustom.Record(), home: root)
                for (file, source) in files { try HostingFilesCopy.place(file, from: source, home: root, replacing: nil) }
            }
            try reset([])
            let mainLinked = OwnFiles.linked("main").message, modLinked = OwnFiles.linked("northwind").message

            // Add a map.
            let addOutside = try outside("add"), addBefore = snapshot(addOutside)
            let added = swapping("publish", "main", to: addOutside) { try HostingFilesCopy.place(packFile, from: pack, home: root, replacing: nil) }
            check(snapshot(addOutside) == addBefore, "add a map: nothing lands in the folder the link points to: \(snapshot(addOutside).keys.sorted())")
            check(message(added) == mainLinked, "add a map: refused as a linked folder: \(message(added))")
            check(!exists(root.appendingPathComponent("main/coastal_pack.iwd")) && HostingCustom.readRecord(home: root).files.isEmpty && incoming().isEmpty,
                  "add a map: nothing is added and no copy is left aside")

            // Replace a map.
            try reset([(packFile, pack)])
            let packed = try Data(contentsOf: root.appendingPathComponent("main/coastal_pack.iwd"))
            let swapNewer = lab.appendingPathComponent("swap-newer/coastal_pack.iwd")
            try manager.createDirectory(at: swapNewer.deletingLastPathComponent(), withIntermediateDirectories: true)
            try zip(["maps/mp/mp_saltmarsh.d3dbsp": Data(count: 302)]).write(to: swapNewer)
            let swapNewerFile = try HostingCustom.inspect(swapNewer)
            let replaceOutside = try outside("replace"), replaceBefore = snapshot(replaceOutside)
            let replaced = swapping("publish", "main", to: replaceOutside) { try HostingFilesCopy.place(swapNewerFile, from: swapNewer, home: root, replacing: packFile) }
            check(snapshot(replaceOutside) == replaceBefore, "replace a map: nothing lands in the folder the link points to: \(snapshot(replaceOutside).keys.sorted())")
            check(message(replaced) == mainLinked, "replace a map: refused as a linked folder: \(message(replaced))")
            check((try? Data(contentsOf: root.appendingPathComponent("main/coastal_pack.iwd"))) == packed && HostingCustom.readRecord(home: root).files == [packFile]
                  && incoming().isEmpty, "replace a map: the old copy and the record stay as they were")

            // Remove a map: the folder the link points to has a file of the same name.
            try reset([(packFile, pack)])
            let removeOutside = try outside("remove")
            try Data("someone else's".utf8).write(to: removeOutside.appendingPathComponent("coastal_pack.iwd"))
            let removeBefore = snapshot(removeOutside)
            let removed = swapping("remove", "main", to: removeOutside) { try HostingFilesCopy.remove(packFile, home: root) }
            check(snapshot(removeOutside) == removeBefore, "remove a map: nothing disappears from the folder the link points to: \(snapshot(removeOutside).keys.sorted())")
            check(message(removed) == mainLinked, "remove a map: refused as a linked folder: \(message(removed))")
            check((try? Data(contentsOf: root.appendingPathComponent("main/coastal_pack.iwd"))) == packed && HostingCustom.readRecord(home: root).files == [packFile]
                  && incoming().isEmpty, "remove a map: the server's copy and the record stay as they were")

            // Add a mod folder.
            try reset([(packFile, pack)])
            let modOutside = try outside("mod-add"), modBefore = snapshot(modOutside)
            let modAdded = swapping("publish", "northwind", to: modOutside) { try HostingFilesCopy.place(modFile, from: northwind, home: root, replacing: nil) }
            check(snapshot(modOutside) == modBefore, "add a mod folder: nothing lands in the folder the link points to: \(snapshot(modOutside).keys.sorted())")
            check(message(modAdded) == modLinked, "add a mod folder: refused as a linked folder: \(message(modAdded))")
            check(HostingCustom.readRecord(home: root).files == [packFile] && !exists(root.appendingPathComponent("northwind/z_northwind.iwd")) && incoming().isEmpty,
                  "add a mod folder: nothing is added and no copy is left aside")

            // Remove a mod: the folder the link points to holds the same names.
            try reset([(packFile, pack), (modFile, northwind)])
            let modRemoveOutside = scratch.appendingPathComponent("swap-outside/mod-remove")
            try manager.copyItem(at: northwind, to: modRemoveOutside)
            let modRemoveBefore = snapshot(modRemoveOutside)
            let modRemoved = swapping("remove", "northwind", to: modRemoveOutside) { try HostingFilesCopy.remove(modFile, home: root) }
            check(snapshot(modRemoveOutside) == modRemoveBefore, "remove a mod: nothing disappears from the folder the link points to: \(snapshot(modRemoveOutside).keys.sorted())")
            check(message(modRemoved) == modLinked, "remove a mod: refused as a linked folder: \(message(modRemoved))")
            check(exists(root.appendingPathComponent("northwind/z_northwind.iwd")) && exists(root.appendingPathComponent("northwind/sounds/loose.txt"))
                  && HostingCustom.readRecord(home: root).files.map(\.id).sorted() == [modFile.id, packFile.id].sorted() && incoming().isEmpty,
                  "remove a mod: its files and the record stay as they were")

            // A link inside a chosen mod folder: one there when the folder is read is skipped and never copied; a
            // file or folder that becomes a link after the folder was read is refused, and nothing is added.
            let linky = lab.appendingPathComponent("swap-source/northwind")
            try manager.createDirectory(at: linky.deletingLastPathComponent(), withIntermediateDirectories: true)
            try manager.copyItem(at: northwind, to: linky)
            let secret = try outside("secret").appendingPathComponent("secret.txt")
            try Data("someone else's".utf8).write(to: secret)
            try manager.createSymbolicLink(at: linky.appendingPathComponent("secret.txt"), withDestinationURL: secret)
            let linkyFile = try HostingCustom.inspect(linky)
            check(!linkyFile.copied.contains("secret.txt"), "a link inside a chosen mod folder is skipped: \(linkyFile.copied)")
            try reset([])
            try HostingFilesCopy.place(linkyFile, from: linky, home: root, replacing: nil)
            check(!OwnFiles.exists(root.appendingPathComponent("northwind/secret.txt")) && exists(root.appendingPathComponent("northwind/z_northwind.iwd")),
                  "the skipped link is not copied")
            try reset([])
            try manager.removeItem(at: linky.appendingPathComponent("sounds"))
            try manager.createSymbolicLink(at: linky.appendingPathComponent("sounds"), withDestinationURL: secret.deletingLastPathComponent())
            var linkedSounds: Error?
            do { try HostingFilesCopy.place(linkyFile, from: linky, home: root, replacing: nil) } catch { linkedSounds = error }
            check(message(linkedSounds) == OwnFiles.changed.message && !OwnFiles.exists(root.appendingPathComponent("northwind/z_northwind.iwd"))
                  && HostingCustom.readRecord(home: root).files.isEmpty && incoming().isEmpty, "a folder inside the chosen mod that became a link is refused: \(message(linkedSounds))")

            // The server start's settings file.
            try reset([])
            let startOutside = try outside("start"), startBefore = snapshot(startOutside)
            let started = swapping("settings", "main", to: startOutside) {
                try HostingFilesCopy.prepareStart(home: root, keepUpdate: false, tracked: [], zpam: [], zpamSource: nil) { _ in "set sv_hostname \"Swap\"\n" }
            }
            check(snapshot(startOutside) == startBefore, "the start's settings file: nothing lands in the folder the link points to: \(snapshot(startOutside).keys.sorted())")
            check(message(started) == mainLinked, "the start's settings file: refused as a linked folder: \(message(started))")

            // The start's removal of zPAM archives from main: the folder the link points to has one of the same name.
            try reset([])
            try Data("zpam".utf8).write(to: root.appendingPathComponent("main/zpam412.iwd"))
            let zpamOutside = try outside("zpam")
            try Data("someone else's".utf8).write(to: zpamOutside.appendingPathComponent("zpam412.iwd"))
            let zpamBefore = snapshot(zpamOutside)
            let cleaned = swapping("zpam", "main", to: zpamOutside) {
                try HostingFilesCopy.prepareStart(home: root, keepUpdate: false, tracked: [], zpam: [], zpamSource: nil) { _ in "set sv_hostname \"Swap\"\n" }
            }
            check(snapshot(zpamOutside) == zpamBefore, "the start's zPAM clean-up: nothing disappears from the folder the link points to: \(snapshot(zpamOutside).keys.sorted())")
            check(message(cleaned) == mainLinked, "the start's zPAM clean-up: refused as a linked folder: \(message(cleaned))")

            // Without a swap the start writes its settings file, readable by its owner only, and clears zPAM's archives.
            try reset([])
            try Data("zpam".utf8).write(to: root.appendingPathComponent("main/zpam412.iwd"))
            try HostingFilesCopy.prepareStart(home: root, keepUpdate: false, tracked: [], zpam: [], zpamSource: nil) { _ in "set sv_hostname \"Swap\"\n" }
            let written = root.appendingPathComponent("main/\(HostingConfig.configName)")
            check((try? String(contentsOf: written, encoding: .utf8)) == "set sv_hostname \"Swap\"\n"
                  && (try? manager.attributesOfItem(atPath: written.path)[.posixPermissions] as? NSNumber)?.intValue == 0o600
                  && exists(root.appendingPathComponent("logs")) && exists(root.appendingPathComponent("user")) && !exists(root.appendingPathComponent("main/zpam412.iwd")),
                  "a start writes its settings file and folders, and removes zPAM's archives from main")
            let pointed = try outside("pointed").appendingPathComponent("elsewhere.cfg")
            try Data("someone else's".utf8).write(to: pointed)
            try manager.removeItem(at: written)
            try manager.createSymbolicLink(at: written, withDestinationURL: pointed)
            try HostingFilesCopy.prepareStart(home: root, keepUpdate: false, tracked: [], zpam: [], zpamSource: nil) { _ in "set sv_hostname \"Again\"\n" }
            check((try? Data(contentsOf: pointed)) == Data("someone else's".utf8) && OwnFiles.isFile(written)
                  && (try? String(contentsOf: written, encoding: .utf8)) == "set sv_hostname \"Again\"\n", "a link in the settings file's place is replaced itself, never followed")
        }
        check(!HostingCustom.validArchiveName(String(repeating: "a", count: 46) + ".iwd") && !HostingCustom.validArchiveName("CON.iwd")
              && !HostingCustom.validModFolder("LPT1"), "an archive name must fit with main/ and its checksum, and be portable")
        check(HostingCustom.serverLine(mod: "", map: "mp_old_mill") == "Runs the custom map Old Mill.",
              "the details do not promise a download when its policy is unknown")
        do {
            let name = "mp/example.arena"
            var archive = zip([name: Data("{ map mp_example longname \"Example Yard\" }".utf8)])
            let central = archive.range(of: Data([0x50, 0x4b, 0x01, 0x02]))!.lowerBound
            archive.replaceSubrange((central + 24)..<(central + 28), with: [1, 0, 0, 0])
            let mismatch = lab.appendingPathComponent("metadata-size.iwd")
            try archive.write(to: mismatch)
            check(IWDDirectory.read(mismatch, name) == nil, "metadata whose expanded size does not match the ZIP directory is ignored")
        }
        // MARK: Kick, through the model and a stand-in server that cuts its answers and drops hasty commands like the engine
        do {
            let manager = FileManager.default, place = scratch.appendingPathComponent("kick")
            let programs = place.appendingPathComponent("Game.app/Contents/MacOS"), data = place.appendingPathComponent("data"), said = place.appendingPathComponent("said.txt")
            try manager.createDirectory(at: programs, withIntermediateDirectories: true)
            try manager.createDirectory(at: data.appendingPathComponent("main"), withIntermediateDirectories: true)
            try Data().write(to: data.appendingPathComponent("main/iw_00.iwd"))
            let program = programs.appendingPathComponent("cod2_macos_ded_stock")
            try Data("""
            #!/usr/bin/python3
            import os, socket, sys, time
            port, parent, last = int(sys.argv[sys.argv.index("net_port") + 1]), os.getppid(), 0
            group = None
            names = {n: b"Player number %d of twenty" % n for n in range(20)}
            names[7], names[9] = b" all", b"Andr\\xe9"
            mark, server = b"\\xff" * 4, socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
            server.bind(("127.0.0.1", port)); server.settimeout(0.5)
            while os.getppid() == parent:
                try: packet, peer = server.recvfrom(2048)
                except socket.timeout: continue
                command = packet[4:]
                if command == b"getstatus":
                    server.sendto(mark + b"statusResponse\\n\\\\mapname\\\\mp_toujane\\n" + b"".join(b'0 40 "%s"\\n' % name for name in names.values()), peer); continue
                if not command.startswith(b"rcon started "): continue
                now, hasty = time.monotonic(), time.monotonic() - last < 0.5
                with open("\(said.path)", "ab") as log: log.write((b"HASTY " if hasty else b"") + command.split(b" ", 2)[2] + b"\\n")
                if hasty: continue
                last, text = now, b""
                if command.endswith(b" status"):
                    text = b"map: mp_toujane\\nnum score ping guid   name            lastmsg address               qport rate\\n"
                    text += b"--- ----- ---- ------ --------------- ------- --------------------- ----- -----\\n"
                    for number, name in names.items():
                        text += b"%3d %5d %4d %6d %s^7%s%7d %-22s%5d %5d\\n" % (number, 0, 40, 0, name, b" " * (16 - len(name)), 50, b"127.0.0.1:28970", 1, 25000)
                    text += b"\\n"
                elif b" inviteOpen " in command:
                    requested = command.split()[-1]
                    if not group or group == requested:
                        group, text = requested, b"Invitation open\\n"
                elif b" inviteClose " in command and command.split()[-1] == group:
                    group, text = None, b"Invitation closed\\n"
                elif b" tempBanClient " in command: names.pop(int(command.split()[-1]))
                for start in range(0, max(1, len(text)), 1294): server.sendto(mark + b"print\\n" + text[start:start + 1294], peer)

            """.utf8).write(to: program)
            try manager.setAttributes([.posixPermissions: 0o755], ofItemAtPath: program.path)
            let model = HostingModel(folder: place.appendingPathComponent("hosting"), gameBundle: place.appendingPathComponent("Game.app"), bindAddress: "127.0.0.1")
            model.dataPath = { data.path }
            var notices: [String] = []
            model.notify = { notices.append($0) }
            var server = HostedServer.new(name: "Kick", engine: .original)
            server.adminPassword = "started"
            server.port = (40100...40200).first { HostingNetwork.portFree($0) }!
            model.draft = server
            let saved = model.saveDraft()!
            // Stopped while its archives are still being read: no server comes after all.
            model.start(saved)
            require(model.isRunning(saved.id), "a start counts at once")
            model.stop(saved)
            await model.refreshContent(saved.id)
            require(model.phase(saved.id) == .stopped, "a start stopped before the server began doesn't go on")
            model.start(saved)
            func wait(_ what: String, _ done: () -> Bool) async throws {
                for _ in 0..<120 { if done() { return }; try await Task.sleep(for: .milliseconds(100)) }
                require(false, "waited for \(what): \(notices) \((try? String(contentsOf: said, encoding: .isoLatin1)) ?? "")")
            }
            try await wait("the stand-in server") { model.statuses[saved.id]?.players.count == 20 }
            let all = model.statuses[saved.id]!.players[7], accent = model.statuses[saved.id]!.players[9]
            require(all.name == " all" && accent.name == "Andr\u{e9}" && accent.shown == "Andr\u{e9}", "names arrive as the game holds them: \(all.name) \(accent.name)")
            model.kick(all, from: saved); model.kick(all, from: saved); model.kick(accent, from: saved)
            try await wait("both to go") { model.statuses[saved.id]?.players.count == 18 }
            model.kick(all, from: saved)
            try await wait("the notice") { !notices.isEmpty }
            let commands = (try? String(contentsOf: said, encoding: .isoLatin1)) ?? ""
            require(commands == "status\ntempBanClient 7\nstatus\ntempBanClient 9\nstatus\n" || commands == "status\ntempBanClient 7\nstatus\ntempBanClient 9\n",
                    "the players go by number, once each, and the pace is kept: \(commands)")
            require(notices == [HostedKick.notice(.gone)!], "the one who left is told of: \(notices)")
            require(HostedStatus.Player(id: 0, name: "Andr\u{c3}\u{a9}^1!", score: 0, ping: 0).shown == "Andr\u{e9}!", "a UTF-8 name is shown as it was meant")
            // An edit waits for the next start: the running server keeps its port and its password.
            var edited = saved
            edited.adminPassword = "changed"; edited.port = saved.port + 1
            model.update(edited)
            require(model.servers == [edited] && model.asStarted(edited) == saved, "the running server is still the one that was started")
            require(model.localAddress(edited).hasSuffix(":\(saved.port)"), "its address is the one it runs on: \(model.localAddress(edited))")
            model.kick(model.statuses[saved.id]!.players[0], from: edited)
            try await wait("a kick after the edit") { model.statuses[saved.id]?.players.count == 17 }
            model.changeInvitation(edited)
            model.changeInvitation(edited)
            try await wait("the server to confirm the invitation") { model.invitations[saved.id] != nil }
            let previous = model.invitations[saved.id]
            model.changeInvitation(edited)
            try await wait("the invitation to end") { model.invitations[saved.id] == nil }
            require(model.isRunning(saved.id), "closing the invitation stopped the host")
            model.changeInvitation(edited)
            try await wait("a different invitation") { model.invitations[saved.id] != nil && model.invitations[saved.id] != previous }
            model.stopAllAndWait()
            try await wait("the server to end") { !model.isRunning(saved.id) }
            require(model.invitations[saved.id] == nil, "invitation survived the server process")
            require(model.asStarted(edited) == edited, "the next start takes the edit")
        }

        require(regressions.isEmpty, regressions.joined(separator: "\n"))
        print("PASS: hosted servers: server.cfg writing and its escaping, zPAM template merge, launch arguments, release listing checks, status parsing, export, saved list, custom maps and mods (archives read, refusals, record, adoption, downloads, web address, words), server downloads list")

        // MARK: A real server, when one is given: COD2_HOSTING_LIVE="<game app>|<game data>"
        guard let live = ProcessInfo.processInfo.environment["COD2_HOSTING_LIVE"]?.split(separator: "|").map(String.init), live.count == 2 else { return }
        for engine in GameEngine.allCases {
            let model = await MainActor.run { () -> HostingModel in
                let model = HostingModel(folder: scratch.appendingPathComponent("live-\(engine.rawValue)"), gameBundle: URL(fileURLWithPath: live[0]), bindAddress: "127.0.0.1")
                model.dataPath = { live[1] }
                model.newServer(engine: engine)
                model.draft?.port = engine == .cod2x ? 28991 : 28992
                model.draft?.name = "Hosting test"
                model.draft?.voiceChat = true
                model.start(model.saveDraft()!)
                return model
            }
            let server = await MainActor.run { model.servers[0] }
            let port = server.port
            cleanup = {
                // Ask the test's own server, by its port, to quit; it is this process's only child there.
                usleep(700_000)
                _ = HostingNetwork.exchange(port: port, command: "rcon \(server.adminPassword) quit")
                usleep(500_000)
            }
            var status: HostedStatus?
            for _ in 0..<60 {
                try await Task.sleep(for: .milliseconds(500))
                status = await MainActor.run { model.statuses[server.id] }
                if status != nil { break }
                if await MainActor.run(body: { !model.isRunning(server.id) }) { break }
            }
            let phase = await MainActor.run { model.phase(server.id) }
            let log = (try? String(contentsOf: await MainActor.run { model.logURL(server.id) }, encoding: .utf8)) ?? ""
            require(status?.map == "mp_toujane" && status?.gameType == "tdm" && status?.maxPlayers == 12, "\(engine): the server answers with its map: \(String(describing: status)) \(phase)\n\(log.suffix(1500))")
            if case .running = phase {} else { require(false, "\(engine): running, not \(phase)") }
            let hostname = HostingNetwork.exchange(port: server.port, command: "getinfo x") ?? ""
            require(hostname.contains("Hosting test"), "\(engine): the name from server.cfg is in use: \(hostname)")
            let voice = HostingNetwork.exchange(port: port, command: "rcon \(server.adminPassword) sv_voice") ?? ""
            let expected = engine == .original ? "1" : "0"
            require(voice.contains("\"sv_voice\" is: \"\(expected)^7\""), "\(engine) voice setting: \(voice)")
            try await Task.sleep(for: .milliseconds(700))
            @MainActor func change() async throws -> String? {
                model.changeInvitation(server)
                for _ in 0..<70 where model.changingInvitation.contains(server.id) {
                    try await Task.sleep(for: .milliseconds(100))
                }
                return model.invitations[server.id]
            }
            guard let group = try await change() else { require(false, "server did not open invitation"); return }
            let closed = try await change()
            require(closed == nil && model.isRunning(server.id), "invitation did not close independently")
            let reopened = try await change()
            require(reopened != nil && reopened != group, "new invitation reused the old group")
            let stale = HostingNetwork.exchange(port: port, command: "invited \"\" \(group)") ?? ""
            require(stale.contains("invitation has ended"), "expired invitation reached admission")
            let ended = try await change()
            require(ended == nil && model.isRunning(server.id), "second invitation did not close")
            print("PASS: \(engine) sv_voice \(expected), private invitation closed, host running, new group and old link refused")
            await MainActor.run { model.nextMap(server) }
            var rotated = false
            for _ in 0..<40 where !rotated {
                try await Task.sleep(for: .milliseconds(500))
                rotated = await MainActor.run { model.statuses[server.id]?.map == "mp_carentan" }
            }
            require(rotated, "\(engine): Next Map reaches the server through its admin channel")
            try await Task.sleep(for: .milliseconds(700))
            let refused = HostingNetwork.exchange(port: server.port, command: "rcon wrong-password status") ?? ""
            require(refused.contains("Invalid password"), "\(engine): a wrong admin password is refused: \(refused)")
            await MainActor.run { model.stop(server) }
            var stopped = false
            for _ in 0..<40 where !stopped {
                try await Task.sleep(for: .milliseconds(250))
                stopped = await MainActor.run { model.phase(server.id) == .stopped }
            }
            require(stopped, "\(engine): Stop Server ends it cleanly: \(await MainActor.run { model.phase(server.id) })")
            require(HostingNetwork.portFree(server.port), "\(engine): the port is free again")
            let home = await MainActor.run { model.home(server.id) }
            let written = try FileManager.default.subpathsOfDirectory(atPath: home.path).sorted()
            cleanup = {}
            print("\(engine) wrote:", written.joined(separator: ", "))
        }
        print("PASS: both dedicated servers start from the launcher's own files, answer status, take Next Map, refuse a wrong admin password and stop cleanly")

        // MARK: Custom maps and a mod on a real server: COD2_HOSTING_CUSTOM=<folder from custom_content_fixture.py>
        if let fixture = ProcessInfo.processInfo.environment["COD2_HOSTING_CUSTOM"].map({ URL(fileURLWithPath: $0) }) {
            var configFailures: [String] = []
            for engine in GameEngine.allCases {
                let port = engine == .cod2x ? 28995 : 28996
                let model = await MainActor.run { () -> HostingModel in
                    let model = HostingModel(folder: scratch.appendingPathComponent("custom-\(engine.rawValue)"), gameBundle: URL(fileURLWithPath: live[0]), bindAddress: "127.0.0.1")
                    model.dataPath = { live[1] }
                    model.newServer(engine: engine)
                    model.draft?.port = port; model.draft?.name = "Custom test"
                    return model
                }
                var server = await MainActor.run { model.saveDraft()! }
                await model.addFiles([fixture.appendingPathComponent("unbound_pack.iwd"), fixture.appendingPathComponent("unboundmod")], to: server)
                server = await MainActor.run { () -> HostedServer in
                    var edited = model.servers[0]
                    edited.gameType = "unbtdm"; edited.maps = ["mp_unbound_yard", "mp_toujane"]
                    edited.joinPassword = "host-choice"
                    // A local address that answers nothing: the server only hands it to players.
                    edited.downloadAddress = "http://127.0.0.1:9/cod2/"
                    model.update(edited)
                    return model.servers[0]
                }
                let content = await MainActor.run { model.content(server.id) }
                let home = await MainActor.run { model.home(server.id) }
                // A sample config supplied by the test mod. It still starts the map so the
                // server can report which settings it loaded, even on a failing build.
                try Data("""
                set sv_hostname "Mod sample"
                set g_password "sample-choice"
                set rcon_password "\(server.adminPassword)"
                set sv_allowDownload "0"
                set sv_wwwDownload "0"
                set sv_maprotation "gametype unbtdm map mp_unbound_yard gametype unbtdm map mp_toujane"
                map_rotate
                """.utf8).write(to: home.appendingPathComponent("unboundmod/server.cfg"))
                require(server.mod == "unboundmod" && content.mod("unboundmod")?.gameTypes == ["unbtdm"] && content.mod("unboundmod")?.gameTypeTitle("unbtdm") == "Unbound TDM"
                        && content.mapTitle("mp_unbound_yard") == "Unbound Yard", "\(engine): the fixture's mod, game type and map are read: \(content)")
                await MainActor.run { _ = model.start(server) }
                cleanup = { usleep(700_000); _ = HostingNetwork.exchange(port: port, command: "rcon \(server.adminPassword) quit"); usleep(500_000) }
                var status: HostedStatus?
                for _ in 0..<80 {
                    try await Task.sleep(for: .milliseconds(500))
                    status = await MainActor.run { model.statuses[server.id] }
                    if status != nil { break }
                    if await MainActor.run(body: { !model.isRunning(server.id) }) { break }
                }
                let logURL = await MainActor.run { model.logURL(server.id) }
                require(status?.map == "mp_unbound_yard" && status?.gameType == "unbtdm",
                        "\(engine): the server runs the custom map with the mod's game type: \(String(describing: status))\n\((try? String(contentsOf: logURL, encoding: .isoLatin1))?.suffix(3000) ?? "")")
                let info = HostingNetwork.exchange(port: port, command: "getstatus") ?? ""
                require(info.contains("\\fs_game\\unboundmod"), "\(engine): players see the mod in the server's status: \(info.prefix(600))")
                // The server's own answers, over its admin channel: its search path and download settings.
                var answers = ""
                for command in ["path", "fs_game", "g_password", "sv_allowDownload", "sv_wwwDownload", "sv_wwwBaseURL", "sv_referencedIwdNames"] {
                    try await Task.sleep(for: .milliseconds(700))
                    answers += "] \(command)\n" + (HostingNetwork.exchange(port: port, command: "rcon \(server.adminPassword) \(command)", timeout: 2) ?? "(no answer)\n")
                }
                try await Task.sleep(for: .milliseconds(700))
                await MainActor.run { model.nextMap(server) }
                var rotated = false
                for _ in 0..<60 where !rotated {
                    try await Task.sleep(for: .milliseconds(500))
                    rotated = await MainActor.run { model.statuses[server.id]?.map == "mp_toujane" && model.statuses[server.id]?.gameType == "unbtdm" }
                }
                require(rotated, "\(engine): the rotation goes on to the next map with the mod's game type")
                await MainActor.run { model.stop(server) }
                var stopped = false
                for _ in 0..<40 where !stopped {
                    try await Task.sleep(for: .milliseconds(250))
                    stopped = await MainActor.run { model.phase(server.id) == .stopped }
                }
                cleanup = {}
                require(stopped, "\(engine): stops cleanly")
                let log = (try? String(contentsOf: logURL, encoding: .isoLatin1)) ?? ""
                // The download switch is published too, so the join hint can tell players the server sends files.
                let configOK = info.contains("\\sv_hostname\\Custom test") && info.lowercased().contains("\\sv_allowdownload\\1") && answers.contains("\"g_password\" is: \"host-choice^7\"")
                    && answers.contains("\"sv_allowDownload\" is: \"1^7\"") && answers.contains("\"sv_wwwDownload\" is: \"1^7\"")
                    && answers.contains("\"sv_wwwBaseURL\" is: \"http://127.0.0.1:9/cod2^7\"")
                if !configOK { configFailures.append("\(engine): the host's config did not win: \(info.prefix(500))\n\(answers.suffix(1600))") }
                // The log names the user's home as ~; the server's folder is matched from its own name on.
                let serverFolder = "/servers/\(server.id)"
                if let keep = ProcessInfo.processInfo.environment["COD2_HOSTING_KEEP"] {
                    let folder = URL(fileURLWithPath: keep).appendingPathComponent(engine.rawValue)
                    try FileManager.default.createDirectory(at: folder, withIntermediateDirectories: true)
                    try? FileManager.default.removeItem(at: folder.appendingPathComponent("server.log"))
                    try FileManager.default.copyItem(at: logURL, to: folder.appendingPathComponent("server.log"))
                    try Data(answers.utf8).write(to: folder.appendingPathComponent("rcon-answers.txt"))
                    try? FileManager.default.removeItem(at: folder.appendingPathComponent(HostingConfig.configName))
                    try FileManager.default.copyItem(at: home.appendingPathComponent("main/\(HostingConfig.configName)"), to: folder.appendingPathComponent(HostingConfig.configName))
                }
                for (text, expected, what) in [(answers, "\(serverFolder)/unboundmod/z_unboundmod.iwd", "the mod's archive is loaded from the server's own folder"),
                                               (answers, "\(serverFolder)/main/unbound_pack.iwd", "the map pack is loaded from the server's main"),
                                               (answers, "\"fs_game\" is: \"unboundmod^7\"", "the mod is the server's game folder"),
                                               (log, "\(serverFolder)/unboundmod", "the server's log shows the mod folder"), (log, "mp_unbound_yard", "the server's log shows the custom map")] {
                    require(text.contains(expected), "\(engine): \(what) (\(expected)):\n\(text.suffix(4000))")
                }
                let cfg = (try? String(contentsOf: home.appendingPathComponent("main/\(HostingConfig.configName)"), encoding: .utf8)) ?? ""
                require(cfg.contains("set sv_maprotation \"gametype unbtdm map mp_unbound_yard gametype unbtdm map mp_toujane\""), "\(engine): the rotation: \(cfg)")
                let lines = (log + "\n" + answers).split(separator: "\n").filter { line in
                    ["unboundmod", "unbound_pack", "mp_unbound_yard", "sv_allowDownload", "sv_wwwDownload", "sv_wwwBaseURL", "sv_referencedIwdNames", "Server: ", "gametype"].contains { line.contains($0) }
                }
                print("\(engine) custom server log lines and admin answers:\n  " + lines.prefix(40).joined(separator: "\n  "))
                print("\(engine) custom server log: \(logURL.path)")
            }
            require(configFailures.isEmpty, configFailures.joined(separator: "\n"))
            print("PASS: both dedicated servers start with a mod, its own game type and a custom map, load them from the server's folder and offer them for download")
        }

        // MARK: zPAM from its real releases, when asked for: COD2_HOSTING_ZPAM=1 (two downloads of about 175 MB)
        guard ProcessInfo.processInfo.environment["COD2_HOSTING_ZPAM"] == "1" else { return }
        for engine in GameEngine.allCases {
            let model = await MainActor.run { () -> HostingModel in
                let model = HostingModel(folder: scratch.appendingPathComponent("zpam-\(engine.rawValue)"), gameBundle: URL(fileURLWithPath: live[0]), bindAddress: "127.0.0.1")
                model.dataPath = { live[1] }
                return model
            }
            let line: ZPAMLine = engine == .cod2x ? .four : .three
            await model.lookUpZPAM(line)
            guard case .missing(let release) = await MainActor.run(body: { model.zpam[line] }) else {
                require(false, "\(engine): the release listing names a download: \(String(describing: await MainActor.run { model.zpam[line] }))"); return
            }
            print("\(engine): zPAM \(release.version), \(release.asset), \(release.bytes) bytes, sha256 \(release.sha256)")
            await MainActor.run { model.getZPAM(line) }
            var state = await MainActor.run { model.zpam[line] }
            for _ in 0..<1200 {
                state = await MainActor.run { model.zpam[line] }
                if case .getting = state { try await Task.sleep(for: .milliseconds(500)) } else { break }
            }
            require(state == .ready(version: release.version), "\(engine): zPAM downloads, matches its checksum and unpacks: \(String(describing: state))")
            let kept = try FileManager.default.subpathsOfDirectory(atPath: scratch.appendingPathComponent("zpam-\(engine.rawValue)/zpam").path).sorted()
            print("\(engine) kept:", kept.joined(separator: ", "))
            let server = await MainActor.run { () -> HostedServer in
                model.newServer(engine: engine)
                model.draft?.port = engine == .cod2x ? 28993 : 28994
                model.draft?.name = "zPAM test"; model.draft?.rules = .zpam; model.draft?.matchMode = "sd:comp_mr15"; model.draft?.maps = ["mp_dawnville", "mp_matmata"]
                let server = model.saveDraft()!
                model.start(server)
                return server
            }
            let port = server.port
            cleanup = { usleep(700_000); _ = HostingNetwork.exchange(port: port, command: "rcon \(server.adminPassword) quit"); usleep(500_000) }
            var status: HostedStatus?
            for _ in 0..<80 {
                try await Task.sleep(for: .milliseconds(500))
                status = await MainActor.run { model.statuses[server.id] }
                if status != nil { break }
                if await MainActor.run(body: { !model.isRunning(server.id) }) { break }
            }
            let log = (try? String(contentsOf: await MainActor.run { model.logURL(server.id) }, encoding: .isoLatin1)) ?? ""
            // zPAM plays its own corrected copy of a stock map, named with _fix.
            require(status.map { HostingCatalog.stockMap($0.map) } == "mp_dawnville" && status?.gameType == "sd", "\(engine): the zPAM server runs the first map of its rotation: \(String(describing: status))\n\(log.suffix(2500))")
            let info = HostingNetwork.exchange(port: port, command: "getstatus") ?? ""
            print("\(engine) zPAM status:", info.split(separator: "\n").dropFirst().first.map { String($0.prefix(700)) } ?? "")
            let match = await MainActor.run { model.statuses[server.id]?.matchInfo } ?? ""
            require(info.contains("\\_zpam\\\(release.version)") && match.contains("Ready-up") && (line == .three || match.contains("MR15")),
                    "\(engine): zPAM \(release.version) runs the match and waits for players to ready up: \(match)")
            await MainActor.run { model.stop(server) }
            var stopped = false
            for _ in 0..<40 where !stopped {
                try await Task.sleep(for: .milliseconds(250))
                stopped = await MainActor.run { model.phase(server.id) == .stopped }
            }
            require(stopped, "\(engine): the zPAM server stops cleanly")
            cleanup = {}
        }
        print("PASS: zPAM downloads from its releases, matches its checksum, and a match server runs with it on both engines")
    }
}
