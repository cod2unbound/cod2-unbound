import Foundation

// Recordings in Library › Demos without a window: what the program demofacts answers, what the page and the
// rows make of it, and what happens when the program hangs, floods, crashes or stops halfway.

@main @MainActor struct RecordingPageTests {
    static var failures = 0, passes = 0
    static func check(_ condition: Bool, _ what: String) {
        if condition { passes += 1 } else { failures += 1; print("FAIL: \(what)") }
    }
    static var fixtures = URL(fileURLWithPath: "/"), scratch = URL(fileURLWithPath: "/")
    static let weapons = WeaponNames(["mp40_mp": "MP40", "thompson_mp": "Thompson", "luger_mp": "Luger"])
    /// The name the hanging program runs under, so its end can be seen.
    static let mark = "cod2-recording-test-\(ProcessInfo.processInfo.processIdentifier)"

    static func answer(_ name: String, status: Int32 = 0) throws -> RecordingProgram.Answer {
        .init(output: try Data(contentsOf: fixtures.appendingPathComponent(name)), status: status)
    }
    static func answer(json: String, status: Int32 = 0) -> RecordingProgram.Answer { .init(output: Data(json.utf8), status: status) }
    static func page(_ reading: RecordingReading) -> RecordingPage? { RecordingPage(reading, weapons: weapons) }
    static func script(_ name: String, _ body: String, shell: String = "/bin/sh") throws -> URL {
        let url = scratch.appendingPathComponent(name)
        try Data(("#!" + shell + "\n" + body + "\n").utf8).write(to: url)
        try FileManager.default.setAttributes([.posixPermissions: 0o755], ofItemAtPath: url.path)
        return url
    }

    static func main() async throws {
        fixtures = URL(fileURLWithPath: CommandLine.arguments[1])
        scratch = URL(fileURLWithPath: CommandLine.arguments[2])
        try answers(); try pages(); try numbers(); try saved(); try names()
        try await programs(); try await rows(); try await openPage(); mapClock(); try await mapPage(); try await mapPlans()
        if CommandLine.arguments.count > 4 {
            try await real(URL(fileURLWithPath: CommandLine.arguments[3]), folder: URL(fileURLWithPath: CommandLine.arguments[4]))
        } else { print("SKIP: the real program on real recordings (COD2_DEMOFACTS and COD2_RECORDINGS not set)") }
        print(failures == 0 ? "PASS: recording page (\(passes) checks)" : "FAIL: \(failures) of \(passes + failures) checks")
        exit(failures == 0 ? 0 : 1)
    }

    // MARK: The answer

    static func answers() throws {
        for name in ["original-sd", "cod2x-sd", "original-dm", "cod2x-dm", "original-bomb", "cod2x-bomb", "original-bomb.index", "original-mapchange", "cod2x-mapchange",
                     "original-nokillcam", "cod2x-nokillcam"] {
            if case .facts = RecordingReading(try answer(name + ".json")) { passes += 1 } else { check(false, "\(name) reads whole") }
        }
        let cut = try answer("state-cut.json")
        if case .stopsEarly = RecordingReading(cut) { passes += 1 } else { check(false, "a cut file stops early") }
        let long = String(decoding: cut.output, as: UTF8.self).replacingOccurrences(of: "\"stopped\":\"cut\"", with: "\"stopped\":\"limit\"")
        if case .tooLong = RecordingReading(answer(json: long)) { passes += 1 } else { check(false, "a file beyond the program's limits is too long") }
        // The list ends in the last round; the recording goes on, so neither the round nor the recording has that length.
        if let listed = page(RecordingReading(answer(json: long))), let last = listed.parts.last?.rounds.last {
            check(listed.facts == "Original 1.3 · 10 players" && listed.length == "4:35", "a list that ends early doesn't give the recording's length (\(listed.facts))")
            check(last.score == "–" && last.length == "–" && last.spoken == "Round \(last.id.number), not listed in full", "the round the list ends in")
            check(listed.parts.last?.rounds.dropLast().allSatisfy { $0.length != "–" } == true, "the rounds before it are whole")
        } else { check(false, "a list that ends early has a page") }
        check(RecordingReading(try answer("state-not-a-recording.json", status: 1)) == .cannotBeRead, "another kind of file cannot be read")
        let other = #"{"format":1,"readable":false,"stopped":"otherVersion","stopOffset":0,"edition":"original","version":"1.0","protocol":115}"#
        check(RecordingReading(answer(json: other, status: 1)) == .otherVersion("1.0"), "another version says which")
        check(RecordingReading(answer(json: other.replacingOccurrences(of: "1.0", with: ""), status: 1)) == .cannotBeRead, "another version without a number cannot be named")
        check(RecordingReading(nil) == .cannotBeRead, "no answer")
        let whole = try answer("original-dm.json"), text = String(decoding: whole.output, as: UTF8.self)
        check(text.contains("\"length\":329900"), "the fixture has the length the next cases change")
        let bad: [(String, RecordingProgram.Answer)] = [
            ("half of an answer", .init(output: whole.output.prefix(whole.output.count / 2), status: 0)),
            ("nothing", .init(output: Data(), status: 0)),
            ("exit status 2", .init(output: whole.output, status: 2)),
            ("a status that contradicts the answer", .init(output: whole.output, status: 1)),
            ("format 2", answer(json: text.replacingOccurrences(of: "\"format\":1", with: "\"format\":2"))),
            ("a header where the facts belong", try answer("cod2x-bomb.header.json")),
            ("a time beyond counting", answer(json: text.replacingOccurrences(of: "\"length\":329900", with: "\"length\":9223372036854775807"))),
            ("a time that is no number", answer(json: text.replacingOccurrences(of: "\"length\":329900", with: "\"length\":1e999"))),
        ]
        for (what, answer) in bad { check(RecordingReading(answer) == .cannotBeRead, "\(what) cannot be read") }
        check(RecordingHeader(try answer("cod2x-bomb.header.json")) == RecordingHeader(map: "mp_toujane", mode: "sd", server: "^3Harbor ^7Lantern"), "a header gives map, mode and server")
        check(RecordingHeader(try answer("state-not-a-recording.json", status: 1)) == nil, "no header from another kind of file")
        let path = #"{"format":1,"readable":true,"stopped":"header","map":"../../etc/x","mode":"sd","server":"x"}"#
        check(RecordingHeader(answer(json: path)) == nil, "a map name that is a path is refused")
    }

