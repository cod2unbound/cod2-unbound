import Foundation

@main struct ConfigCheckerTests {
    static func require(_ condition: @autoclosure () -> Bool, _ message: String) {
        if !condition() { FileHandle.standardError.write(Data("FAIL: \(message)\n".utf8)); exit(1) }
    }
    static func main() async throws {
        let resources = URL(fileURLWithPath: CommandLine.arguments[1])
        let catalog = try ConfigCatalog(data: Data(contentsOf: resources.appendingPathComponent("ConfigCatalog.json")))
        let rules = try ConfigRules(data: Data(contentsOf: resources.appendingPathComponent("ConfigRulesets.json")))
        if CommandLine.arguments.dropFirst(2).first == "--variables" {
            try await variables(catalog)
            try await corpus(catalog, paths: Array(CommandLine.arguments.dropFirst(3)))
            return
        }
        try await credentials(catalog)
        try await variables(catalog)
        let text = [
            "// a sample config",                     // 1
            "seta com_maxfps \"333\"",                // 2  zPAM keeps it between 125 and 250
            "seta sensitivity \"1.4\"",               // 3
            "seta cl_maxpakets \"100\"",              // 4  typo
            "seta rate \"25000\"",                    // 5
            "seta snaps \"40\"",                      // 6  above the limit
            "seta cg_fov \"90\"",                     // 7  set again on line 14
            "seta r_vsync \"0\"",                     // 8  another game's
            "seta r_picmip \"3\"",                    // 9
            "seta m_pitch \"0.022\"",                 // 10 repeat
            "seta m_pitch \"0.022\"",                 // 11
            "bind MOUSE1 \"+attack\"",                // 12
            "bind F9 \"rcon login synthetic-secret\"",// 13 password
            "seta cg_fov \"90\"; seta m_rinput \"1\"" // 14 cheats, and a CoD2x-only setting
        ].joined(separator: "\r\n") + "\r\n"
        let data = Data(text.utf8)
        let report = try await ConfigChecker.check(data, dialect: .stock, ruleset: "zpam-3.36", catalog: catalog, rules: rules)
        func finding(_ line: Int) -> ConfigCheckFinding? { report.findings.first { $0.line == line } }
        for finding in report.findings { print(finding.line, finding.kind, "|", finding.title, "|", finding.detail, "|", finding.note, "|", finding.fixLabel ?? "-") }
        require(report.lines.count == 14 && report.bytes == data, "every line is listed and the bytes are untouched")
        require(finding(4)?.kind == .note && finding(4)?.fix == .replace("seta cl_maxpackets \"100\""), "a typo offers a manual rename to the one close name")
        require(finding(6)?.kind == .different && finding(6)?.fix == .replace("seta snaps \"30\""), "a value above the limit offers the limit")
        require(finding(7)?.title == "cg_fov is set twice", "the earlier of two assignments is the repeat")
        require(report.findings.contains { $0.line == 14 && $0.title.contains("cheats") } && report.findings.contains { $0.line == 14 && $0.title.contains("m_rinput") },
                "the later cg_fov is the one checked for cheats; a CoD2x-only setting is named")
        require(finding(8)?.kind == .note && finding(8)?.fix == .remove, "an unused unknown setting offers only a manual removal")
        require(finding(2)?.kind == .note && finding(2)?.fixLabel == "Set to 250" && finding(2)?.fix == .replace("seta com_maxfps \"250\""), "a zPAM limit is a note with its own fix")
        require(finding(10)?.kind == .different && finding(11) == nil, "only the earlier m_pitch is marked")
        require(finding(13)?.kind == .note && !report.lines[12].text.contains("synthetic-secret"), "a password is a note and is never shown")
        require(finding(3) == nil && finding(5) == nil && finding(9) == nil && finding(12) == nil, "sound lines have no finding")
        require(!report.findings.map { $0.title + $0.detail + $0.note }.joined().contains("synthetic-secret"), "no finding repeats a password")

        let cod2x = try await ConfigChecker.check(data, dialect: .cod2x, ruleset: nil, catalog: catalog, rules: rules)
        require(!cod2x.findings.contains { $0.title.contains("m_rinput") } && !cod2x.findings.contains { $0.line == 2 }, "CoD2x has m_rinput; without rules there is no rules note")

        let fixed = report.applying(Set(report.fixable.map(\.id)))
        let fixedText = String(decoding: fixed, as: UTF8.self)
        require(fixedText.contains("seta cl_maxpakets \"100\"") && fixedText.contains("seta snaps \"30\"") && fixedText.contains("r_vsync"), "Fix All limits known settings and leaves unknown names intact")
        require(ConfigDocument.text(report.applying([finding(4)!.id])).contains("seta cl_maxpackets \"100\""), "choosing a typo fix renames only that line")
        require(fixedText.contains("seta com_maxfps \"333\"") && fixedText.contains("rcon login"), "Fix All leaves notes alone")
        require(fixedText.components(separatedBy: "seta m_pitch").count == 2 && !fixedText.contains("\r\n\r\n"), "a removed line takes its line break with it")
        let again = try await ConfigChecker.check(fixed, dialect: .stock, ruleset: "zpam-3.36", catalog: catalog, rules: rules)
        require(again.fixable.isEmpty && again.findings.allSatisfy { $0.kind == .note }, "after Fix All only notes remain")
        let shown = report.shown(applied: Set(report.fixable.map(\.id)))
        require(shown[3].mark == .finding(.note) && shown[5].note == "Changed to 30" && shown[7].mark == .finding(.note) && shown[1].mark == .finding(.note), "the page shows what each fix did")
        require(report.applying([]) == data, "no fix, no change")
        require(ConfigChecker.nearest("cl_maxpakets", in: catalog, mode: .stock) == "cl_maxpackets" && ConfigChecker.nearest("zz_nothing_alike", in: catalog, mode: .stock) == nil, "only a close name is offered")
        print("PASS: config checker findings, fixes and display")
    }

