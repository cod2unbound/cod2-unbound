import Foundation

/// What both launchers make of the answers of `demofacts`: the page's state, its words and where each part is
/// watched from. `file` names an answer in tests/launcher/fixtures/recordings; `output` is a made-up one.
enum RecordingsParity {
    static func build(root: URL) throws -> [String: Any] {
        let folder = root.appendingPathComponent("tests/launcher/fixtures/recordings")
        let weapons = try WeaponNames(data: Data(contentsOf: root.appendingPathComponent("launcher/Resources/WeaponNames.json")))
        let files = try FileManager.default.contentsOfDirectory(atPath: folder.path).filter { $0.hasSuffix(".json") && !$0.contains(".header.") && !$0.contains(".index.") && !$0.contains(".places.") && !$0.contains(".plan.") }.sorted()
        var pages: [[String: Any]] = []
        for file in files {
            let status: Int32 = file == "state-not-a-recording.json" ? 1 : 0
            pages.append(row(["file": file], .init(output: try Data(contentsOf: folder.appendingPathComponent(file)), status: status), weapons))
        }
        for (id, output, status) in answers { pages.append(row(["id": id, "output": output], .init(output: Data(output.utf8), status: status), weapons)) }

        let headers: [(String, Int32)] = [
            (try String(contentsOf: folder.appendingPathComponent("cod2x-bomb.header.json"), encoding: .utf8), 0),
            (#"{"format":1,"readable":true,"stopped":"header","map":"mp_old_mill","mode":"","server":"^1\u202eWild^7 \u0007Orchard"}"#, 0),
            (#"{"format":1,"readable":true,"stopped":"header","map":"../mp_toujane","mode":"sd","server":"x"}"#, 0),
            (#"{"format":1,"readable":false,"stopped":"notARecording","stopOffset":0}"#, 1),
        ]
        let rows: [[String: Any]] = headers.map { output, status in
            let header = RecordingHeader(.init(output: Data(output.utf8), status: status))
            return ["output": output, "status": status, "place": header.map { RecordingText.place(map: $0.map, mode: $0.mode) } as Any? ?? NSNull(),
                    "server": header.map { runs($0.server) } as Any? ?? NSNull()]
        }
        let texts = ["^1Red\u{202E}evil\n^7\u{200F}x\u{0007}", "^1^2^3", String(repeating: "W", count: 200), "a" + String(repeating: "\u{0301}", count: 5), "^2Al^9pha^", "  ^4x  "]
        let times = [-5, 0, 999, 61_000, 740_999, 3_599_999, 3_600_000, 3_752_000]
        let weaponFiles = ["kar98k_mp", "KAR98K_MP", "mg42_bipod_stand_mp", "raygun_mp", "raygun", "_mp", "^1x\u{202E}y_mp"]
        let launches: [[String: Any]] = try [nil, 0, 1, 73_000].map { (time: Int?) in
            let plan = try GameLaunchPlan(settings: GameSettings(), dataPath: "/Game", homePath: "/Home", demo: "round.one-2", demoTime: time)
            let start = plan.arguments.firstIndex(of: "+demo") ?? plan.arguments.count
            return ["time": time as Any? ?? NSNull(), "arguments": Array(plan.arguments[start...])]
        }
        return ["map": try map(folder), "pages": pages, "headers": rows, "launches": launches,
                "texts": texts.map { ["text": $0, "runs": runs($0)] as [String: Any] },
                "times": times.map { ["milliseconds": $0, "shown": RecordingText.time($0), "spoken": RecordingText.spokenTime($0)] as [String: Any] },
                "weapons": weaponFiles.map { ["file": $0, "shown": weapons.shown($0)] },
                "words": ["stopsEarly": RecordingPage.stopsEarly(at: "13:44"), "tooLong": RecordingPage.tooLong(at: "13:44"), "cannotBeRead": RecordingPage.cannotBeRead,
                          "otherVersion": RecordingPage.otherVersion("1.0"), "killCams": RecordingPage.killCamNote, "nobodyKilled": RecordingPage.nobodyKilled,
                          "noScoreboard": RecordingPage.noScoreboardNote, "roundsNote": RecordingPage.roundsNote],
                "save": ["title": RecordingExport.sheetTitle, "message": RecordingExport.sheetMessage("Toujane · Search & Destroy"), "note": RecordingExport.note,
                         "kinds": RecordingExport.allCases.map { ["detail": $0.detail, "name": $0.fileName("toujane.sd_1110.dm_1")] },
                         "cells": ["=1+1", " +1", "-x", "@x", "a;=1", "a, -b", "＝1", "x=1", "a\"b", "|=x", ""].map { ["text": $0, "cell": RecordingExport.cell($0)] }] as [String: Any]]
    }

    /// The match seen from above: the made-up one of recording_map_fixture.py, moment by moment.
    private static func map(_ folder: URL) throws -> [String: Any] {
        func or(_ value: Any?) -> Any { value ?? NSNull() }
        func answer(_ name: String) throws -> RecordingProgram.Answer { .init(output: try Data(contentsOf: folder.appendingPathComponent("made-up-map" + name)), status: 0) }
        func point(_ point: RecordingPlaces.Point) -> [Int] { [point.x, point.y, point.z] }
        // Lists of numbers are written as text, so that the file stays short: “x y z ago, x y z ago / x y z ago, …”.
        func text(_ numbers: [Int]) -> String { numbers.map(String.init).joined(separator: " ") }
        func way(_ pieces: [[RecordingMoment.Trailed]]) -> String { pieces.map { $0.map { text(point($0.at) + [$0.ago]) }.joined(separator: ", ") }.joined(separator: " / ") }
        let given = try answer(".places.json"), drawn = try answer(".plan.json")
        guard let facts = RecordingReading(try answer(".json")).facts, let places = RecordingPlaces.read(given, parts: facts.parts), let plan = MapPlan(drawn) else {
            throw CocoaError(.coderReadCorrupt)
        }
        let names = Dictionary(uniqueKeysWithValues: facts.players.map { ($0.id, RecordingText.runs($0.name).isEmpty ? "Player" : RecordingText.clean($0.name)) })
        let parts = places.map { part -> [String: Any] in
            let moment = RecordingMoment(part), words = RecordingMapWords(moment, names: names)
            var times = Array(stride(from: part.start, to: part.end, by: 1130)) + [part.end]
            times += part.kills.flatMap { [$0.time - 1, $0.time, $0.time + 1] }
            let moments = times.map { time -> [String: Any] in
                let round = moment.round(at: time)
                return ["time": time, "round": round ?? -1, "spoken": moment.spoken(at: time, round: round.map { $0 + 1 }),
                        "players": moment.players(at: time).map { mark -> [String] in
                            let up = mark.at.map(plan.isUpstairs) ?? false
                            return ["\(mark.player) \(mark.side.rawValue) \(mark.presence.rawValue) \(mark.at.map { text(point($0)) } ?? "–") \(mark.look) \(mark.since) \(up)", mark.word, mark.spoken("Ann", upstairs: up)]
                        },
                        "trails": moment.everyone.map { way(moment.trail($0, at: time)) },
                        "flights": moment.flights(at: time).map { [text(point($0.at)), way($0.way)] },
                        "marks": moment.marks(at: time).map { $0.what.rawValue + " " + text(point($0.at)) },
                        "recent": [RecordingPlaces.killLine, RecordingPlaces.feed].map { text(moment.recent(at: time, within: $0).map(\.time)) }]
            }
            var heats: [[String: Any]] = []
            let spans: [(RecordingPlaces.Span?, Int?)] = [(nil, nil)] + part.rounds.prefix(1).map { ($0, 1) }
            for kind in RecordingHeat.Kind.allCases {
                for (span, round) in spans {
                    let some: [(RecordingHeat.Of, String?, RecordingPlaces.Side?)] = [(.everyone, nil, nil), (.side(.allies), nil, .allies), (.side(.axis), nil, .axis), (.player(0), names[0], nil), (.player(1), names[1], nil)]
                    for (of, player, side) in some {
                        let heat = RecordingHeat(part, kind, of: of, in: span), rounds = RecordingMapWords.rounds(part.rounds.count, chosen: round)
                        let words = words.heat(kind, player: player, side: side, rounds: rounds, count: heat.count, placed: heat.points.count), note = self.note(part, names, kind, player, side)
                        heats.append(["kind": kind.rawValue, "side": or(side?.rawValue), "player": or(player == nil ? nil : player == names[0] ? 0 : 1), "round": or(round),
                                      "cells": text([heat.left, heat.top, heat.columns, heat.rows]), "strengths": Data(heat.strengths).base64EncodedString(), "points": heat.points.map { text(point($0)) }.joined(separator: ", "), "count": heat.count,
                                      "words": [words.0, words.1], "note": or(note)])
                    }
                }
            }
            return ["everyone": moment.everyone, "recorder": or(words.recorder), "foot": [words.foot(narrow: false), words.foot(narrow: true)],
                    "shares": [RecordingPlaces.Side.allies, .axis, .none].map { side -> [Any] in let share = moment.share(side); return [share.seen, share.all, or(share.percent), share.word] },
                    "moments": moments, "heats": heats]
        }
        let pieces = RecordingSegment.all(facts, shown: Array(facts.parts.indices), stopsEarly: true)
        let list = String(decoding: given.output, as: UTF8.self), ground = String(decoding: drawn.output, as: UTF8.self)
        func changed(_ text: String, _ pairs: [(String, String)]) -> [String] {
            pairs.map { from, to in precondition(text.contains(from), from); return text.replacingOccurrences(of: from, with: to) }
        }
        let badPlaces = changed(list, [("\"format\":1", "\"format\":2"), ("\"readable\":true", "\"readable\":false"), ("\"start\":0,\"tracks\"", "\"start\":1,\"tracks\""), ("[210,-90,8]", "[210,-90]"),
                                       ("[210,-90,8]", "[210,-90,32001]"), ("\"siteB\"", "\"siteC\""), ("\"places\":\"", "\"places\":\"A"), ("\"places\":\"", "\"places\":\"AAAA"), ("\"places\":\"", "\"places\":\"////////"),
                                       ("\"planted\":[48000]", "\"planted\":[-1]"), ("\"killCams\":[[35500,38000]]", "\"killCams\":[[35500]]"), ("\"stays\":", "\"stay\":")])
        let badPlans = changed(ground, [("\"format\":1", "\"format\":2"), ("\"width\":24", "\"width\":25"), ("\"width\":24", "\"width\":-24"), ("\"width\":24", "\"width\":4097"), ("\"unit\":64", "\"unit\":0"),
                                        ("\"left\":-768", "\"left\":-1000001"), ("\"low\":-20", "\"low\":130"), ("\"levels\":31", "\"levels\":30"), ("\"grass\"", "\"lava\""), ("\"ground\":\"", "\"ground\":\"AP8A"),
                                        ("\"upstairs\":\"", "\"upstairs\":\"A")])
        for bad in badPlaces { precondition(RecordingPlaces.read(.init(output: Data(bad.utf8), status: 0), parts: facts.parts) == nil, bad) }
        for bad in badPlans { precondition(MapPlan(.init(output: Data(bad.utf8), status: 0)) == nil, bad) }
        let segments: [[String: Any]] = pieces.map { ["part": $0.part, "start": $0.start, "end": $0.end, "label": $0.label, "round": or($0.round), "cut": $0.cut] }
        let ways: [[String: Any]] = [0, 21_000, 22_000, 24_000, 24_001, 43_000, 65_999, 79_000].map { (time: Int) -> [String: Any] in
            ["time": time, "previous": RecordingSegment.previous(pieces, from: time), "next": or(RecordingSegment.next(pieces, from: time))]
        }
        let scores: [[String: Any]] = [(0, 1), (1, 1), (1, 2), (1, 3), (1, 4), (2, 1)].map { (part: Int, round: Int) -> [String: Any] in
            ["part": part, "round": round, "score": facts.scoreBefore(part: part, round: round)]
        }
        let grounds: [[Any]] = [0, 1, 2, 32, 33, 126, 249, 250, 255].map { (value: Int) -> [Any] in
            let ground = MapPlan.ground(UInt8(value))
            return [value, or(ground?.kind.rawValue), or(ground?.level)]
        }
        // Somebody walks past two others: the names give way, come back later than they left, and keep their side.
        var before: [Int: Bool] = [:]
        let named: [String] = stride(from: 0, through: 200, by: 5).map { (step: Int) -> String in
            let walking = MapNameWish(player: 2, x: Double(step), y: 96, half: 20, rank: step > 150 ? 0 : 2)
            let wishes: [MapNameWish] = [MapNameWish(player: 0, x: 100, y: 100, half: 30, rank: 1), MapNameWish(player: 1, x: 140, y: 110, half: 12, lines: 2, rank: 3), walking,
                                         MapNameWish(player: 3, x: 104, y: 128, half: 16, rank: 4)]
            before = MapNameWish.place(wishes, before: before)
            let sorted = before.sorted { $0.key < $1.key }
            return sorted.map { "\($0.key) " + ($0.value ? "above" : "below") }.joined(separator: ", ")
        }
        let some = Array(stride(from: 0, to: 256, by: 5)).map { UInt8($0) }
        let tones: [[String]] = [MapTones.dark, MapTones.light].map { (tones: MapTones) -> [String] in
            let map: [Int] = [tones.outside, tones.wall] + tones.ground
            let marks: [Int] = [tones.text, tones.dim, tones.halo, tones.site, tones.allies, tones.axis, tones.none, tones.bomb]
            let ground: [Int] = some.map { MapTones.ground($0, dark: tones == .dark) }
            let heat: [Int] = some.flatMap { (strength: UInt8) -> [Int] in let found = tones.heat(strength); return [found.tone, found.cover] }
            return [text(map), text(marks + tones.heat), text(ground), text(heat)]
        }
        let words: [String] = [RecordingMapWords.reading, RecordingMapWords.noPicture, RecordingMapWords.noPlaces, RecordingMapWords.rounds(0, chosen: nil), RecordingMapWords.rounds(1, chosen: nil), RecordingMapWords.rounds(13, chosen: 7)]
        return ["parts": parts, "badPlaces": badPlaces, "badPlans": badPlans, "segments": segments, "ways": ways, "scores": scores, "grounds": grounds, "names": named, "tones": tones, "words": words]
    }
    private static func note(_ part: RecordingPlaces, _ names: [Int: String], _ kind: RecordingHeat.Kind, _ player: String?, _ side: RecordingPlaces.Side?) -> String? {
        RecordingMapWords(RecordingMoment(part), names: names).heatNote(kind, player: player, side: side)
    }

    private static func runs(_ text: String) -> [[String: Any]] { RecordingText.runs(text).map { ["text": $0.text, "code": $0.code] } }

    private static func row(_ input: [String: Any], _ answer: RecordingProgram.Answer, _ weapons: WeaponNames) -> [String: Any] {
        var row = input
        row["status"] = answer.status
        let reading = RecordingReading(answer)
        switch reading {
        case .loading: row["state"] = "loading"
        case .facts: row["state"] = "facts"
        case .stopsEarly: row["state"] = "stopsEarly"
        case .tooLong: row["state"] = "tooLong"
        case .cannotBeRead: row["state"] = "cannotBeRead"
        case .otherVersion(let version): row["state"] = "otherVersion"; row["version"] = version
        }
        guard let page = RecordingPage(reading, weapons: weapons) else { return row }
        func or(_ value: Any?) -> Any { value ?? NSNull() }
        row["page"] = ["map": page.map, "title": page.title, "server": page.server, "facts": page.facts, "length": page.length, "killCams": page.hasKillCams,
                       "killsTitle": page.killsTitle(nil),
                       "parts": page.parts.map { part -> [String: Any] in
                           ["map": part.mapName, "scoreboard": part.hasScoreboard,
                            "rounds": part.rounds.map { ["number": $0.id.number, "score": $0.score, "length": $0.length, "spoken": $0.spoken, "why": $0.why, "ended": $0.ended, "start": $0.start, "title": page.killsTitle($0.id)] as [String: Any] },
                            "kills": part.kills.map { ["time": $0.time, "round": or($0.round), "player": or($0.player), "weapon": $0.weapon, "weaponMissing": $0.weaponMissing,
                                                       "killed": or($0.killed), "spoken": $0.spoken, "start": $0.start] as [String: Any] },
                            "note": RecordingPage.playersNote(part),
                            "columns": RecordingPage.columns(part).map { [$0.title, $0.short] },
                            "teams": part.teams.map { team -> [String: Any] in ["name": or(team.name), "players": team.players.map { player($0, part) }] }]
                       }] as [String: Any]
        // The whole text of a file is long, so it is compared for one of our recordings and the made-up ones.
        if input["id"] != nil || input["file"] as? String == "original-named.json" {
            row["saved"] = Dictionary(uniqueKeysWithValues: RecordingExport.allCases.map { ($0.rawValue, $0.text(reading, page: page, recording: "round \"one\".dm_1")) })
        }
        return row
    }

    private static func player(_ player: RecordingPage.Player, _ part: RecordingPage.Part) -> [String: Any] {
        ["name": player.name, "madeRecording": player.madeRecording, "about": RecordingPage.about(player), "spoken": RecordingPage.spoken(player, in: part),
         "row": RecordingPage.columns(part).map { $0.value(player) as Any? ?? NSNull() },
         "figures": RecordingPage.figures(player).map { [$0.title, $0.value] },
         "rounds": player.statistics.rounds.map(\.spoken),
         "weapons": player.statistics.weapons.map { ["name": $0.name, "kills": $0.kills] as [String: Any] },
         "weaponsNote": RecordingPage.weaponsNote(player), "shotsTitle": RecordingPage.shotsTitle(player), "shotsNote": RecordingPage.shotsNote(player, in: part)]
    }

    /// States and kinds of kills our recordings don't hold. Every name is invented.
    private static let answers: [(String, String, Int32)] = {
        let shots = #"[{"round":null,"player":0,"shots":2,"grenades":0},{"round":2,"player":0,"shots":11,"grenades":3},{"round":2,"player":1,"shots":4,"grenades":1},{"round":3,"player":1,"shots":1,"grenades":0}]"#
        let tooMany = #"[{"round":null,"player":0,"shots":9223372036854775807,"grenades":0}]"#
        func kill(_ time: Int, _ attacker: String, _ weapon: String, _ way: String, bomb: Bool = false) -> String {
            #"{"time":\#(time),"round":2,"victim":1,"victimTeam":"axis","attacker":\#(attacker),"attackerTeam":null,"weapon":null,"weaponName":\#(weapon),"way":\#(way),"withBomb":\#(bomb),"fromKillCam":false}"#
        }
        let players = #"[{"id":0,"name":"^2Alpha","team":"allies"},{"id":1,"name":"^1","team":"axis"},{"id":2,"name":"Watcher","team":"spectator"}]"#
        let rounds = #"[{"number":1,"start":0,"end":60000,"until":70000,"allies":3,"axis":9},{"number":2,"start":70000,"end":90000,"until":100000,"allies":9,"axis":4},{"number":3,"start":100000,"end":110000,"until":111000,"allies":null,"axis":null},{"number":4,"start":111000,"end":null,"until":4000001,"allies":null,"axis":null}]"#
        func whole(_ stopped: String, rounds: String, kills: [String], recorder: String, length: String = "4000000") -> String {
            let part = #"{"map":"mp_harbor_night","mode":"sd","server":"","start":0,"end":4000000,"recorder":\#(recorder),"rounds":\#(rounds),"kills":[\#(kills.joined(separator: ","))],"killCams":[],"scoreboard":null}"#
            return #"{"format":1,"readable":true,"stopped":"\#(stopped)","edition":"original","version":"1.3","length":\#(length),"players":\#(players),"parts":[\#(part)]}"#
        }
        /// Two maps, each with a last round that has no end: the first because the map changed.
        func maps(_ stopped: String) -> String {
            func part(_ map: String, _ start: Int, _ end: Int) -> String {
                #"{"map":"\#(map)","mode":"sd","server":"","start":\#(start),"end":\#(end),"recorder":0,"rounds":[{"number":1,"start":\#(start),"end":\#(start + 60000),"until":\#(start + 70000),"allies":1,"axis":0},{"number":2,"start":\#(start + 70000),"end":null,"until":\#(end),"allies":null,"axis":null}],"kills":[],"killCams":[],"scoreboard":null}"#
            }
            return #"{"format":1,"readable":true,"stopped":"\#(stopped)","edition":"cod2x","version":"1.4.6.8","length":200000,"players":\#(players),"parts":[\#(part("mp_toujane", 0, 100000)),\#(part("mp_carentan", 100000, 200000))]}"#
        }
        /// Everything a player's numbers can hold: names that look like formulas, a team kill, grenades, shots in full and
        /// at least, a round that began before the recording, a draw, one out of time and one that is cut off.
        func numbers(mode: String = "sd", recorder: String = "0", fired: String = shots) -> String {
            let players = #"[{"id":0,"name":"=SUM(1)","team":"allies"},{"id":1,"name":"^1@Tam;=2","team":"axis"},{"id":2,"name":"Quo\"te \\","team":"allies"},{"id":3,"name":"Late","team":"axis"}]"#
            func round(_ number: Int, _ start: Int, _ end: String, _ winner: String, _ how: String, _ score: String, seen: Bool = true, played: String) -> String {
                #"{"number":\#(number),"start":\#(start),"end":\#(end),"until":\#(start + 60000),"startSeen":\#(seen),"winner":\#(winner),"how":\#(how),\#(score),"played":\#(played)}"#
            }
            let even = #""allies":1,"axis":1"#
            let rounds = mode == "dm" ? "" : [round(1, 0, "50000", #""axis""#, "null", #""allies":0,"axis":1"#, seen: false, played: "[]"),
                                              round(2, 60000, "110000", #""allies""#, #""defused""#, even, played: "[0,1,2]"),
                                              round(3, 120000, "170000", #""draw""#, #""eliminated""#, even, played: "[0,1,2,3]"),
                                              round(4, 180000, "230000", #""draw""#, #""time""#, even, played: "[0,1,2,3]"),
                                              round(5, 240000, "null", "null", "null", #""allies":null,"axis":null"#, played: "[]")].joined(separator: ",")
            func kill(_ time: Int, _ round: Int, _ attacker: Int, _ victim: Int, _ weapon: String?, _ way: String? = nil, mate: Bool = false) -> String {
                func word(_ text: String?) -> String { text.map { "\"\($0)\"" } ?? "null" }
                let number = mode == "dm" ? "null" : "\(round)"
                return #"{"time":\#(time),"round":\#(number),"victim":\#(victim),"victimTeam":"\#(victim % 2 == 0 ? "allies" : "axis")","attacker":\#(attacker),"attackerTeam":"\#(attacker % 2 == 0 ? "allies" : "axis")","weaponName":\#(word(weapon)),"way":\#(word(way)),"withBomb":false,"fromKillCam":false,"teamKill":\#(mate)}"#
            }
            let kills = [kill(1000, 1, 0, 1, "mp40_mp"), kill(61000, 2, 0, 2, "thompson_mp", mate: true), kill(62000, 2, 0, 1, "frag_grenade_american_mp"), kill(63000, 2, 0, 3, nil, "headShot"),
                         kill(64000, 2, 0, 1, "thompson_mp"), kill(121000, 3, 1, 0, "thompson_mp", "melee"), kill(122000, 3, 1, 1, nil, "suicide"), kill(181000, 4, 0, 1, "thompson_mp"),
                         kill(241000, 5, 1, 2, nil, "melee")].joined(separator: ",")
            let part = #"{"map":"mp_=harbor","mode":"\#(mode)","server":"^3=Harbor","start":0,"end":250000,"recorder":\#(recorder),"rounds":[\#(rounds)],"kills":[\#(kills)],"killCams":[[1,2]],"fired":\#(fired),"scoreboard":{"rows":[{"player":1,"team":"axis","score":7,"deaths":9}]}}"#
            let text = #"{"format":1,"readable":true,"stopped":"end","edition":"cod2x","version":"1.4.6.8","length":250000,"players":\#(players),"parts":[\#(part)]}"#
            return mode == "dm" ? text.replacingOccurrences(of: #""allies""#, with: #""none""#).replacingOccurrences(of: #""axis""#, with: #""none""#) : text
        }
        let kinds = [kill(500, "0", #""thompson_mp""#, "null"), kill(75000, "0", "null", #""headShot""#), kill(76000, "0", "null", #""melee""#), kill(77000, "null", "null", #""fell""#),
                     kill(78000, "null", "null", "null", bomb: true), kill(79000, "1", "null", #""suicide""#), kill(80000, "null", "null", #""crushed""#),
                     kill(81000, "0", "null", #""other""#), kill(82000, "0", "null", "null"), kill(83000, "9", "null", "null"), kill(3_752_000, "0", #""raygun_mp""#, "null")]
        let all = whole("end", rounds: rounds, kills: kinds, recorder: "0")
        return [("statistics", numbers(), 0), ("statistics-unknown-recorder", numbers(recorder: "null"), 0), ("statistics-deathmatch", numbers(mode: "dm"), 0),
                ("statistics-without-shots", numbers(fired: "null"), 0), ("shots-too-large", numbers(fired: tooMany), 0),
                ("kinds-of-kills", all, 0),
                ("nobody-killed", whole("end", rounds: "[]", kills: [], recorder: "2"), 0),
                ("too-long", whole("limit", rounds: rounds, kills: [], recorder: "null"), 0),
                ("revision-seven", maps("end").replacingOccurrences(of: "1.4.6.8", with: "1.4.7.1-test.3"), 0),
                ("too-long-second-map", maps("limit"), 0), ("cut-second-map", maps("cut"), 0),
                ("damaged", whole("damaged", rounds: rounds, kills: [], recorder: "0"), 0),
                ("other-version", #"{"format":1,"readable":false,"stopped":"otherVersion","stopOffset":0,"edition":"original","version":"1.0","protocol":115}"#, 1),
                ("other-version-unnamed", #"{"format":1,"readable":false,"stopped":"otherVersion","stopOffset":0,"edition":"original","version":"","protocol":1}"#, 1),
                ("exit-2", "", 2), ("half", String(all.prefix(all.count / 2)), 0), ("contradiction", all, 1),
                ("format-2", all.replacingOccurrences(of: #""format":1"#, with: #""format":2"#), 0),
                ("time-too-large", whole("end", rounds: rounds, kills: [], recorder: "0", length: "9223372036854775807"), 0)]
    }()
}
