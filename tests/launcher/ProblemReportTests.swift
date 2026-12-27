import Foundation

// The problem report's file: what it must never hold, what it must keep, and how saving fails. Every
// check reads the saved ZIP back; problem_report.sh reads it again with a second ZIP reader.

@main struct ProblemReportTests {
    nonisolated(unsafe) static var failures = 0
    static func check(_ condition: Bool, _ message: String) {
        print((condition ? "PASS: " : "FAIL: ") + message)
        if !condition { failures += 1 }
    }
    static func write(_ text: String, _ path: String, in home: URL, encoding: String.Encoding = .utf8) throws {
        let file = home.appendingPathComponent(path)
        try FileManager.default.createDirectory(at: file.deletingLastPathComponent(), withIntermediateDirectories: true)
        try text.data(using: encoding)!.write(to: file)
    }

    /// The made-up key passes the game's checksum; every name, password and address here is invented.
    static let key = "0000-0000-0000-0000-86D3"
    static let forbidden = [
        "86d3", "8^16d3", "codkey",                                             // the key, whole, grouped and with a colour code inside
        "joinword", "adminword", "oldrcon", "clientword", "consoleword", "word two", "shownword", "hatchword", "launchword", "bindword", "privateword", "let me in", "letmein",
        "alice", "bob smith",                                                    // account names in folder paths
        "vargr", "jörg", "j\u{fffd}rg", "kestrel",                               // names in the game
        "203.0.113.7", "198.51.100.20", "192.0.2.44",          // addresses in logs
        "hunter2",                                                               // sign-in details in a web address
    ]
    static let gameLog = """
    CoD2 MP 1.3 build
    couldn't exec autoexec.cfg
    cdkey is \(key)
    pasted 0000 0000 0000 0000 ^186D3
    broken 0000-0000-0000-0000-8^16d3
    ]/password clientword
    joined with clientword just now
    /connect sniper.example:28960
    sniper.example:28960 resolved to 198.51.100.20:28960
    Connected to 198.51.100.20:28960
    Command line: +set fs_basepath /Users/alice/Games +connect 198.51.100.20
    Loading /Users/alice/Games/CoD2/main/iw_00.iwd
    Loading /Users/Bob Smith/Games/CoD2/main/iw_01.iwd
    ^3Var^1gr^7: hello from me
    VARGR killed Mako with a Kar98k
    vargrson joined the game
    j\u{f6}rg^7 joined the game
    Mako: nice shot, ^2rook
    ----- R_Init: Mako's server Team Northwind -----
    [address omitted] resolved to [address omitted]
    CoD2x 1.4.6.8 started
    joined with consoleword and ^1console^7word
    tried word two
    tried shownword
    tried hatchword
    xy marks the spot
    last whole line

    """

    static let lastMinute = "The last minute of the game, form 1\nedition cod2x\n12.345 connection seconds=10.000 snapshots=200 rate=20.0 late=1 dropped=0 clock=2 ping=40 players=12\n19.158 error server reason=server-closed\n"
    static let serverLog = "Client 3 connecting with 50 challenge ping from 203.0.113.7:28960\nrcon from 203.0.113.7\nBad rcon: adminword\nsaid letmein aloud\nnyx: gg\n"