    static func credentials(_ catalog: ConfigCatalog) async throws {
        let unreadableLine = "bind F8 \"say " + String(repeating: "x", count: 4081) + "\""
        let source = """
            password audit-direct
            "password" "audit-quoted words"
            set password audit-set
            seta "rconpassword" "audit-seta words"
            sets g_password audit-sets words
            setu password audit-setu
            bind F9 "rcon login audit-bind"
            seta loginScript "password audit-stored"
            seta carrier "password audit-embedded"
            password audit-first; seta snaps "99"; rconpassword "audit-last"
            password "audit-open-quote
            seta firstValue "audit-copied"
            setfromdvar nextValue firstValue
            setfromdvar password nextValue
            \(unreadableLine)
            """.replacingOccurrences(of: "\n", with: "\r\n") + "\r\n"
        let bytes = try ConfigDocument.encode(source)
        for dialect in [ConfigDialect.stock, .cod2x] {
            let report = try await ConfigChecker.check(bytes, dialect: dialect, ruleset: nil, catalog: catalog, rules: nil)
            require(report.lines.allSatisfy { !$0.text.contains("audit-") }, "every credential is masked in the original preview")
            guard let snaps = report.findings.first(where: { $0.line == 10 && $0.fix != nil }),
                  let unreadable = report.findings.first(where: { $0.line == 15 && $0.fix == .remove }) else {
                require(false, "the neighboring value and unreadable line offer fixes")
                return
            }
            let ids: Set<Int> = [snaps.id]
            require(report.shown(applied: ids).allSatisfy { !$0.text.contains("audit-") }, "the fixed preview also masks credentials")
            require(!report.lines[14].text.contains(unreadableLine), "the preview masks a command at the game’s line limit")
            require(report.findings.allSatisfy { !String(describing: $0).contains("audit-") }, "finding labels and suggested edits omit credentials")
            require(report.lines[9].text.contains("snaps") && report.lines[9].text.contains("rconpassword"), "mixed commands keep their readable names")
            let limit = dialect == .stock ? 30 : 40
            let fixed = source.replacingOccurrences(of: "; seta snaps \"99\"", with: ";seta snaps \"\(limit)\"")
            let fixedBytes = try ConfigDocument.encode(fixed)
            let removed = try ConfigDocument.encode(fixed.replacingOccurrences(of: unreadableLine + "\r\n", with: ""))
            require(report.applying([]) == bytes && report.applying(ids) == fixedBytes, "private outputs preserve passwords and unreadable lines byte for byte")
            require(report.applying([snaps.id, unreadable.id]) == removed, "an unreadable line is removed when its fix is selected")
            require(report.findings.first { $0.line == 1 }?.detail == "Anyone you share this file with would see it.", "the password note describes the risk of sharing this file")
            require(report.shown(applied: ids)[9].text.contains("snaps \"\(limit)\""), "the masked preview shows a neighboring fix on the same line")
        }
        print("PASS: config checker credential previews, findings and export")
    }

