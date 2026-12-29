import Foundation

/// The check of the game files, on archives made up here. With `--data <game folder>` it checks that folder
/// instead, read only, and says how long both checks took.
@main struct GameFilesTests {
    nonisolated(unsafe) static var failures = 0, passed = 0
    static func expect(_ condition: Bool, _ what: String) {
        if condition { passed += 1 } else { failures += 1; print("FAIL: \(what)") }
    }
    static func main() throws {
        let arguments = CommandLine.arguments
        if arguments.count == 3, arguments[1] == "--data" { return try measure(arguments[2]) }
        let scratch = URL(fileURLWithPath: arguments[1])
        try setup(scratch)
        try discs(scratch)
        try archives(scratch.appendingPathComponent("a"))
        try control(scratch.appendingPathComponent("b"))
        try remembered(scratch.appendingPathComponent("c"), scratch.appendingPathComponent("home"))
        words()
        print("game files: \(passed) passed, \(failures) failed")
        if failures > 0 { exit(1) }
        print("PASS")
    }

    static func setup(_ scratch: URL) throws {
        let files = FileManager.default, game = scratch.appendingPathComponent("disc"), home = scratch.appendingPathComponent("private")
        try ArchiveFixture.folder(game)
        try files.setAttributes([.posixPermissions: 0o555], ofItemAtPath: game.path)
        defer { try? files.setAttributes([.posixPermissions: 0o755], ofItemAtPath: game.path) }
        let check = SetupCheck.inspect(home: home, game: game.path, metal: false)
        expect(check.problem == nil && !files.fileExists(atPath: home.path), "read-only game passes without a write")
        expect(SetupCheck.destination(game, bytes: 1, download: true) != nil, "download needs a writable folder")
        expect(SetupCheck.destination(home, bytes: .max, download: true) != nil, "download needs space")
        expect(SetupCheck.inspect(home: home, game: scratch.path, metal: false).problem != nil, "missing game refused")
        let marker = scratch.appendingPathComponent("progress")
        try Data("prepared\n".utf8).write(to: marker)
        expect(SetupProgress.completed(marker), "earlier setup stays complete")
        let state = SetupProgress(gameFolder: game.path, shadersReady: false, keySaved: false)
        try JSONEncoder().encode(state).write(to: marker)
        expect(SetupProgress.completed(marker) && state.needsSetup, "completion preserves a deliberate skip")
        var partial = state
        partial.through = .game
        try JSONEncoder().encode(partial).write(to: marker)
        expect(!SetupProgress.completed(marker) && SetupProgress.read(marker) == partial, "a saved step does not complete Setup")
        try Data("unfinished".utf8).write(to: marker)
        expect(!SetupProgress.completed(marker), "partial record needs repair")
    }

    static func measure(_ folder: String) throws {
        let clock = ContinuousClock()
        var look = GameFilesLook()
        for _ in 0..<3 { print("quick look:", try clock.measure { look = try GameFilesCheck.look(folder) }) }
        print("archives: \(look.files.count), bytes: \(look.bytes), missing: \(look.missing), damaged: \(look.damaged)")
        guard look.missing.isEmpty else { return }
        var result: GameFilesResult?
        print("full check:", try clock.measure { result = try GameFilesCheck.full(folder, control: GameFilesControl()) })
        print("damaged: \(result!.damaged)")
    }

