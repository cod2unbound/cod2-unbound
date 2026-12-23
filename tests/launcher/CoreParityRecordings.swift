import Foundation

/// What both launchers make of the answers of `demofacts`: the page's state, its words and where each part is
/// watched from. `file` names an answer in tests/launcher/fixtures/recordings; `output` is a made-up one.
enum RecordingsParity {
    static func build(root: URL) throws -> [String: Any] {
        let folder = root.appendingPathComponent("tests/launcher/fixtures/recordings")
        let weapons = try WeaponNames(data: Data(contentsOf: root.appendingPathComponent("launcher/Resources/WeaponNames.json")))
        let files = try FileManager.default.contentsOfDirectory(atPath: folder.path).filter { $0.hasSuffix(".json") && !$0.contains(".header.") && !$0.contains(".index.") }.sorted()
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
        return ["pages": pages, "headers": rows, "launches": launches,
                "texts": texts.map { ["text": $0, "runs": runs($0)] as [String: Any] },
                "times": times.map { ["milliseconds": $0, "shown": RecordingText.time($0), "spoken": RecordingText.spokenTime($0)] as [String: Any] },
                "weapons": weaponFiles.map { ["file": $0, "shown": weapons.shown($0)] },
                "words": ["stopsEarly": RecordingPage.stopsEarly(at: "13:44"), "tooLong": RecordingPage.tooLong(at: "13:44"), "cannotBeRead": RecordingPage.cannotBeRead,
                          "otherVersion": RecordingPage.otherVersion("1.0"), "killCams": RecordingPage.killCamNote, "nobodyKilled": RecordingPage.nobodyKilled,
                          "scoreboard": RecordingPage.scoreboardNote, "noScoreboard": RecordingPage.noScoreboardNote]]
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
                            "rounds": part.rounds.map { ["number": $0.id.number, "score": $0.score, "length": $0.length, "spoken": $0.spoken, "start": $0.start, "title": page.killsTitle($0.id)] as [String: Any] },
                            "kills": part.kills.map { ["time": $0.time, "round": or($0.round), "player": or($0.player), "weapon": $0.weapon, "weaponMissing": $0.weaponMissing,
                                                       "killed": or($0.killed), "spoken": $0.spoken, "start": $0.start] as [String: Any] },
                            "teams": part.teams.map { team -> [String: Any] in
                                ["name": or(team.name), "players": team.players.map { ["name": $0.name, "madeRecording": $0.madeRecording, "score": or($0.score), "deaths": or($0.deaths)] as [String: Any] }]
                            }]
                       }] as [String: Any]
        return row
    }

    /// States and kinds of kills our recordings don't hold. Every name is invented.
    private static let answers: [(String, String, Int32)] = {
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
        let kinds = [kill(500, "0", #""thompson_mp""#, "null"), kill(75000, "0", "null", #""headShot""#), kill(76000, "0", "null", #""melee""#), kill(77000, "null", "null", #""fell""#),
                     kill(78000, "null", "null", "null", bomb: true), kill(79000, "1", "null", #""suicide""#), kill(80000, "null", "null", #""crushed""#),
                     kill(81000, "0", "null", #""other""#), kill(82000, "0", "null", "null"), kill(83000, "9", "null", "null"), kill(3_752_000, "0", #""raygun_mp""#, "null")]
        let all = whole("end", rounds: rounds, kills: kinds, recorder: "0")
        return [("kinds-of-kills", all, 0),
                ("nobody-killed", whole("end", rounds: "[]", kills: [], recorder: "2"), 0),
                ("too-long", whole("limit", rounds: rounds, kills: [], recorder: "null"), 0),
                ("too-long-second-map", maps("limit"), 0), ("cut-second-map", maps("cut"), 0),
                ("damaged", whole("damaged", rounds: rounds, kills: [], recorder: "0"), 0),
                ("other-version", #"{"format":1,"readable":false,"stopped":"otherVersion","stopOffset":0,"edition":"original","version":"1.0","protocol":115}"#, 1),
                ("other-version-unnamed", #"{"format":1,"readable":false,"stopped":"otherVersion","stopOffset":0,"edition":"original","version":"","protocol":1}"#, 1),
                ("exit-2", "", 2), ("half", String(all.prefix(all.count / 2)), 0), ("contradiction", all, 1),
                ("format-2", all.replacingOccurrences(of: #""format":1"#, with: #""format":2"#), 0),
                ("time-too-large", whole("end", rounds: rounds, kills: [], recorder: "0", length: "9223372036854775807"), 0)]
    }()
}
