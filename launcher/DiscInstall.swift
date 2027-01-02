import Darwin
import Foundation
import zlib

/// Read only selected media. A cabinet path never becomes an output path. The destination
/// appears as a game folder only after all the archives have passed their own checksums.
struct DiscInstall: Sendable {
    /// One chosen file. A copy for a CD swap has no name on disk. Closing the
    /// last handle (including on Cancel or exit) releases it.
    private struct Input: Sendable {
        let url: URL
        let size: Int
        var saved: FileHandle?

        func open() throws -> FileHandle {
            guard let saved else { return try DiscInstall.open(url) }
            // Setup serializes selection and installation. Each reader starts at zero.
            let fd = fcntl(saved.fileDescriptor, F_DUPFD_CLOEXEC, 0)
            guard fd >= 0 else { throw invalid }
            let handle = FileHandle(fileDescriptor: fd, closeOnDealloc: true)
            try handle.seek(toOffset: 0)
            return handle
        }

        func keep(in folder: URL) throws -> Input {
            let path = folder.appendingPathComponent(UUID().uuidString).path
            let fd = Darwin.open(path, O_CREAT | O_EXCL | O_RDWR | O_CLOEXEC | O_NOFOLLOW, 0o600)
            guard fd >= 0 else { throw LauncherError(message: "Setup couldn’t save a temporary copy of this disc.") }
            let output = FileHandle(fileDescriptor: fd, closeOnDealloc: true)
            guard unlink(path) == 0 else { throw invalid }
            let input = try open()
            defer { try? input.close() }
            var left = size
            while left > 0 {
                try Task.checkCancellation()
                guard let chunk = try input.read(upToCount: min(left, 256 << 10)), !chunk.isEmpty else { throw invalid }
                try output.write(contentsOf: chunk)
                left -= chunk.count
            }
            return Input(url: url, size: size, saved: output)
        }
    }

    private struct Volume: Sendable {
        let root: URL?
        let files: [Input]
    }
    private var volumes: [Volume] = []
    private(set) var canEject = false
    private(set) var needsVolume = false
    private struct Part: Sendable {
        let file: Input
        let offset, bytes: Int
    }
    private struct Archive: Sendable {
        let parts: [Part]
        let size: Int
        let compressed: Bool
    }
    private var archives: [String: Archive] = [:]
    private static let invalid = LauncherError(message: "This disc is incomplete or uses an unsupported format.")
    static let folderName = "Call of Duty 2"
    var bytes: Int64 { archives.values.reduce(0) { $0 + Int64($1.size) } }
    var missing: [String] { GameArchives.names.filter { archives[$0] == nil } }

    private static func regular(_ url: URL) throws -> Int {
        var info = stat()
        guard lstat(url.path, &info) == 0, info.st_mode & S_IFMT == S_IFREG,
              info.st_size > 0, info.st_size <= 16 << 30 else { throw invalid }
        return Int(info.st_size)
    }

    private static func open(_ file: URL) throws -> FileHandle {
        let fd = Darwin.open(file.path, O_RDONLY | O_NOFOLLOW_ANY | O_NONBLOCK | O_CLOEXEC)
        guard fd >= 0 else { throw invalid }
        let handle = FileHandle(fileDescriptor: fd, closeOnDealloc: true)
        var info = stat()
        guard fstat(fd, &info) == 0, info.st_mode & S_IFMT == S_IFREG else { throw invalid }
        return handle
    }

    private static func isDisc(_ root: URL) -> Bool {
        guard let values = try? root.resourceValues(forKeys: [.volumeIsLocalKey, .volumeIsReadOnlyKey, .volumeIsEjectableKey]) else { return false }
        return values.volumeIsLocal == true && values.volumeIsReadOnly == true && values.volumeIsEjectable == true
    }

    private static func cabinet(_ lower: String) -> Int? {
        guard lower.hasPrefix("data"), lower.hasSuffix(".cab"),
              let number = Int(lower.dropFirst(4).dropLast(4)), (1...99).contains(number) else { return nil }
        return number
    }

    private static func scan(_ root: URL) throws -> Volume {
        var entries: [Input] = []
        for path in ["", "main", "Data", "Data/main", "Setup", "Setup/Data", "Setup/Data/main"] {
            let folder = path.isEmpty ? root : root.appendingPathComponent(path)
            guard folder.resolvingSymlinksInPath().path == folder.path,
                  let names = try? FileManager.default.contentsOfDirectory(atPath: folder.path) else { continue }
            for name in names {
                let lower = name.lowercased()
                guard GameFilesCheck.isGameArchive(lower) || lower == "data1.hdr" || cabinet(lower) != nil else { continue }
                let url = folder.appendingPathComponent(name)
                entries.append(Input(url: url, size: try regular(url)))
            }
        }
        return Volume(root: root, files: entries)
    }

