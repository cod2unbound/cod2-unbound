import Darwin
import Foundation
import zlib

/// Read only selected media. A cabinet path never becomes an output path. The destination
/// appears as a game folder only after all the archives have passed their own checksums.
struct DiscInstall: Sendable {
    private struct Part: Sendable {
        let file: URL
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

    init(_ sources: [URL]) throws {
        var cabinets: [Int: URL] = [:], headers: [URL] = []
        guard sources.count <= 32 else { throw Self.invalid }
        for source in Set(sources) {
            let root = source.standardizedFileURL
            for path in ["", "main", "Data", "Data/main", "Setup", "Setup/Data", "Setup/Data/main"] {
                let folder = path.isEmpty ? root : root.appendingPathComponent(path)
                guard folder.resolvingSymlinksInPath().path == folder.path,
                      let names = try? FileManager.default.contentsOfDirectory(atPath: folder.path) else { continue }
                for name in names {
                    let file = folder.appendingPathComponent(name), lower = name.lowercased()
                    if GameFilesCheck.isGameArchive(lower) {
                        let size = try Self.regular(file)
                        try add(lower, Archive(parts: [Part(file: file, offset: 0, bytes: size)], size: size, compressed: false))
                    } else if lower == "data1.hdr" {
                        headers.append(file)
                    } else if lower.hasPrefix("data"), lower.hasSuffix(".cab"),
                              let number = Int(lower.dropFirst(4).dropLast(4)), (1...99).contains(number) {
                        guard cabinets.updateValue(file, forKey: number) == nil else { throw Self.invalid }
                    }
                }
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
    private mutating func readHeader(_ file: URL, _ volumes: [Int: URL]) throws {
        guard try Self.regular(file) <= 32 << 20 else { throw Self.invalid }
        let header = try Self.open(file)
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
                let length = try Self.regular(volume), stream = try Self.open(volume)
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
                let input = try Self.open(part.file)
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
