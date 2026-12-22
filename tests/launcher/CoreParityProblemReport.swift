import Foundation

/// The problem report's words (ProblemReportWords in both languages) and its about-this-report.txt, with the
/// Mac's slots. The Windows slots are checked in the core's own tests.
enum ProblemReportParity {
    static func build() -> [String: Any] {
        func rows(_ rows: [(title: String, detail: String)]) -> [[String]] { rows.map { [$0.title, $0.detail] } }
        let release = "CoD2 Unbound 0.5.2 (512)", system = "macOS 27.0"
        let full = ProblemReportContents(blanked: .init(leftOut: 3, passwords: 2, names: 14, accounts: 5, addresses: 7),
                                         files: ["facts.txt", "logs/game/game-1.log"], shortened: ["logs/crash/console_mp.log"],
                                         unread: ["settings/launcher-settings.json"], withheld: ["logs/game/game-2.log"])
        let abouts: [[String: Any]] = [ProblemReportContents(files: ["facts.txt"]), full].map { contents in
            let counts = contents.blanked
            return ["stamp": "2026-12-19 14.02", "release": release, "system": system, "files": contents.files, "shortened": contents.shortened,
                    "unread": contents.unread, "withheld": contents.withheld,
                    "blanked": [counts.leftOut, counts.passwords, counts.names, counts.accounts, counts.addresses],
                    "text": ProblemReportWords.about(stamp: "2026-12-19 14.02", release: release, system: system, contents: contents)]
        }
        let stamps = [1_797_681_720, 1_767_225_599, 1_772_323_200].map { seconds in
            ["seconds": seconds, "stamp": ProblemReportWords.stamp(Date(timeIntervalSince1970: Double(seconds)), timeZone: TimeZone(secondsFromGMT: 0)!)] as [String: Any]
        }
        return [
            "words": ["action": ProblemReportWords.action, "title": ProblemReportWords.title, "message": ProblemReportWords.message,
                      "inTitle": ProblemReportWords.inTitle, "outTitle": ProblemReportWords.outTitle, "save": ProblemReportWords.save,
                      "staysIn": ProblemReportWords.staysIn, "savingTitle": ProblemReportWords.savingTitle, "savingMessage": ProblemReportWords.savingMessage,
                      "savedTitle": ProblemReportWords.savedTitle, "show": ProblemReportWords.show, "done": ProblemReportWords.done,
                      "failedTitle": ProblemReportWords.failedTitle, "tryAgain": ProblemReportWords.tryAgain, "checkFailed": ProblemReportWords.checkFailed,
                      "rowTitle": ProblemReportWords.rowTitle, "rowDetail": ProblemReportWords.rowDetail, "aboutName": ProblemReportWords.aboutName],
            "release": release, "system": system,
            "inRows": rows(ProblemReportWords.inRows(release: release, system: system)), "outRows": rows(ProblemReportWords.outRows),
            "steps": ProblemReportWords.steps.indices.map(ProblemReportWords.step),
            "saved": [["folder": NSNull(), "size": "1.8 MB", "text": ProblemReportWords.saved(folder: nil, size: "1.8 MB")],
                      ["folder": "Shared", "size": "640 KB", "text": ProblemReportWords.saved(folder: "Shared", size: "640 KB")]] as [[String: Any]],
            "noSpace": [0, 1, 1_000_000, 1_000_001, 1_800_000, 25_400_000].map {
                ["volume": "Macintosh HD", "bytes": $0, "text": ProblemReportWords.noSpace(volume: "Macintosh HD", bytes: $0)] as [String: Any]
            },
            "cannotWrite": ["folder": "Shared", "text": ProblemReportWords.cannotWrite(folder: "Shared")],
            "stamps": stamps, "fileName": ProblemReportWords.fileName(stamp: "2026-12-19 14.02"), "abouts": abouts,
        ]
    }
}