    static func archives(_ folder: URL) throws {
        let files = FileManager.default, nine = folder.appendingPathComponent("main/iw_09.iwd"), whole = ArchiveFixture.archive()
        try ArchiveFixture.folder(folder)
        try Data("not the game's".utf8).write(to: folder.appendingPathComponent("main/z_custom.iwd"))
        func full() throws -> [String] { try GameFilesCheck.full(folder.path, control: GameFilesControl()).damaged }
        func look() throws -> GameFilesLook { try GameFilesCheck.look(folder.path) }
        let first = try look()
        expect(first.missing.isEmpty && first.damaged.isEmpty && first.files.count == 17 && first.bytes == Int64(whole.count * 17), "a whole folder, without a custom archive in it")
        expect(try full().isEmpty, "a whole folder in the full check")
        for (what, data, atOnce) in ArchiveFixture.damage() {
            try data.write(to: nine)
            expect(try look().damaged == (atOnce ? ["main/iw_09.iwd"] : []), "quick look: \(what)")
            expect(try full() == ["main/iw_09.iwd"], "full check: \(what)")
        }
        for (what, data) in ArchiveFixture.harmless() {
            try data.write(to: nine)
            expect(try look().damaged.isEmpty && full().isEmpty, "the game reads it: \(what)")
        }
        // Every place a copy can stop, and every byte of the table of contents changed: an answer, never a crash.
        for length in stride(from: 0, to: whole.count, by: 97) { try whole.prefix(length).write(to: nine); expect(try full() == ["main/iw_09.iwd"], "cut at \(length)") }
        let table = whole.range(of: Data([0x50, 0x4b, 1, 2]))!.lowerBound
        for at in table..<whole.count { try ArchiveFixture.changed(whole, at).write(to: nine); _ = try look(); _ = try full() }
        try whole.write(to: nine)
        let language = folder.appendingPathComponent("main/localized_english_iw00.iwd")
        try ArchiveFixture.damage().first { !$0.atOnce }!.data.write(to: language)
        expect(try full() == ["main/localized_english_iw00.iwd"], "a localised archive is read too")
        try whole.prefix(whole.count / 2).write(to: language)
        expect(try look().damaged.isEmpty && full() == ["main/localized_english_iw00.iwd"], "a localised archive that is cut off never stops Setup, and the full check names it")
        try files.removeItem(at: language)
        expect(try full().isEmpty && look().missing.isEmpty, "no localised archive is said to be missing")
        try files.removeItem(at: folder.appendingPathComponent("main/iw_15.iwd"))
        expect(try look().missing == ["main/iw_15.iwd"], "only iw_15 missing")
        try files.removeItem(at: nine)
        expect(try look().missing == ["main/iw_09.iwd", "main/iw_15.iwd"], "two missing")
        // A folder in an archive's place counts as missing; a file that can't be read is not damaged.
        try files.createDirectory(at: nine, withIntermediateDirectories: false)
        expect(try look().missing.contains("main/iw_09.iwd"), "a folder in an archive's place")
        try files.removeItem(at: nine); try whole.write(to: nine)
        try files.setAttributes([.posixPermissions: 0], ofItemAtPath: nine.path)
        expect(try look().damaged.isEmpty, "a file that can't be read isn't damaged")
        do { _ = try full(); expect(false, "the check stops at a file it can't read") } catch { expect(error as? GameFilesStopped == .file("main/iw_09.iwd"), "stopped: \(error)") }
        try files.setAttributes([.posixPermissions: 0o444], ofItemAtPath: nine.path)
        do { _ = try GameFilesCheck.full(folder.path + "-gone", control: GameFilesControl()); expect(false, "a folder that is gone") } catch { expect(error as? GameFilesStopped == .folder, "gone: \(error)") }
    }

    static func control(_ folder: URL) throws {
        try ArchiveFixture.folder(folder)
        // Changed while it was being checked: no answer.
        do {
            _ = try GameFilesCheck.full(folder.path, control: GameFilesControl()) { progress in
                if progress.file == "main/iw_05.iwd" { try? Data().write(to: folder.appendingPathComponent("main/iw_06.iwd")) }
            }
            expect(false, "files that change under the check")
        } catch { expect(error as? GameFilesStopped == .changed, "changed: \(error)") }
        // The same for the file it is reading, which ends before the table of contents said it would.
        try ArchiveFixture.archive().write(to: folder.appendingPathComponent("main/iw_06.iwd"))
        do {
            var pieces = 0
            _ = try GameFilesCheck.full(folder.path, control: GameFilesControl()) { progress in
                if progress.file == "main/iw_06.iwd" { pieces += 1; if pieces == 2 { truncate(folder.appendingPathComponent("main/iw_06.iwd").path, 60) } }
            }
            expect(false, "a file that is cut while it is read")
        } catch { expect(error as? GameFilesStopped == .changed, "cut: \(error)") }
        // And a folder that goes away meanwhile, whatever it was reading.
        let away = folder.deletingLastPathComponent().appendingPathComponent("away")
        try ArchiveFixture.archive().write(to: folder.appendingPathComponent("main/iw_06.iwd"))
        do {
            _ = try GameFilesCheck.full(folder.path, control: GameFilesControl()) { progress in
                if progress.file == "main/iw_07.iwd" { try? FileManager.default.moveItem(at: folder, to: away) }
            }
            expect(false, "a folder that goes away under the check")
        } catch { expect(error as? GameFilesStopped == .folder, "went away: \(error)") }
        try FileManager.default.moveItem(at: away, to: folder)
        try ArchiveFixture.archive().write(to: folder.appendingPathComponent("main/iw_06.iwd"))
        var amounts: [Int64] = []
        let result = try GameFilesCheck.full(folder.path, control: GameFilesControl()) { amounts.append($0.done); expect($0.done <= $0.total, "never past the end") }
        expect(amounts == amounts.sorted() && amounts.count > 17 && result.damaged.isEmpty, "progress only goes up")
        let control = GameFilesControl(), done = DispatchSemaphore(value: 0)
        nonisolated(unsafe) var outcome: Error?
        nonisolated(unsafe) var pieces = 0
        control.wait(true)
        Thread.detachNewThread {
            do { _ = try GameFilesCheck.full(folder.path, control: control) { _ in pieces += 1 } } catch { outcome = error }
            done.signal()
        }
        expect(done.wait(timeout: .now() + 0.4) == .timedOut && pieces == 0, "it waits while the game runs")
        control.cancel()
        expect(done.wait(timeout: .now() + 1) == .success && outcome is CancellationError, "Cancel ends it within a second, also while it waits")
    }