    // MARK: The page

    static func pages() throws {
        let sd = page(RecordingReading(try answer("original-sd.json")))!
        check(sd.title == "Toujane · Search & Destroy" && sd.facts == "Original 1.3 · 10 players · 15:49" && sd.server == "^3Harbor ^7Lantern", "title and facts: \(sd.title) | \(sd.facts)")
        check(sd.parts.count == 1 && sd.parts[0].rounds.count == 23, "an empty part after the last map is left out")
        check(sd.parts[0].rounds[4].score == "4 – 1" && sd.parts[0].rounds[5].score == "4 – 1", "a drawn round keeps the score")
        check(sd.parts[0].rounds[0].length == "0:25" && sd.parts[0].rounds[0].start == 10150, "a round's length and start")
        check(sd.killsTitle(nil) == "All rounds · 155 kills" && sd.killsTitle(.init(part: 0, number: 1)).hasPrefix("Round 1 · "), "the kill list's titles")
        check(sd.hasKillCams, "kill cams are noticed")
        let perRound = sd.parts[0].rounds.reduce(0) { $0 + sd.kills(in: $1.id)[0].kills.count }
        check(perRound + sd.parts[0].kills.filter { $0.round == nil }.count == 155, "every kill is in its round or in the warm-up")
        let players = sd.parts[0].teams.flatMap(\.players)
        check(sd.parts[0].teams.map(\.name) == ["Allies", "Axis"] && players.count == 10, "two sides, ten players")
        check(players.filter(\.madeRecording).map(\.name) == ["^2Scout"], "the player who recorded")
        let dm = page(RecordingReading(try answer("cod2x-dm.json")))!
        check(!dm.hasRounds && dm.killsTitle(nil) == "76 kills" && dm.facts == "CoD2x · 10 players · 5:29", "a mode without rounds: \(dm.facts)")
        check(dm.parts[0].teams.map(\.name) == [nil] && dm.parts[0].teams[0].players[0].score != nil, "a mode without sides")
        let maps = page(RecordingReading(try answer("original-mapchange.json")))!
        let counts = maps.parts.map { $0.teams.flatMap(\.players).count }
        check(maps.parts.map(\.mapName) == ["Toujane", "Carentan"] && maps.parts[1].rounds.map(\.id.number) == [1, 2, 3, 4], "two maps, each with rounds of its own")
        check(counts == [10, 7] && maps.facts == "Original 1.3 · 2 maps · 16 players · 4:57", "players of one map only: \(counts), \(maps.facts)")
        check(maps.players(in: .init(part: 1, number: 2)).map(\.id) == [1] && maps.players(in: nil).count == 2, "a round's players are its map's")
        let cut = page(RecordingReading(try answer("state-cut.json")))!
        check(cut.parts[0].rounds.last?.score == "Cut off" && cut.parts[0].rounds.last?.length == "0:12" && cut.length == "4:35", "the round the file ends in")
        try madeUp()
    }

