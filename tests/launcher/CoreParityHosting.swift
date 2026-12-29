import CryptoKit
import Foundation

enum HostingParity {
    static func build(scratch: URL) throws -> [String: Any] {
        var open = HostedServer.new(id: "one", name: "Friday \"Rifles\"; quit // night")
        open.joinPassword = "let me in"
        open.adminPassword = "admin\";quit"
        open.maps = ["mp_toujane", "../etc", "mp_carentan; quit", "mp_burgundy"]
        open.players = 500
        open.friendlyFire = true
        var match = HostedServer.new(id: "two", name: "Scrim Room", engine: .original)
        match.rules = .zpam
        match.voiceChat = true
        match.reach = .listed
        match.matchMode = "sd:comp_mr15"
        match.maps = ["mp_dawnville", "mp_matmata"]
        match.port = 28962
        match.joinPassword = "scrimnight"
        match.adminPassword = "secretword"
        let template = ["// zPAM", "set g_gametype \"sd\"", "seta sv_wwwBaseURL \"http://cod2x.me/zpam\"",
                        "set pam_mode \"comp\"", "set scr_sd_timelimit 0", "map mp_toujane_fix", ""].joined(separator: "\r\n")
        let digest = String(repeating: "ab", count: 32)
        let base = "https://github.com/eyza-cod2/zpam3/releases/download"
        func asset(_ name: String, _ url: String, _ digest: String?) -> [String: Any] {
            var result: [String: Any] = ["name": name, "browser_download_url": url, "size": 1000]
            if let digest { result["digest"] = digest }
            return result
        }
        let listing = try JSONSerialization.data(withJSONObject: [
            ["draft": true, "assets": [asset("zpam499.zip", "\(base)/4.99/zpam499.zip", "sha256:\(digest)")]],
            ["prerelease": true, "assets": [asset("zpam498.zip", "\(base)/4.98/zpam498.zip", "sha256:\(digest)")]],
            ["assets": [asset("zpam413.zip", "https://example.invalid/zpam413.zip", "sha256:\(digest)"),
                        asset("zpam413_test.zip", "\(base)/4.13/zpam413_test.zip", "sha256:\(digest)")]],
            ["assets": [asset("zpam412.zip", "\(base)/4.12/zpam412.zip", nil)]],
            ["assets": [asset("zpam411.zip", "\(base)/4.11/zpam411.zip", "sha256:\(digest.uppercased())")]],
            ["assets": [asset("zpam336.zip", "\(base)/3.36/zpam336.zip", "sha256:\(digest)")]]
        ], options: [.sortedKeys, .withoutEscapingSlashes])
        let release = ZPAMRelease.newest(.three, in: listing)!
        let servers = [open, match]
        let configs: [[String: Any]] = try servers.map { server in
            let raw = try JSONEncoder().encode(server)
            let record = try JSONSerialization.jsonObject(with: raw)
            let tpl = server.rules == .zpam ? template : nil
            return ["server": record, "template": tpl as Any? ?? NSNull(),
                    "config": tpl.map { HostingConfig.serverConfig(server, zpamTemplate: $0) } ?? HostingConfig.serverConfig(server),
                    "fileName": HostingConfig.fileName(server),
                    "export": HostingConfig.export(server, zpamTemplate: tpl, zpam: release, passwords: false, matchSettings: true),
                    "publicExport": HostingConfig.export(server, zpamTemplate: tpl, zpam: release, passwords: true, matchSettings: false),
                    "otherPort": HostingConfig.otherPort(for: server, free: { $0 != 28961 })]
        }
        let statuses = [
            "statusResponse\n\\g_gametype\\tdm\\mapname\\mp_toujane\\sv_maxclients\\12\\sv_hostname\\Friday\n14 4 \"Sample Player\"\n9 21 \"Second \"Sample\"\n",
            "statusResponse\n\\_match_info\\Round 0 | MR15 Ready-up\\mapname\\mp_toujane_fix\n",
            "statusResponse\n\\_match_round\\^2Ready-up\\mapname\\mp_toujane_fix\n",
            "statusResponse\n\\mapname\\first\\MAPNAME\\last\ninvalid\n1 2 \"After a bad row\"\n",
            "print\nBad rcon", ""
        ].map { value -> [String: Any] in
            guard let status = HostedStatus.parse(value) else { return ["input": value, "status": NSNull()] }
            return ["input": value, "status": ["map": status.map, "gameType": status.gameType,
                "maxPlayers": status.maxPlayers, "matchInfo": status.matchInfo as Any? ?? NSNull(),
                "players": status.players.map { ["id": $0.id, "name": $0.name, "score": $0.score, "ping": $0.ping] }]]
        }
        let releases = [ZPAMLine.four, .three].compactMap { line -> [String: Any]? in
            guard let release = ZPAMRelease.newest(line, in: listing) else { return nil }
            return ["line": line.rawValue, "version": release.version, "asset": release.asset,
                    "url": release.url.absoluteString, "bytes": release.bytes, "sha256": release.sha256]
        }
        let sources = ["unbound_pack.iwd", "unboundmod/z_unboundmod.iwd", "unboundmod/description.txt"]
        let archives = try sources.map { path in
            ["path": path, "bytes": try Data(contentsOf: scratch.appendingPathComponent(path)).base64EncodedString()]
        }
        let pack = try HostingCustom.inspect(scratch.appendingPathComponent("unbound_pack.iwd"))
        let mod = try HostingCustom.inspect(scratch.appendingPathComponent("unboundmod"))
        let content = HostedContent(files: [pack, mod])
        let contentJSON = try JSONSerialization.jsonObject(with: JSONEncoder().encode(content.files))
        var custom = HostedServer.new(id: "custom", name: "Unbound Test")
        custom.adminPassword = "sampleadmin"; custom.mod = mod.name
        custom.gameType = "unbtdm"; custom.maps = ["mp_unbound_yard", "mp_gone", "mp_toujane"]
        var web = custom; web.downloadAddress = "  https://maps.example.net/cod2//  "
        var invalid = custom; invalid.downloadAddress = "maps.example.net/cod2"
        var off = web; off.allowDownload = false
        var competitive = match; competitive.mod = mod.name; competitive.maps = custom.maps
        let customCases: [[String: Any]] = try [custom, web, invalid, off, competitive].map { server in
            let tpl = server.rules == .zpam ? template : nil
            let record = try JSONSerialization.jsonObject(with: JSONEncoder().encode(server))
            return [
                "server": record, "template": tpl as Any? ?? NSNull(),
                "config": tpl.map { HostingConfig.serverConfig(server, zpamTemplate: $0, content: content) }
                    ?? HostingConfig.serverConfig(server, content: content),
                "arguments": try HostingConfig.arguments(server, dataPath: "/Games/CoD2", home: "/home/test", content: content),
                "export": HostingConfig.export(server, zpamTemplate: tpl, zpam: release, passwords: false, matchSettings: true, content: content),
                "customMaps": HostingConfig.customMaps(server, content).map { ["map": $0.map, "file": $0.file] },
                "gameTypes": HostingConfig.gameTypes(server, content),
                "downloadsLine": HostingCustom.downloadsLine(server, content),
                "runningLine": HostingCustom.runningLine(server, content) as Any? ?? NSNull(),
                "addressProblem": HostingDownloads.check(server.downloadAddress).problem as Any? ?? NSNull()
            ]
        }
        let sizes = [0, 1, 960, 1000, 7741, 999999, 1123456, 12_462_000, 8_123_456_789].map {
            ["bytes": $0, "title": HostingCustom.size(Int64($0))] as [String: Any]
        }
        // Names both launchers accept: the whole game-relative name with the game's checksum suffix fits.
        let longFolder = String(repeating: "m", count: 32)
        let names: [[String: Any]] = [("coastal_pack.iwd", "main"), (String(repeating: "a", count: 45) + ".iwd", "main"), (String(repeating: "a", count: 46) + ".iwd", "main"),
                                      (String(repeating: "b", count: 17) + ".iwd", longFolder), (String(repeating: "b", count: 18) + ".iwd", longFolder),
                                      ("CON.iwd", "main"), ("com1.pack.iwd", "main"), ("conin$.iwd", "main"), ("console.iwd", "main"), ("x.iwd", "main")].map { name, folder in
            ["name": name, "folder": folder, "valid": HostingCustom.validArchiveName(name, folder: folder)]
        }
        let folders: [[String: Any]] = ["northwind", "LPT1", "aux", "nul2", longFolder, longFolder + "m", "main", "launcher"].map {
            ["name": $0, "valid": HostingCustom.validModFolder($0)]
        }
        let serverLines: [[String: Any]] = [("northwind", "mp_saltmarsh", true), ("northwind", "mp_saltmarsh", false), ("", "mp_old_mill", false), ("", "mp_old_mill", true),
                                            ("northwind", "mp_toujane", false), ("", "mp_toujane", true)].map { mod, map, allows in
            ["mod": mod, "map": map, "allowsDownload": allows, "line": HostingCustom.serverLine(mod: mod, map: map, allowsDownload: allows) as Any? ?? NSNull()]
        }
        // Measured with the original server: 14 letters 7 of 8, 28 letters 4 of 5, a mod of 9 letters 6 of 7.
        func files(_ count: Int, _ letters: Int) -> [String] { (0..<count).map { String(UnicodeScalar(UInt8(97 + $0))) + String(repeating: "x", count: letters - 1) + ".iwd" } }
        let room: [[String: Any]] = try [("original", "public", 7, 14, 0), ("original", "public", 8, 14, 0), ("cod2x", "public", 8, 14, 0), ("original", "public", 4, 28, 0), ("original", "public", 5, 28, 0),
                                         ("original", "public", 0, 14, 6), ("original", "public", 0, 14, 7), ("original", "public", 4, 14, 3), ("original", "zpam", 5, 14, 9), ("original", "zpam", 6, 14, 0),
                                         ("original", "zpam", 0, 14, 0)].map { engine, rules, maps, letters, modFiles in
            var server = HostedServer.new(id: "room", name: "Room", engine: GameEngine(rawValue: engine)!)
            server.adminPassword = "sample"; server.rules = HostedServer.Rules(rawValue: rules)!; server.mod = modFiles == 0 ? "" : "harbormod"
            var content = HostedContent(files: files(maps, letters).map { .init(kind: .map, name: $0, copied: [$0], maps: [], archives: [$0], bytes: 1, archiveBytes: 1) })
            if modFiles > 0 { content.files.append(.init(kind: .mod, name: "harbormod", copied: [], maps: [], archives: files(modFiles, letters), bytes: 1, archiveBytes: 1)) }
            return ["server": try JSONSerialization.jsonObject(with: JSONEncoder().encode(server)), "content": try JSONSerialization.jsonObject(with: JSONEncoder().encode(content.files)),
                    "outOfRoom": HostingCustom.outOfRoom(server, content)]
        }
        let limits = try contentLimits(scratch)
        // The game's download record, read by both launchers the same way.
        let downloadHome = scratch.appendingPathComponent("download-home")
        let downloadFiles: [(String, Int)] = [("main/coastal_pack.iwd", 96), ("main/old_mill.iwd", 21), ("main/old_mill.1a2b3c4d.iwd", 22),
                                              ("northwind/z_northwind.iwd", 31), ("mods/ironlarks/ironlarks_maps.iwd", 164), ("main/iw_00.iwd", 9), ("main/caf\u{e9}.iwd", 4)]
        for (path, bytes) in downloadFiles {
            let url = downloadHome.appendingPathComponent(path)
            try FileManager.default.createDirectory(at: url.deletingLastPathComponent(), withIntermediateDirectories: true)
            try Data(count: bytes).write(to: url)
        }
        var downloadRecord = Data("cod2-unbound-downloads 1\n96 MAIN/Coastal_Pack.iwd\n22 main/old_mill.1a2b3c4d.iwd\n31 northwind/z_northwind.iwd\n32 NORTHWIND/Z_NORTHWIND.iwd\n".utf8)
        downloadRecord += Data("164 mods/ironlarks/ironlarks_maps.iwd\n9 main/iw_00.iwd\n+4 main/caf\u{e9}.iwd\n4 main/caf".utf8) + Data([0xE9]) + Data(".iwd\n".utf8)
        downloadRecord += Data("21 main/".utf8) + Data(repeating: 0x61, count: 270) + Data("\n12 main/unterminated.iwd".utf8)
        try downloadRecord.write(to: downloadHome.appendingPathComponent("server-downloads.txt"))
        let listed = ServerDownloads.list(home: downloadHome, dataPath: "").map(\.id)
        let downloads: [String: Any] = ["files": downloadFiles.map { ["path": $0.0, "bytes": $0.1] }, "record": downloadRecord.base64EncodedString(), "listed": listed]
        for (path, _) in downloadFiles { try FileManager.default.removeItem(at: downloadHome.appendingPathComponent(path)) }
        try FileManager.default.removeItem(at: downloadHome)
        return ["configs": configs, "status": statuses, "kicks": try KickParity.build(), "joinAgain": KickParity.joinAgain(), "listing": listing.base64EncodedString(), "releases": releases, "configName": HostingConfig.configName, "publicList": PublicListParity.build(),
                "custom": ["archives": archives, "content": contentJSON, "cases": customCases, "limits": limits,
                           "summary": HostingCustom.summary(content), "footer": HostingCustom.footer(content), "sizes": sizes,
                           "names": names, "folders": folders, "serverLines": serverLines, "downloads": downloads,
                           "room": room, "roomWords": [HostingCustom.roomTitle, HostingCustom.roomMessage]]]

    }