    static func remembered(_ folder: URL, _ home: URL) throws {
        try ArchiveFixture.folder(folder)
        let record = home.appendingPathComponent(GameFilesRecord.name)
        func known(_ path: String? = nil) throws -> GameFilesResult? { GameFilesRecord.result(record, folder: path ?? folder.path, files: try GameFilesCheck.files(folder.path)) }
        expect(try known() == nil, "nothing remembered yet")
        var result = try GameFilesCheck.full(folder.path, control: GameFilesControl())
        result.checkedAt = Date(timeIntervalSince1970: 1_797_940_920)
        try GameFilesRecord.remember(result, in: record)
        expect(try known() == result, "a result comes back the same")
        expect(try known("/elsewhere") == nil, "it belongs to its folder")
        let three = folder.appendingPathComponent("main/iw_03.iwd")
        let date = try FileManager.default.attributesOfItem(atPath: three.path)[.modificationDate] as! Date
        try FileManager.default.setAttributes([.modificationDate: date.addingTimeInterval(1)], ofItemAtPath: three.path)
        expect(try known() == nil, "another file date forgets it")
        try FileManager.default.setAttributes([.modificationDate: date], ofItemAtPath: three.path)
        try (ArchiveFixture.archive() + Data([0])).write(to: three)
        expect(try known() == nil, "another size forgets it")
        for index in 0..<12 { try GameFilesRecord.remember(.init(folder: "/copy\(index)", files: result.files, damaged: [], checkedAt: Date()), in: record) }
        expect(GameFilesRecord.read(record).count == 8 && GameFilesRecord.read(record).first?.folder == "/copy11", "the newest eight folders are kept")
        try Data("{".utf8).write(to: record)
        expect(GameFilesRecord.read(record).isEmpty, "a broken record is no record")
        expect(try FileManager.default.contentsOfDirectory(atPath: folder.path) == ["main"], "nothing is written into the game folder")
    }