    /// The numbers of original-named.json were counted by hand from the kill lines of the server's own log; the shots from
    /// the recorder's magazine in the recording. Shots of the others have no log to hold them against.
    static func numbers() throws {
        guard let page = page(RecordingReading(try answer("original-named.json"))), let part = page.parts.first else { return check(false, "the named recording has a page") }
        let players = part.teams.flatMap(\.players)
        func of(_ name: String) -> RecordingStatistics { players.first { $0.name == name }?.statistics ?? .init() }
        let own = of("Sgt. Morrow")
        check(own.kills == 9 && own.deaths == 0 && own.headShots == 1 && own.firstKills == 0 && own.bigRounds == 1 && own.teamKills == 0, "the recorder's numbers: \(own)")
        check(own.weapons == [.init(name: "Thompson", kills: 8), .init(name: "Head shot", kills: 1)] && own.weaponMissing, "the recorder's kills by weapon: \(own.weapons)")
        check(own.rounds.map(\.kills) == [2, 2, 1, 3, 0, 1] && own.rounds.map(\.word) == ["Lived", "Lived", "Lived", "Lived", "Lived", ""], "the recorder's rounds: \(own.rounds.map(\.spoken))")
        check(own.shots == .init(value: 287, atLeast: false) && own.grenades == .init(value: 0, atLeast: false), "the recorder's own shots")
        let hand: [(String, kills: Int, deaths: Int, first: Int)] = [("kestrel", 5, 2, 3), ("Aurora", 6, 5, 2), ("Quill", 2, 4, 0), ("Mako", 2, 3, 1), ("rook", 2, 5, 0), ("nyx", 5, 2, 0), ("Tamsin", 0, 4, 0), ("vargr", 1, 5, 0), ("PIKE", 3, 5, 0)]
        for (name, kills, deaths, first) in hand {
            let numbers = of(name)
            check(numbers.kills == kills && numbers.deaths == deaths && numbers.firstKills == first, "\(name): \(numbers.kills) kills, \(numbers.deaths) deaths, \(numbers.firstKills ?? -1) first kills")
            check(numbers.shots?.atLeast == true, "\(name): shots are at least")
        }
        check(of("Aurora").rounds.map(\.kills) == [0, 2, 0, 2, 0, 2] && of("Aurora").rounds.map(\.word) == ["Died", "Died", "Died", "Died", "Lived", "Died"], "Aurora's rounds: \(of("Aurora").rounds.map(\.spoken))")
        check(players.reduce(0) { $0 + $1.statistics.deaths } == part.kills.count && part.kills.count == 35, "every kill is somebody's death")
        check(part.rounds.map(\.why) == ["Eliminated", "Eliminated", "Eliminated", "Time ran out", "Time ran out", ""] && part.rounds[3].ended == "Axis won · time ran out", "why the rounds ended: \(part.rounds.map(\.ended))")
    }

    /// What Save Statistics writes: a table a spreadsheet reads as text and numbers, and JSON a program reads.
    static func saved() throws {
        check(RecordingExport.cell("=1+1") == "\"'=1+1\"" && RecordingExport.cell("  +1") == "\"  '+1\"" && RecordingExport.cell("a;-1") == "\"a;'-1\"" && RecordingExport.cell("x=1") == "\"x=1\"", "no name is a formula")
        let reading = RecordingReading(try answer("original-named.json"))
        guard let page = page(reading) else { return check(false, "the named recording has a page") }
        let table = RecordingExport.table.text(reading, page: page, recording: "a.dm_1").components(separatedBy: "\r\n")
        check(table.count == 12 && table[0].hasPrefix("\u{feff}\"Map\",\"Player\"") && table[11].isEmpty, "one row for each player")
        check(table.contains { $0 == "\"Toujane\",\"Sgt. Morrow\",\"Allies\",\"Yes\",,9,0,1,0,0,0,1,0,287,,0," }, "the recorder's row: \(table[1])")
        check(table.contains { $0.hasPrefix("\"Toujane\",\"Mako\",\"Allies\",\"\",,2,3,0,0,0,1,0,0,,") && $0.hasSuffix(",,") }, "another player's shots stand under at least")
        let json = RecordingExport.json.text(reading, page: page, recording: "a \"b\".dm_1")
        let read = try JSONSerialization.jsonObject(with: Data(json.utf8)) as? [String: Any]
        let map = (read?["maps"] as? [[String: Any]])?.first, players = map?["players"] as? [[String: Any]]
        check(read?["recording"] as? String == "a \"b\".dm_1" && (map?["kills"] as? [Any])?.count == 35 && (map?["rounds"] as? [Any])?.count == 6 && players?.count == 10, "the JSON is whole")
        if var facts = reading.facts {
            facts.chat = [.init(time: 100, team: true, text: "hello")]
            let withChat = RecordingExport.json.text(.facts(facts), page: page, recording: "file", includeChat: true)
            let saved = try JSONSerialization.jsonObject(with: Data(withChat.utf8)) as? [String: Any]
            check((saved?["chat"] as? [[String: Any]])?.first?["text"] as? String == "hello", "selected chat is exported")
            check(!RecordingExport.json.text(.facts(facts), page: page, recording: "file").contains("hello"), "ordinary export omits chat")
        }
        check(players?.first?["shots"] as? Int == 287 && players?.first?["shotsAtLeast"] is NSNull && players?.last?["shots"] is NSNull, "unknown is null")
    }

