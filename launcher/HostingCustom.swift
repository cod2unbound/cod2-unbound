import Darwin
import Foundation
import zlib

// Servers › Hosting: maps and mods a host adds to one server, the downloads players get from it, and
// Settings › Game Data › Server downloads (what the game downloaded from servers the player joined).
// Foundation only, so the unit tests and the Windows core can follow it line by line; the views and
// the copying with its sheets live in HostingModel.swift and HostingView.swift.

/// The names inside a game archive (.iwd, a ZIP file), read from its central directory only. Nothing
/// is unpacked. A file that isn't a ZIP, or whose directory doesn't add up, throws.
struct IWDDirectory {
    struct NotAnArchive: Error {}
    /// The most names read from one archive, and the largest directory accepted.
    static let entryLimit = 65_535
    static let directoryLimit = 32 * 1024 * 1024

    private let index: [String: Entry]
    /// What the directory lists, in its own order.
    let entries: [Entry]
    var names: [String] { entries.map(\.name) }
    /// Where the directory begins: every entry's bytes come before it. Like the entries' offsets it counts from the
    /// start of the file, also when something stands in front of the archive.
    let start: Int
    /// The directory lists no more entries than it counts: the game would never see the ones after the last.
    let exact: Bool

    init(_ url: URL) throws {
        let file = try FileHandle(forReadingFrom: url)
        defer { try? file.close() }
        try self.init(file)
    }
    /// An archive already open for reading (a staged copy, read through its held folder).
    init(_ file: FileHandle) throws {
        (entries, start, exact) = try Self.entries(file)
        index = Dictionary(entries.map { ($0.name.lowercased(), $0) }, uniquingKeysWith: { first, _ in first })
    }

    static func names(_ url: URL) throws -> [String] { try IWDDirectory(url).names }
    static func read(_ url: URL, _ name: String, limit: Int = 65_536) -> Data? {
        guard let directory = try? IWDDirectory(url), let file = try? FileHandle(forReadingFrom: url) else { return nil }
        defer { try? file.close() }
        return directory.read(name, from: file, limit: limit)
    }
    struct Entry: Equatable { var name: String; var flags: Int; var method: Int; var crc: UInt32; var compressed: Int; var expanded: Int; var offset: Int; var nameBytes: Int }
    /// A small text file inside the archive (a game type's description, a map list), or nil when it is
    /// missing, larger than `limit`, or can't be read. Stored and deflated entries only.
    func read(_ name: String, from file: FileHandle, limit: Int = 65_536) -> Data? {
        guard let entry = index[name.lowercased()], [0, 8].contains(entry.method),
              entry.expanded <= limit, entry.compressed <= limit else { return nil }
        guard (try? file.seek(toOffset: UInt64(entry.offset))) != nil, let header = try? file.read(upToCount: 30), header.count == 30,
              header[0] == 0x50, header[1] == 0x4b, header[2] == 3, header[3] == 4 else { return nil }
        let skip = (Int(header[26]) | Int(header[27]) << 8) + (Int(header[28]) | Int(header[29]) << 8)
        guard (try? file.seek(toOffset: UInt64(entry.offset + 30 + skip))) != nil, let body = try? file.read(upToCount: entry.compressed),
              body.count == entry.compressed else { return nil }
        if entry.method == 0 { return body.count == entry.expanded ? body : nil }
        var stream = z_stream()
        guard inflateInit2_(&stream, -MAX_WBITS, ZLIB_VERSION, Int32(MemoryLayout<z_stream>.size)) == Z_OK else { return nil }
        defer { inflateEnd(&stream) }
        // ZIP uses raw DEFLATE. A fixed-size output buffer also bounds an incorrect size declaration.
        var output = Data(count: entry.expanded + 1)
        let result = output.withUnsafeMutableBytes { destination in
            body.withUnsafeBytes { source in
                stream.next_in = UnsafeMutablePointer(mutating: source.bindMemory(to: UInt8.self).baseAddress)
                stream.avail_in = UInt32(source.count)
                stream.next_out = destination.bindMemory(to: UInt8.self).baseAddress
                stream.avail_out = UInt32(destination.count)
                return inflate(&stream, Z_FINISH)
            }
        }
        guard result == Z_STREAM_END, stream.total_out == entry.expanded, stream.total_in == body.count else { return nil }
        output.removeLast()
        return output
    }
    private static func entries(_ file: FileHandle) throws -> ([Entry], start: Int, exact: Bool) {
        let length = Int(try file.seekToEnd())
        guard length >= 22, length < Int(UInt32.max) else { throw NotAnArchive() }
        // As the game finds it: the last end record in the last 65,535 bytes, whatever stands after it.
        let tailStart = max(0, length - 65_535)
        try file.seek(toOffset: UInt64(tailStart))
        let tail = [UInt8](try file.read(upToCount: length - tailStart) ?? Data())
        guard tail.count == length - tailStart else { throw NotAnArchive() }
        func word(_ bytes: [UInt8], _ at: Int) -> Int { Int(bytes[at]) | Int(bytes[at + 1]) << 8 }
        func dword(_ bytes: [UInt8], _ at: Int) -> Int { word(bytes, at) | word(bytes, at + 2) << 16 }
        var trailer: Int?
        for offset in stride(from: tail.count - 4, through: 0, by: -1) where dword(tail, offset) == 0x06054b50 { trailer = offset; break }
        guard let trailer, trailer + 22 <= tail.count, word(tail, trailer + 4) == 0, word(tail, trailer + 6) == 0 else { throw NotAnArchive() }
        let count = word(tail, trailer + 10), size = dword(tail, trailer + 12)
        // The directory ends at the end record. Bytes in front of the archive move every place in it by as much.
        let start = tailStart + trailer - size, front = start - dword(tail, trailer + 16)
        guard count <= entryLimit, size <= directoryLimit, start >= 0, front >= 0 else { throw NotAnArchive() }
        try file.seek(toOffset: UInt64(start))
        let directory = [UInt8](try file.read(upToCount: size) ?? Data())
        guard directory.count == size else { throw NotAnArchive() }
        var found: [Entry] = [], offset = 0
        for _ in 0..<count {
            guard offset + 46 <= size, dword(directory, offset) == 0x02014b50 else { throw NotAnArchive() }
            let nameSize = word(directory, offset + 28), next = offset + 46 + nameSize + word(directory, offset + 30) + word(directory, offset + 32)
            guard nameSize > 0, next <= size else { throw NotAnArchive() }
            found.append(Entry(name: String(decoding: directory[(offset + 46)..<(offset + 46 + nameSize)], as: UTF8.self),
                               flags: word(directory, offset + 8), method: word(directory, offset + 10), crc: UInt32(dword(directory, offset + 16)), compressed: dword(directory, offset + 20), expanded: dword(directory, offset + 24), offset: front + dword(directory, offset + 42), nameBytes: nameSize))
            offset = next
        }
        return (found, start, word(tail, trailer + 8) == count && !(offset + 4 <= size && dword(directory, offset) == 0x02014b50))
    }
}