    /// How much is read from one archive: mods of `maps` maps, `types` game types and `lists` map lists, the last name
    /// first, each list naming `named` maps and padded to `padding` letters. The Windows tests make the same archives.
    private static func contentLimits(_ scratch: URL) throws -> [[String: Any]] {
        try [(1500, 1500, 1500, 1, 0), (400, 6, 400, 1, 0), (1500, 0, 1, 1500, 0), (60, 2, 60, 1, 60_000)].map { maps, types, lists, named, padding in
            var entries: [(String, String)] = []
            for number in (0..<max(maps, types, lists)).reversed() {
                if number < maps { entries.append(("maps/mp/mp_field_\(number).d3dbsp", "")) }
                if number < types { entries += [("maps/mp/gametypes/kind_\(number).gsc", ""), ("maps/mp/gametypes/kind_\(number).txt", "\"Kind \(number)\" team")] }
                if number < lists {
                    let text = (0..<named).map { "{ map \"mp_field_\(number + $0)\" longname \"Field \(number + $0), France\" }\n" }.joined()
                    entries.append(("mp/list_\(number).arena", text + String(repeating: "a ", count: max(0, padding - text.utf8.count) / 2)))
                }
            }
            let folder = scratch.appendingPathComponent("limits/largemod")
            try FileManager.default.createDirectory(at: folder, withIntermediateDirectories: true)
            defer { try? FileManager.default.removeItem(at: folder.deletingLastPathComponent()) }
            try storedArchive(entries).write(to: folder.appendingPathComponent("z_large.iwd"))
            let mod = try HostingCustom.inspect(folder)
            return ["maps": maps, "types": types, "lists": lists, "named": named, "padding": padding,
                    "found": [mod.maps, mod.gameTypes, mod.names.sorted { $0.key < $1.key }.map { "\($0.key)=\($0.value)" }]
                        .map { ["count": $0.count, "sha256": SHA256.hash(data: Data($0.joined(separator: "\n").utf8)).map { String(format: "%02x", $0) }.joined()] as [String: Any] }]
        }
    }
    private static func storedArchive(_ entries: [(String, String)]) -> Data {
        func le(_ value: Int, _ count: Int) -> [UInt8] { (0..<count).map { UInt8((value >> ($0 * 8)) & 0xff) } }
        var body: [UInt8] = [], directory: [UInt8] = []
        for (name, text) in entries {
            let name = Array(name.utf8), text = Array(text.utf8), offset = body.count
            let same = le(0, 8) + le(0, 4) + le(text.count, 4) + le(text.count, 4) + le(name.count, 2) + le(0, 2)
            body += le(0x04034b50, 4) + le(20, 2) + same + name + text
            directory += le(0x02014b50, 4) + le(20, 2) + le(20, 2) + same + le(0, 10) + le(offset, 4) + name
        }
        return Data(body + directory + le(0x06054b50, 4) + le(0, 4) + le(entries.count, 2) + le(entries.count, 2) + le(directory.count, 4) + le(body.count, 4) + le(0, 2))
    }
}