    /// Kinds of kills, half-time, no scoreboard, nobody killed: not in our recordings.
    static func madeUp() throws {
        func kill(_ time: Int, _ attacker: String, _ weapon: String = "null", _ way: String = "null", bomb: Bool = false) -> String {
            #"{"time":\#(time),"round":2,"victim":1,"victimTeam":"axis","attacker":\#(attacker),"attackerTeam":null,"weapon":null,"weaponName":\#(weapon),"way":\#(way),"withBomb":\#(bomb),"fromKillCam":false}"#
        }
        func made(_ kills: [String], recorder: Int = 0) -> RecordingPage {
            let players = #"[{"id":0,"name":"^2Alpha","team":"allies"},{"id":1,"name":"Bravo","team":"axis"},{"id":2,"name":"Watcher","team":"spectator"}]"#
            let rounds = #"[{"number":1,"start":0,"end":60000,"until":70000,"allies":3,"axis":9},{"number":2,"start":70000,"end":90000,"until":100000,"allies":9,"axis":4}]"#
            let part = #"{"map":"mp_harbor_night","mode":"sd","server":"","start":0,"end":4000000,"recorder":\#(recorder),"rounds":\#(rounds),"kills":[\#(kills.joined(separator: ","))],"killCams":[],"scoreboard":null}"#
            return page(RecordingReading(answer(json: #"{"format":1,"readable":true,"stopped":"end","edition":"original","version":"1.3","length":4000000,"players":\#(players),"parts":[\#(part)]}"#)))!
        }
        let kinds = made([kill(500, "0", #""thompson_mp""#), kill(75000, "0", "null", #""headShot""#), kill(76000, "0", "null", #""melee""#), kill(77000, "null", "null", #""fell""#),
                          kill(78000, "null", bomb: true), kill(79000, "1", "null", #""suicide""#), kill(80000, "null", "null", #""crushed""#), kill(81000, "0", "null", #""other""#),
                          kill(82000, "0"), kill(3_750_000, "0", #""raygun_mp""#)])
        let list = kinds.parts[0].kills
        check(list.map(\.weapon) == ["Thompson", "Head shot", "Melee", "Fell", "Bomb explosion", "Suicide", "Crushed", "Weapon not recorded", "Weapon not recorded", "raygun"],
              "weapons in words: \(list.map(\.weapon))")
        check(list.map(\.weaponMissing) == [false, true, true, false, false, false, false, true, true, false], "what is not recorded says so")
        check(list.map { $0.player != nil } == [true, true, true, false, false, true, false, true, true, true], "the world has no name")
        check(list[0].start == 0 && list[1].start == 73000, "a kill is watched from two seconds before it")
        check(list[9].time == "1:02:30" && list[9].spoken == "1 hour 2 minutes 30 seconds, Alpha killed Bravo, raygun", "an hour in: \(list[9].spoken)")
        check(list[1].spoken == "1 minute 15 seconds, Alpha killed Bravo, Head shot, weapon not recorded" && list[3].spoken == "1 minute 17 seconds, Bravo died, Fell", "whole sentences: \(list[1].spoken)")
        check(kinds.parts[0].rounds.map(\.score) == ["3 – 9", "9 – 4"], "after half-time the score follows the sides as the file says")
        check(kinds.title == "Harbor Night · Search & Destroy" && kinds.server.isEmpty && !kinds.hasKillCams, "a map of a mod, no server name")
        check(!kinds.parts[0].hasScoreboard && kinds.parts[0].teams.flatMap(\.players).map(\.name) == ["^2Alpha", "Bravo"], "no scoreboard: names only, no spectators")
        let watched = made([], recorder: 2), last = watched.parts[0].teams.last
        check(watched.killsTitle(nil) == "Kills" && watched.killCount == 0, "nobody killed")
        check(last?.name == nil && last?.players.first?.madeRecording == true && watched.facts.contains("2 players"), "a spectator who recorded is named but not counted")
    }

    // MARK: Names of strangers

    static func names() throws {
        check(RecordingText.plain("^1Red\u{202E}evil\n^7\u{200F}x\u{0007}") == "Redevilx", "direction and control characters go")
        check(RecordingText.runs("^1^2^3").isEmpty && RecordingText.runs(" \u{200B} ").isEmpty, "a name of nothing is nothing")
        let wide = String(repeating: "\u{1F0A1}W", count: 16)
        check(RecordingText.plain(wide) == wide, "32 wide characters stay whole")
        check(RecordingText.plain(String(repeating: "W", count: 5000)).count == RecordingText.nameLimit && RecordingText.plain(String(repeating: "W", count: 5000)).hasSuffix("…"), "a name has an end and says it was cut")
        check(RecordingText.plain("a" + String(repeating: "\u{0301}", count: 500)).unicodeScalars.count <= 3, "marks don't pile up")
        check(RecordingText.runs("^2Al^9pha^") == [ColorRun(text: "Al", code: 2), ColorRun(text: "pha^", code: 9)], "colours as in the server list")
        check(RecordingText.time(740_999) == "12:20" && RecordingText.time(-5) == "0:00" && RecordingText.time(3_600_000) == "1:00:00", "times")
        check(RecordingText.spokenTime(0) == "0 seconds" && RecordingText.spokenTime(61_000) == "1 minute 1 second", "spoken times")
        check(RecordingText.place(map: "mp_toujane", mode: "") == "Toujane" && RecordingText.place(map: "../x", mode: "sd") == "Unknown map · Search & Destroy", "places")
        var root = fixtures
        for _ in 0..<4 { root.deleteLastPathComponent() }
        let stock = try WeaponNames(data: Data(contentsOf: root.appendingPathComponent("launcher/Resources/WeaponNames.json")))
        check(stock.names.count == 42 && stock.names.keys.allSatisfy { $0.hasSuffix("_mp") }, "all 42 stock weapons have a name")
        check(stock.shown("KAR98K_mp") == "Kar98k" && stock.shown("shotgun_mp") == "M1897 Trench Gun", "stock weapons")
        check(stock.shown("^1x\u{202E}y_mp") == "xy" && stock.shown("_mp") == "_mp", "a mod's weapon")
    }

    // MARK: The program

    static func timed(_ body: () async -> RecordingProgram.Answer?) async -> (RecordingProgram.Answer?, Double) {
        let start = ContinuousClock.now, answer = await body()
        return (answer, (ContinuousClock.now - start) / .seconds(1))
    }
    static func hangingRuns() -> Bool {
        let process = Process(); process.executableURL = URL(fileURLWithPath: "/usr/bin/pgrep"); process.arguments = ["-f", mark]
        process.standardOutput = FileHandle.nullDevice
        do { try process.run() } catch { return false }
        process.waitUntilExit()
        return process.terminationStatus == 0
    }

    static func programs() async throws {
        let recording = scratch.appendingPathComponent("a recording's $(name).dm_1")
        try Data("x".utf8).write(to: recording)
        var short = RecordingProgram.Limits(); short.seconds = 1
        let limits = short
        func read(_ tool: URL, header: Bool = false, _ limits: RecordingProgram.Limits) async -> (RecordingProgram.Answer?, Double) {
            await timed { await RecordingProgram.read(recording, header: header, tool: tool, limits: limits) }
        }
        let (said, _) = await read(try script("arguments", #"printf '%s|' "$#" "$@"; exit 1"#), header: true, limits)
        check(said.map { String(decoding: $0.output, as: UTF8.self) } == "2|--header|\(recording.path)|" && said?.status == 1, "the path is one argument and the status comes back")
        let (much, _) = await read(try script("big", "/usr/bin/head -c 3000000 /dev/zero"), .init())
        check(much?.output.count == 3_000_000, "an answer larger than a pipe holds arrives whole")
        let hangs = try script("hangs", "trap '' TERM\nexec -a \(mark) /bin/sleep 60", shell: "/bin/bash")
        let (none, took) = await read(hangs, limits)
        check(none == nil && took > 0.9 && took < 3 && !hangingRuns(), "a program that hangs is ended at the limit (\(took) s)")
        let (closed, closedTook) = await read(try script("silent", "exec >&-\nexec /bin/sleep 5"), limits)
        check(closed == nil && closedTook < 3, "one that closes its output and stays is ended too (\(closedTook) s)")
        let (flood, floodTook) = await read(try script("floods", "exec /usr/bin/yes"), .init())
        check(flood == nil && floodTook < 10, "one that says too much is ended (\(floodTook) s)")
        let (crash, _) = await read(try script("crashes", "printf '{\"format\":1'\nkill -SEGV $$"), limits)
        check(crash == nil, "a crash is no answer")
        let (missing, _) = await read(scratch.appendingPathComponent("nothing"), limits)
        check(missing == nil, "a missing program is no answer")
        let task = Task { await read(hangs, .init()) }
        try await Task.sleep(for: .milliseconds(400))
        check(hangingRuns(), "the program runs while the page is open")
        task.cancel()
        let (cancelled, cancelTook) = await task.value
        check(cancelled == nil && cancelTook < 2 && !hangingRuns(), "leaving ends it at once (\(cancelTook) s)")
    }

    // MARK: The rows

    static var longest = Duration.zero, reading = false
    /// 200 files, a program that notes every start, one file it crashes on and one that is no recording.
    static func rows() async throws {
        let folder = scratch.appendingPathComponent("demos"), starts = scratch.appendingPathComponent("starts"), cache = scratch.appendingPathComponent("home/recording-headers.json")
        try FileManager.default.createDirectory(at: folder, withIntermediateDirectories: true)
        let tool = try script("header", """
        printf 'x' >> '\(starts.path)'
        case "$2" in
        *match-007.dm_1) kill -SEGV $$;;
        *match-008.dm_1) printf '{"format":1,"readable":false,"stopped":"notARecording","stopOffset":0}'; exit 1;;
        *) printf '{"format":1,"readable":true,"stopped":"header","map":"mp_toujane","mode":"sd","server":"^4Quarry Row"}';;
        esac
        """)
        func count() -> Int { (try? Data(contentsOf: starts).count) ?? 0 }
        func files() -> [RecordingFile] {
            ((try? FileManager.default.contentsOfDirectory(at: folder, includingPropertiesForKeys: nil)) ?? []).sorted { $0.path < $1.path }.map { RecordingFile(url: $0) }
        }
        for index in 0..<200 { try Data("demo \(index)".utf8).write(to: folder.appendingPathComponent(String(format: "match-%03d.dm_1", index))) }
        let model = RecordingsModel(tool: tool, cacheURL: cache, weapons: weapons)
        var changes = 0; model.headersChanged = { changes += 1 }
        let all = files(), start = ContinuousClock.now
        model.update(all)
        let listed = ContinuousClock.now - start
        check(listed < .milliseconds(200) && model.headers.isEmpty, "the list doesn't wait for the reading (\(listed))")
        // The main thread stays free while the files are read: the longest gap between two short waits.
        longest = .zero; reading = true
        let watch = Task { @MainActor in
            while reading { let before = ContinuousClock.now; try? await Task.sleep(for: .milliseconds(5)); longest = max(longest, ContinuousClock.now - before) }
        }
        await model.rowsFinished(); reading = false; await watch.value
        print("200 files read in \(ContinuousClock.now - start), longest gap on the main thread \(longest), \(changes) changes of the list")
        check(model.headers.count == 198 && count() == 200 && model.headers["match-000.dm_1"]?.server == "^4Quarry Row", "200 files are read once each (\(model.headers.count), \(count()))")
        check(changes < 100, "the list changes in steps (\(changes))")
        model.update(files()); await model.rowsFinished()
        check(count() == 200, "nothing is read twice, not even a file the program crashed on")
        let later = RecordingsModel(tool: tool, cacheURL: cache, weapons: weapons)
        later.update(files())
        check(later.headers.count == 198, "a later start knows them at once")
        await later.rowsFinished()
        check(count() == 201, "and tries only the one without an answer again (\(count()))")
        check(try FileManager.default.attributesOfItem(atPath: cache.path)[.posixPermissions] as? Int == 0o600, "the memory is private")
        try Data("another match".utf8).write(to: folder.appendingPathComponent("match-000.dm_1"))
        try FileManager.default.removeItem(at: folder.appendingPathComponent("match-001.dm_1"))
        later.update(files())
        check(later.headers["match-000.dm_1"] == nil && later.headers["match-001.dm_1"] == nil, "a changed file is not described by its old facts")
        await later.rowsFinished()
        check(count() == 202 && later.headers["match-000.dm_1"] != nil, "a changed file is read again")
        check(!String(decoding: try Data(contentsOf: cache), as: UTF8.self).contains("match-001"), "a deleted file is forgotten")
        try Data("not json".utf8).write(to: cache)
        let damaged = RecordingsModel(tool: tool, cacheURL: cache, weapons: weapons)
        damaged.update([]); await damaged.rowsFinished()
        check(damaged.headers.isEmpty, "a damaged memory starts again")
    }

    // MARK: The match from above

    static func mapClock() {
        let clock = MapClock(start: 1000, end: 9000, time: 2000)
        var steps = 0; clock.moved = { steps += 1 }
        clock.step(1); check(clock.time == 2000 && steps == 0, "a clock that stands still doesn't move")
        clock.play(); clock.step(5); clock.step(5.125)
        check(clock.playing && clock.exact == 2125 && clock.time == 2000, "it moves with the pictures, the lists behind it follow later (\(clock.exact), \(clock.time))")
        clock.step(5.375); check(clock.time == 2375, "four times a second (\(clock.time))")
        clock.step(65); check(clock.exact == 2625, "a minute behind another window is no minute of the match (\(clock.exact))")
        clock.change(speed: 1); clock.step(65.125); check(clock.speed == 2 && clock.exact == 2875, "twice as fast")
        for _ in 0..<9 { clock.change(speed: 1) }
        check(clock.speed == 8, "8× is the fastest")
        for _ in 0..<9 { clock.change(speed: -1) }
        check(clock.speed == 0.5, "½× the slowest")
        clock.seek(99_000); check(clock.time == 9000, "no further than the end")
        clock.toggle(); check(clock.time == 9000 && !clock.playing, "pausing keeps the moment")
        clock.toggle(); check(clock.time == 1000 && clock.playing, "playing from the end starts again")
        clock.set(speed: 8); clock.step(100); for index in 1...9 { clock.step(100 + Double(index) * 0.2) }
        check(!clock.playing && clock.time == 9000, "it stops at the end by itself")
    }

    static func mapPage() async throws {
        let folder = scratch.appendingPathComponent("map"), url = folder.appendingPathComponent("match.dm_1"), broken = folder.appendingPathComponent("broken")
        try FileManager.default.createDirectory(at: folder, withIntermediateDirectories: true)
        try Data("one".utf8).write(to: url)
        let tool = try script("facts-and-places", """
        [ "$1" = --places ] || exec /bin/cat '\(fixtures.path)/made-up-map.json'
        [ -e '\(broken.path)' ] && exit 1
        exec /bin/cat '\(fixtures.path)/made-up-map.places.json'
        """)
        let plan = MapPlan(try answer("made-up-map.plan.json"))
        let model = RecordingsModel(tool: tool, cacheURL: nil, weapons: weapons)
        var asked: [String] = []
        model.planOf = { asked.append($0); return $0 == "mp_old_mill" ? plan : nil }
        model.open(url); await model.pageFinished()
        check(model.page?.map == nil, "nobody asked for the map yet")
        try Data().write(to: broken)
        model.showMap()
        guard let map = model.page?.map else { check(false, "the map opens"); return }
        check(model.page?.side == .map && map.state == .reading, "the map opens before it is read")
        await map.finished()
        check(map.state == .failed && map.plans.isEmpty, "places that can't be read are said to be so")
        try FileManager.default.removeItem(at: broken)
        model.loadMap(); await map.finished()
        check(map.state == .ready && asked == ["mp_old_mill", "mp_second_mill"], "Try Again reads them (\(map.state), \(asked))")
        check(map.part == 0 && map.plan == plan && plan != nil && !map.hasNoPicture, "each map has its own picture")
        map.follow(1); let first = map.followed
        check(first != nil, "Down follows the first of the list")
        map.follow(-1); check(map.followed == nil, "before the first nobody is followed")
        map.followed = first; map.toggle(hidden: first!)
        check(map.followed == nil && map.hidden == [first!], "a hidden player isn't followed")
        map.followed = first; check(map.hidden.isEmpty, "a followed one isn't hidden")
        model.page?.round = .init(part: 1, number: 2); model.showMap()
        let second = map.facts.parts[1].rounds[1]
        check(map.clock.time == second.start && map.part == 1 && map.round == 2 && map.hasNoPicture, "the map opens at the chosen round, and a map without a picture says so")
        map.clock.seek(second.start + 700); model.showMap()
        check(map.clock.time == second.start + 700, "a moment in that round stays")
        map.previousRound(); check(map.round == 1 || map.clock.time == second.start, "Previous Round goes back")
        map.clock.play(); map.showHeat(true)
        check(!map.clock.playing && map.heat == .init(), "a heat map stands still")
        model.showMap(following: .init(part: 0, id: 0))
        check(map.heat == nil && map.followed == 0 && map.part == 0, "Show on the Map goes to the player's map")
        map.clock.play(); model.close()
        check(!map.clock.playing && model.page == nil, "leaving the page stops the clock")
    }

    static func mapPlans() async throws {
        let game = scratch.appendingPathComponent("game"), main = game.appendingPathComponent("main"), starts = scratch.appendingPathComponent("plan-starts")
        let cache = scratch.appendingPathComponent("plan-home/" + MapPlans.folder)
        try FileManager.default.createDirectory(at: main, withIntermediateDirectories: true)
        for name in ["iw_01.iwd", "iw_15.iwd", "localized_english_iw11.iwd", "localized_french_iw11.iwd", "notes.txt", ".hidden.iwd"] { try Data(name.utf8).write(to: main.appendingPathComponent(name)) }
        let tool = try script("plan", """
        printf '%s\\n' "$*" >> '\(starts.path)'
        case "$1" in *nothing*) exit 1;; *broken*) printf '{"format":1'; exit 0;; esac
        exec /bin/cat '\(fixtures.path)/made-up-map.plan.json'
        """)
        func lines() -> [String] { ((try? String(contentsOf: starts, encoding: .utf8)) ?? "").split(separator: "\n").map(String.init) }
        let sent = scratch.appendingPathComponent("sent.iwd")
        let plans = MapPlans(tool: tool, cache: cache, downloads: { [sent] })
        check(plans.archives(game.path).map(\.lastPathComponent) == ["iw_15.iwd", "iw_01.iwd", "localized_english_iw11.iwd", "sent.iwd"], "the game's archives come first, in its order")
        let one = await plans.plan("MP_Mill", dataPath: game.path)
        check(one != nil && lines().first?.hasPrefix("maps/mp/mp_mill.d3dbsp /") == true, "a map is drawn from the game's files")
        let again = await plans.plan("mp_mill", dataPath: game.path)
        check(again == one && lines().count == 1, "and only once")
        let kept = try FileManager.default.contentsOfDirectory(at: cache, includingPropertiesForKeys: nil)
        let rights = try FileManager.default.attributesOfItem(atPath: kept[0].path)[.posixPermissions] as? Int
        check(kept.count == 1 && rights == 0o600, "kept privately in the launcher's own folder")
        check(try FileManager.default.contentsOfDirectory(atPath: main.path).count == 6, "nothing is written into the game's folder")
        try Data("damaged".utf8).write(to: kept[0])
        let repaired = await plans.plan("mp_mill", dataPath: game.path)
        check(repaired == one && lines().count == 2, "a damaged one is drawn again")
        try Data("another".utf8).write(to: main.appendingPathComponent("iw_01.iwd"))
        _ = await plans.plan("mp_mill", dataPath: game.path)
        check(lines().count == 3, "other game files, another drawing")
        for name in ["mp_nothing", "mp_broken", "../mp_mill", "mp mill", "", String(repeating: "m", count: 80)] {
            let none = await plans.plan(name, dataPath: game.path)
            check(none == nil, "no picture for \(name)")
        }
        check(lines().count == 5, "a name that is none never reaches the program (\(lines().count))")
        let nowhere = await plans.plan("mp_mill", dataPath: "")
        check(nowhere == nil, "without a game there is no picture")
        for index in 0..<60 { try Data("{}".utf8).write(to: cache.appendingPathComponent("old-\(index).json")) }
        try Data("third".utf8).write(to: main.appendingPathComponent("iw_01.iwd"))
        _ = await plans.plan("mp_mill", dataPath: game.path)
        let left = try FileManager.default.contentsOfDirectory(atPath: cache.path).count
        check(left == MapPlans.mostKept, "only the newest are kept (\(left))")
    }

    // MARK: The open page

    static func openPage() async throws {
        let folder = scratch.appendingPathComponent("page"); try FileManager.default.createDirectory(at: folder, withIntermediateDirectories: true)
        let url = folder.appendingPathComponent("match.dm_1"); try Data("one".utf8).write(to: url)
        let tool = try script("facts", "exec /bin/cat '\(fixtures.path)/original-mapchange.json'")
        let model = RecordingsModel(tool: tool, cacheURL: nil, weapons: weapons)
        model.open(url)
        check(model.page?.reading == .loading && model.page?.content == nil, "a page opens before it is read")
        await model.pageFinished()
        check(model.page?.content?.parts.count == 2, "then shows its facts")
        model.moveRound(1); model.moveRound(1)
        check(model.page?.round == .init(part: 0, number: 2), "the arrow keys go through the rounds")
        for _ in 0..<20 { model.moveRound(1) }
        check(model.page?.round == .init(part: 1, number: 4), "to the last one of the last map")
        for _ in 0..<20 { model.moveRound(-1) }
        check(model.page?.round == nil, "and back to All rounds")
        model.moveKill(1); check(model.chosenKill?.id == 0, "the first kill")
        model.moveKill(-1); check(model.chosenKill?.id == 0, "stays the first")
        model.page?.side = .players; model.choose(round: .init(part: 0, number: 1))
        check(model.page?.side == .kills && model.page?.kill == nil, "choosing a round shows its kills")
        let renamed = folder.appendingPathComponent("final.dm_1"); try FileManager.default.moveItem(at: url, to: renamed)
        model.update([RecordingFile(url: renamed)])
        check(model.page?.file.url.lastPathComponent == "final.dm_1" && model.page?.content != nil, "a renamed recording keeps its page")
        model.update([])
        check(model.page == nil, "a deleted one closes it")
        let slow = RecordingsModel(tool: scratch.appendingPathComponent("hangs"), cacheURL: nil, weapons: weapons)
        slow.open(renamed); try await Task.sleep(for: .milliseconds(400))
        check(hangingRuns(), "a page's program runs"); slow.close()
        try await Task.sleep(for: .milliseconds(400))
        check(!hangingRuns(), "leaving the page ends its program")
    }

    // MARK: The real program

    static func real(_ tool: URL, folder: URL) async throws {
        let recordings = ((FileManager.default.enumerator(at: folder, includingPropertiesForKeys: nil)?.allObjects as? [URL]) ?? []).filter { $0.pathExtension == "dm_1" }
        check(recordings.count == 11, "eleven recordings (\(recordings.count))")
        for url in recordings.sorted(by: { $0.path < $1.path }) {
            let name = url.deletingPathExtension().lastPathComponent
            let header = RecordingHeader(await RecordingProgram.read(url, header: true, tool: tool))
            let reading = RecordingReading(await RecordingProgram.read(url, header: false, tool: tool))
            check(header.map { RecordingText.plain($0.server) } == "Harbor Lantern", "\(name): the first message")
            check(reading == RecordingReading(try answer(name + ".json")), "\(name): the same facts as its fixture")
        }
        print("The real program ran on \(recordings.count) recordings")
    }
}