/// One thing a host added to a server: a map archive in its `main` folder, or a mod folder beside it.
struct HostedFile: Codable, Equatable, Sendable, Identifiable {
    enum Kind: String, Codable, Sendable { case map, mod }
    var kind: Kind
    /// `old_mill.iwd` for a map archive; the folder's name for a mod.
    var name: String
    /// What the launcher copied, relative to the server's `main` (a map archive) or to the mod's folder.
    /// Only these are ever removed.
    var copied: [String]
    /// The maps inside (`mp_old_mill`), from `maps/mp/<name>.d3dbsp`.
    var maps: [String]
    /// A mod's own game types (`maps/mp/gametypes/<name>.gsc`, not helpers starting with an underscore,
    /// not the stock five).
    var gameTypes: [String] = []
    /// A mod's name from its description.txt, as the game's Mods menu shows it; empty when it has none.
    var title: String = ""
    /// Names the archives give their maps (`mp/*.arena` long names) and game types (`<type>.txt`), by id.
    var names: [String: String] = [:]
    /// The archives players download: a map archive itself, or the .iwd files at the top of a mod's folder.
    var archives: [String]
    var bytes: Int64
    /// Bytes of `archives` alone.
    var archiveBytes: Int64
    var id: String { "\(kind.rawValue):\(name.lowercased())" }

    /// “Northwind Realism” from description.txt, or the folder's name tidied up.
    var displayName: String { kind == .mod ? (title.isEmpty ? HostingCustom.tidy(name) : title) : name }
    /// The kind badge in the sheet.
    var badge: String { kind == .mod ? "Mod" : maps.count > 1 ? "Map pack" : maps.count == 1 ? "Map" : "Archive" }
    /// The line under its name in the sheet.
    var detail: String {
        if kind == .mod {
            var parts = ["Folder \(name)"]
            if !gameTypes.isEmpty { parts.append("game types " + gameTypes.map(gameTypeTitle).joined(separator: ", ")) }
            if !maps.isEmpty { parts.append("maps " + maps.map(mapTitle).joined(separator: ", ")) }
            return parts.joined(separator: " · ")
        }
        return maps.isEmpty ? "No maps inside" : maps.map(mapTitle).joined(separator: ", ")
    }
    func mapTitle(_ map: String) -> String { names[map.lowercased()] ?? MapCatalog.displayName(map) }
    func gameTypeTitle(_ type: String) -> String { names[type.lowercased()] ?? HostingCatalog.gameTypeTitle(type) }
}

/// What a server has on disk, as the config writer and the form need it.
struct HostedContent: Equatable, Sendable {
    var files: [HostedFile] = []
    static let none = HostedContent()
    var isEmpty: Bool { files.isEmpty }
    var mapArchives: [HostedFile] { files.filter { $0.kind == .map } }
    var mods: [HostedFile] { files.filter { $0.kind == .mod } }
    func mod(_ folder: String) -> HostedFile? {
        folder.isEmpty ? nil : mods.first { $0.name.lowercased() == folder.lowercased() }
    }
    /// The archives the server's players can download: every map archive, and the running mod's own.
    func downloads(mod: HostedFile?) -> (files: Int, bytes: Int64) {
        let sets = mapArchives + (mod.map { [$0] } ?? [])
        return (sets.reduce(0) { $0 + $1.archives.count }, sets.reduce(0) { $0 + $1.archiveBytes })
    }
    /// A map's name as its archive gives it, or the file's own name tidied up.
    func mapTitle(_ map: String) -> String {
        files.lazy.compactMap { $0.names[map.lowercased()] }.first ?? MapCatalog.displayName(HostingCatalog.stockMap(map))
    }
    /// Every archive a host added, for the form's “3 files · 148 MB”.
    var archiveCount: Int { files.reduce(0) { $0 + $1.archives.count } }
    var bytes: Int64 { files.reduce(0) { $0 + $1.bytes } }
}

/// The checks, names and words of custom maps and mods.
enum HostingCustom {
    /// The record of what the launcher added, in the server's own folder.
    static let recordName = "custom-files.json"
    /// Folders of the server's home that are never a mod: the game's own, and the launcher's.
    static let serverFolders: Set<String> = ["main", "logs", "user"]
    /// Folders of the player's game home the launcher keeps for itself. A server's mod folder may not
    /// use these names either: a player's game downloads a mod's files into a folder of that name.
    static let launcherFolders: Set<String> = ["hosting", "cod2x", "shaders", "shaders-previous", "steam", "tmp", "logs",
                                               "directory", "map-artwork-v1", "map-plans-v1", "user", "launcher"]

    /// “hold_the_line” → “Hold The Line”, “lts” → “LTS”: a file's own name made readable.
    static func tidy(_ name: String) -> String {
        let plain = name.hasSuffix(".iwd") ? String(name.dropLast(4)) : name
        if plain.count <= 4, !plain.contains("_") { return plain.uppercased() }
        return plain.split(whereSeparator: { $0 == "_" || $0 == "-" }).map { $0.prefix(1).uppercased() + $0.dropFirst() }.joined(separator: " ")
    }