/// What the public list proves about a server, and what the page says then.
enum PublicListParity {
    static func build() -> [String: Any] {
        let own = "203.0.113.24", there = ["198.51.100.7:28960", "203.0.113.24:28960"]
        let looks: [(own: String?, port: Int, others: [Int], listed: [String], answered: Bool, seconds: Int)] = [
            (own, 28960, [], there, true, 600), (own, 28960, [28960], there, true, 600), (own, 28960, [], there, false, 5), (nil, 28960, [], there, true, 600),
            (own, 28961, [], there, true, 600), (own, 28961, [28960], there, true, 600), (own, 28961, [28960], there, true, 179), (own, 28961, [28960], there, true, 180),
            (own, 28961, [28960], there, false, 600), (own, 28960, [28961], ["203.0.113.24:28961", "203.0.113.24:40123"], true, 600),
            (own, 28960, [], ["203.0.113.24:40124", "203.0.113.24:40123"], true, 600), (own, 28960, [], ["203.0.113.240:28960", "203.0.113.24", "203.0.113.24:x"], true, 600),
            (own, 28960, [], [], true, 600), (own, 28960, [], [], false, 600)]
        let answers = ["getIpResponse \"203.0.113.24:41000\"", "getIpResponse \"192.168.1.20:41000\"", "getIpResponse \"\"", "getIpResponse 203.0.113.24", "getIpResponse 203.0.113.24:41000\n\0", "getIpResponse 192.168.1.20", "getIpResponse 100.64.0.9", "getIpResponse 0.0.0.0",
                       "getIpResponse name.example", "getIpResponse", "getIpResponse 203.0.113.24 more", "getIp 203.0.113.24", ""]
        return ["looks": looks.map { look -> [String: Any] in
            let found = HostingLookup.result(own: look.own, port: look.port, others: Set(look.others), listed: look.listed, answered: look.answered,
                                             runningFor: Double(look.seconds), at: Date(timeIntervalSince1970: 0))
            return ["own": look.own as Any? ?? NSNull(), "port": look.port, "others": look.others, "listed": look.listed, "answered": look.answered, "seconds": look.seconds,
                    "state": found.state.rawValue, "address": found.address as Any? ?? NSNull(), "title": found.title(time: "20:14"),
                    "detail": found.detail(port: look.port).replacingOccurrences(of: "this Mac", with: "this computer")]
        }, "answers": answers.map { ["packet": $0, "address": WireParser.ownAddress(WireParser.marker + Data($0.utf8)) as Any? ?? NSNull()] },
           "network": [HostingLookup.networkTitle, HostingLookup.networkDetail],
           "copies": HostingPlace.allCases.flatMap { [$0.copyCode("7K2F-9QXM"), $0.copyAddress("203.0.113.24:28960")] }]
    }
}

