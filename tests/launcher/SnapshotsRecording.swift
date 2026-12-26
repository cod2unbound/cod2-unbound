import AppKit
import SwiftUI

// Review harness: the page of one recording (Recording and RecordingStates boards) and the rows that lead to it.
// The facts are the boards' own, put through the same reading as the program's answers. Every name is invented.

extension Snapshots {
    static let recordingScreens = ["library-recording", "library-recording-all", "library-recording-players", "library-recording-noscore", "library-recording-reading",
                                   "library-recording-cut", "library-recording-toolong", "library-recording-unread", "library-recording-version", "library-recording-norounds",
                                   "library-recording-nokills", "library-recording-maps", "library-recording-maps-players", "library-recording-names",
                                   "library-recording-one", "library-recording-other", "library-recording-one-norounds", "library-recording-save", "library-recording-save-json",
                                   "library-recording-map", "library-recording-map-reading", "library-recording-map-failed", "library-recording-map-follow", "library-recording-map-upper",
                                   "library-recording-map-heat", "library-recording-map-heat-side", "library-recording-map-kills", "library-recording-map-nopicture", "library-recording-map-two"]
    static let recordingLabels: [String: [String]] = [
        "library-recording": ["Back to Demos", "Toujane · Search & Destroy", "More actions", "Watch", "Round 7, Allies 4, Axis 3, bomb exploded, 2 minutes 22 seconds", "Watch from round 7",
                              "12 minutes 20 seconds, vargr killed kestrel, M1 Garand", "Watch from 12:20", "Kills", "Players"],
        "library-recording-players": ["Sgt. Morrow, made this recording, score 21, 11 kills, 1 death, 2 head shots, 3 first kills, 0 rounds with 3 or more kills"],
        "library-recording-noscore": ["Sgt. Morrow, made this recording, 11 kills, 1 death, 2 head shots, 3 first kills, 0 rounds with 3 or more kills"],
        "library-recording-one": ["Back to all players", "Round 7, 1 kill, died", "MP40, 3 kills"],
        "library-recording-save": ["Kind of file", "Save…", "Cancel"],
        "library-recording-reading": ["Reading the recording…"],
        "library-recording-map": ["The map from above with the players of this moment", "Match", "Heat Map", "Time", "Play", "5 seconds back", "Speed", "Keys", "Watch From Here", "Larger", "Whole Map"],
        "library-recording-map-heat": ["The map from above with a heat map", "Rounds", "What to add up", "Everyone"],
        "library-recording-map-reading": ["Reading where everyone was…"],
        "library-recording-map-failed": ["Try Again"],
        "library-recording-unread": ["Try to Watch", "old_match.dm_1"],
        "library-recording-norounds": ["13 kills"],
    ]
}

@MainActor enum RecordingPreview {
    static let file = "toujane_sd_1110_2114.dm_1", deathmatch = "carentan_dm_1110.dm_1", unread = "old_match.dm_1"

    /// The Demos list of the Library board.
    static func seedList(_ model: LauncherModel) {
        model.media = [(file, 10, 21, 14, 9_200_000), ("carentan_tdm_1108_2240.dm_1", 8, 22, 40, 4_800_000),
                       ("Iron Larks, semi-final, second map.dm_1", 4, 19, 18, 12_600_000), ("matmata_old.dm_1", 2, 20, 2, 2_000_000)].map { entry(model, $0, day: $1, $2, $3, bytes: $4) }
        model.recordings.preview(headers: [
            file: .init(map: "mp_toujane", mode: "sd", server: "^4Northern^7 Lights | Public"),
            "carentan_tdm_1108_2240.dm_1": .init(map: "mp_carentan", mode: "tdm", server: "^2Sunday^7 Rifles · EU"),
            "Iron Larks, semi-final, second map.dm_1": .init(map: "mp_leningrad", mode: "sd", server: "^5Night^7 Sessions, the weekly cup server of Team Northwind and friends, all welcome after eight")])
    }
    private static func date(_ day: Int, _ hour: Int, _ minute: Int) -> Date {
        Calendar(identifier: .gregorian).date(from: DateComponents(year: 2026, month: 11, day: day, hour: hour, minute: minute)) ?? Date()
    }
    private static func entry(_ model: LauncherModel, _ name: String, day: Int, _ hour: Int, _ minute: Int, bytes: Int) -> MediaEntry {
        MediaEntry(url: model.home.appendingPathComponent("main/demos/" + name), facts: MediaFacts(name: name, date: date(day, hour, minute), bytes: bytes))
    }