    static func variables(_ catalog: ConfigCatalog) async throws {
        let source = """
            seta cl_maxpakets "vstr zoom_in"
            seta zoom_in "cg_fov 65; vstr zoom_out"
            seta zoom_out "cg_fov 80"
            bind MOUSE3 "vstr CL_MAXPAKETS"
            seta middle "1"
            toggle middle 1 2 3
            seta direct_alias "wait 1"
            vstr direct_alias
            seta alternate "weapnext"
            seta helper "alternate"
            bind F7 "toggle z_cycle 0 1"
            seta z_cycle "0"
            seta r_vsync "0"
            seta cl_maxpacets "95"
            seta snaps "99"
            """ + "\r\n"
        for dialect in [ConfigDialect.stock, .cod2x] {
            let report = try await ConfigChecker.check(Data(source.utf8), dialect: dialect, ruleset: nil, catalog: catalog, rules: nil)
            require(!report.findings.contains { [1, 2, 3, 5, 7, 9, 12].contains($0.line) }, "referenced custom definitions receive no finding or fix")
            require(report.findings.contains { $0.line == 13 }, "unused unknown setting is reported")
            let fixed = report.applying(Set(report.fixable.map(\.id)))
            let limit = dialect == .stock ? 30 : 40
            require(ConfigDocument.text(fixed) == source.replacingOccurrences(of: "snaps \"99\"", with: "snaps \"\(limit)\""), "Fix All keeps every custom and unknown declaration byte-for-byte")
        }
        print("PASS: referenced custom variables and Fix All")
    }

    static func corpus(_ catalog: ConfigCatalog, paths: [String]) async throws {
        var count = 0, unknown = 0, refused = 0
        for path in paths {
            let root = URL(fileURLWithPath: path)
            guard let files = configFiles(in: root) else {
                require(false, "the optional fixture directory is unavailable")
                return
            }
            for file in files {
                let data = try Data(contentsOf: file)
                for dialect in [ConfigDialect.stock, .cod2x] {
                    let mode: ConfigCatalogMode = dialect == .stock ? .stock : .cod2x
                    let document = ConfigDocument(data: data, dialect: dialect)
                    let report: ConfigCheckReport
                    do {
                        report = try await ConfigChecker.check(data, dialect: dialect, ruleset: nil, catalog: catalog, rules: nil)
                    } catch ConfigImportError.nonText {
                        // The grammar fixtures include a NUL-terminated file. The checker refuses it before applying edits.
                        refused += 1
                        continue
                    }
                    let commands = document.commands.filter {
                        guard let setting = ConfigChecker.assignment($0) else { return false }
                        return catalog.setting(named: setting.name)?.variant(for: mode) == nil
                    }
                    let fixed = Set(report.fixable.map(\.id))
                    let applied = ConfigDocument(data: report.applying(fixed), dialect: dialect)
                    for command in commands where command.tokenizationFailure == nil && !command.splitAtLimit && command.tokens.allSatisfy(\.closed) {
                        require(applied.commands.contains { $0.tokens.map(\.value) == command.tokens.map(\.value) }, "Fix All preserves an unknown declaration in the local corpus")
                        unknown += 1
                    }
                    if file.lastPathComponent == "handwritten_chains.cfg" {
                        for name in ["fps", "fps_on", "fps_off"] {
                            let command = document.commands.first { ConfigChecker.assignment($0)?.name == name }!
                            require(!report.findings.contains { $0.range == command.range }, "the handwritten alias chain has no finding")
                        }
                    }
                }
                count += 1
            }
        }
        if !paths.isEmpty {
            require(count > 0 && unknown > 0, "the fixture directories contain custom declarations")
            print("PASS: \(count) fixture and redacted-corpus files, \(unknown) unknown declarations preserved and \(refused) non-text readings refused across both dialects")
        }
    }

    private static func configFiles(in root: URL) -> [URL]? {
        guard let files = FileManager.default.enumerator(at: root, includingPropertiesForKeys: [.isRegularFileKey]) else { return nil }
        return files.compactMap { $0 as? URL }.filter { $0.pathExtension.lowercased() == "cfg" }
    }
}