/// Kick, with a server made up here that prints like the engine: `SV_Status_f` and `SVC_Status` in src/PC/server_mp.
enum KickParity {
    struct Client {
        var slot: Int, name: String, score = 0, ping = 40, state = 4
        var draw: Int { name.replacingOccurrences(of: "\\^[0-9]", with: "", options: .regularExpression).count }
    }
    static func pad(_ value: String, _ width: Int) -> String { String(repeating: " ", count: max(0, width - value.count)) + value }
    static func console(_ clients: [Client]) -> String {
        var text = "map: mp_toujane\nnum score ping guid   name            lastmsg address               qport rate\n"
            + "--- ----- ---- ------ --------------- ------- --------------------- ----- -----\n"
        for one in clients {
            let ping = one.state == 2 ? "CNCT" : one.state == 1 ? "ZMBI" : pad(String(one.ping), 4), address = "127.0.0.1:\(28970 + one.slot)"
            text += "\(pad(String(one.slot), 3)) \(pad(String(one.score), 5)) \(ping) \(pad("0", 6)) \(one.name)^7" + String(repeating: " ", count: max(0, 16 - one.draw))
            text += "\(pad("50", 7)) \(address)" + String(repeating: " ", count: max(0, 22 - address.count)) + "\(pad(String(4000 + one.slot), 5)) \(pad("25000", 5))\n"
        }
        return text + "\n"
    }
    static func status(_ clients: [Client]) -> String {
        "statusResponse\n\\g_gametype\\sd\\mapname\\mp_toujane\\sv_maxclients\\20\n" + clients.filter { $0.state > 1 }.map { "\($0.score) \($0.ping) \"\($0.name)\"\n" }.joined()
    }
    /// `row` is the clicked line; the server is in `then` from the first command on, and in `last` for the second look.
    struct Case { var title: String, shown: [Client], row = 1, then: [Client]? = nil, compared: [Client]? = nil, last: [Client]? = nil, want: String }

