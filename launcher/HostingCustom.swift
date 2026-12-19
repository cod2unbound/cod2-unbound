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
    let names: [String]

    init(_ url: URL) throws {
        let file = try FileHandle(forReadingFrom: url)
        defer { try? file.close() }
        let entries = try Self.entries(file)
        names = entries.map(\.name)
        index = Dictionary(entries.map { ($0.name.lowercased(), $0) }, uniquingKeysWith: { first, _ in first })
    }

    static func names(_ url: URL) throws -> [String] { try IWDDirectory(url).names }
    static func read(_ url: URL, _ name: String, limit: Int = 65_536) -> Data? {
        guard let directory = try? IWDDirectory(url), let file = try? FileHandle(forReadingFrom: url) else { return nil }
        defer { try? file.close() }
        return directory.read(name, from: file, limit: limit)
    }
    struct Entry { var name: String; var method: Int; var compressed: Int; var expanded: Int; var offset: Int }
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
    private static func entries(_ file: FileHandle) throws -> [Entry] {
        let length = Int(try file.seekToEnd())
        guard length >= 22, length < Int(UInt32.max) else { throw NotAnArchive() }
        let tailStart = max(0, length - 65_557)
        try file.seek(toOffset: UInt64(tailStart))
        let tail = [UInt8](try file.read(upToCount: length - tailStart) ?? Data())
        guard tail.count == length - tailStart else { throw NotAnArchive() }
        func word(_ bytes: [UInt8], _ at: Int) -> Int { Int(bytes[at]) | Int(bytes[at + 1]) << 8 }
        func dword(_ bytes: [UInt8], _ at: Int) -> Int { word(bytes, at) | word(bytes, at + 2) << 16 }
        var trailer: Int?
        for offset in stride(from: tail.count - 22, through: 0, by: -1)
        where dword(tail, offset) == 0x06054b50 && offset + 22 + word(tail, offset + 20) == tail.count {
            trailer = offset; break
        }
        guard let trailer, word(tail, trailer + 4) == 0, word(tail, trailer + 6) == 0 else { throw NotAnArchive() }
        let count = word(tail, trailer + 10), size = dword(tail, trailer + 12), start = dword(tail, trailer + 16)
        guard count <= entryLimit, size <= directoryLimit, start + size == tailStart + trailer else { throw NotAnArchive() }
        try file.seek(toOffset: UInt64(start))
        let directory = [UInt8](try file.read(upToCount: size) ?? Data())
        guard directory.count == size else { throw NotAnArchive() }
        var found: [Entry] = [], offset = 0
        for _ in 0..<count {
            guard offset + 46 <= size, dword(directory, offset) == 0x02014b50 else { throw NotAnArchive() }
            let nameSize = word(directory, offset + 28), next = offset + 46 + nameSize + word(directory, offset + 30) + word(directory, offset + 32)
            guard nameSize > 0, next <= size else { throw NotAnArchive() }
            found.append(Entry(name: String(decoding: directory[(offset + 46)..<(offset + 46 + nameSize)], as: UTF8.self), method: word(directory, offset + 10),
                               compressed: dword(directory, offset + 20), expanded: dword(directory, offset + 24), offset: dword(directory, offset + 42)))
            offset = next
        }
        return found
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
                                               "directory", "map-artwork-v1", "user", "launcher"]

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
        }
        return found.sorted()
    }
    /// A mod's own game types from its archives' entries: scripts in maps/mp/gametypes, without the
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
        }
        return found.sorted()
    }

    /// The names an archive gives its maps and game types. A name written as a translation key
    /// (`MPUI_TEAM_DEATHMATCH`) isn't one a person reads, so it is left for the tidied file name.
    static func names(_ archive: IWDDirectory, at url: URL, gameTypes: [String]) -> [String: String] {
        guard let file = try? FileHandle(forReadingFrom: url) else { return [:] }
        defer { try? file.close() }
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
        for type in gameTypes {
            if let data = archive.read("maps/mp/gametypes/\(type).txt", from: file, limit: 1023), let first = tokens(data).first, let name = readable(first) { names[type] = name }
        }
        for entry in archive.names where entry.lowercased().hasPrefix("mp/") && entry.lowercased().hasSuffix(".arena") {
            guard let data = archive.read(entry, from: file) else { continue }
            var map: String?
            let words = tokens(data)
            for (index, word) in words.enumerated() where index + 1 < words.count {
                if word.lowercased() == "map" { map = words[index + 1].lowercased() }
                if word.lowercased() == "longname", let map, let name = readable(words[index + 1]) {
                    // “Beltot, France”: the place is the name players know; the country stays out.
                    names[map] = name.split(separator: ",").first.map { String($0).trimmingCharacters(in: .whitespaces) } ?? name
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
            guard validModFolder(name) else { throw Problem.badFolder(name) }
            var copied: [String] = [], archives: [String] = [], bytes: Int64 = 0, archiveBytes: Int64 = 0, entries: [String] = [], named: [(String, IWDDirectory)] = []
            let base = source.standardizedFileURL.path
            guard let walker = manager.enumerator(at: source, includingPropertiesForKeys: [.isRegularFileKey, .isSymbolicLinkKey, .fileSizeKey],
                                                  options: [.skipsHiddenFiles, .skipsPackageDescendants]) else { throw Problem.noArchives(name) }
            for case let item as URL in walker {
                let info = try? item.resourceValues(forKeys: [.isRegularFileKey, .isSymbolicLinkKey, .fileSizeKey])
                guard info?.isSymbolicLink != true, info?.isRegularFile == true else { continue }
                let relative = String(item.standardizedFileURL.path.dropFirst(base.count + 1))
                let size = Int64(info?.fileSize ?? 0)
                copied.append(relative); bytes += size
                guard copied.count <= modFileLimit, bytes <= modByteLimit else { throw Problem.tooMuch(name) }
                // The game loads the archives at the top of a mod's folder; only those reach players.
                if !relative.contains("/"), relative.lowercased().hasSuffix(".iwd") {
                    guard validArchiveName(relative, folder: name) else { throw Problem.badName(relative) }
                    guard let archive = try? IWDDirectory(item) else { throw Problem.notArchive(relative) }
                    archives.append(relative); archiveBytes += size; entries += archive.names; named.append((relative, archive))
                }
            }
            guard !archives.isEmpty else { throw Problem.noArchives(name) }
            let types = gameTypes(entries)
            // The game reads archives in name order, later ones winning: so do the names.
            let titles = named.sorted { $0.0 < $1.0 }
                .reduce(into: [String: String]()) { result, item in result.merge(names(item.1, at: source.appendingPathComponent(item.0), gameTypes: types)) { _, later in later } }
            return HostedFile(kind: .mod, name: name, copied: copied.sorted(), maps: maps(entries), gameTypes: types,
                              title: description(source), names: titles, archives: archives.sorted(), bytes: bytes, archiveBytes: archiveBytes)
        }
        guard values?.isRegularFile == true, values?.isSymbolicLink != true, name.lowercased().hasSuffix(".iwd") else { throw Problem.notArchive(name) }
        guard !isStockArchive(name) else { throw Problem.stock(name) }
        guard validArchiveName(name) else { throw Problem.badName(name) }
        guard let archive = try? IWDDirectory(source) else { throw Problem.notArchive(name) }
        let size = Int64(values?.fileSize ?? 0)
        return HostedFile(kind: .map, name: name, copied: [name], maps: maps(archive.names), names: names(archive, at: source, gameTypes: []),
                          archives: [name], bytes: size, archiveBytes: size)
    }
    /// The first line of a mod's description.txt, as much as the game's Mods menu shows (48 bytes).
    static func description(_ folder: URL) -> String {
        guard let data = try? FileHandle(forReadingFrom: folder.appendingPathComponent("description.txt")).read(upToCount: 48) else { return "" }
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
        guard OwnFiles.isDirectory(home), let data = OwnFiles.read(home.appendingPathComponent(recordName), limit: 32 * 1024 * 1024),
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
        try OwnFiles.makeDirectory(home)
        let encoder = JSONEncoder(); encoder.outputFormatting = [.prettyPrinted, .sortedKeys]
        try OwnFiles.replace(home.appendingPathComponent(recordName), with: try encoder.encode(record))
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
        // A mod's archives can change by hand too: read them again, keeping what was copied.
        for index in record.files.indices where record.files[index].kind == .mod {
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
    /// The Player downloads switch's line.
    static func downloadsLine(_ server: HostedServer, _ content: HostedContent) -> String {
        guard server.allowDownload else { return "Players need these files already to join." }
        let total = content.downloads(mod: HostingConfig.activeMod(server, content))
        if server.rules == .zpam {
            return "Players who don’t have them download \(files(total.files)), \(size(total.bytes)), from this server. zPAM’s own files still come from cod2x.me."
        }
        return "Players who don’t have them download \(files(total.files)), \(size(total.bytes))."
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
        return runs + " Players who don’t have them download them from this server."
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

    /// Whether `relative` is there under `base`; every folder on the way must be a plain folder.
    static func existsInside(_ base: URL, _ relative: String) throws -> Bool {
        var url = base
        let parts = relative.split(separator: "/").map(String.init)
        for (index, part) in parts.enumerated() {
            url.appendPathComponent(part)
            guard exists(url) else { return false }
            if index < parts.count - 1, !isDirectory(url) { throw type(url) == S_IFLNK ? linked(part) : notOurs(part) }
        }
        return true
    }
    /// A folder of the launcher's own, made when it is missing.
    static func makeDirectory(_ url: URL) throws {
        if !exists(url) { try FileManager.default.createDirectory(at: url, withIntermediateDirectories: true, attributes: [.posixPermissions: 0o700]) }
        guard isDirectory(url) else { throw linked(url.lastPathComponent) }
    }
    /// The folders `relative` sits in under `base`, made one at a time and each checked.
    static func makeFolders(_ base: URL, for relative: String) throws {
        var url = base
        for part in relative.split(separator: "/").dropLast() {
            url.appendPathComponent(String(part))
            if !exists(url) { _ = mkdir(url.path, 0o755) }
            guard isDirectory(url) else { throw type(url) == S_IFLNK ? linked(String(part)) : notOurs(String(part)) }
        }
    }
    /// A small file, read without following a link and refused when it is larger than `limit`.
    static func read(_ url: URL, limit: Int) -> Data? {
        let descriptor = open(url.path, O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK)
        guard descriptor >= 0 else { return nil }
        let file = FileHandle(fileDescriptor: descriptor, closeOnDealloc: true)
        var info = stat()
        guard fstat(descriptor, &info) == 0, info.st_mode & S_IFMT == S_IFREG, info.st_size <= limit,
              let data = try? file.read(upToCount: limit + 1), data.count <= limit else { return nil }
        return data
    }
    /// Replaces a file of the launcher's own through a new file beside it, so a reader sees the old one or
    /// the new one whole. A link in its place is refused.
    static func replace(_ url: URL, with data: Data) throws {
        if exists(url), !isFile(url) { throw linked(url.lastPathComponent) }
        let temp = url.deletingLastPathComponent().appendingPathComponent(".\(url.lastPathComponent)-\(UUID().uuidString).tmp")
        let descriptor = open(temp.path, O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0o600)
        guard descriptor >= 0 else { throw POSIXError(POSIXErrorCode(rawValue: errno) ?? .EIO) }
        let file = FileHandle(fileDescriptor: descriptor, closeOnDealloc: true)
        do {
            try file.write(contentsOf: data)
            try file.synchronize()
            try file.close()
            guard rename(temp.path, url.path) == 0 else { throw POSIXError(POSIXErrorCode(rawValue: errno) ?? .EIO) }
        } catch {
            _ = unlink(temp.path)
            throw error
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