    static func fixture(_ root: URL) throws -> ProblemReportInput {
        let home = root.appendingPathComponent("home")
        try write(gameLog, "logs/game-2026-12-19T12-00-00.000Z-AAAAAAAA.log", in: home)
        try write("older session\n", "logs/game-2026-12-18T12-00-00.000Z-BBBBBBBB.log", in: home)
        // The second is not one that the game writes: it shows that the record passes the blanking like every log.
        try write(lastMinute, "logs/last-minute-1.log", in: home)
        try write("joinword 198.51.100.20:28960 /Users/alice/x vargr\n", "logs/last-minute-2.log", in: home)
        let servers = """
        [{"id":"one","name":"Iron Larks","joinPassword":"let me in","adminPassword":"adminword","port":28960,
          "downloadAddress":"https://host:hunter2@files.example/maps?token=hunter2","friendlyFire":true},
         {"id":"two","name":"Iron Larks","joinPassword":"","adminPassword":"joinword","port":28961,"downloadAddress":"","friendlyFire":false},
         {"id":"three","name":"../Vargr/room","joinPassword":"","adminPassword":"","port":28962,"downloadAddress":"","friendlyFire":false}]
        """
        try write(servers, "hosting/servers.json", in: home)
        try write(serverLog, "hosting/servers/one/logs/server-2026-12-19T12-00-00.000Z-CCCCCCCC.log", in: home)
        try write("second server\n", "hosting/servers/two/logs/server-2026-12-19T12-00-00.000Z-CCCCCCCC.log", in: home)
        try write("third server\n", "hosting/servers/three/logs/server-2026-12-19T12-00-00.000Z-DDDDDDDD.log", in: home)
        try write("""
        // Password to join, empty for an open server
        set g_password "letmein"
        set rcon_password "adminword"
        // set rcon_password "oldrcon"
        set sv_privatePassword privateword
        set sv_hostname "Iron Larks"
        seta sv_wwwBaseURL "https://host:hunter2@files.example/maps?token=hunter2"  // where players download from
        seta sv_other "https://host:hunter2@files.example/maps?key=hunter2"
        set g_gametype "sd"

        """, "hosting/servers/one/main/unbound_server.cfg", in: home)
        try write("set g_password \"\"\nset sv_hostname \"Iron Larks\"\n", "hosting/servers/two/main/unbound_server.cfg", in: home)
        try write("Reason: SIGSEGV\nCommand line: cod2 +connect 192.0.2.44\nPath: /Users/alice/Library/x\nconsole: vargr dropped by 192.0.2.44:28960\n]/password consoleword\n]set g_password word two; map mp_dawnville\n\"password\" is: \"shownword^7\" default: \"^7\"\n]\\rcon login \"hatchword\"\n]password xy\nframe 0 main\n",
                  "cod2x_crash.20261219.4242.log", in: home)
        try write("console from an older build\n", "main/console_mp.log", in: home)
        let config = """
        // generated by Call of Duty
        seta name "^3Var^7gr"
        seta password "clientword"
        seta sensitivity "2.35"
        bind F1 "connect 198.51.100.77:28960"
        bind F2 "rcon login bindword"
        bind F3 "set name kestrel"
        seta cl_hwid "x"
        // \(key)
        seta snd_volume "0.8"

        """
        try write(config, "main/players/Vargr/config_mp.cfg", in: home, encoding: .isoLatin1)
        try write("seta name \"J\u{f6}rg\"\nseta r_mode \"1280x720\"\n", "main/players/scrim/config_mp.cfg", in: home, encoding: .isoLatin1)
        try write("""
        {"advanced":"+set password launchword\\ncl_maxpackets 100\\n+set fs_extra /Users/alice/mods","fps":125,"resolution":"2560x1440","vsync":false,"volume":0.8}
        """, "launcher-settings.json", in: home)
        // Never in the report.
        try write("NEVERLIBRARY 198.51.100.20:28960", "launcher-library.json", in: home)
        try write("NEVERSHARED", "shared-setups.json", in: home)
        try write("NEVERSTEAM", "logs/steam-download.log", in: home)
        try write("NEVERCOMPANION", "main/players/Vargr/studio.json", in: home)
        try write("codkey=\(key)", "user/.cod2/preferences", in: root)
        // A link must not lead out of the launcher's folder.
        try write("NEVERLINKED", "elsewhere.txt", in: root)
        try FileManager.default.createSymbolicLink(at: home.appendingPathComponent("cod2_crash_1.txt"), withDestinationURL: root.appendingPathComponent("elsewhere.txt"))
        try write("archive", "alice/CoD2/main/iw_00.iwd", in: root)
        return ProblemReportInput(home: home, userHome: root.appendingPathComponent("alice").path, dataPath: root.appendingPathComponent("alice/CoD2").path,
                                  archives: ["iw_00.iwd", "iw_01.iwd"],
                                  details: ReportDetails(version: "0.5.2", build: "512", engines: ["CoD2x 1.4.6.8", "Original 1.3"], macOS: "27.0",
                                                         model: "MacBook Pro, Apple M4 Pro", shaders: "original", display: "2560 × 1440, macOS Full Screen"),
                                  renderer: "Metal", renderScale: 100, menusInstalled: true, keyStored: true)
    }

