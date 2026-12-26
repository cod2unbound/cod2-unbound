import Foundation

enum ReadyParity {
    static func build(root: URL) throws -> [[String: Any]] {
        let resources = root.appendingPathComponent("launcher/Resources")
        let catalog = try ConfigCatalog(data: Data(contentsOf: resources.appendingPathComponent("ConfigCatalog.json")))
        let rules = try ConfigRules(data: Data(contentsOf: resources.appendingPathComponent("ConfigRulesets.json")))
        let checker = ConfigReadyCheck(catalog: catalog, rules: rules)
        let base = ["protocol":"120", "fs_game":"", "g_competitive":"1", "sv_fps":"20", "sv_maxRate":"25000"]
        let text = """
        seta com_maxfps "333"
        seta rate "25000"
        seta snaps "40"
        seta cl_maxpackets "125"
        seta sc_enable "0"
        seta fx_sort "1"
        seta mss_q3fs "1"
        seta m_filter "0"
        seta cl_mouseAccel "0"
        seta r_picmip "1"
        seta r_picmip_manual "1"
        """ + "\n"
        typealias Case = (String, [String: String], [String], String, [String], ConfigCatalogMode, Int?, Bool)
        var cases: [Case] = [
            ("competitive", base, [], text, [], .cod2x, 10, true),
            ("compatible", base, [], text.replacingOccurrences(of: "333", with: "250"), [], .cod2x, 1, true),
            ("locked", base, [], text, ["COM_MAXFPS"], .cod2x, 1, true),
            ("stale", base, [], text, [], .cod2x, 61, true),
            ("future", base, [], text, [], .cod2x, -61, true),
            ("confirmed", base, [], text, [], .cod2x, 300, false),
            ("never observed", base, [], text, [], .cod2x, nil, false),
            ("wrong client", base, [], text, [], .stock, 1, true),
            ("different replies", base, ["g_competitive"], text, [], .cod2x, 1, true),
            ("wait bind", base, [], text + "bind MOUSE5 \"+attack; wait; -attack\"\n", [], .cod2x, 2, true),
            ("dynamic bind", base, [], text + "bind MOUSE5 \"vstr script\"\n", [], .cod2x, 2, true),
            ("the game's own Pause key", base, [], text + "bind PAUSE \"toggle cl_paused\"\n", [], .cod2x, 2, true),
            ("only what the server sets", base, [], text.replacingOccurrences(of: "333", with: "250").replacingOccurrences(of: "snaps \"40\"", with: "snaps \"20\""), [], .cod2x, 2, true),
            ("a fix and a bind that stays", base, [], text + "bind MOUSE5 \"+attack; wait; -attack\"\nseta m_filter \"1\"\n", ["M_FILTER"], .cod2x, 2, true),
            ("missing value", base, [], "seta com_maxfps 250\n", [], .cod2x, 2, true),
        ]
        for (name, fields) in [("no protocol", [:]), ("no competitive flag", ["protocol":"120", "fs_game":""]),
            ("unknown mod", ["protocol":"118", "fs_game":"pam"]), ("unknown zpam", ["protocol":"120", "fs_game":"zpam", "_zpam":"4.99", "g_competitive":"1"]),
            ("contradictory mod", ["protocol":"120", "fs_game":"zpam408", "_zpam":"3.36"]),
            ("contradictory zpam4", ["protocol":"120", "fs_game":"zpam413", "_zpam":"4.12", "g_competitive":"1"]),
            ("zpam4 on Original", ["protocol":"118", "fs_game":"zpam413"]),
            ("extra league", ["protocol":"118", "fs_game":"", "sv_ruleset":"invented"]),
            ("invalid rate", base.merging(["sv_maxRate":"NaN"]) { _, new in new }),
            ("stock", ["protocol":"118", "fs_game":""]), ("zpam3", ["protocol":"118", "fs_game":"zpam336"]),
            ("zpam4", ["protocol":"120", "fs_game":"zpam408", "g_competitive":"1"]),
            ("zpam4, a later version", ["protocol":"120", "fs_game":"zpam413", "g_competitive":"1"]),
            ("zpam4, a later version in its own folder", ["protocol":"120", "fs_game":"zpam", "_zpam":"4.10", "g_competitive":"1"])] {
            cases.append((name, fields, [], text, [], fields["protocol"] == "118" ? .stock : .cod2x, 1, true))
        }
        return cases.map { name, fields, conflicts, text, locks, mode, age, requireFresh in
            let bytes = Data(text.utf8)
            let document = ConfigDocument(data: bytes, dialect: mode == .cod2x ? .cod2x : .stock)
            var metadata = ConfigStudioMetadata(displayName: "Fixture"); metadata.locks = Set(locks)
            let profile = ConfigProfileRead(profile: .init(id: "Fixture", displayName: "Fixture", isActive: true),
                document: document, metadata: metadata, version: .init(config: bytes, metadata: nil))
            let server = GameServer(address: "localhost", fields: fields, ping: 12, players: [],
                observedAt: age.map { Date(timeIntervalSinceNow: -Double($0)) }, queryConflicts: conflicts)
            let report = checker.evaluate(server: server, profile: profile, mode: mode, requireFresh: requireFresh)
            let words = ReadyCheckPresentation(report: report, loadout: "Fixture", rules: rules,
                                               spec: { catalog.setting(named: $0).flatMap { ConfigSettingSpec(setting: $0, mode: mode) } }, title: { catalog.setting(named: $0)?.title })
            return ["words": ["kind": words.kind.rawValue, "title": words.title, "message": words.message as Any? ?? NSNull(), "changes": words.changes.map(\.text),
                              "serverSets": words.serverSets as Any? ?? NSNull(), "fixes": words.fixes, "exact": words.exact,
                              "values": ReadyCheckPresentation.values(report.fixes) { catalog.setting(named: $0).flatMap { ConfigSettingSpec(setting: $0, mode: mode) } }],
                    "name": name, "fields": fields, "conflicts": conflicts, "input": bytes.base64EncodedString(), "locks": locks,
                    "mode": mode.rawValue, "age": age as Any? ?? NSNull(), "requireFresh": requireFresh, "summary": report.summary,
                    "status": report.status.rawValue, "ids": report.rulesetIDs, "fixes": report.fixes, "facts": report.facts,
                    "details": report.details.map { ["setting": $0.setting, "status": $0.status.rawValue, "reason": $0.reason] },
                    "limitations": report.limitations]
        }
    }
}
