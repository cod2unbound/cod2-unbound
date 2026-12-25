import Darwin
import Foundation
import zlib

// Are the player's game files complete? Two checks of the same archives: a quick look (names, sizes and each
// archive's table of contents) when a folder is chosen, and the full check, which unpacks every file inside in
// memory and compares it with the checksum stored beside it. The game folder is only ever read.
// Foundation only, so the unit tests and the Windows core can follow it line by line; the launcher's own state
// is in ModelGameFiles.swift.

/// The game's sixteen archives, main/iw_00.iwd through main/iw_15.iwd.
enum GameArchives {
    static let names = (0..<16).map { String(format: "iw_%02d.iwd", $0) }
    /// For a folder that isn't valid game data: how many archives its likeliest `main` holds and which
    /// are missing. The folder itself, its `main`, or an app's Resources are looked at, as setup accepts them.
    static func survey(_ folder: String) -> (found: Int, missing: [String]) {
        let root = URL(fileURLWithPath: folder)
        var candidates = ["main", "Contents/Resources/main", "Contents/main", "Call of Duty 2.app/Contents/Resources/main"].map { root.appendingPathComponent($0) }
        // Someone who picks “main” itself gets the count of what's in it.
        if root.lastPathComponent.lowercased() == "main" { candidates.insert(root, at: 0) }
        var best: (found: Int, missing: [String]) = (0, names.map { "main/" + $0 })
        for main in candidates {
            let present = Set(((try? FileManager.default.contentsOfDirectory(atPath: main.path)) ?? []).map { $0.lowercased() })
            let missing = names.filter { !present.contains($0) }
            if names.count - missing.count > best.found { best = (names.count - missing.count, missing.map { "main/" + $0 }) }
        }
        return best
    }
    /// What is gone from a folder the game was set up with, from the archives that are there (lower case, with
    /// `main/`). Nothing when none of the sixteen is there: then the folder has moved or its drive isn't connected.
    static func gone(_ there: Set<String>) -> [String] {
        let missing = names.map { "main/" + $0 }.filter { !there.contains($0) }
        guard missing.count < names.count else { return [] }
        // The English game's own sentences. Without them an error in the game shows only its internal name. Between
        // its two neighbours it is a gap; other languages can be numbered differently, so nothing is said of them.
        func english(_ number: Int) -> String { String(format: "main/localized_english_iw%02d.iwd", number) }
        let sentences = there.contains(english(8)) && there.contains(english(10)) && !there.contains(english(9))
        return missing + (sentences ? [english(9)] : [])
    }
}

/// One archive of the game as it is on disk: `main/iw_07.iwd`, its size and its file date.
struct GameFile: Codable, Equatable, Sendable {
    var name: String
    var bytes: Int64
    /// Nanoseconds since 1970: a remembered result counts only while this is the same.
    var modified: Int64
}

/// What the quick look found.
struct GameFilesLook: Equatable, Sendable {
    /// Of the sixteen, `main/iw_00.iwd` through `main/iw_15.iwd`.
    var missing: [String] = []
    /// Of the sixteen, those without a whole table of contents: a copy that stopped, or something else under
    /// that name. A localised one never stops Setup; the full check names it.
    var damaged: [String] = []
    var files: [GameFile] = []
    var bytes: Int64 { files.reduce(0) { $0 + $1.bytes } }
}

/// What the full check found in one folder.
struct GameFilesResult: Codable, Equatable, Sendable {
    var folder: String
    var files: [GameFile]
    var damaged: [String]
    var checkedAt: Date
}

struct GameFilesProgress: Equatable, Sendable {
    /// The archive being read.
    var file: String
    var done: Int64
    var total: Int64
}

/// Cancel, and the wait while the game runs. Read by the check between two pieces of a file.
final class GameFilesControl: @unchecked Sendable {
    private let lock = NSCondition()
    private var cancelled = false, waiting = false
    func cancel() { lock.withLock { cancelled = true; lock.broadcast() } }
    func wait(_ on: Bool) { lock.withLock { waiting = on; lock.broadcast() } }
    /// Returns when the check may go on, or throws once it was cancelled.
    func proceed() throws {
        lock.lock(); defer { lock.unlock() }
        while waiting && !cancelled { lock.wait() }
        if cancelled { throw CancellationError() }
    }
}

/// Why a full check ended without an answer. None of these says that a file is damaged.
enum GameFilesStopped: Error, Equatable {
    case file(String), folder, changed
}

