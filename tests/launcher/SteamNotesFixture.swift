import Foundation

/// The record the Steam download tool keeps in its folder, `depot.config`: for each part of the game its number
/// and the number of its list of files, packed.
enum SteamNotesFixture {
    static func text(_ parts: [(part: Int, list: UInt64)]) -> Data {
        func number(_ value: UInt64) -> [UInt8] {
            value < 128 ? [UInt8(value)] : [UInt8(value & 127) | 128] + number(value >> 7)
        }
        return Data(parts.flatMap { entry -> [UInt8] in
            let field = [0x08] + number(UInt64(entry.part)) + [0x10] + number(entry.list)
            return [0x0a, UInt8(field.count)] + field
        })
    }
    /// One stored block: what any unpacker reads, without one of our own to write it.
    static func packed(_ text: Data) -> Data {
        let count = UInt16(text.count)
        return Data([1, UInt8(count & 255), UInt8(count >> 8), UInt8(~count & 255), UInt8(~count >> 8)]) + text
    }
    static func record(_ parts: [(part: Int, list: UInt64)]) -> Data { packed(text(parts)) }

    /// `finished` as the rule has it: both launchers read each of them the same.
    static var cases: [(name: String, record: Data, names: [String], finished: Bool)] {
        let names = ["depot.config", "staging", "2631_18499437072808110.manifest", "2632_7.manifest", "2632_7.manifest.sha"]
        let whole = text([(2631, 18_499_437_072_808_110), (2632, 7)])
        // As the tool itself wrote it for one part of the Mac game.
        let real = Data([0xe3, 0xe2, 0xe5, 0xf8, 0x3d, 0x99, 0x4f, 0x60, 0xdd, 0xc7, 0xc9, 0xbb, 0xf6, 0x2e, 0x79, 0xa7, 0x00, 0x00])
        return [("two parts, both finished", packed(whole), names, true),
                ("the tool's own bytes", real, ["231931_18499437072808110.manifest"], true),
                ("the tool's own bytes without the list", real, names, false),
                ("one part under way", record([(2631, 18_499_437_072_808_110), (2632, .max)]), names, false),
                ("a list that isn't there", record([(2631, 18_499_437_072_808_110), (2633, 7)]), names, false),
                ("only a checksum of the list", record([(2632, 7)]), ["2632_7.manifest.sha"], false),
                ("nothing recorded", packed(Data()), names, false),
                ("an empty file", Data(), names, false),
                ("not packed", whole, names, false),
                ("cut short", Data(packed(whole).dropLast(3)), names, false),
                ("a field cut short", packed(Data(whole.dropLast(1))), names, false),
                ("something else in the field", packed(whole + Data([0x12, 0])), names, false),
                ("a number that never ends", packed(Data([0x0a, 17, 0x08, 1, 0x10] + [UInt8](repeating: 0x80, count: 14))), names, false),
                ("more than the tool ever writes", packed(Data((0..<60_000).map { _ in 0x0a })), names, false)]
    }
}