    init(_ sources: [URL], after previous: DiscInstall? = nil,
         removable: (URL) -> Bool = DiscInstall.isDisc, available: Int64? = nil) throws {
        let prior = previous?.volumes ?? []
        guard sources.count + prior.count <= 32 else { throw Self.invalid }
        var all = try prior.map { volume in
            if let root = volume.root { return try Self.scan(root) }
            return volume
        }
        var seen = Set(all.compactMap(\.root))
        var keep: [Int] = []
        for source in sources {
            let root = source.standardizedFileURL
            guard seen.insert(root).inserted else { continue }
            if removable(root) { keep.append(all.count) }
            let volume = try Self.scan(root)
            guard !volume.files.isEmpty else { throw LauncherError(message: "Choose a disc or folder with game files.") }
            all.append(volume)
        }
        self = try DiscInstall(volumes: all)
        // Complete DVDs install directly. Only an incomplete removable set
        // needs a private copy before the player puts in the next disc.
        guard !missing.isEmpty, !keep.isEmpty else { return }
        let folder = FileManager.default.temporaryDirectory
        let free = try available ?? folder.resourceValues(forKeys: [.volumeAvailableCapacityKey]).volumeAvailableCapacity.map(Int64.init) ?? 0
        var total: Int64 = 0, needed: Int64 = 0
        for (index, volume) in all.enumerated() where volume.root == nil || keep.contains(index) {
            for file in volume.files {
                total += Int64(file.size)
                if volume.root != nil { needed += Int64(file.size) }
                guard total <= 16 << 30 else { throw Self.invalid }
            }
        }
        guard free >= needed + 1_048_576 else { throw LauncherError(message: "Make more room on this Mac to copy the disc, then try again.") }
        for index in keep {
            all[index] = Volume(root: nil, files: try all[index].files.map { try $0.keep(in: folder) })
        }
        self = try DiscInstall(volumes: all)
        canEject = true
    }

    private init(volumes: [Volume]) throws {
        self.volumes = volumes
        var cabinets: [Int: Input] = [:], headers: [Input] = []
        for file in volumes.flatMap(\.files) {
            let lower = file.url.lastPathComponent.lowercased()
            if GameFilesCheck.isGameArchive(lower) {
                try add(lower, Archive(parts: [Part(file: file, offset: 0, bytes: file.size)], size: file.size, compressed: false))
            } else if lower == "data1.hdr" {
                headers.append(file)
            } else if let number = Self.cabinet(lower) {
                guard cabinets.updateValue(file, forKey: number) == nil else { throw Self.invalid }
            }
        }
        guard headers.count <= 1 else { throw Self.invalid }
        if let header = headers.first { try readHeader(header, cabinets) }
        if archives.isEmpty && cabinets.isEmpty { throw Self.invalid }
    }

    private mutating func add(_ name: String, _ archive: Archive) throws {
        guard name.utf8.count <= 96, archives[name] == nil, archives.count < 1024,
              archive.size > 0, archive.size <= 4 << 30, bytes + Int64(archive.size) <= 16 << 30 else { throw Self.invalid }
        archives[name] = archive
    }

    /// InstallShield 6 and later, narrow names, 87-byte file descriptors. Separate header
    /// and numbered volumes. Reject links and protected entries instead of running Setup.
    private mutating func readHeader(_ file: Input, _ volumes: [Int: Input]) throws {
        guard file.size <= 32 << 20 else { throw Self.invalid }
        let header = try file.open()
        defer { try? header.close() }
        let data = try header.read(upToCount: 32 << 20) ?? Data()
        guard try data.discInt(0) == 0x28635349 else { throw Self.invalid }
        let base = try data.discInt(12), table = try base + data.discInt(base + 12)
        let count = try data.discInt(base + 40), first = try table + data.discInt(base + 44)
        guard count <= 100_000, first + count * 87 <= data.count else { throw Self.invalid }
        for index in 0..<count {
            let row = first + index * 87, flags = try data.discInt(row, 2)
            if flags & 8 != 0 { continue }
            let start = try table + data.discInt(row + 58)
            guard start < data.count else { throw Self.invalid }
            let raw = data[start..<min(start + 97, data.count)]
            guard let end = raw.firstIndex(of: 0), let name = String(data: raw[..<end], encoding: .ascii)?.lowercased(),
                  GameFilesCheck.isGameArchive(name) else { continue }
            guard flags & ~5 == 0, data[row + 84] == 0 else { throw Self.invalid }
            let size = try data.discInt(row + 2, 8), stored = try data.discInt(row + 10, 8)
            var number = try data.discInt(row + 85, 2), left = stored, parts: [Part] = []
            guard size > 0, size <= 4 << 30, stored > 0, stored <= 2 * size + 65536,
                  flags & 4 != 0 || stored == size else { throw Self.invalid }
            while left > 0, let volume = volumes[number] {
                let length = volume.size, stream = try volume.open()
                defer { try? stream.close() }
                let info = try stream.read(upToCount: 84) ?? Data()
                guard try info.discInt(0) == 0x28635349 else { throw Self.invalid }
                var offset = try data.discInt(row + 18, 8), amount = left
                if flags & 1 != 0 {
                    let last = try info.discInt(32) == index && info.discInt(60, 8) != 0x7fffffff
                    guard try last || info.discInt(28) == index else { throw Self.invalid }
                    let field = last ? 60 : 36
                    offset = try info.discInt(field, 8)
                    amount = try info.discInt(field + (flags & 4 == 0 ? 8 : 16), 8)
                }
                guard amount > 0, amount <= left, offset + amount <= length else { throw Self.invalid }
                parts.append(Part(file: volume, offset: offset, bytes: amount))
                left -= amount
                number += 1
            }
            if left == 0 { try add(name, Archive(parts: parts, size: size, compressed: flags & 4 != 0)) }
            else { needsVolume = true }
        }
    }