/// The files that hold the keys the game sets by itself, read from the player's own archives.
enum GameKeyFiles {
    static let names = ["default_localize_mp.cfg", "default_mp.cfg", "language.cfg"]

    /// Each file from the archive the game takes it from: the last one by name first, and a language's after all others.
    /// Empty when an archive can't be read or more than one language is there: then nobody knows what the game takes.
    static func read(_ folder: String) -> [String: Data] {
        guard let files = try? GameFilesCheck.files(folder) else { return [:] }
        let localized = files.filter { $0.name.lowercased().hasPrefix("main/localized_") }
        guard Set(localized.map { $0.name.lowercased().split(separator: "_")[1] }).count <= 1 else { return [:] }
        var found: [String: Data] = [:]
        for file in files.filter({ !localized.contains($0) }).reversed() + localized.reversed() {
            let url = URL(fileURLWithPath: folder).appendingPathComponent(file.name)
            guard let directory = try? IWDDirectory(url), let archive = try? FileHandle(forReadingFrom: url) else { return [:] }
            defer { try? archive.close() }
            // The game counts an empty file as missing.
            for entry in directory.entries where entry.expanded > 0 {
                let name = entry.name.lowercased()
                guard names.contains(name), found[name] == nil else { continue }
                guard let text = directory.read(name, from: archive) else { return [:] }
                found[name] = text
            }
        }
        return found
    }
}

enum GameFilesCheck {
    /// The folder, or something in it, can't be read.
    struct Unreadable: Error {}

    /// The most of one entry held in memory, packed and unpacked.
    static let piece = 256 * 1024