    static func words() {
        func problem(missing: [Int] = [], damaged: [String] = []) -> String? { GameFilesWords.problem(.init(missing: missing.map { String(format: "main/iw_%02d.iwd", $0) }, damaged: damaged)) }
        expect(problem() == nil, "nothing wrong, nothing said")
        expect(problem(missing: [4, 11, 13]) == "These files are missing: main/iw_04.iwd, main/iw_11.iwd and main/iw_13.iwd. Copy them from your disc or let Steam verify the game, then check again.", "three missing")
        expect(problem(missing: [4]) == "This file is missing: main/iw_04.iwd. Copy it from your disc or let Steam verify the game, then check again.", "one missing")
        expect(problem(missing: [15]) == "This is an older version of the game: main/iw_15.iwd comes with the 1.3 update. Install the official 1.3 update, or let Steam verify the game, then check again.", "an older version")
        expect(problem(missing: [4, 15]) == "These files are missing: main/iw_04.iwd and main/iw_15.iwd. Copy them from your disc or let Steam verify the game, then check again. main/iw_15.iwd comes with the official 1.3 update, not the disc.", "iw_15 among others")
        expect(problem(damaged: ["main/iw_15.iwd"]) == "main/iw_15.iwd is damaged or wasn’t copied completely, so parts of the game are missing. Install the official 1.3 update again, or let Steam verify the game, then check again.", "iw_15 damaged")
        expect(problem(damaged: ["main/iw_09.iwd", "main/iw_15.iwd"]) == "main/iw_09.iwd and main/iw_15.iwd are damaged or weren’t copied completely, so parts of the game are missing. Copy them again from your disc or let Steam verify the game, then check again. main/iw_15.iwd comes with the official 1.3 update, not the disc.", "iw_15 damaged with another")
        for (names, disc) in [(["main/iw_09.iwd"], "copy the file again"), (["main/iw_09.iwd", "main/iw_12.iwd"], "copy the two files again"), (["main/iw_15.iwd"], "install the official 1.3 update again"),
                              (["main/iw_09.iwd", "main/iw_15.iwd"], "copy the files again, and install the official 1.3 update again for main/iw_15.iwd"),
                              (["main/localized_english_iw11.iwd"], "copy it again, or install the official 1.3 update again if it isn’t on the disc"),
                              (["main/iw_09.iwd", "main/localized_english_iw11.iwd"], "copy the two files again, or install the official 1.3 update again for main/localized_english_iw11.iwd if it isn’t on the disc")] {
            expect(GameFilesWords.bannerText(names) == "From Steam: open the game’s Properties › Installed Files there and choose Verify integrity of game files. From a disc: \(disc). Then verify here once more. CoD2 Unbound never changes these files.", "from a disc: \(names)")
        }
        expect(problem(missing: Array(4..<16)) == "This folder is missing main/iw_04.iwd and 11 more game archives. Choose the Call of Duty 2 folder itself, the one that contains “main” with iw_00.iwd through iw_15.iwd.", "the wrong folder")
        expect(problem(damaged: ["main/iw_09.iwd"]) == "main/iw_09.iwd is damaged or wasn’t copied completely, so parts of the game are missing. Copy it again from your disc or let Steam verify the game, then check again.", "one damaged")
        expect(GameFilesWords.row(.init(damaged: ["main/iw_09.iwd", "main/iw_12.iwd"])) == "All 16 game archives present, two of them incomplete", "the row for two damaged")
        expect(GameFilesWords.row(.init(missing: ["main/iw_15.iwd"])) == "15 of 16 game archives found", "the row for one missing")
        expect(GameFilesWords.neverChecked(3_693_000_000) == "Not checked yet. The check reads every file, about 4 GB, and usually takes about a minute.", "the size is measured")
        expect(GameFilesWords.checking(.init(file: "main/iw_07.iwd", done: 1_690_000_000, total: 4_100_000_000)) == "Checking main/iw_07.iwd · 1.6 of 4.1 GB. You can go on using CoD2 Unbound.", "checking")
        for (why, words) in [(GameFilesStopped.file("main/iw_09.iwd"), "main/iw_09.iwd couldn’t be read. Verify again; if it stops there again, copy that file again."),
                             (.folder, "the game folder couldn’t be read. Connect its drive, then verify again."), (.changed, "the game files changed while it ran. Verify again.")] {
            expect(GameFilesWords.stopped(why) == "The check stopped: " + words, "stopped: \(why)")
        }
        expect(GameFilesWords.bannerTitle((1...8).map { "main/iw_0\($0).iwd" }) == "main/iw_01.iwd, main/iw_02.iwd, main/iw_03.iwd, main/iw_04.iwd, main/iw_05.iwd and 3 more are damaged or weren’t copied completely.", "at most five are named")
        for (bytes, words) in [(Int64(1), "less than a minute"), (1_499_999, "less than a minute"), (1_500_000, "1 minute"), (3_600_000, "2 minutes"), (14_999_999, "10 minutes"),
                               (52_000_000, "35 minutes"), (89_000_000, "1 hour"), (90_000_000, "1 hour"), (117_000_000, "1 hour 20 minutes"), (148_000_000, "1 hour 40 minutes"),
                               (195_000_000, "2 hours 10 minutes")] {
            expect(HostingCustom.wait(bytes).words == words, "\(bytes) bytes wait \(words), not \(HostingCustom.wait(bytes).words)")
        }
    }
}
