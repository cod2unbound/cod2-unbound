import Foundation
import zlib

/// A small game archive (.iwd, a ZIP file) made up in memory, with what a damaged one gets wrong.
enum ArchiveFixture {
    struct Entry { var name: String; var data: Data; var stored = false; var leftover = Data() }
    static let entries = [Entry(name: "maps/", data: Data(), stored: true),
                          Entry(name: "maps/notes.txt", data: Data(String(repeating: "Harbour at first light. ", count: 400).utf8)),
                          Entry(name: "sound/tone.wav", data: Data((0..<9_000).map { UInt8(truncatingIfNeeded: $0 &* 31 ^ $0 >> 5) }), stored: true),
                          Entry(name: "images/empty.iwi", data: Data())]

    /// Numbers of two or four bytes, the lowest byte first.
    private static func record(_ fields: [(value: Int, bytes: Int)]) -> Data {
        Data(fields.flatMap { field in (0..<field.bytes).map { UInt8(field.value >> ($0 * 8) & 255) } })
    }
    static func deflate(_ data: Data) -> Data {
        var stream = z_stream()
        precondition(deflateInit2_(&stream, Z_DEFAULT_COMPRESSION, Z_DEFLATED, -MAX_WBITS, 8, Z_DEFAULT_STRATEGY, ZLIB_VERSION, Int32(MemoryLayout<z_stream>.size)) == Z_OK)
        defer { deflateEnd(&stream) }
        var input = [UInt8](data) + [0], output = [UInt8](repeating: 0, count: Int(deflateBound(&stream, uLong(data.count))) + 16)
        let size = input.withUnsafeMutableBufferPointer { from in
            output.withUnsafeMutableBufferPointer { to in
                stream.next_in = from.baseAddress; stream.avail_in = uInt(data.count)
                stream.next_out = to.baseAddress; stream.avail_out = uInt(to.count)
                precondition(zlib.deflate(&stream, Z_FINISH) == Z_STREAM_END)
                return Int(stream.total_out)
            }
        }
        return Data(output.prefix(size))
    }
    /// `central` may change what the table of contents says of an entry: its packed size, size and place. With
    /// `trailing` the checksum and sizes stand after each file and the header before it holds none.
    static func archive(_ entries: [Entry] = entries, count: Int? = nil, trailing: Bool = false, spare: Data = Data(),
                        central: (Int, inout Int, inout Int, inout Int) -> Void = { _, _, _, _ in }) -> Data {
        var file = Data(), table = Data()
        for (index, entry) in entries.enumerated() {
            let packed = (entry.stored ? entry.data : deflate(entry.data)) + entry.leftover
            let crc = Int(entry.data.withUnsafeBytes { crc32(0, $0.bindMemory(to: UInt8.self).baseAddress, uInt(entry.data.count)) })
            let name = Data(entry.name.utf8), method = entry.stored ? 0 : 8
            var size = packed.count, expanded = entry.data.count, offset = file.count
            file += record([(0x04034b50, 4), (20, 2), (trailing ? 8 : 0, 2), (method, 2), (0, 4)] + [crc, size, expanded].map { (trailing ? 0 : $0, 4) } + [(name.count, 2), (0, 2)])
            file += name; file += packed
            if trailing { file += record([(0x08074b50, 4), (crc, 4), (size, 4), (expanded, 4)]) }
            central(index, &size, &expanded, &offset)
            table += record([(0x02014b50, 4), (20, 2), (20, 2), (0, 2), (method, 2), (0, 4), (crc, 4), (size, 4), (expanded, 4),
                             (name.count, 2), (0, 2), (0, 2), (0, 2), (0, 2), (0, 4), (offset, 4)])
            table += name
        }
        table += spare
        let number = count ?? entries.count
        return file + table + record([(0x06054b50, 4), (0, 2), (0, 2), (number, 2), (number, 2), (table.count, 4), (file.count, 4), (0, 2)])
    }
    /// Unusual archives the game reads all the same: none of them may be called damaged.
    static func harmless() -> [(name: String, data: Data)] {
        let whole = archive(), twice = [entries[1], Entry(name: "maps/again.txt", data: entries[1].data)]
        return [("checksums and sizes after each file", archive(trailing: true)),
                ("bytes in front of the archive", Data(repeating: 0x20, count: 700) + whole),
                ("bytes after the archive", whole + Data(count: 700)),
                ("a comment at the end", whole.dropLast(2) + record([(9, 2)]) + Data("repacked.".utf8)),
                ("spare bytes in the table", archive(spare: Data([0x50, 0x4b, 5, 5, 0, 0]))),
                ("two names for one file", archive(twice) { index, _, _, offset in if index == 1 { offset = 0 } }),
                ("packed bytes left over after a file", archive([Entry(name: "maps/notes.txt", data: entries[1].data, leftover: Data(count: 90))]))]
    }
    static func changed(_ data: Data, _ at: Int) -> Data { var data = data; data[at] ^= 0x10; return data }
    /// Everything that can be wrong with an archive; `atOnce` when the quick look sees it too.
    static func damage() -> [(name: String, data: Data, atOnce: Bool)] {
        let whole = archive(), text = 30 + 5 + 30 + 14, tone = whole.range(of: entries[2].data)!.lowerBound
        return [("cut off at the end", whole.prefix(whole.count - 40), true),
                ("cut in half", whole.prefix(whole.count / 2), true),
                ("an empty file", Data(), true),
                ("full size but never filled", Data(count: whole.count), true),
                ("no entries", archive([]), true),
                ("fewer entries counted than there are", archive(count: 2), true),
                ("more entries counted than there are", archive(count: 5), true),
                ("65,535 entries counted", archive(count: 65_535), true),
                ("a packed size past the end", archive { index, size, _, _ in if index == 1 { size = 0xFFFF_FFFF } }, true),
                ("a place past the end", archive { index, _, _, offset in if index == 1 { offset = 0xFFFF_FFF0 } }, true),
                ("bytes after the archive, more than the game looks through", whole + Data(count: 65_600), true),
                ("two entries in one place", archive { index, _, _, offset in if index == 2 { offset = 0 } }, true),
                ("one changed byte in a packed file", changed(whole, text + 20), false),
                ("one changed byte in a stored file", changed(whole, tone + 4_000), false),
                ("a broken header before a file", changed(whole, 30 + 5), false),
                ("another checksum in the header before a file", changed(whole, 35 + 14), false),
                ("another method in the header before a file", changed(whole, 35 + 8), false),
                ("another name length in the header before a file", changed(whole, 35 + 26), false),
                ("a size that is too small", archive(trailing: true) { index, _, expanded, _ in if index == 1 { expanded = 10 } }, false),
                ("a size that is too large", archive(trailing: true) { index, _, expanded, _ in if index == 1 { expanded = 0xFFFF_FFFF } }, false),
                ("a packed size that is too small", archive(trailing: true) { index, size, _, _ in if index == 1 { size -= 6 } }, false),
                ("a stored file with two sizes", archive(trailing: true) { index, _, expanded, _ in if index == 2 { expanded += 1 } }, false)]
    }
    /// A game folder with sixteen whole archives and one localised one.
    static func folder(_ url: URL, localized: String? = "main/localized_english_iw00.iwd") throws {
        try FileManager.default.createDirectory(at: url.appendingPathComponent("main"), withIntermediateDirectories: true)
        for name in GameArchives.names.map({ "main/" + $0 }) + [localized].compactMap({ $0 }) { try archive().write(to: url.appendingPathComponent(name)) }
    }
}