    static func joinAgain() -> [[String: String]] {
        GameEngine.allCases.flatMap { engine in HostedServer.Reach.allCases.map { reach in
            var server = HostedServer.new(engine: engine); server.reach = reach
            return ["engine": engine.rawValue, "reach": reach.rawValue, "text": HostedKick.joinAgain(server)]
        } }
    }
    static func build() throws -> [[String: Any]] {
        let ash = Client(slot: 0, name: "Ash", score: 4), oak = Client(slot: 5, name: "Oak", score: 9)
        func one(_ title: String, _ name: String, _ slot: Int = 3) -> Case {
            Case(title: title, shown: [ash, Client(slot: slot, name: name), oak], want: "tempBanClient \(slot)")
        }
        let birch = Client(slot: 1, name: "Birch", score: 3), other = Client(slot: 4, name: "Birch", score: 7)
        let row = "x^7 0 a 1 1\n  5 0 1 0 Oak", line = "x\"\n5 10 \"Oak"
        var cases = [
            one("plain", "Rowan"), one("colours", "^2Ro^1wan"), one("colour at the end", "Rowan^7"), one("spaces outside", "  Rowan "), one("spaces inside", "Old  Rowan Tree"),
            one("semicolon", "Rowan;Tree"), one("quotes", "Ro\"wan\""), one("accented letter", "Andr\u{e9} \u{df}"), one("32 characters", String(repeating: "Rowan-Tree", count: 3) + "ab"),
            one("digits only", "12"), one("all", "all"), one("all with a space before", " all"), one("all with a semicolon", "all;"), one("all in colour", "^1all"),
            one("no name", ""), one("percent and backslash", "50%s\\n"), one("two digits", "Rowan", 17), one("a console row in the name", row), one("a list line in the name", line),
            one("line breaks in the name", "a\n\nb"),
            Case(title: "still connecting", shown: [ash, Client(slot: 2, name: "Rowan", ping: 999, state: 2)], want: "tempBanClient 2"),
            Case(title: "one is leaving", shown: [ash, Client(slot: 2, name: "Gone", state: 1), Client(slot: 3, name: "Rowan")], want: "tempBanClient 3"),
            Case(title: "beside a console row in a name", shown: [ash, Client(slot: 2, name: row), oak], row: 3, want: "tempBanClient 5"),
            Case(title: "the made-up console row", shown: [ash, Client(slot: 2, name: row), oak], row: 2, want: "tempBanClient 2"),
            Case(title: "the made-up list line", shown: [ash, Client(slot: 2, name: line), Client(slot: 6, name: "Elm")], row: 2, want: "tempBanClient 2"),
            Case(title: "beside a list line in a name", shown: [ash, Client(slot: 2, name: line), Client(slot: 6, name: "Elm")], row: 3, want: "tempBanClient 6"),
            Case(title: "equal names, the first", shown: [birch, other], row: 0, want: "tempBanClient 1"),
            Case(title: "equal names, the second", shown: [birch, other], row: 1, want: "tempBanClient 4"),
            Case(title: "equal names, someone came", shown: [birch, other], row: 1, then: [ash, birch, other], want: "tempBanClient 4"),
            Case(title: "equal names, the other one left", shown: [birch, other], row: 1, then: [other], want: "tempBanClient 4"),
            Case(title: "equal names, this one left", shown: [birch, other], row: 0, then: [other], want: "alike"),
            Case(title: "equal names and scores in a changed list", shown: [birch, Client(slot: 4, name: "Birch", score: 3)], row: 1, then: [ash, birch, Client(slot: 4, name: "Birch", score: 3)], want: "alike"),
            Case(title: "a second one came", shown: [ash, birch], then: [ash, birch, Client(slot: 4, name: "Birch", score: 3)], want: "alike"),
            Case(title: "left before", shown: [ash, birch], then: [ash], want: "gone"),
            Case(title: "renamed", shown: [ash, birch], then: [ash, Client(slot: 1, name: "Beech", score: 3)], want: "gone"),
            Case(title: "left in between", shown: [ash, birch], compared: [ash], want: "gone"),
            Case(title: "left, and another took the number", shown: [ash, birch], compared: [ash, Client(slot: 1, name: "Beech")], want: "gone"),
            Case(title: "someone else came in between", shown: [ash, oak], compared: [ash, birch, oak], last: [ash, birch, oak], want: "tempBanClient 5"),
            Case(title: "someone keeps coming and going", shown: [ash, oak], compared: [ash, birch, oak], last: [ash, oak], want: "changed")
        ]
        // More than one packet of `status`: the engine cuts it every 1,294 bytes.
        let full = (0..<20).map { Client(slot: $0, name: "Player number \($0) of twenty", score: $0) }
        cases.append(Case(title: "a full server", shown: full, row: 18, want: "tempBanClient 18"))
        return try cases.map { one in
            let then = one.then ?? one.shown, consoles = [console(then), console(one.last ?? then)]
            // The second look finds what `last` says; for "keeps coming and going" the list differs again.
            let nows = [status(one.compared ?? then), status(one.title == "someone keeps coming and going" ? one.compared! : one.last ?? then)]
            let shown = HostedStatus.parse(status(one.shown))!.players, player = shown[one.row]
            let ran = Ran(consoles: consoles, nows: nows)
            let done = DispatchSemaphore(value: 0), result = Box()
            Task.detached {
                result.outcome = await HostedKick.run(player, shown: shown, command: { ran.command($0) }, status: { ran.status() })
                done.signal()
            }
            done.wait()
            let outcome = result.outcome
            let kick = ran.commands.first { $0.hasPrefix("tempBanClient") }
            guard (kick ?? outcome.rawValue) == one.want, (kick != nil) == (outcome == .kicked) else {
                throw NSError(domain: "Kick", code: 1, userInfo: [NSLocalizedDescriptionKey: "\(one.title): \(ran.commands) \(outcome), wanted \(one.want)"])
            }
            return ["title": one.title, "shown": status(one.shown), "row": one.row, "consoles": consoles, "nows": nows, "commands": ran.commands,
                    "outcome": outcome.rawValue, "notice": HostedKick.notice(outcome) as Any? ?? NSNull()]
        }
    }
    final class Box: @unchecked Sendable { var outcome = HostedKick.Outcome.noAnswer }
    final class Ran: @unchecked Sendable {
        var commands: [String] = []
        private let consoles: [String], nows: [String]
        private var asked = 0
        init(consoles: [String], nows: [String]) { self.consoles = consoles; self.nows = nows }
        func command(_ text: String) -> String? {
            commands.append(text)
            guard text == "status" else { return "print\n" }
            defer { asked += 1 }
            return consoles[asked]
        }
        func status() -> String? { commands.append("getstatus"); return nows[asked - 1] }
    }
}