    func install(in parent: URL) throws -> URL {
        let files = FileManager.default, destination = parent.appendingPathComponent(Self.folderName)
        guard missing.isEmpty else { throw LauncherError(message: "Add the disc or version 1.3 folder with \(missing[0]).") }
        guard !files.fileExists(atPath: destination.path) else { throw LauncherError(message: "Choose a folder that doesn’t already contain Call of Duty 2.") }
        if let problem = SetupCheck.destination(parent, bytes: bytes + 1_048_576, download: true) { throw LauncherError(message: problem) }
        let stage = parent.appendingPathComponent(".cod2-install-" + UUID().uuidString)
        try files.createDirectory(at: stage, withIntermediateDirectories: false, attributes: [.posixPermissions: 0o700])
        defer { try? files.removeItem(at: stage) }
        let main = stage.appendingPathComponent("main")
        try files.createDirectory(at: main, withIntermediateDirectories: false)
        for (name, archive) in archives {
            let url = main.appendingPathComponent(name)
            try Data().write(to: url, options: .withoutOverwriting)
            let output = try FileHandle(forWritingTo: url)
            defer { try? output.close() }
            var written = 0, pending = Data()
            for part in archive.parts {
                let input = try part.file.open()
                defer { try? input.close() }
                try input.seek(toOffset: UInt64(part.offset))
                var left = part.bytes
                while left > 0 {
                    try Task.checkCancellation()
                    guard let chunk = try input.read(upToCount: min(left, 256 << 10)), !chunk.isEmpty else { throw Self.invalid }
                    left -= chunk.count
                    if archive.compressed {
                        pending.append(chunk)
                        var position = 0
                        while position + 2 <= pending.count {
                            let n = try pending.discInt(position, 2)
                            guard n > 0 else { throw Self.invalid }
                            if position + 2 + n > pending.count { break }
                            let block = try Self.expand(pending.subdata(in: position + 2..<position + 2 + n))
                            written += block.count
                            guard written <= archive.size else { throw Self.invalid }
                            try output.write(contentsOf: block)
                            position += n + 2
                        }
                        pending = Data(pending.dropFirst(position))
                    } else {
                        written += chunk.count
                        try output.write(contentsOf: chunk)
                    }
                }
            }
            guard written == archive.size, pending.isEmpty else { throw Self.invalid }
            try output.synchronize()
        }
        let result = try GameFilesCheck.full(stage.path, control: GameFilesControl())
        guard result.damaged.isEmpty, result.files.count == archives.count else { throw Self.invalid }
        try files.moveItem(at: stage, to: destination)
        return destination
    }

    private static func expand(_ block: Data) throws -> Data {
        var stream = z_stream(), output = Data(count: 65537)
        guard inflateInit2_(&stream, -MAX_WBITS, ZLIB_VERSION, Int32(MemoryLayout<z_stream>.size)) == Z_OK else { throw invalid }
        defer { inflateEnd(&stream) }
        let result = block.withUnsafeBytes { input in
            output.withUnsafeMutableBytes { destination in
                stream.next_in = UnsafeMutablePointer(mutating: input.bindMemory(to: Bytef.self).baseAddress)
                stream.avail_in = uInt(input.count)
                stream.next_out = destination.bindMemory(to: Bytef.self).baseAddress
                stream.avail_out = uInt(destination.count)
                return inflate(&stream, Z_FINISH)
            }
        }
        guard (result == Z_STREAM_END || result == Z_BUF_ERROR), stream.avail_in == 0,
              stream.total_out > 0, stream.total_out <= 65536 else { throw invalid }
        return output.prefix(Int(stream.total_out))
    }
}

private extension Data {
    func discInt(_ offset: Int, _ width: Int = 4) throws -> Int {
        guard offset >= 0, offset + width <= count else { throw LauncherError(message: "The disc index is incomplete.") }
        var result: UInt64 = 0
        for i in 0..<width { result |= UInt64(self[offset + i]) << (8 * i) }
        guard result <= 16 << 30 else { throw LauncherError(message: "The disc index is invalid.") }
        return Int(result)
    }
}