    /// The game's archives in `folder`: the sixteen, and every localised one that is there.
    static func files(_ folder: String) throws -> [GameFile] {
        let main = URL(fileURLWithPath: folder).appendingPathComponent("main")
        guard let names = try? FileManager.default.contentsOfDirectory(atPath: main.path) else { throw Unreadable() }
        return names.filter(isGameArchive).sorted { $0.lowercased() < $1.lowercased() }.compactMap { name in
            var info = stat()
            guard stat(main.appendingPathComponent(name).path, &info) == 0, info.st_mode & S_IFMT == S_IFREG else { return nil }
            return GameFile(name: "main/" + name, bytes: Int64(info.st_size),
                            modified: Int64(info.st_mtimespec.tv_sec) * 1_000_000_000 + Int64(info.st_mtimespec.tv_nsec))
        }
    }
    /// The archives gone from `folder`, for Launch; nothing when the folder itself can't be read.
    static func gone(_ folder: String) -> [String] {
        guard let files = try? files(folder) else { return [] }
        return GameArchives.gone(Set(files.map { $0.name.lowercased() }))
    }
    static func isGameArchive(_ name: String) -> Bool {
        let lower = name.lowercased()
        return lower.range(of: #"^(iw_(0[0-9]|1[0-5])|localized_[a-z]+_iw[0-9][0-9])\.iwd$"#, options: .regularExpression) != nil
    }

    /// The quick look: no contents are read.
    static func look(_ folder: String) throws -> GameFilesLook {
        var look = GameFilesLook()
        look.files = try files(folder)
        let there = Set(look.files.map { $0.name.lowercased() })
        look.missing = GameArchives.names.map { "main/" + $0 }.filter { !there.contains($0) }
        for file in look.files where file.name.lowercased().hasPrefix("main/iw_") {
            guard let handle = open(folder, file) else { continue }
            defer { try? handle.close() }
            if try contents(handle) == nil { look.damaged.append(file.name) }
        }
        return look
    }

    /// The full check, one archive at a time. `progress` is called for each piece read. Throws `GameFilesStopped`
    /// when it can't come to an answer.
    static func full(_ folder: String, control: GameFilesControl, progress: (GameFilesProgress) -> Void = { _ in }) throws -> GameFilesResult {
        guard let files = try? files(folder), !files.isEmpty else { throw GameFilesStopped.folder }
        /// What went wrong when `name` couldn't be read, or nil for the look back at the end.
        func stopped(_ name: String?) -> GameFilesStopped? {
            // A drive that went away or a copy still being made is not damage.
            guard let now = try? self.files(folder), !now.isEmpty else { return .folder }
            return now == files ? name.map { .file($0) } : .changed
        }
        let total = files.reduce(0) { $0 + $1.bytes }
        var done: Int64 = 0, damaged: [String] = []
        for file in files {
            try control.proceed()
            progress(.init(file: file.name, done: done, total: total))
            do {
                guard let handle = open(folder, file) else { throw Unreadable() }
                defer { try? handle.close() }
                // 4 GB of game files must not push everything else out of the Mac's file cache.
                _ = fcntl(handle.fileDescriptor, F_NOCACHE, 1)
                let whole = try autoreleasepool {
                    try isWhole(handle, control: control) { read in progress(.init(file: file.name, done: done + min(read, file.bytes), total: total)) }
                }
                if !whole { damaged.append(file.name) }
            } catch is Unreadable { throw stopped(file.name) ?? .file(file.name) }
            done += file.bytes
        }
        if let stopped = stopped(nil) { throw stopped }
        return GameFilesResult(folder: folder, files: files, damaged: damaged, checkedAt: Date())
    }

    private static func open(_ folder: String, _ file: GameFile) -> FileHandle? {
        let descriptor = Darwin.open(URL(fileURLWithPath: folder).appendingPathComponent(file.name).path, O_RDONLY | O_CLOEXEC | O_NONBLOCK)
        guard descriptor >= 0 else { return nil }
        let handle = FileHandle(fileDescriptor: descriptor, closeOnDealloc: true)
        var info = stat()
        return fstat(descriptor, &info) == 0 && info.st_mode & S_IFMT == S_IFREG ? handle : nil
    }

    /// The archive's entries in the order they lie in the file, or nil when its table of contents is missing or
    /// doesn't add up: each entry must fit before the table and none may lie over another. Names that share the
    /// very same bytes, as some packers write them, are listed once.
    private static func contents(_ handle: FileHandle) throws -> (entries: [IWDDirectory.Entry], end: Int)? {
        let directory: IWDDirectory
        do { directory = try IWDDirectory(handle) } catch is IWDDirectory.NotAnArchive { return nil } catch { throw Unreadable() }
        guard directory.exact, !directory.entries.isEmpty else { return nil }
        var entries: [IWDDirectory.Entry] = [], end = 0
        for entry in directory.entries.sorted(by: { $0.offset < $1.offset }) {
            if var same = entries.last, same.offset == entry.offset {
                same.name = entry.name; same.flags = entry.flags
                if same == entry, entry.flags & 1 == 0 { continue }
            }
            guard entry.offset >= end, [0, 8].contains(entry.method), entry.flags & 1 == 0 else { return nil }
            end = entry.offset + 30 + entry.compressed
            guard end <= directory.start else { return nil }
            entries.append(entry)
        }
        return (entries, directory.start)
    }

    private static func isWhole(_ handle: FileHandle, control: GameFilesControl, read report: (Int64) -> Void) throws -> Bool {
        guard let (entries, end) = try contents(handle) else { return false }
        let packed = UnsafeMutablePointer<UInt8>.allocate(capacity: piece), unpacked = UnsafeMutablePointer<UInt8>.allocate(capacity: piece)
        defer { packed.deallocate(); unpacked.deallocate() }
        var stream = z_stream()
        guard inflateInit2_(&stream, -MAX_WBITS, ZLIB_VERSION, Int32(MemoryLayout<z_stream>.size)) == Z_OK else { throw Unreadable() }
        defer { inflateEnd(&stream) }
        func read(_ count: Int, at offset: Int) throws {
            var have = 0
            while have < count {
                let got = pread(handle.fileDescriptor, packed + have, count - have, off_t(offset + have))
                if got < 0, errno == EINTR { continue }
                // The sizes fit the file when it was opened: an early end means it changed.
                guard got > 0 else { throw Unreadable() }
                have += got
            }
        }
        for (index, entry) in entries.enumerated() {
            try control.proceed()
            try read(30, at: entry.offset)
            guard packed[0] == 0x50, packed[1] == 0x4b, packed[2] == 3, packed[3] == 4 else { return false }
            // The game opens a file only when the header before it agrees with the table; with bit 3 of the flags
            // the checksum and the sizes stand after the file instead.
            func word(_ at: Int) -> Int { Int(packed[at]) | Int(packed[at + 1]) << 8 }
            func dword(_ at: Int) -> Int { word(at) | word(at + 2) << 16 }
            guard word(8) == entry.method, word(26) == entry.nameBytes,
                  word(6) & 8 != 0 || (dword(14) == Int(entry.crc) && dword(18) == entry.compressed && dword(22) == entry.expanded) else { return false }
            var position = entry.offset + 30 + word(26) + word(28)
            let limit = index + 1 < entries.count ? entries[index + 1].offset : end
            guard position + entry.compressed <= limit else { return false }
            var left = entry.compressed, length = 0, crc = crc32(0, nil, 0)
            if entry.method == 0 {
                guard entry.compressed == entry.expanded else { return false }
                while left > 0 {
                    try control.proceed()
                    let count = min(left, piece)
                    try read(count, at: position)
                    crc = crc32(crc, packed, uInt(count))
                    position += count; left -= count
                    report(Int64(position))
                }
            } else {
                guard inflateReset(&stream) == Z_OK else { throw Unreadable() }
                stream.avail_in = 0
                var status = Z_OK
                // Each turn takes in packed bytes or gives out unpacked ones, or zlib says it can do neither.
                while status == Z_OK {
                    try control.proceed()
                    if stream.avail_in == 0, left > 0 {
                        let count = min(left, piece)
                        try read(count, at: position)
                        position += count; left -= count
                        stream.next_in = packed; stream.avail_in = uInt(count)
                        report(Int64(position))
                    }
                    stream.next_out = unpacked; stream.avail_out = uInt(piece)
                    status = inflate(&stream, Z_NO_FLUSH)
                    guard status == Z_OK || status == Z_STREAM_END else { return false }
                    let made = piece - Int(stream.avail_out)
                    length += made
                    guard length <= entry.expanded else { return false }
                    crc = crc32(crc, unpacked, uInt(made))
                }
                // Packed bytes left over after the end hurt nobody: the game stops where the file is complete.
                guard length == entry.expanded else { return false }
            }
            guard UInt32(crc) == entry.crc else { return false }
        }
        return true
    }
}

/// The results of earlier full checks, one per game folder, in the launcher's own data folder.
enum GameFilesRecord {
    static let name = "game-files-check.json"
    private static let limit = 8
    private struct Stored: Codable { var version = 1; var results: [GameFilesResult] }