    /// A name the game can send to players and store on every system: ASCII letters, digits, `_`, `-`
    /// and inner dots, no spaces (the server lists its archives separated by spaces).
    // The game's 64-byte path buffer includes the terminator. Leave room for .xxxxxxxx before .iwd.
    static func validArchiveName(_ name: String, folder: String = "main") -> Bool {
        let lower = name.lowercased()
        guard lower.hasSuffix(".iwd"), name.count > 4, folder.utf8.count + 1 + name.utf8.count + 9 <= 63, !name.hasPrefix("."), !reservedBasename(name) else { return false }
        return name.allSatisfy { $0.isASCII && ($0.isLetter || $0.isNumber || $0 == "_" || $0 == "-" || $0 == ".") }
    }
    /// The game's own archives, which a server already has and never sends.
    static func isStockArchive(_ name: String) -> Bool {
#if COD2_CODX_147
        if CoD2xFiles.menus.pins.contains(where: { $0.name.caseInsensitiveCompare(name) == .orderedSame }) { return true }
#endif
        let lower = name.lowercased()
        return lower.range(of: #"^(iw_\d\d|localized_[a-z]+_iw\d\d)\.iwd$"#, options: .regularExpression) != nil
    }
    /// A mod folder's name as `fs_game` can carry it and every player's game can store it.
    static func validModFolder(_ name: String) -> Bool {
        !name.isEmpty && name.count <= 32 && !serverFolders.contains(name.lowercased()) && !launcherFolders.contains(name.lowercased()) && !reservedBasename(name)
            && name.allSatisfy { $0.isASCII && ($0.isLetter || $0.isNumber || $0 == "_" || $0 == "-") }
    }

    private static func reservedBasename(_ name: String) -> Bool {
        let stem = name.split(separator: ".", maxSplits: 1, omittingEmptySubsequences: false).first ?? ""
        return stem.trimmingCharacters(in: .whitespaces).range(of: #"^(CON|PRN|AUX|NUL|COM[1-9¹²³]|LPT[1-9¹²³]|CONIN\$|CONOUT\$)$"#,
                                                                 options: [.regularExpression, .caseInsensitive]) != nil
    }
    static func safeRelative(_ path: String) -> Bool {
        path.utf8.count <= 255 && path.split(separator: "/", omittingEmptySubsequences: false).allSatisfy { component in
            !component.isEmpty && !component.hasPrefix(".") && !component.hasSuffix(".") && !component.hasSuffix(" ")
                && !reservedBasename(String(component))
                && component.unicodeScalars.allSatisfy { $0.value >= 32 && $0.value != 127 && !"<>:\"\\|?*".unicodeScalars.contains($0) }
        }
    }

    /// The most maps, the most game types of a mod, the most map lists (`mp/*.arena`) and the most named maps taken from one
    /// archive, in the archive's own order, and the most text read from it for their names. A pack of some hundred maps
    /// stays far below. What lies beyond is copied and sent to players like the rest; the launcher only doesn't list it.
    static let contentLimit = 1_024, textLimit = 2 * 1024 * 1024

    /// Map names (`mp_old_mill`) from an archive's entries.
    static func maps(_ entries: [String]) -> [String] {
        var seen = Set<String>(), found: [String] = []
        for entry in entries {
            let lower = entry.lowercased()
            guard lower.hasPrefix("maps/mp/"), lower.hasSuffix(".d3dbsp") else { continue }
            // The game finds a map by name whatever its case; the rotation and the server list use lower case.
            let name = String(lower.dropFirst(8).dropLast(7))
            guard HostingConfig.validMap(name), seen.insert(name).inserted else { continue }
            found.append(name)
            if found.count == contentLimit { break }
        }
        return found.sorted()
    }
    /// A mod's own game types from an archive's entries: scripts in maps/mp/gametypes, without the
    /// helpers (a leading underscore) and without the stock five, which every server has.
    static func gameTypes(_ entries: [String]) -> [String] {
        var seen = Set<String>(), found: [String] = []
        for entry in entries {
            let lower = entry.lowercased()
            guard lower.hasPrefix("maps/mp/gametypes/"), lower.hasSuffix(".gsc") else { continue }
            let name = String(lower.dropFirst(18).dropLast(4))
            guard !name.hasPrefix("_"), !name.contains("/"), HostingConfig.validMap(name),
                  !HostingCatalog.gameTypes.contains(where: { $0.id == name }), seen.insert(name).inserted else { continue }
            found.append(name)
            if found.count == contentLimit { break }
        }
        return found.sorted()
    }

    /// The names an archive gives its maps and game types. A name written as a translation key
    /// (`MPUI_TEAM_DEATHMATCH`) isn't one a person reads, so it is left for the tidied file name.
    static func names(_ archive: IWDDirectory, at url: URL, gameTypes: [String]) -> [String: String] {
        guard let file = try? FileHandle(forReadingFrom: url) else { return [:] }
        defer { try? file.close() }
        return names(archive, from: file, gameTypes: gameTypes)
    }
    static func names(_ archive: IWDDirectory, from file: FileHandle, gameTypes: [String]) -> [String: String] {
        var names: [String: String] = [:]
        func readable(_ text: String) -> String? {
            let plain = String(text.unicodeScalars.filter { $0.value >= 32 && $0.value != 127 && $0.value != 0xFFFD }).trimmingCharacters(in: .whitespaces)
            guard !plain.isEmpty, plain.count <= 40, plain.range(of: #"^[A-Z0-9_]+$"#, options: .regularExpression) == nil else { return nil }
            return plain
        }
        func tokens(_ data: Data) -> [String] {
            var result: [String] = [], current = "", quoted = false
            for character in String(decoding: data, as: UTF8.self) {
                if character == "\"" { if quoted { result.append(current); current = "" }; quoted.toggle() }
                else if quoted { current.append(character) }
                else if character.isWhitespace || "{}".contains(character) { if !current.isEmpty { result.append(current); current = "" } }
                else { current.append(character) }
            }
            if !current.isEmpty { result.append(current) }
            return result
        }
        var text = 0
        for type in gameTypes where text < textLimit {
            guard let data = archive.read("maps/mp/gametypes/\(type).txt", from: file, limit: 1023) else { continue }
            text += data.count
            if let first = tokens(data).first, let name = readable(first) { names[type] = name }
        }
        var lists = Set<String>(), named = 0
        for entry in archive.names where lists.count < contentLimit && text < textLimit && named < contentLimit {
            let lower = entry.lowercased()
            guard lower.hasPrefix("mp/"), lower.hasSuffix(".arena"), lists.insert(lower).inserted, let data = archive.read(entry, from: file) else { continue }
            text += data.count
            var map: String?
            let words = tokens(data)
            for (index, word) in words.enumerated() where index + 1 < words.count && named < contentLimit {
                if word.lowercased() == "map" { map = words[index + 1].lowercased() }
                if word.lowercased() == "longname", let map, let name = readable(words[index + 1]) {
                    // “Beltot, France”: the place is the name players know; the country stays out.
                    names[map] = name.split(separator: ",").first.map { String($0).trimmingCharacters(in: .whitespaces) } ?? name
                    named += 1
                }
            }
        }
        return names
    }

    // MARK: Adding

    /// The most a mod folder may hold, so a folder chosen by mistake (a home or a whole game) is refused
    /// before anything is read or copied.
    static let modFileLimit = 2_000
    static let modByteLimit: Int64 = 8_000_000_000

    enum Problem: Error, Equatable {
        case notArchive(String), badName(String), stock(String), noArchives(String), badFolder(String), room(String, needed: Int64, free: Int64), tooMuch(String)
        var title: String {
            switch self {
            case .notArchive(let name): "“\(name)” isn’t a game archive."
            case .badName(let name): "“\(name)” has a name players’ games can’t download."
            case .stock(let name): "“\(name)” is one of the game’s own archives."
            case .noArchives(let name): "The folder “\(name)” has no .iwd files in it."
            case .badFolder(let name): "“\(name)” can’t be a mod folder’s name."
            case .room(let name, _, _): "There isn’t room on this Mac for “\(name)”."
            case .tooMuch(let name): "The folder “\(name)” holds more than a mod does."
            }
        }
        var message: String {
            switch self {
            case .notArchive(let name): name.lowercased().hasSuffix(".iwd") ? "It can’t be read as an .iwd file. Nothing was copied."
                                                                             : "Open it in Finder and add the .iwd files inside it. Nothing was copied."
            case .badName: "Rename it with letters, digits and underscores only, then add it again. Nothing was copied."
            case .stock: "Every server already has it. Nothing was copied."
            case .noArchives: "The game only loads a mod folder that holds at least one .iwd file. Nothing was copied."
            case .badFolder(let name): HostingCustom.serverFolders.contains(name.lowercased())
                ? "Add the .iwd files inside it instead. Nothing was copied."
                : "Rename the folder with letters, digits and underscores only, then add it again. Nothing was copied."
            case .room(_, let needed, let free): "It needs \(HostingCustom.size(needed)) and \(HostingCustom.size(free)) is free. Nothing was copied."
            case .tooMuch: "Choose the mod’s own folder, the one with its .iwd files at the top. Nothing was copied."
            }
        }
    }

    /// What an archive or a mod folder the host chose would become, before anything is copied.
    static func inspect(_ source: URL) throws -> HostedFile {
        let manager = FileManager.default
        let values = try? source.resourceValues(forKeys: [.isDirectoryKey, .isRegularFileKey, .fileSizeKey, .isSymbolicLinkKey])
        let name = source.lastPathComponent
        if values?.isDirectory == true {
            var scan = try ModScan(name)
            let base = source.standardizedFileURL.path
            guard let walker = manager.enumerator(at: source, includingPropertiesForKeys: [.isRegularFileKey, .isSymbolicLinkKey, .fileSizeKey],
                                                  options: [.skipsHiddenFiles, .skipsPackageDescendants]) else { throw Problem.noArchives(name) }
            for case let item as URL in walker {
                let info = try? item.resourceValues(forKeys: [.isRegularFileKey, .isSymbolicLinkKey, .fileSizeKey])
                // A link inside a chosen mod folder is skipped: it is never read or copied.
                guard info?.isSymbolicLink != true, info?.isRegularFile == true else { continue }
                try scan.add(String(item.standardizedFileURL.path.dropFirst(base.count + 1)), size: Int64(info?.fileSize ?? 0)) { try? IWDDirectory(item) }
            }
            return try scan.finish(title: description(source)) { relative, archive, types in names(archive, at: source.appendingPathComponent(relative), gameTypes: types) }
        }
        guard values?.isRegularFile == true, values?.isSymbolicLink != true, name.lowercased().hasSuffix(".iwd") else { throw Problem.notArchive(name) }
        return try mapArchive(name, size: Int64(values?.fileSize ?? 0)) { try? FileHandle(forReadingFrom: source) }
    }
    /// A staged copy, read only through the folder holding it: the map archive `name` in `folder`, or the whole
    /// of `folder` as the mod `name`. Links and hidden files in it are skipped, as they are in a chosen folder.
    static func inspect(held folder: HeldFolder, kind: HostedFile.Kind, name: String) throws -> HostedFile {
        func size(_ file: FileHandle) -> Int64 { var info = stat(); return fstat(file.fileDescriptor, &info) == 0 ? Int64(info.st_size) : 0 }
        if kind == .map {
            guard name.lowercased().hasSuffix(".iwd"), let file = folder.openFile(name) else { throw Problem.notArchive(name) }
            return try mapArchive(name, size: size(file)) { file }
        }
        var scan = try ModScan(name)
        func walk(_ here: HeldFolder, _ prefix: String) throws {
            for entry in here.names().sorted() where !entry.hasPrefix(".") {
                let relative = prefix.isEmpty ? entry : "\(prefix)/\(entry)"
                switch here.type(entry) {
                case S_IFDIR: if let below = try? here.folderIfThere(entry) { try walk(below, relative) }
                case S_IFREG:
                    guard let file = here.openFile(entry) else { continue }
                    try scan.add(relative, size: size(file)) { try? IWDDirectory(file) }
                default: continue
                }
            }
        }
        try walk(folder, "")
        return try scan.finish(title: description(folder.openFile("description.txt"))) { relative, archive, types in
            folder.openFile(relative).map { names(archive, from: $0, gameTypes: types) } ?? [:]
        }
    }
    private static func mapArchive(_ name: String, size: Int64, open: () -> FileHandle?) throws -> HostedFile {
        guard !isStockArchive(name) else { throw Problem.stock(name) }
        guard validArchiveName(name) else { throw Problem.badName(name) }
        guard let file = open(), let archive = try? IWDDirectory(file) else { throw Problem.notArchive(name) }
        defer { try? file.close() }
        return HostedFile(kind: .map, name: name, copied: [name], maps: maps(archive.names), names: names(archive, from: file, gameTypes: []),
                          archives: [name], bytes: size, archiveBytes: size)
    }
    /// A mod folder's files, one at a time in the order a walk finds them, and what they add up to.
    private struct ModScan {
        let name: String
        var copied: [String] = [], archives: [String] = [], bytes: Int64 = 0, archiveBytes: Int64 = 0, maps = Set<String>(), types = Set<String>(), named: [(String, IWDDirectory)] = []
        init(_ name: String) throws {
            guard HostingCustom.validModFolder(name) else { throw Problem.badFolder(name) }
            self.name = name
        }
        mutating func add(_ relative: String, size: Int64, archive: () -> IWDDirectory?) throws {
            copied.append(relative); bytes += size
            guard copied.count <= HostingCustom.modFileLimit, bytes <= HostingCustom.modByteLimit else { throw Problem.tooMuch(name) }
            // The game loads the archives at the top of a mod's folder; only those reach players.
            if !relative.contains("/"), relative.lowercased().hasSuffix(".iwd") {
                guard HostingCustom.validArchiveName(relative, folder: name) else { throw Problem.badName(relative) }
                guard let directory = archive() else { throw Problem.notArchive(relative) }
                archives.append(relative); archiveBytes += size; named.append((relative, directory))
                maps.formUnion(HostingCustom.maps(directory.names)); types.formUnion(HostingCustom.gameTypes(directory.names))
            }
        }
        func finish(title: String, names read: (String, IWDDirectory, [String]) -> [String: String]) throws -> HostedFile {
            guard !archives.isEmpty else { throw Problem.noArchives(name) }
            let types = types.sorted()
            // The game reads archives in name order, later ones winning: so do the names.
            let titles = named.sorted { $0.0 < $1.0 }.reduce(into: [String: String]()) { result, item in result.merge(read(item.0, item.1, types)) { _, later in later } }
            return HostedFile(kind: .mod, name: name, copied: copied.sorted(), maps: maps.sorted(), gameTypes: types,
                              title: title, names: titles, archives: archives.sorted(), bytes: bytes, archiveBytes: archiveBytes)
        }
    }
    /// The first line of a mod's description.txt, as much as the game's Mods menu shows (48 bytes).
    static func description(_ folder: URL) -> String {
        description(try? FileHandle(forReadingFrom: folder.appendingPathComponent("description.txt")))
    }
    static func description(_ file: FileHandle?) -> String {
        guard let data = try? file?.read(upToCount: 48) else { return "" }
        let text = String(decoding: data, as: UTF8.self).split(whereSeparator: \.isNewline).first.map(String.init) ?? ""
        return String(text.replacingOccurrences(of: #"\^[0-9]"#, with: "", options: .regularExpression)
            .unicodeScalars.filter { $0.value >= 32 && $0.value != 127 && $0.value != 0xFFFD }).trimmingCharacters(in: .whitespaces)
    }
    /// An archive zPAM rules put into a server's `main` at a start: one of zPAM's own (`known`, the names in
    /// the zPAM versions kept on this Mac), or named like one. 0.5.1 removed every archive there before each
    /// start; these are still removed, and never taken for the host's own.
    static func isZPAMArchive(_ name: String, known: Set<String>) -> Bool {
        known.contains(name.lowercased()) || name.lowercased().hasPrefix("zpam")
    }
    /// Where a chosen item goes inside the server's home.
    static func destination(_ file: HostedFile, home: URL) -> URL {
        file.kind == .map ? home.appendingPathComponent("main/\(file.name)") : home.appendingPathComponent(file.name)
    }

    // MARK: The record

    struct Record: Codable, Equatable { var version = 1; var files: [HostedFile] = [] }
    /// The record as saved, with only entries the launcher could have written: a name players' games can
    /// download, and, for a mod, at most `modFileLimit` relative names that stay inside its folder. Anything
    /// else in it (an edited or damaged file) is not trusted to say what may be removed.
    static func readRecord(home: URL) -> Record {
        guard let root = try? HeldFolder.open(home, create: false) else { return Record() }
        return readRecord(root)
    }
    /// The record read through the server's held home, without following a link.
    static func readRecord(_ root: HeldFolder) -> Record {
        guard let data = root.read(recordName, limit: 32 * 1024 * 1024),
              let record = try? JSONDecoder().decode(Record.self, from: data), record.version == 1 else { return Record() }
        var seen = Set<String>()
        return Record(files: record.files.filter { usable($0) && seen.insert($0.id).inserted })
    }
    static func usable(_ file: HostedFile) -> Bool {
        let names = Set(file.copied.map { $0.lowercased() })
        guard names.count == file.copied.count else { return false }
        switch file.kind {
        case .map: return validArchiveName(file.name) && !isStockArchive(file.name) && file.copied == [file.name]
        case .mod: return validModFolder(file.name) && file.copied.count <= modFileLimit && file.copied.allSatisfy(safeRelative)
        }
    }
    static func writeRecord(_ record: Record, home: URL) throws {
        try writeRecord(record, try HeldFolder.open(home, create: true))
    }
    /// The record written through the server's held home: a new file beside it, then a rename.
    static func writeRecord(_ record: Record, _ root: HeldFolder) throws {
        let encoder = JSONEncoder(); encoder.outputFormatting = [.prettyPrinted, .sortedKeys]
        try root.replace(recordName, with: try encoder.encode(record))
    }
    /// The record checked against the disk: entries whose files are gone are dropped, and archives a host
    /// put into the server's `main` by hand, or mod folders put beside it, are adopted rather than deleted.
    /// `zpam` names the archives zPAM rules link into `main` at each start; those are never adopted.
    /// A `main` or mod folder that is a link to somewhere else is not the server's, and is left out.
    static func reconcile(home: URL, zpam: Set<String>) -> (record: Record, changed: Bool) {
        let manager = FileManager.default
        guard OwnFiles.isDirectory(home) else { return (Record(), false) }
        var record = readRecord(home: home), changed = false
        let before = record.files
        record.files = record.files.filter { file in
            let target = destination(file, home: home)
            return file.kind == .map ? OwnFiles.isDirectory(target.deletingLastPathComponent()) && OwnFiles.isFile(target)
                : OwnFiles.isDirectory(target) && file.archives.contains { OwnFiles.isFile(target.appendingPathComponent($0)) }
        }
        // A mod's archives can change by hand too: read them again, keeping what was copied. So is a map archive that 0.6.1
        // recorded with more maps than are taken now.
        for index in record.files.indices where record.files[index].kind == .mod || record.files[index].maps.count > contentLimit {
            let file = record.files[index]
            if var fresh = try? inspect(destination(file, home: home)) { fresh.copied = file.copied; record.files[index] = fresh }
        }
        let tracked = Set(record.files.map { $0.name.lowercased() })
        let main = home.appendingPathComponent("main")
        if OwnFiles.isDirectory(main) {
            for name in ((try? manager.contentsOfDirectory(atPath: main.path)) ?? []).sorted()
            where name.lowercased().hasSuffix(".iwd") && !tracked.contains(name.lowercased()) && !isZPAMArchive(name, known: zpam) {
                if let file = try? inspect(main.appendingPathComponent(name)) { record.files.append(file) }
            }
        }
        for name in ((try? manager.contentsOfDirectory(atPath: home.path)) ?? []).sorted() where !tracked.contains(name.lowercased()) && validModFolder(name) {
            guard OwnFiles.isDirectory(home.appendingPathComponent(name)), var file = try? inspect(home.appendingPathComponent(name)) else { continue }
            // Only its archives count as the host's: logs the server wrote there are not removed with it.
            file.copied = file.copied.filter { !$0.contains("/") && $0.lowercased().hasSuffix(".iwd") }
            record.files.append(file)
        }
        changed = record.files != before
        return (record, changed)
    }

    // MARK: Words

    static func size(_ bytes: Int64) -> String { ByteCountFormatter.string(fromByteCount: max(0, bytes), countStyle: .file) }
    static func files(_ count: Int) -> String { count == 1 ? "1 file" : "\(count) files" }
    /// The form's Custom files value: “3 files · 148 MB”, or “None”.
    static func summary(_ content: HostedContent) -> String {
        content.isEmpty ? "None" : "\(files(content.archiveCount)) · \(size(content.bytes))"
    }
    /// The sheet's footer.
    static func footer(_ content: HostedContent) -> String {
        let copied = "Added files are copied into this server’s own folder. Your game folder is never changed."
        return content.isEmpty ? copied : "\(files(content.archiveCount)), \(size(content.bytes)). \(copied)"
    }
    /// The most a game server sends one player: a limit of the game's own network protocol, in bytes a second.
    static let serverRate: Int64 = 25_000
    /// How long one player waits, at best, for `bytes` from the game server, rounded to a step that suits its
    /// length: whole minutes under ten, five under an hour, ten from there.
    static func wait(_ bytes: Int64) -> (words: String, underAMinute: Bool) {
        let minute = serverRate * 60
        guard bytes >= minute else { return ("less than a minute", true) }
        let step = minute * (bytes < 10 * minute ? 1 : bytes < 60 * minute ? 5 : 10)
        let minutes = (bytes + step / 2) / step * (step / minute)
        func count(_ value: Int64, _ unit: String) -> String { "\(value) \(unit)\(value == 1 ? "" : "s")" }
        guard minutes >= 60 else { return (count(minutes, "minute"), false) }
        return (count(minutes / 60, "hour") + (minutes % 60 == 0 ? "" : " " + count(minutes % 60, "minute")), false)
    }
    /// “, at least 1 hour 20 minutes each”; empty when there is nothing to download.
    private static func waitEach(_ bytes: Int64) -> String {
        guard bytes > 0 else { return "" }
        let wait = wait(bytes)
        return wait.underAMinute ? ", \(wait.words) each" : ", at least \(wait.words) each"
    }
    /// The text under “Web address for faster downloads” while the address has no problem.
    static func addressDetail(_ server: HostedServer, _ content: HostedContent) -> String {
        let bytes = content.downloads(mod: HostingConfig.activeMod(server, content)).bytes
        guard server.allowDownload, bytes > 0 else { return "Optional, and much faster than the server. Put the same files there, in the same folders." }
        guard HostingDownloads.check(server.downloadAddress).address == nil else {
            return "Players download from here, as fast as this address sends. Keep the same files there, in the same folders."
        }
        let wait = wait(bytes)
        return "Without one, each player waits \(wait.underAMinute ? "" : "at least ")\(wait.words): a game server sends no more than 25 KB a second. Put the same files on a web server, in the same folders."
    }
    /// The Player downloads switch's line.
    static func downloadsLine(_ server: HostedServer, _ content: HostedContent) -> String {
        guard server.allowDownload else { return "Players need these files already to join." }
        let total = content.downloads(mod: HostingConfig.activeMod(server, content))
        if server.rules == .zpam {
            return "Players who don’t have them download \(files(total.files)), \(size(total.bytes)), from this server\(waitEach(total.bytes)). zPAM’s own files still come from cod2x.me."
        }
        return "Players who don’t have them download \(files(total.files)), \(size(total.bytes))."
    }
    static let roomTitle = "Too many custom files for Original 1.3"
    static let roomMessage = "Players may not be able to join. An Original 1.3 server has little room for the names of its files. Remove some in Custom files or give them shorter names, or host with CoD2x, which has room for more."
    /// An Original 1.3 server tells its players the names and checksums of its files in one text of 1024
    /// characters. What doesn't fit is left out whole, and then the game refuses to join. Measured with the
    /// original server: the game's own part takes 610, and a file its name twice, two checksums and its folder.
    /// Which files a map reads isn't known before, so every one counts.
    static func outOfRoom(_ server: HostedServer, _ content: HostedContent) -> Bool {
        guard server.engine == .original else { return false }
        func room(_ file: HostedFile, in folder: String) -> Int {
            file.archives.reduce(0) { $0 + 25 + folder.utf8.count + 2 * ($1.utf8.count - ".iwd".utf8.count) }
        }
        var used = 610 + content.mapArchives.reduce(0) { $0 + room($1, in: "main") }
        if let mod = HostingConfig.activeMod(server, content) { used += 9 + mod.name.utf8.count + room(mod, in: mod.name) }
        // zPAM 3.36 and its map pack.
        if server.rules == .zpam { used += 110 }
        return used > 1024 && !content.isEmpty
    }
    /// The running page's line under its tiles; nil for a server without custom files.
    static func runningLine(_ server: HostedServer, _ content: HostedContent) -> String? {
        guard !content.isEmpty else { return nil }
        let mod = HostingConfig.activeMod(server, content)
        let total = content.downloads(mod: mod)
        let runs = mod.map { "Runs the mod \($0.displayName) with \(total.files) custom \(total.files == 1 ? "file" : "files"), \(size(total.bytes))." }
            ?? "Runs with \(total.files) custom \(total.files == 1 ? "file" : "files"), \(size(total.bytes))."
        guard server.allowDownload else { return runs + " Players need these files already to join." }
        if server.rules == .open, HostingDownloads.check(server.downloadAddress).address != nil {
            return runs + " Players who don’t have them download them from your web address."
        }
        return runs + " Players who don’t have them download them from this server\(waitEach(total.bytes))."
    }
    /// Server details: what a server says about its mod and map, for a player about to join. Nil when it
    /// runs no mod and a map the catalogue knows.
    static func serverLine(mod: String, map: String, allowsDownload: Bool = false) -> String? {
        let mod = String(mod.unicodeScalars.filter { $0.value >= 32 && $0.value != 127 }).trimmingCharacters(in: .whitespaces).prefix(32)
        let custom = MapCatalog.key(map).map { !MapCatalog.stockKeys.contains($0) } ?? false
        let after = allowsDownload ? " The game downloads what you don’t have when you join." : ""
        switch (mod.isEmpty, custom) {
        case (false, true): return "Runs the mod \(mod) and the custom map \(MapCatalog.displayName(map)).\(after)"
        case (false, false): return "Runs the mod \(mod).\(after)"
        case (true, true): return "Runs the custom map \(MapCatalog.displayName(map)).\(after)"
        case (true, false): return nil
        }
    }
}

/// The optional web address players download a server's files from.
enum HostingDownloads {
    struct Check: Equatable { var address: String?; var problem: String? }
    static let example = "https://maps.example.net/cod2"
    /// Empty is fine (the game server sends the files itself). Otherwise http or https with a site name,
    /// nothing a config line can't hold, and without the slash at the end (the server adds its own).
    static func check(_ text: String) -> Check {
        let trimmed = text.trimmingCharacters(in: .whitespacesAndNewlines)
        guard !trimmed.isEmpty else { return Check(address: nil, problem: nil) }
        let lower = trimmed.lowercased()
        guard lower.hasPrefix("http://") || lower.hasPrefix("https://") else {
            return Check(address: nil, problem: "Start the address with http:// or https://, for example \(example)")
        }
        var address = trimmed
        while address.hasSuffix("/") { address.removeLast() }
        guard address.count <= 200, address.unicodeScalars.allSatisfy({ $0.value > 32 && $0.value < 127 && !"\"';\\".unicodeScalars.contains($0) }) else {
            return Check(address: nil, problem: "A web address has no spaces, quotes or semicolons, for example \(example)")
        }
        guard let url = URL(string: address), let host = url.host, !host.isEmpty, url.user == nil, url.query == nil, url.fragment == nil else {
            return Check(address: nil, problem: "Put the site’s name after the http:// or https://, for example \(example)")
        }
        return Check(address: address, problem: nil)
    }
}

/// The launcher's own folders, looked at without following links: a folder or file there that is a link
/// to somewhere else is never written, replaced or removed through.
enum OwnFiles {
    static func type(_ url: URL) -> mode_t? {
        var info = stat()
        return lstat(url.path, &info) == 0 ? info.st_mode & S_IFMT : nil
    }
    static func exists(_ url: URL) -> Bool { type(url) != nil }
    static func isDirectory(_ url: URL) -> Bool { type(url) == S_IFDIR }
    static func isFile(_ url: URL) -> Bool { type(url) == S_IFREG }

    static func linked(_ name: String) -> LauncherError {
        LauncherError(message: "“\(name)” in the server’s folder is a link to another place, and CoD2 Unbound doesn’t change files through links.")
    }
    static func notOurs(_ name: String) -> LauncherError {
        LauncherError(message: "The server’s folder already has “\(name)”, which CoD2 Unbound didn’t put there. Move it out of the folder, then try again.")
    }
    static let changed = LauncherError(message: "Another program may still be saving it. Wait until it has finished, then add it again. Nothing was copied.")
}

/// A folder of the launcher's own held open by a descriptor while an edit works in it. It is opened without
/// following a link, and every step below it goes through the descriptor (`openat`, `mkdirat`, `renameat`,
/// `unlinkat`, `fstatat`, `fdopendir`): no path string is resolved again once it is open, so a folder swapped
/// for a link part way through an edit is never followed, and the edit acts on the folder it checked.
final class HeldFolder {
    let descriptor: Int32
    /// Its name in the folder it was opened from, for the words of a refusal.
    let name: String

    private init(descriptor: Int32, name: String) { self.descriptor = descriptor; self.name = name }
    deinit { close(descriptor) }

    private static let folderFlags = O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC
    private static func failure() -> POSIXError { POSIXError(POSIXErrorCode(rawValue: errno) ?? .EIO) }

    /// A server's home (or a folder a host chose), refused when it is a link or not a folder. `create` makes it,
    /// and the launcher's own folders above it, when it is missing.
    static func open(_ url: URL, create: Bool) throws -> HeldFolder {
        if create, !OwnFiles.exists(url) {
            try FileManager.default.createDirectory(at: url, withIntermediateDirectories: true, attributes: [.posixPermissions: 0o700])
        }
        let descriptor = Darwin.open(url.path, folderFlags)
        guard descriptor >= 0 else {
            // A link (ELOOP) or a file (ENOTDIR) in its place.
            if errno == ELOOP || errno == ENOTDIR { throw OwnFiles.linked(url.lastPathComponent) }
            throw failure()
        }
        return HeldFolder(descriptor: descriptor, name: url.lastPathComponent)
    }

    /// What `name` is here (`S_IFDIR`, `S_IFREG`, `S_IFLNK`…), looked at without following a link; nil when nothing is.
    func type(_ name: String) -> mode_t? {
        var info = stat()
        return fstatat(descriptor, name, &info, AT_SYMLINK_NOFOLLOW) == 0 ? info.st_mode & S_IFMT : nil
    }
    private func refusal(_ name: String) -> LauncherError {
        let kind = type(name)
        return kind == S_IFLNK || kind == nil ? OwnFiles.linked(name) : OwnFiles.notOurs(name)
    }
    /// The folder `name` here, or nil when nothing is there. A link or a file in its place is refused.
    func folderIfThere(_ name: String) throws -> HeldFolder? {
        let opened = openat(descriptor, name, Self.folderFlags)
        if opened >= 0 { return HeldFolder(descriptor: opened, name: name) }
        if errno == ENOENT { return nil }
        if errno == ELOOP || errno == ENOTDIR { throw refusal(name) }
        throw Self.failure()
    }
    /// The folder `name` here, made when it is missing.
    func folder(_ name: String, mode: mode_t = 0o755) throws -> HeldFolder {
        if mkdirat(descriptor, name, mode) != 0, errno != EEXIST { throw Self.failure() }
        guard let folder = try folderIfThere(name) else { throw OwnFiles.linked(name) }
        return folder
    }
    /// A new folder `name` here; anything already there fails.
    func newFolder(_ name: String, mode: mode_t) throws -> HeldFolder {
        guard mkdirat(descriptor, name, mode) == 0 else { throw Self.failure() }
        guard let folder = try folderIfThere(name) else { throw OwnFiles.linked(name) }
        return folder
    }
    /// The folder `relative`'s last part sits in, opened one level at a time from here (each made when `create`),
    /// and that last part. Nil when a folder on the way is missing; a link or a file on the way is refused.
    func parent(of relative: String, create: Bool) throws -> (folder: HeldFolder, name: String)? {
        let parts = relative.split(separator: "/").map(String.init)
        guard let last = parts.last else { return nil }
        var folder = self
        for part in parts.dropLast() {
            if create { folder = try folder.folder(part) } else { guard let below = try folder.folderIfThere(part) else { return nil }; folder = below }
        }
        return (folder, last)
    }
    /// Whether the folder `name` here is still `held`, the folder opened from it: one swapped for a link or for
    /// another folder since is refused.
    func confirm(_ held: HeldFolder) throws {
        var here = stat(), there = stat()
        guard fstatat(descriptor, held.name, &here, AT_SYMLINK_NOFOLLOW) == 0, fstat(held.descriptor, &there) == 0,
              here.st_dev == there.st_dev, here.st_ino == there.st_ino else { throw refusal(held.name) }
    }

    /// The names in this folder.
    func names() -> [String] {
        // fdopendir keeps the descriptor it is given: a second one, opened through this one.
        let opened = openat(descriptor, ".", Self.folderFlags)
        guard opened >= 0 else { return [] }
        guard let listing = fdopendir(opened) else { close(opened); return [] }
        defer { closedir(listing) }
        var names: [String] = []
        while let entry = readdir(listing) {
            let length = Int(entry.pointee.d_namlen)
            let name = withUnsafeBytes(of: entry.pointee.d_name) { String(decoding: $0.prefix(length), as: UTF8.self) }
            if name != ".", name != ".." { names.append(name) }
        }
        return names
    }
    /// The plain file `name` here, open for reading; nil for a link or anything else.
    func openFile(_ name: String) -> FileHandle? {
        let opened = openat(descriptor, name, O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK)
        guard opened >= 0 else { return nil }
        let file = FileHandle(fileDescriptor: opened, closeOnDealloc: true)
        var info = stat()
        return fstat(opened, &info) == 0 && info.st_mode & S_IFMT == S_IFREG ? file : nil
    }
    /// A small plain file here, refused when it is larger than `limit`.
    func read(_ name: String, limit: Int) -> Data? {
        guard let file = openFile(name), let data = try? file.read(upToCount: limit + 1), data.count <= limit else { return nil }
        return data
    }
    /// A new file `name` here; anything already there, a link too, fails.
    func create(_ name: String, mode: mode_t = 0o644) throws -> FileHandle {
        let opened = openat(descriptor, name, O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, mode)
        guard opened >= 0 else { throw Self.failure() }
        return FileHandle(fileDescriptor: opened, closeOnDealloc: true)
    }
    /// Copies the plain file `input` into a new file `name` here (a clone where the volume allows, otherwise its
    /// bytes) and returns its size. More than `limit` bytes means it changed since it was read: refused.
    func copy(_ input: FileHandle, as name: String, limit: Int64) throws -> Int64 {
        var info = stat()
        guard fstat(input.fileDescriptor, &info) == 0, info.st_mode & S_IFMT == S_IFREG, Int64(info.st_size) <= limit else { throw OwnFiles.changed }
        if fclonefileat(input.fileDescriptor, descriptor, name, 0) == 0 {
            guard fstatat(descriptor, name, &info, AT_SYMLINK_NOFOLLOW) == 0, Int64(info.st_size) <= limit else { _ = unlinkat(descriptor, name, 0); throw OwnFiles.changed }
            return Int64(info.st_size)
        }
        if errno == EEXIST { throw Self.failure() }
        let output = try create(name)
        var copied: Int64 = 0
        do {
            while let chunk = try input.read(upToCount: 1 << 20), !chunk.isEmpty {
                copied += Int64(chunk.count)
                guard copied <= limit else { throw OwnFiles.changed }
                try output.write(contentsOf: chunk)
            }
            try output.close()
        } catch {
            _ = unlinkat(descriptor, name, 0)
            throw error
        }
        return copied
    }
    /// Moves `name` here to `target` in `folder`, never over anything already there.
    func move(_ name: String, to folder: HeldFolder, as target: String) throws {
        guard renameatx_np(descriptor, name, folder.descriptor, target, UInt32(RENAME_EXCL)) == 0 else { throw Self.failure() }
    }
    /// Replaces the file `name` through a new file beside it, so a reader sees the old one or the new one whole.
    /// A folder in its place is refused, and a link too unless `replacingLink` (then the link itself is replaced,
    /// never what it points to).
    func replace(_ name: String, with data: Data, mode: mode_t = 0o600, replacingLink: Bool = false) throws {
        if let kind = type(name), kind != S_IFREG, !(replacingLink && kind == S_IFLNK) { throw OwnFiles.linked(name) }
        let temporary = ".\(name)-\(UUID().uuidString).tmp"
        let file = try create(temporary, mode: mode)
        do {
            try file.write(contentsOf: data)
            try file.synchronize()
            try file.close()
            // rename replaces a link that appeared in the meantime itself, never what it points to.
            guard renameat(descriptor, temporary, descriptor, name) == 0 else { throw Self.failure() }
        } catch {
            _ = unlinkat(descriptor, temporary, 0)
            throw error
        }
    }
    /// Removes the file `name` here; a link is removed itself, never what it points to.
    func remove(_ name: String) throws {
        guard unlinkat(descriptor, name, 0) == 0 else { throw Self.failure() }
    }
    /// Removes the folder `name` here when it is empty; a link in its place is left.
    @discardableResult func removeFolder(_ name: String) -> Bool { unlinkat(descriptor, name, AT_REMOVEDIR) == 0 }
    /// Removes everything in this folder, one entry at a time, opening each folder below without following a link.
    func removeContents() {
        for entry in names() {
            if type(entry) == S_IFDIR, let below = try? folderIfThere(entry) { below.removeContents(); removeFolder(entry) }
            else { _ = unlinkat(descriptor, entry, 0) }
        }
    }
}

/// A test build's way in between a step's checks and the step itself, so a hosting test can change the
/// server's folder there (swap a folder for a link) without a race. The launcher itself has no hook.
enum HostingFileSteps {
    #if COD2_HOSTING_TESTS
    nonisolated(unsafe) static var between: ((String) -> Void)?
    static func checked(_ step: String) { between?(step) }
    #else
    @inline(__always) static func checked(_ step: String) {}
    #endif
}

/// Settings › Game Data › Server downloads: the archives the game downloaded into its own home from
/// servers the player joined. The game folder, the launcher's own folders, hosted servers, the game's
/// stock archives and CoD2x's menus are never listed.
enum ServerDownloads {
    struct Item: Equatable, Identifiable, Sendable {
        var folder: String
        var name: String
        var bytes: Int64
        var date: Date
        var url: URL
        var id: String { "\(folder)/\(name)" }
        var removeLabel: String { "Move \(id) to the Trash" }
    }
    static func list(home: URL, dataPath: String, limit: Int = 2000) -> [Item] {
        let manager = FileManager.default
        guard let rootInfo = try? home.resourceValues(forKeys: [.isDirectoryKey, .isSymbolicLinkKey]),
              rootInfo.isDirectory == true, rootInfo.isSymbolicLink != true else { return [] }
        let root = home.resolvingSymlinksInPath().standardizedFileURL
        let records = readRecords(root)
        guard !records.isEmpty else { return [] }
        let data = dataPath.isEmpty ? nil : URL(fileURLWithPath: dataPath).resolvingSymlinksInPath().standardizedFileURL.path
        var items: [Item] = []
        func visit(_ folder: URL, _ relative: String, depth: Int) {
            guard items.count < limit, depth <= 3 else { return }
            let path = folder.standardizedFileURL.path
            if let data, path == data || path.hasPrefix(data + "/") { return }
            guard let names = try? manager.contentsOfDirectory(atPath: folder.path) else { return }
            for name in names.sorted() where !name.hasPrefix(".") && items.count < limit {
                let url = folder.appendingPathComponent(name)
                guard let info = try? url.resourceValues(forKeys: [.isDirectoryKey, .isRegularFileKey, .isSymbolicLinkKey, .fileSizeKey, .creationDateKey, .contentModificationDateKey]),
                      info.isSymbolicLink != true else { continue }
                if info.isDirectory == true {
                    if depth == 0 && HostingCustom.launcherFolders.contains(name.lowercased()) { continue }
                    visit(url, relative.isEmpty ? name : "\(relative)/\(name)", depth: depth + 1)
                } else if info.isRegularFile == true, depth > 0, name.lowercased().hasSuffix(".iwd"), !HostingCustom.isStockArchive(name),
                          name.caseInsensitiveCompare(CoD2xFiles.archiveName) != .orderedSame,
                          let bytes = records["\(relative)/\(name)".lowercased()], info.fileSize.map(Int64.init) == bytes {
                    items.append(Item(folder: relative, name: name, bytes: bytes,
                                      date: info.creationDate ?? info.contentModificationDate ?? .distantPast, url: url))
                }
            }
        }
        visit(root, "", depth: 0)
        return items.sorted { $0.folder == $1.folder ? $0.name.lowercased() < $1.name.lowercased() : ($0.folder == "main" || ($1.folder != "main" && $0.folder < $1.folder)) }
    }
    private static func readRecords(_ home: URL) -> [String: Int64] {
        let url = home.appendingPathComponent("server-downloads.txt")
        let fd = open(url.path, O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK)
        guard fd >= 0 else { return [:] }
        let file = FileHandle(fileDescriptor: fd, closeOnDealloc: true)
        var status = stat()
        guard fstat(fd, &status) == 0, (status.st_mode & S_IFMT) == S_IFREG else { return [:] }
        var records: [String: Int64] = [:], line = Data()
        var header = true, overlong = false
        do {
            while let chunk = try file.read(upToCount: 8192), !chunk.isEmpty {
                for byte in chunk {
                    if byte != 10 {
                        if line.count < 275 { line.append(byte) } else { overlong = true }
                        continue
                    }
                    if header {
                        guard !overlong, line == Data("cod2-unbound-downloads 1".utf8) else { return [:] }
                        header = false
                    } else if !overlong, let separator = line.firstIndex(of: 32), separator > 0,
                              line[..<separator].allSatisfy({ (48...57).contains($0) }),
                              let bytes = Int64(String(decoding: line[..<separator], as: UTF8.self)),
                              let name = String(bytes: line.suffix(from: separator + 1), encoding: .utf8), !name.isEmpty {
                        records[name.lowercased()] = bytes
                    }
                    line.removeAll(keepingCapacity: true)
                    overlong = false
                }
            }
        } catch { return [:] }
        return records
    }

    /// Game Data's row: “7 files · 412 MB, from servers you joined”.
    static func summary(_ items: [Item]) -> String {
        items.isEmpty ? "None yet. Maps and mods the game downloads from servers you join show up here."
            : "\(HostingCustom.files(items.count)) · \(HostingCustom.size(items.reduce(0) { $0 + $1.bytes })), from servers you joined"
    }
    static func footer(_ items: [Item]) -> String {
        "\(HostingCustom.files(items.count)), \(HostingCustom.size(items.reduce(0) { $0 + $1.bytes })). Removed files go to the Trash. Stock game files and your own files are never listed."
    }
    /// Moves one download to the Trash, only when it is one this list holds. `trash` is the move itself;
    /// a check run passes its own, so a test file never lands in the account's Trash.
    static func remove(_ item: Item, home: URL, dataPath: String,
                       trash: (URL) throws -> Void = { try FileManager.default.trashItem(at: $0, resultingItemURL: nil) }) throws {
        guard let current = list(home: home, dataPath: dataPath).first(where: {
            $0.url.standardizedFileURL == item.url.standardizedFileURL && $0.bytes == item.bytes
        }) else {
            throw LauncherError(message: "“\(item.name)” isn’t a server download any more.")
        }
        try trash(current.url)
    }
}
