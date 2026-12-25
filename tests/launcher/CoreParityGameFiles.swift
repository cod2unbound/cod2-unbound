import Foundation

/// The check of the game files: made-up archives with what both checks say of them, every sentence, and how
/// long players wait for a server's own files.
enum GameFilesParity {
    static func build(scratch: URL) throws -> [String: Any] {
        defer { try? FileManager.default.removeItem(at: scratch) }
        try ArchiveFixture.folder(scratch)
        let nine = scratch.appendingPathComponent("main/iw_09.iwd"), whole = ArchiveFixture.archive()
        func verdict(_ data: Data) throws -> (look: Bool, full: Bool) {
            try data.write(to: nine)
            return (try GameFilesCheck.look(scratch.path).damaged.isEmpty, try GameFilesCheck.full(scratch.path, control: GameFilesControl()).damaged.isEmpty)
        }
        let archives = try ([("whole", whole)] + ArchiveFixture.harmless() + ArchiveFixture.damage().map { ($0.name, $0.data) }).map { name, data -> [String: Any] in
            let answer = try verdict(data)
            return ["name": name, "bytes": data.base64EncodedString(), "look": answer.look, "full": answer.full]
        }
        let table = whole.range(of: Data([0x50, 0x4b, 1, 2]))!.lowerBound
        let changes = try (table..<whole.count).map { at -> [String: Any] in
            let answer = try verdict(ArchiveFixture.changed(whole, at))
            return ["at": at, "look": answer.look, "full": answer.full]
        }
        func names(_ numbers: [Int]) -> [String] { numbers.map { String(format: "main/iw_%02d.iwd", $0) } }
        let looks: [([String], [String])] = [
            ([], []), (names([4]), []), (names([4, 11, 13]), []), (names([15]), []), (names([13, 15]), []), (names(Array(4..<9)), []), (names(Array(4..<16)), []),
            (names([4]), names([9])), ([], names([9])), ([], names([9, 12])), ([], names([15])), ([], names([9, 15])), ([], names(Array(1..<9))),
            ([], ["main/localized_german_iw03.iwd"]), ([], ["main/localized_english_iw11.iwd"]), ([], ["main/iw_09.iwd", "main/localized_english_iw11.iwd"]),
            ([], ["main/iw_15.iwd", "main/localized_english_iw11.iwd"])]
        let words = looks.map { missing, damaged -> [String: Any] in
            let look = GameFilesLook(missing: missing, damaged: damaged)
            return ["missing": missing, "damaged": damaged, "problem": GameFilesWords.problem(look) as Any? ?? NSNull(),
                    "row": GameFilesWords.row(look), "title": GameFilesWords.bannerTitle(damaged), "text": GameFilesWords.bannerText(damaged),
                    "status": GameFilesWords.status(damaged: damaged.count), "attention": GameFilesWords.attention(damaged.count),
                    "checked": GameFilesWords.checked(damaged: damaged.count, when: "22 Dec at 14:02")]
        }
        let amounts: [(Int64, Int64)] = [(0, 3_685_129_248), (1_690_000_000, 4_100_000_000), (3_685_129_247, 3_685_129_248), (49_999_999, 949_999_999)]
        let progress = amounts.map { done, total -> [String: Any] in
            let progress = GameFilesProgress(file: "main/iw_07.iwd", done: done, total: total)
            return ["done": done, "total": total, "checking": GameFilesWords.checking(progress), "waiting": GameFilesWords.waiting(progress)]
        }
        let sizes: [Int64] = [0, 1, 499_999, 949_999_999, 950_000_000, 3_499_999_999, 3_685_129_248, 4_500_000_000]
        let waits: [Int64] = [1, 1_499_999, 1_500_000, 2_249_999, 2_250_000, 3_600_000, 14_249_999, 14_999_999, 15_000_000, 52_000_000, 86_249_999, 86_250_000,
                              89_000_000, 89_999_999, 90_000_000, 97_499_999, 97_500_000, 117_000_000, 148_000_000, 195_000_000, 2_000_000_000]
        // What Launch names, by the archives that are there: gaps, a folder that has gone, and one language's own numbers.
        let sixteen = names(Array(0..<16)), english = (0..<12).map { String(format: "main/localized_english_iw%02d.iwd", $0) }
        let folders: [[String]] = [
            sixteen, [], english, Array(sixteen.dropLast()), sixteen.filter { $0 != "main/iw_04.iwd" } + english, [sixteen[3]],
            sixteen + english, sixteen + english.filter { $0 != "main/localized_english_iw09.iwd" }, sixteen + english.filter { $0 != "main/localized_english_iw05.iwd" },
            sixteen + Array(english.prefix(9)), sixteen + ["main/localized_german_iw08.iwd", "main/localized_german_iw10.iwd"],
            sixteen.filter { $0 != "main/iw_15.iwd" } + english.filter { $0 != "main/localized_english_iw09.iwd" }]
        let gone = folders.map { there -> [String: Any] in
            let gone = GameArchives.gone(Set(there))
            return ["there": there, "gone": gone, "problem": GameFilesWords.problem(GameFilesLook(missing: gone)) as Any? ?? NSNull()]
        }
        return ["gone": gone, "archives": archives, "changes": changes, "words": words, "progress": progress,
                "stopped": [("file", .file("main/iw_09.iwd")), ("folder", .folder), ("changed", .changed)].map { (why: String, stopped: GameFilesStopped) in ["why": why, "text": GameFilesWords.stopped(stopped)] },
                "never": sizes.map { ["bytes": $0, "text": GameFilesWords.neverChecked($0)] },
                "waits": waits.map { bytes -> [String: Any] in let wait = HostingCustom.wait(bytes); return ["bytes": bytes, "words": wait.words, "under": wait.underAMinute] },
                "addresses": addresses()]
    }
    /// The hosting page's three sentences by what the server offers and where from.
    private static func addresses() -> [[String: Any]] {
        var rows: [[String: Any]] = []
        for bytes in [Int64(0), 900_000, 117_000_000] {
            for rules in [HostedServer.Rules.open, .zpam] {
                for (allow, address) in [(true, ""), (true, "https://files.example.org/cod2"), (true, "not an address"), (false, "")] {
                    var server = HostedServer.new(id: "one", name: "Harbour")
                    server.rules = rules; server.allowDownload = allow; server.downloadAddress = address
                    let content = HostedContent(files: bytes == 0 ? [] : [HostedFile(kind: .map, name: "harbour.iwd", copied: ["harbour.iwd"], maps: ["mp_harbour"], archives: ["harbour.iwd"], bytes: bytes, archiveBytes: bytes)])
                    rows.append(["bytes": bytes, "zpam": rules == .zpam, "allow": allow, "address": address,
                                 "detail": HostingCustom.addressDetail(server, content), "downloads": HostingCustom.downloadsLine(server, content),
                                 "running": HostingCustom.runningLine(server, content) as Any? ?? NSNull()])
                }
            }
        }
        return rows
    }
}