    static func read(_ file: URL) -> [GameFilesResult] {
        guard let handle = try? FileHandle(forReadingFrom: file), let data = try? handle.read(upToCount: 1 << 20),
              let stored = try? JSONDecoder().decode(Stored.self, from: data), stored.version == 1 else { return [] }
        return stored.results
    }
    /// The result remembered for `folder`, while every file is still the one that was checked.
    static func result(_ file: URL, folder: String, files: [GameFile]) -> GameFilesResult? {
        read(file).first { $0.folder == folder && !files.isEmpty && $0.files == files }
    }
    static func remember(_ result: GameFilesResult, in file: URL) throws {
        let others = read(file).filter { $0.folder != result.folder }
        try PrivateFile.write(try JSONEncoder().encode(Stored(results: Array(([result] + others).prefix(limit)))), to: file)
    }
}

/// Every sentence about the game files, for Setup, Settings › Game Data and Home.
enum GameFilesWords {
    static let newest = "main/iw_15.iwd"
    /// The most files a sentence names; with more missing, the folder is probably the wrong one.
    static let named = 5

    static func list(_ names: [String]) -> String {
        if names.count > named { return names.prefix(named).joined(separator: ", ") + " and \(names.count - named) more" }
        guard names.count > 1 else { return names.first ?? "" }
        return names.dropLast().joined(separator: ", ") + " and " + names[names.count - 1]
    }
    static func number(_ count: Int) -> String {
        let words = ["no", "one", "two", "three", "four", "five", "six", "seven", "eight", "nine", "ten", "eleven", "twelve"]
        return words.indices.contains(count) ? words[count] : String(count)
    }

    // MARK: Setup

