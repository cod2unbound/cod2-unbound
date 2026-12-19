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
        return ["configs": configs, "status": statuses, "listing": listing.base64EncodedString(), "releases": releases, "configName": HostingConfig.configName,
                "custom": ["archives": archives, "content": contentJSON, "cases": customCases,
                           "summary": HostingCustom.summary(content), "footer": HostingCustom.footer(content), "sizes": sizes,
                           "names": names, "folders": folders, "serverLines": serverLines, "downloads": downloads]]

    }
}