    static func main() throws {
        let root = URL(fileURLWithPath: CommandLine.arguments[1])
        let desktop = root.appendingPathComponent("Desktop")
        try FileManager.default.createDirectory(at: desktop, withIntermediateDirectories: true)
        let input = try fixture(root)
        if CommandLine.arguments.count > 2 { try measure(input); return }
        let now = Date(timeIntervalSince1970: 1_797_681_720)
        let target = desktop.appendingPathComponent(ProblemReportWords.fileName(stamp: ProblemReportWords.stamp(now, timeZone: TimeZone(identifier: "UTC")!)))
        check(target.lastPathComponent == "CoD2 Unbound problem report 2026-12-19 12.02.zip", "the file name carries the date and time")
        nonisolated(unsafe) var steps: [Int] = []
        let size = try ProblemReportBuilder.save(input, to: target, now: now, progress: { steps.append($0) })
        let archive = try Data(contentsOf: target)
        check(size == archive.count && steps == [0, 1, 2, 3, 4], "five steps in order, and the size is the file's")
        check(try FileManager.default.contentsOfDirectory(atPath: desktop.path) == [target.lastPathComponent], "nothing else is left beside the report")
        let entries = try ProblemReportZip.entries(archive)
        let files = Dictionary(uniqueKeysWithValues: entries.map { ($0.name, String(decoding: $0.data, as: UTF8.self)) })

        // MARK: What must not be in it
        for word in forbidden {
            let held = entries.filter { String(decoding: $0.data, as: UTF8.self).localizedCaseInsensitiveContains(word) && !(word == "vargr" && $0.name.hasPrefix("logs/game/")) || $0.name.localizedCaseInsensitiveContains(word) }.map(\.name)
            check(held.isEmpty, "nowhere in the report: \(word)\(held.isEmpty ? "" : " (in \(held.joined(separator: ", ")))")")
        }
        check(!files.values.contains { $0.contains("NEVER") }, "the server library, shared setups, Steam log, companion files and linked files stay out")

        // MARK: What must still be in it
        let log = files["logs/game/game-2026-12-19T12-00-00.000Z-AAAAAAAA.log"] ?? ""
        for line in ["CoD2 MP 1.3 build", "couldn't exec autoexec.cfg", "Loading ~/Games/CoD2/main/iw_00.iwd", "vargrson joined the game", "Mako: nice shot, ^2rook",
                     "----- R_Init: Mako's server Team Northwind -----", "[address omitted] resolved to [address omitted]", "CoD2x 1.4.6.8 started", "xy marks the spot", "last whole line"] {
            check(log.components(separatedBy: "\n").contains(line), "the game log keeps: \(line)")
        }
        check(log.contains("[name omitted]: hello from me") && log.contains("[name omitted] killed Mako with a Kar98k"), "the player's name is blanked with and without colours, and the line stays")
        check(!log.components(separatedBy: "\n").contains { $0.localizedCaseInsensitiveContains("vargr") && $0 != "vargrson joined the game" }, "only another player's longer name still holds those letters")
        let server = files["logs/servers/Iron Larks/server-2026-12-19T12-00-00.000Z-CCCCCCCC.log"] ?? ""
        check(server.contains("Client 3 connecting with 50 challenge ping from [address omitted]") && server.contains("nyx: gg"), "a hosted server's log keeps its lines without the players' addresses")
        check(files["logs/servers/Iron Larks 2/server-2026-12-19T12-00-00.000Z-CCCCCCCC.log"] == "second server\n", "a second server of the same name has its own folder")
        check(entries.contains { $0.data == Data("third server\n".utf8) && $0.name.hasPrefix("logs/servers/") } && !entries.contains { $0.name.contains("..") || $0.name.split(separator: "/").count > 4 },
              "a server's name can't lead out of its folder")
        check(files["logs/last-minute/last-minute-1.log"] == lastMinute && files["logs/last-minute/last-minute-2.log"] != nil, "what led up to an error goes in, word for word")
        check(!CrashReports.all(in: input.home, since: .distantPast).contains { $0.path.contains("last-minute") }, "and is not taken for a crash report, which could be sent")
        let crash = files["logs/crash/cod2x_crash.20261219.4242.log"] ?? ""
        check(crash.contains("Reason: SIGSEGV") && crash.contains("Path: ~/Library/x") && crash.contains("frame 0 main"), "a crash report keeps its reason and frames")
        check(files["logs/crash/console_mp.log"] == "console from an older build\n", "an older build's console log goes in")
        let config = files["settings/loadouts/[name omitted]/config_mp.cfg"] ?? ""
        check(config.contains("seta name \"[name omitted]\"") && config.contains("seta sensitivity \"2.35\"") && config.contains("seta snd_volume \"0.8\""), "a loadout keeps its settings and loses the name")
        check(config.contains("connect 198.51.100.77:28960"), "a loadout's own server bind keeps its address")
        check(files["settings/loadouts/scrim/config_mp.cfg"]?.contains("seta r_mode \"1280x720\"") == true, "every loadout goes in")
        let hosted = (try? JSONSerialization.jsonObject(with: Data((files["settings/hosting/servers.json"] ?? "").utf8))) as? [[String: Any]] ?? []
        check(hosted.count == 3 && hosted[0]["joinPassword"] as? String == "[password omitted]" && hosted[1]["joinPassword"] as? String == ""
              && hosted[0]["port"] as? Int == 28960 && hosted[0]["friendlyFire"] as? Bool == true, "the hosted servers stay readable JSON, and say whether a password is set")
        check((hosted.first?["downloadAddress"] as? String) == "https://files.example/maps", "a download address loses its sign-in details")
        let rules = files["settings/hosting/Iron Larks/unbound_server.cfg"] ?? ""
        check(rules.contains("set g_password \"[password omitted]\"") && rules.contains("set rcon_password \"[password omitted]\"") && rules.contains("set g_gametype \"sd\"")
              && rules.contains("// Password to join, empty for an open server"), "a server's config keeps everything but its passwords")
        check(rules.contains("seta sv_other \"https://files.example/maps\""), "a web address in a config loses its sign-in details too")
        check(files["settings/hosting/Iron Larks 2/unbound_server.cfg"]?.contains("set g_password \"\"") == true, "an open server's empty password stays empty")
        let settings = (try? JSONSerialization.jsonObject(with: Data((files["settings/launcher-settings.json"] ?? "").utf8))) as? [String: Any] ?? [:]
        check(settings["fps"] as? Int == 125 && (settings["advanced"] as? String)?.contains("cl_maxpackets 100") == true && (settings["advanced"] as? String)?.contains("~/mods") == true, "the launcher's settings keep their values")
        let facts = files["facts.txt"] ?? ""
        for line in ["CoD2 Unbound 0.5.2 (512)", "Renderer: Metal · Render scale: 100%", "CD key stored: yes", "Game folder: ~/CoD2", "Game archives: 1 of 2", "main/iw_00.iwd: 7 bytes", "main/iw_01.iwd: missing"] {
            check(facts.components(separatedBy: "\n").contains(line), "the facts say: \(line)")
        }
        let about = files["about-this-report.txt"] ?? ""
        check(Set(about.components(separatedBy: "\n")).isSuperset(of: Set(files.keys).subtracting(["about-this-report.txt"])), "about-this-report.txt lists every other file")
        for kind in ["Left out, for a possible key, password or command line: ", "Password blanked: ", "Your name in the game blanked: ", "Your account name in a folder path blanked: ", "Address blanked: "] {
            let count = about.components(separatedBy: "\n").first { $0.hasPrefix(kind) }.flatMap { Int($0.dropFirst(kind.count)) }
            check((count ?? 0) > 0, "it counts the blanked lines: \(kind)\(count ?? -1)")
        }

        // MARK: The quick pass over a log never skips a line the rules change
        var pass = ProblemReportBlanker(home: input.userHome, secrets: ["let me in", "Xy9"], names: ["^3Var^7gr", "J\u{f6}rg", "[TNW] Pike"])
        let tricky = gameLog.components(separatedBy: "\n") + serverLog.components(separatedBy: "\n") + CrashReporting.sensitiveWords.flatMap { word in
            ["a \(word) b", word.uppercased(), "x^1" + word.prefix(2) + "^7" + word.dropFirst(2)]
        } + ["xy9", "say Xy9.", "Let Me In", "l^1et me in", "[tnw] pike left", "V^1A^2R^3G^4R", "10.0.0.1", "at 10.0.0.1:28960", "udp://a.example/x", "[fe80::1]:28960",
             "/USERS/alice/x", "/Users/alice", "argv = a", "  Args: b", "CmdLine=c", "arguments: d", "command: e", "x +SETA name", "+exec a.cfg", "+demo b", "+connect c",
             "0000 0000-000000000000 0000", "0000000000000000 86d3", "\(key)x", "x\(key)", "(\(key))", "a.b.c.example resolved to nothing", "version 1.4.6.8", "HWID2: 1234", "Ser^1ial number: AB12", "machine-guid 12", "IP: fe80::1c2b%en0 (en0)", "IP: 2001:db8:0:0:0:0:0:8", "1.2.3", "", "^", "^^1", "J\u{f6}rg"]
        let skipped = tricky.filter { !pass.scans($0) && pass.line($0) != $0 }
        check(skipped.isEmpty, "every line a rule changes is sent to the rules (\(tricky.count) lines)\(skipped.isEmpty ? "" : ": \(skipped)")")
        check(!pass.scans("Sound file not found: weapons/kar98k_fire_01.wav in main/iw_07.iwd at 12 of 340") && !pass.scans("^2Mako^7: nice shot 1.25"), "an ordinary line is not")
        let long = String(repeating: "x ", count: 700) + "password hidden"
        check(pass.line(long) == ProblemReportBlanker.lineMark && !pass.config("bind x \"" + long + "\"").contains("hidden"), "a password word far along a long line is still seen")

        // MARK: A file that can't go in never stops the report
        var odd = input
        odd.dataPath = "/Volumes/\(key)/CoD2"
        try write("{not json", "launcher-settings.json", in: input.home)
        let locked = input.home.appendingPathComponent("logs/game-2026-12-18T12-00-00.000Z-BBBBBBBB.log")
        chmod(locked.path, 0)
        try write(String(repeating: "x", count: 99) + "\n" + String(repeating: String(repeating: "y", count: 99) + "\n", count: ProblemReportBuilder.logLimit / 100), "main/console_mp.log", in: input.home)
        let partial = try ProblemReportZip.entries(ProblemReportBuilder.gather(odd))
        let told = String(decoding: partial.first { $0.name == "about-this-report.txt" }?.data ?? Data(), as: UTF8.self)
        check(!partial.contains { $0.name == "facts.txt" } && told.contains("still looked like a CD key\nfacts.txt"), "a file that still holds something key-shaped is left out and listed")
        check(told.contains("Couldn’t be read\nsettings/launcher-settings.json\nlogs/game/\(locked.lastPathComponent)"), "files that can't be read are listed")
        let console = partial.first { $0.name == "logs/crash/console_mp.log" }?.data ?? Data()
        check(told.contains("Only the end of these logs is in this report\nlogs/crash/console_mp.log") && !console.contains(UInt8(ascii: "x")) && console.count <= ProblemReportBuilder.logLimit, "a log over the limit goes in from its end, and is listed")
        chmod(locked.path, 0o600)

        // MARK: Saving that fails
        func failure(_ target: URL, free: Int64? = nil, readBack: (URL) throws -> Data = ProblemReportBuilder.readBack) -> ProblemReportFailure? {
            do { _ = try ProblemReportBuilder.save(input, to: target, freeSpace: { free ?? ProblemReportBuilder.freeSpace($0) }, readBack: readBack); return nil }
            catch { return error as? ProblemReportFailure }
        }
        let full = failure(target, free: 10)
        if case .noSpace(let volume, let bytes) = full { check(!volume.isEmpty && bytes > 10, "too little space names the disk and what is needed") } else { check(false, "too little space names the disk and what is needed (\(String(describing: full)))") }
        check(ProblemReportFailure.noSpace(volume: "Macintosh HD", bytes: 1_800_000).message == "There isn’t enough space on “Macintosh HD”. Free up 2 MB, or choose another place.", "the space reason reads as on its board")
        check(ProblemReportBuilder.failure(code: ENOSPC, target: target, bytes: 5) == .noSpace(volume: (try? target.deletingLastPathComponent().resourceValues(forKeys: [.volumeLocalizedNameKey]))?.volumeLocalizedName ?? "", bytes: 5), "a disk that fills up while writing gives the same reason")
        let shared = root.appendingPathComponent("Shared")
        try FileManager.default.createDirectory(at: shared, withIntermediateDirectories: true, attributes: [.posixPermissions: 0o500])
        check(failure(shared.appendingPathComponent("a.zip")) == .cannotWrite(folder: "Shared"), "a folder that can't be written is named")
        chmod(shared.path, 0o700)
        check(failure(target, readBack: { var data = try ProblemReportBuilder.readBack($0); data[data.count / 2] ^= 1; return data }) == .checkFailed, "a file that reads back differently is refused")
        check(try Data(contentsOf: target) == archive && FileManager.default.contentsOfDirectory(atPath: desktop.path) == [target.lastPathComponent],
              "after every failure the earlier report is untouched and no unfinished file is left")

        // MARK: Cancel
        let done = DispatchSemaphore(value: 0)
        nonisolated(unsafe) var cancelled = 0
        for step in 0..<5 {
            Task.detached {
                do { _ = try ProblemReportBuilder.save(input, to: target, progress: { if $0 == step { withUnsafeCurrentTask { $0?.cancel() } } }) }
                catch is CancellationError { cancelled += 1 } catch {}
                done.signal()
            }
            done.wait()
        }
        check(cancelled == 5, "Cancel stops at every step")
        check(try Data(contentsOf: target) == archive && FileManager.default.contentsOfDirectory(atPath: desktop.path) == [target.lastPathComponent], "Cancel leaves no unfinished file and the earlier report as it was")

        print("Problem report: \(failures) failed")
        exit(failures == 0 ? 0 : 1)
    }

    /// `ProblemReportTests ROOT measure`: ten full session logs, to time the blanking.
    static func measure(_ input: ProblemReportInput) throws {
        let block = gameLog + String(repeating: "Sound file not found: weapons/kar98k_fire_01.wav in main/iw_07.iwd at 12 of 340\n", count: 400)
        for index in 0..<5 { try write(String(repeating: block, count: 4_000_000 / block.utf8.count), "logs/game-2026-12-2\(index)T12-00-00.000Z-MEASURE\(index).log", in: input.home) }
        let start = Date()
        nonisolated(unsafe) var marks: [String] = []
        let data = try ProblemReportBuilder.gather(input, progress: { marks.append("step \($0) at \(Date().timeIntervalSince(start))") })
        print(marks.joined(separator: "\n"), "\ngathered \(data.count) bytes in \(Date().timeIntervalSince(start)) s")
    }
}