    /// The row under the folder for a folder that can't be used yet.
    static func row(_ look: GameFilesLook) -> String {
        guard look.missing.isEmpty else { return "\(16 - look.missing.count) of 16 game archives found" }
        return "All 16 game archives present, \(number(look.damaged.count)) of them incomplete"
    }
    /// Why the folder can't be used yet, and what to do; nil when the quick look found nothing wrong.
    static func problem(_ look: GameFilesLook) -> String? {
        if look.missing.count > named {
            let more = look.missing.count - 1
            return "This folder is missing \(look.missing[0]) and \(more) more game archives. Choose the Call of Duty 2 folder itself, the one that contains “main” with iw_00.iwd through iw_15.iwd."
        }
        if look.missing == [newest] {
            return "This is an older version of the game: \(newest) comes with the 1.3 update. Install the official 1.3 update, or let Steam verify the game, then check again."
        }
        if !look.missing.isEmpty {
            let one = look.missing.count == 1
            return "\(one ? "This file is" : "These files are") missing: \(list(look.missing)). Copy \(one ? "it" : "them") from your disc or let Steam verify the game, then check again.\(newestNote(look.missing))"
        }
        guard !look.damaged.isEmpty else { return nil }
        if look.damaged.count == 1, hasNewest(look.damaged) {
            return damaged(look.damaged) + ", so parts of the game are missing. Install the official 1.3 update again, or let Steam verify the game, then check again."
        }
        let one = look.damaged.count == 1
        return damaged(look.damaged) + ", so parts of the game are missing. Copy \(one ? "it" : "them") again from your disc or let Steam verify the game, then check again.\(newestNote(look.damaged))"
    }
    /// The last archive came with the updates of 2006: a disc of 2005 doesn't have it.
    private static func hasNewest(_ names: [String]) -> Bool { names.contains { $0.lowercased() == newest } }
    private static func newestNote(_ names: [String]) -> String {
        hasNewest(names) ? " \(newest) comes with the official 1.3 update, not the disc." : ""
    }
    private static func damaged(_ names: [String]) -> String {
        list(names) + (names.count == 1 ? " is damaged or wasn’t copied completely" : " are damaged or weren’t copied completely")
    }

    // MARK: Settings › Game Data

    /// “about 4 GB”, measured from the files that are there.
    static func about(_ bytes: Int64) -> String {
        bytes >= 950_000_000 ? "about \((bytes + 500_000_000) / 1_000_000_000) GB" : "about \(max(1, (bytes + 500_000) / 1_000_000)) MB"
    }
    static func amount(_ progress: GameFilesProgress) -> String {
        // Rounded down, so the last file never reads as finished before it is.
        func tenths(_ bytes: Int64) -> String { "\(bytes / 1_000_000_000).\(bytes % 1_000_000_000 / 100_000_000)" }
        return "\(tenths(progress.done)) of \(tenths(progress.total + 50_000_000)) GB"
    }
    static func neverChecked(_ bytes: Int64?) -> String {
        guard let bytes, bytes > 0 else { return "Not checked yet." }
        return "Not checked yet. The check reads every file, \(about(bytes)), and usually takes about a minute."
    }
    static func checking(_ progress: GameFilesProgress) -> String {
        "Checking \(progress.file) · \(amount(progress)). You can go on using CoD2 Unbound."
    }
    static func waiting(_ progress: GameFilesProgress) -> String { "Waits while the game runs · \(amount(progress))." }
    /// Why the last check gave no answer.
    static func stopped(_ why: GameFilesStopped) -> String {
        "The check stopped: " + {
            switch why {
            case .file(let name): "\(name) couldn’t be read. Verify again; if it stops there again, copy that file again."
            case .folder: "the game folder couldn’t be read. Connect its drive, then verify again."
            case .changed: "the game files changed while it ran. Verify again."
            }
        }()
    }
    static func checked(damaged: Int, when: String) -> String { (damaged == 0 ? "Every file is complete. " : "") + "Checked on \(when)." }
    static func status(damaged: Int) -> String { damaged == 0 ? "Complete" : "\(damaged) damaged" }
    static func bannerTitle(_ names: [String]) -> String { damaged(names) + "." }
    static func bannerText(_ names: [String]) -> String {
        "From Steam: open the game’s Properties › Installed Files there and choose Verify integrity of game files. From a disc: \(fromDisc(names)). Then verify here once more. CoD2 Unbound never changes these files."
    }
    private static func fromDisc(_ names: [String]) -> String {
        let update = "install the official 1.3 update again"
        if hasNewest(names) { return names.count == 1 ? update : "copy the files again, and \(update) for \(newest)" }
        // Some localised archives numbered 11 date from the updates too.
        let localized = names.first { let name = $0.lowercased(); return name.hasPrefix("main/localized_") && name.hasSuffix("_iw11.iwd") }
        if names.count == 1 { return localized == nil ? "copy the file again" : "copy it again, or \(update) if it isn’t on the disc" }
        return "copy the \(number(names.count)) files again" + (localized.map { ", or \(update) for \($0) if it isn’t on the disc" } ?? "")
    }

    // MARK: Home

    static func attention(_ damaged: Int) -> String { damaged == 1 ? "1 game file is damaged" : "\(damaged) game files are damaged" }
    static let attentionFix = "Open Game Data settings"
}