    /// Sets up one of `recordingScreens`; false for any other name.
    static func show(_ screen: String, _ model: LauncherModel) -> Bool {
        guard Snapshots.recordingScreens.contains(screen) else { return false }
        model.page = .library; model.libraryTab = .demos
        let state = String(screen.dropFirst("library-recording".count).drop { $0 == "-" })
        let name = state == "unread" ? unread : ["norounds", "nokills", "one-norounds"].contains(state) ? deathmatch : file
        let bytes = [("cut", 5_900_000), ("norounds", 1_100_000), ("nokills", 400_000)].first { $0.0 == state }?.1 ?? 9_200_000
        model.media.insert(entry(model, name, day: 10, 21, 14, bytes: bytes), at: 0)
        model.recordings.preview(headers: [:])
        let round7 = RecordingPage.Round.ID(part: 0, number: 7)
        func open(_ reading: RecordingReading, round: RecordingPage.Round.ID? = round7, kill: String? = nil, side: RecordingsModel.Side = .kills) {
            model.recordings.preview(open: RecordingFile(url: model.media[0].url, bytes: bytes, modified: date(10, 21, 14).timeIntervalSince1970), reading: reading)
            model.recordings.page?.round = round; model.recordings.page?.side = side
            if let kill { model.recordings.page?.kill = model.recordings.page?.content?.parts.flatMap(\.kills).first { $0.time == kill }?.id }
        }
        switch state {
        case "all": open(match(), round: nil)
        case "players": open(match(), side: .players)
        case "noscore": open(match(scoreboard: false), side: .players)
        case "reading": open(.loading, round: nil)
        case "cut": open(match(stopped: "cut"), kill: "12:20")
        case "toolong": open(match(stopped: "limit"), kill: "12:20")
        case "unread": open(.cannotBeRead, round: nil)
        case "version": open(.otherVersion("1.0"), round: nil)
        case "norounds": open(freeForAll(kills: true), round: nil, kill: "0:38")
        case "nokills": open(freeForAll(kills: false), round: nil)
        case "maps": open(twoMaps(), round: nil)
        case "maps-players": open(twoMaps(), round: nil, side: .players)
        case "one": open(match(), round: nil, side: .players); model.recordings.page?.player = .init(part: 0, id: 0)
        case "other": open(match(), round: nil, side: .players); model.recordings.page?.player = .init(part: 0, id: 1)
        case "one-norounds": open(freeForAll(kills: true), round: nil, side: .players); model.recordings.page?.player = .init(part: 0, id: 2)
        case "save", "save-json":
            open(match(), round: nil)
            model.recordings.statisticsKind = state == "save" ? .table : .json
            model.recordings.savesStatistics = true
        case "names": open(match(hostile: true), kill: "12:20")
        case _ where state.hasPrefix("map-") || state == "map": seedMap(model, String(state.dropFirst(4)))
        default: open(match(), kill: "12:20")
        }
        return true
    }

    // MARK: The match from above

    /// The made-up match of recording_map_fixture.py. COD2_RECORDING_MAP names another one on this Mac, as the path its
    /// three answers have in common (….json, ….places.json, ….plan.json), and COD2_RECORDING_MAP_TIME a moment of it.
    static func seedMap(_ model: LauncherModel, _ state: String) {
        let given = ProcessInfo.processInfo.environment
        let base = given["COD2_RECORDING_MAP"] ?? URL(fileURLWithPath: #filePath).deletingLastPathComponent().appendingPathComponent("fixtures/recordings/made-up-map").path
        func answer(_ end: String) -> RecordingProgram.Answer? { (try? Data(contentsOf: URL(fileURLWithPath: base + end))).map { .init(output: $0, status: 0) } }
        let reading = RecordingReading(answer(".json"))
        guard let facts = reading.facts, let places = RecordingPlaces.read(answer(".places.json"), parts: facts.parts) else { return }
        model.recordings.preview(open: RecordingFile(url: model.media[0].url, bytes: 9_200_000, modified: date(10, 21, 14).timeIntervalSince1970), reading: reading)
        model.recordings.showMap()
        guard let map = model.recordings.page?.map else { return }
        if state == "reading" { return }
        if state == "failed" { map.preview(nil, plans: [:]); return }
        let plan = state == "nopicture" ? nil : MapPlan(answer(".plan.json"))
        map.preview(places, plans: Dictionary(uniqueKeysWithValues: places.indices.map { ($0, $0 == 0 ? plan : nil) }))
        map.clock.seek(given["COD2_RECORDING_MAP_TIME"].flatMap(Int.init) ?? (state == "two" ? facts.parts.last!.start + 9000 : 9000))
        switch state {
        case "follow": map.followed = map.moment?.everyone.first
        case "upper": map.upper = true
        case "heat": map.showHeat(true)
        case "heat-side": map.showHeat(true); map.heat?.of = map.moment?.everyone.last.map { .player($0) } ?? .everyone
        case "kills": map.showHeat(true); map.heat?.kind = .kills
        default: break
        }
    }

    // MARK: The boards' facts

    private static let names = ["Sgt. Morrow", "vargr", "Mako", "PIKE", "rook", "kestrel", "IRON-LARKS.Quartermaster of the North", "nyx", "Tamsin", "Aurora", "Moss"]
    private static func id(_ name: String) -> Any { names.firstIndex(of: name) as Any? ?? NSNull() }
    private static func players(hostile: Bool = false, teams: Bool = true) -> [[String: Any]] {
        names.prefix(10).enumerated().map { index, name in
            // Thirty-two wide characters, text from right to left with a direction override, colours only, marks piled up.
            let bad = [1: String(repeating: "W", count: 32), 5: "\u{05D0}\u{05D1}\u{05D2} \u{202E}abc \u{05D3}", 7: "^1^2", 8: "T" + String(repeating: "\u{0301}\u{0323}", count: 20) + "am", 9: "^1Aur^3ora"]
            return ["id": index, "name": hostile ? bad[index] ?? name : name, "team": !teams ? "none" : index < 5 ? "allies" : "axis"]
        }
    }
    private static func kill(_ time: String, _ player: String, _ what: String, _ killed: String, round: Int?) -> [String: Any] {
        let parts = time.split(separator: ":").compactMap { Int($0) }
        let way = ["Head shot": "headShot", "Melee": "melee", "Fell": "fell"][what]
        return ["time": (parts[0] * 60 + parts[1]) * 1000, "round": round as Any? ?? NSNull(), "victim": id(killed), "victimTeam": round == nil ? "none" : (names.firstIndex(of: killed) ?? 0) < 5 ? "allies" : "axis", "attacker": id(player), "attackerTeam": NSNull(),
                "weaponName": way == nil && what != "bomb" ? what : NSNull(), "way": way as Any? ?? NSNull(), "withBomb": what == "bomb"]
    }
    private static let scores = [(0, 21, 9), (1, 18, 11), (2, 14, 12), (3, 11, 13), (4, 9, 12), (5, 19, 13), (6, 13, 14), (7, 12, 14), (8, 10, 15), (9, 7, 17)]
    private static func board(_ show: Bool, teams: Bool = true) -> Any {
        !show ? NSNull() : ["rows": scores.map { ["player": $0.0, "team": !teams ? "none" : $0.0 < 5 ? "allies" : "axis", "score": $0.1, "deaths": $0.2] }]
    }
    private static let table = [(1, 0, 98), (1, 1, 121), (2, 1, 74), (2, 2, 133), (3, 2, 88), (4, 2, 109), (4, 3, 142), (5, 3, 81), (5, 4, 97), (6, 4, 115), (6, 5, 69), (7, 5, 94), (8, 5, 69)]
    /// The boards' thirteen rounds from `start`, about six seconds apart.
    private static func rounds(_ count: Int = 13, from start: Int = 0, cut: Int? = nil) -> [[String: Any]] {
        var time = start
        return table.prefix(count).enumerated().map { index, row in
            let begin = time, end = begin + row.2 * 1000, last = index == count - 1 && cut != nil
            time = end + 6000
            let axis = row.1 > (index == 0 ? 0 : table[index - 1].1), how = [6: "exploded", 12: "defused"][index] ?? "eliminated"
            return ["winner": last ? NSNull() : axis ? "axis" : "allies", "how": last ? NSNull() : how, "startSeen": true, "played": last ? [] : Array(0..<10),
                    "number": index + 1, "start": begin, "end": last ? NSNull() : end, "until": last ? begin + (cut ?? 0) : time, "allies": last ? NSNull() : row.0, "axis": last ? NSNull() : row.1]
        }
    }
    private static let seventh = [("11:09", "Mako", "m1garand_mp", "Aurora"), ("11:26", "Tamsin", "Head shot", "rook"), ("11:41", "kestrel", "kar98k_mp", "Mako"), ("11:58", "Sgt. Morrow", "thompson_mp", "PIKE"),
                                  ("12:20", "vargr", "m1garand_mp", "kestrel"), ("12:33", "nyx", "Melee", "PIKE"), ("12:38", "IRON-LARKS.Quartermaster of the North", "frag_grenade_american_mp", "Sgt. Morrow"),
                                  ("12:44", "", "bomb", "vargr")]
    /// All of the recorder's own, and what the server sent of one other.
    private static let fired: [[String: Any]] = [["round": 1, "player": 0, "shots": 148, "grenades": 9], ["round": 5, "player": 1, "shots": 52, "grenades": 1]]
    private static func part(_ map: String, _ mode: String, _ start: Int, _ end: Int, rounds: [[String: Any]], kills: [[String: Any]], board: Any, killCams: Bool = false) -> [String: Any] {
        ["map": map, "mode": mode, "server": "^4Northern^7 Lights | Public", "start": start, "end": end, "recorder": 0, "rounds": rounds, "kills": kills,
         "killCams": killCams ? [[start, start + 1]] : [], "scoreboard": board, "fired": fired]
    }
    private static func read(_ stopped: String, edition: String = "original", length: Int, players: [[String: Any]], parts: [[String: Any]]) -> RecordingReading {
        let answer: [String: Any] = ["format": 1, "readable": true, "stopped": stopped, "edition": edition, "version": edition == "cod2x" ? "1.4.6.8" : "1.3", "length": length, "players": players, "parts": parts]
        guard let output = try? JSONSerialization.data(withJSONObject: answer) else { return .cannotBeRead }
        return RecordingReading(.init(output: output, status: 0))
    }
    private static func match(stopped: String = "end", scoreboard: Bool = true, hostile: Bool = false) -> RecordingReading {
        let whole = stopped == "end", list = whole ? rounds() : rounds(9, cut: 41_000)
        let length = whole ? 1_290_000 : (list.last?["until"] as? Int ?? 0)
        // A few kills in the other rounds, so that All rounds has a list worth scrolling.
        var kills: [[String: Any]] = []
        for (index, round) in list.enumerated() {
            guard let number = round["number"] as? Int, let start = round["start"] as? Int else { continue }
            if number == 7 { kills += seventh.map { kill($0.0, $0.1, $0.2, $0.3, round: 7) }; continue }
            kills += (0..<4).map { step in
                let time = start / 1000 + 9 + step * 7
                return kill("\(time / 60):\(time % 60)", names[(index + step) % 5], ["mp40_mp", "thompson_mp", "Head shot", "kar98k_mp"][step], names[5 + (index + step * 2) % 5], round: number)
            }
        }
        return read(stopped, length: length, players: players(hostile: hostile), parts: [part("mp_toujane", "sd", 0, length, rounds: list, kills: kills, board: board(scoreboard), killCams: true)])
    }
    private static func freeForAll(kills: Bool) -> RecordingReading {
        let list = [("0:21", "nyx", "kar98k_mp", "rook"), ("0:38", "Sgt. Morrow", "m1garand_mp", "nyx"), ("0:52", "Tamsin", "Head shot", "Sgt. Morrow"), ("1:07", "kestrel", "mp40_mp", "Tamsin"),
                    ("1:16", "", "Fell", "rook"), ("1:40", "Mako", "thompson_mp", "kestrel"), ("1:58", "nyx", "Melee", "Mako"), ("2:12", "Sgt. Morrow", "m1garand_mp", "nyx"),
                    ("2:31", "rook", "ppsh_mp", "Tamsin"), ("2:44", "kestrel", "mp40_mp", "Sgt. Morrow"), ("3:02", "Tamsin", "kar98k_mp", "kestrel"), ("3:19", "Mako", "frag_grenade_american_mp", "nyx"),
                    ("3:27", "nyx", "kar98k_mp", "Mako")].map { kill($0.0, $0.1, $0.2, $0.3, round: nil) }
        let length = kills ? 214_000 : 51_000, some = players(teams: false).filter { [0, 2, 4, 5, 7, 8].contains($0["id"] as? Int ?? -1) }
        return read("end", edition: "cod2x", length: length, players: some, parts: [part("mp_carentan", "dm", 0, length, rounds: [], kills: kills ? list : [], board: NSNull())])
    }
    private static func twoMaps() -> RecordingReading {
        let first = rounds(3), change = 340_000, second = rounds(4, from: change)
        let kills = [("0:41", "vargr", "m1garand_mp", "kestrel", 1), ("2:30", "nyx", "Head shot", "Mako", 2), ("4:20", "Tamsin", "kar98k_mp", "rook", 3)].map { kill($0.0, $0.1, $0.2, $0.3, round: $0.4) }
        let later = [("6:10", "Sgt. Morrow", "thompson_mp", "Aurora", 1), ("8:02", "kestrel", "Melee", "PIKE", 2), ("10:20", "Mako", "luger_mp", "nyx", 3), ("12:01", "nyx", "mp40_mp", "vargr", 4)]
            .map { kill($0.0, $0.1, $0.2, $0.3, round: $0.4) }
        return read("end", length: 800_000, players: players(), parts: [part("mp_toujane", "sd", 0, change, rounds: first, kills: kills, board: board(true)),
                                                                       part("mp_carentan", "sd", change, 800_000, rounds: second, kills: later, board: NSNull())])
    }
}

/// The page driven by the keyboard and by VoiceOver in a real window: `--suite recording-page`.
@MainActor enum RecordingChecks {
    /// What a press on a recording's row does with VoiceOver: `--suite recording-press`; its window is never shown.
    static func press(output: URL) async -> Bool {
        let model = LauncherModel(snapshot: true)
        model.preview("library-demos")
        let host = NSHostingView(rootView: Snapshots.root(model, dark: true, glass: false, screen: "library-demos"))
        let window = NSWindow(contentRect: NSRect(x: 0, y: 0, width: 1440, height: 900), styleMask: [.borderless], backing: .buffered, defer: true)
        window.isReleasedWhenClosed = false; window.contentView = host
        host.layoutSubtreeIfNeeded()
        AccessibilityTree.wake(window)
        try? await Task.sleep(for: .milliseconds(700))
        guard let row = AccessibilityTree.elements(of: window).first(where: { $0.role == "AXButton" && $0.label.hasPrefix("Demo " + RecordingPreview.file) }) else {
            print("FAIL: VoiceOver finds no row for the recording"); return false
        }
        model.selectedMedia = nil
        guard AccessibilityTree.perform("Select", on: row) else { print("FAIL: the row has no action to select it"); return false }
        try? await Task.sleep(for: .milliseconds(200))
        guard model.selectedMedia?.lastPathComponent == RecordingPreview.file, model.recordings.page == nil else { print("FAIL: Select did more or less than select the recording"); return false }
        guard AccessibilityTree.press(row) else { print("FAIL: the row can't be pressed"); return false }
        try? await Task.sleep(for: .milliseconds(200))
        guard model.recordings.page?.file.url.lastPathComponent == RecordingPreview.file, !window.isVisible else { print("FAIL: a press on the row did not open the recording's page"); return false }
        print("PASS: with VoiceOver a press on a recording's row opens its page, and Select selects it")
        return true
    }
    /// The match from above by its keys and by VoiceOver, and what playing costs: `--suite recording-map`.
    static func map(output: URL) async -> Bool {
        let model = LauncherModel(snapshot: true)
        model.preview("library-demos")
        let window = await Snapshots.show(model: model, dark: true, glass: true)
        defer { window.orderOut(nil); window.close() }
        AccessibilityTree.wake(window)
        var passed = true
        func check(_ condition: Bool, _ what: String) { if !condition { passed = false; print("FAIL: \(what)") } }
        func settle(_ milliseconds: Int = 300) async { try? await Task.sleep(for: .milliseconds(milliseconds)) }
        func element(_ role: String, _ label: String) -> AccessibilityTree.Element? { AccessibilityTree.elements(of: window).first { $0.role == role && $0.label.hasPrefix(label) } }
        func key(_ code: UInt16, _ characters: String, _ modifiers: NSEvent.ModifierFlags = []) async { ConfigsPreview.press(window, keyCode: code, characters: characters, modifiers: modifiers); await settle(150) }
        func arrow(_ code: UInt16) async { ConfigsPreview.pressArrow(window, keyCode: code); await settle(150) }

        RecordingPreview.seedMap(model, "reading"); await settle(500)
        RecordingPreview.seedMap(model, "ready"); await settle(800)
        guard let map = model.recordings.page?.map, let moment = map.moment else { print("FAIL: the map did not open"); return false }
        let clock = map.clock, begin = clock.time
        await arrow(124); check(clock.time == begin + 5000, "Right goes 5 seconds on (\(clock.time - begin))")
        await arrow(123); check(clock.time == begin, "Left goes 5 seconds back")
        await arrow(125); check(map.followed != nil, "Down follows a player")
        await arrow(126); check(map.followed == nil, "Up from the first follows nobody")
        await key(24, "+", .shift); check(clock.speed == 2, "Plus is faster")
        await key(27, "-"); check(clock.speed == 1, "Minus is slower")
        await key(49, " "); check(clock.playing, "Space plays"); await settle(700)
        await key(49, " "); check(!clock.playing && clock.exact > Double(begin) + 500, "Space pauses, and the match went on (\(clock.exact - Double(begin)))")
        model.gameRunning = true
        await key(36, "\r"); check(model.mediaMessage == "Close the game before watching a recording.", "Return watches from here")
        model.gameRunning = false; model.mediaMessage = nil; model.mediaError = false

        let spoken = AccessibilityTree.elements(of: window)
        for (role, label) in [("AXButton", "Play"), ("AXSlider", "Time"), ("AXButton", "Larger"), ("AXButton", "Whole Map"), ("AXButton", "Keys"), ("AXButton", "Watch From Here")] {
            check(spoken.contains { $0.role == role && $0.label.hasPrefix(label) }, "VoiceOver finds \(label)")
        }
        for mark in moment.players(at: clock.time) {
            let name = map.plain[mark.player] ?? ""
            check(spoken.contains { $0.role == "AXButton" && $0.label.hasPrefix(name + ",") }, "VoiceOver reads how it is with \(name)")
        }
        if let first = moment.everyone.first, let hide = element("AXButton", "Hide " + (map.plain[first] ?? "")) {
            _ = AccessibilityTree.press(hide); await settle()
            check(map.hidden == [first], "a player can be hidden"); map.hidden = []
        } else { check(false, "VoiceOver finds no way to hide a player") }
        if !passed { for one in spoken { print("  \(one.role) \(one.label)") } }

        // What playing costs, and that a map that stands still costs nothing.
        var pictures = 0, last = 0.0, longest = 0.0
        let moved = clock.moved
        clock.moved = { let now = ProcessInfo.processInfo.systemUptime; if last > 0 { longest = max(longest, now - last) }; last = now; pictures += 1; moved() }
        func spent() -> Double {
            var usage = rusage(); getrusage(RUSAGE_SELF, &usage)
            return Double(usage.ru_utime.tv_sec + usage.ru_stime.tv_sec) + Double(usage.ru_utime.tv_usec + usage.ru_stime.tv_usec) / 1e6
        }
        let still = spent(); await settle(3000)
        let idle = spent() - still
        check(pictures == 0 && idle < 0.15, "a map that stands still draws nothing (\(pictures) pictures, \(idle) s)")
        for speed in [1.0, 8.0] {
            clock.set(speed: speed); clock.play(); await settle(500)
            (pictures, last, longest) = (0, 0, 0)
            let before = spent(), start = ProcessInfo.processInfo.systemUptime
            await settle(5000)
            let cost = spent() - before, time = ProcessInfo.processInfo.systemUptime - start
            clock.pause()
            print(String(format: "at %.0f times: %d pictures in %.1f s, %.2f ms of processor each, longest gap %.1f ms", speed, pictures, time, cost * 1000 / Double(max(1, pictures)), longest * 1000))
        }
        print(String(format: "standing still for 3 s: %.0f ms of processor", idle * 1000))
        if passed { print("PASS: the match from above answers its keys, reads its players and rests when it stands still") }
        return passed
    }
    static func run(output: URL) async -> Bool {
        let model = LauncherModel(snapshot: true)
        model.preview("library-demos")
        let window = await Snapshots.show(model: model, dark: true, glass: true)
        defer { window.orderOut(nil); window.close() }
        AccessibilityTree.wake(window)
        var passed = true
        func check(_ condition: Bool, _ what: String) { if !condition { passed = false; print("FAIL: \(what)") } }
        func settle(_ milliseconds: Int = 300) async { try? await Task.sleep(for: .milliseconds(milliseconds)) }
        func element(_ role: String, _ label: String) -> AccessibilityTree.Element? { AccessibilityTree.elements(of: window).first { $0.role == role && $0.label.hasPrefix(label) } }
        func key(_ code: UInt16, _ characters: String, _ modifiers: NSEvent.ModifierFlags = []) async { ConfigsPreview.press(window, keyCode: code, characters: characters, modifiers: modifiers); await settle() }
        func arrow(_ code: UInt16) async { ConfigsPreview.pressArrow(window, keyCode: code); await settle(150) }
        /// The harness's model has no files, so what the page would read is set once it is open.
        func fill() async {
            guard model.recordings.page != nil else { return }
            _ = RecordingPreview.show("library-recording-all", model); await settle(400)
        }

        guard let row = element("AXButton", "Demo " + RecordingPreview.file), AccessibilityTree.perform("Select", on: row) else { print("FAIL: the recording's row can't be selected"); return false }
        await settle()
        check(row.label.contains("Toujane · Search & Destroy · Northern Lights | Public") && row.label.contains("file date 10 NOV 21:14"), "a row reads its facts: \(row.label)")
        await key(36, "\r")
        check(model.recordings.page?.file.url.lastPathComponent == RecordingPreview.file, "Return opens the selected recording")
        check(element("AXButton", "Back to Demos") != nil, "the page has a way back")
        await key(53, "\u{1b}")
        check(model.recordings.page == nil && model.selectedMedia?.lastPathComponent == RecordingPreview.file, "Escape goes back and the row stays selected")
        await key(36, "\r")
        check(model.recordings.page != nil, "the list has the keyboard again after going back")
        await key(33, "[", .command)
        check(model.recordings.page == nil, "Command-[ goes back")
        if let open = element("AXButton", "Open " + RecordingPreview.file) { _ = AccessibilityTree.press(open); await settle() }
        check(model.recordings.page != nil, "the row's arrow opens the page")
        await fill()
        await arrow(125); await arrow(125)
        check(model.recordings.page?.round == .init(part: 0, number: 2), "Down goes through the rounds (\(String(describing: model.recordings.page?.round)))")
        await arrow(124); await arrow(125)
        check(model.recordings.chosenKill?.round == 2, "Right goes to the kills, Down chooses the first")
        // Return watches from the kill; with a game running the page says why it can't.
        model.gameRunning = true
        await key(36, "\r")
        check(model.mediaMessage == "Close the game before watching a recording.", "Return on a kill watches from it")
        model.gameRunning = false; model.mediaMessage = nil; model.mediaError = false
        await arrow(123); await arrow(126)
        check(model.recordings.page?.round == .init(part: 0, number: 1), "Left goes back to the rounds")
        guard let seventh = element("AXButton", "Round 7, Allies 4, Axis 3"), AccessibilityTree.press(seventh) else { print("FAIL: VoiceOver finds no round 7"); return false }
        await settle()
        check(element("AXButton", "12 minutes 20 seconds, vargr killed kestrel, M1 Garand") != nil, "VoiceOver reads a kill as a sentence")
        check(element("AXButton", "Watch from 12:20") != nil && element("AXButton", "Watch from round 7") != nil, "each row says where it watches from")
        model.recordings.page?.side = .players; await settle()
        guard let player = element("AXButton", "Sgt. Morrow, made this recording, score 21"), AccessibilityTree.press(player) else { print("FAIL: VoiceOver finds no player"); return false }
        await settle()
        check(model.recordings.page?.player == .init(part: 0, id: 0) && element("AXButton", "Back to all players") != nil, "a player's row opens the player")
        await key(53, "\u{1b}")
        check(model.recordings.page != nil && model.recordings.page?.player == nil && element("AXButton", "vargr, score 18") != nil, "Escape goes from one player to all of them")
        model.libraryTab = .screenshots; await settle(500)
        check(model.recordings.page == nil, "another tab leaves the page")
        if passed { print("PASS: the recording page answers Return, Escape, Command-[ and the arrow keys, and reads whole sentences") }
        return passed
    }
}
