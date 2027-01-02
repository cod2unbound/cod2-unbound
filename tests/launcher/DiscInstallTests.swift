import Foundation

extension GameFilesTests {
    static func discs(_ scratch: URL) throws {
        let files = FileManager.default
        let first = scratch.appendingPathComponent("DVD"), second = scratch.appendingPathComponent("CD2")
        let parent = scratch.appendingPathComponent("save")
        try ArchiveFixture.folder(first)
        for folder in [second, parent] { try files.createDirectory(at: folder, withIntermediateDirectories: false) }
        let removed = first.appendingPathComponent("main/iw_15.iwd")
        let archive = try Data(contentsOf: removed)
        try files.removeItem(at: removed)
        try archive.write(to: first.appendingPathComponent("main/custom.iwd"))
        try archive.write(to: first.appendingPathComponent("setup.exe"))
        func number(_ data: inout Data, _ at: Int, _ value: Int, _ length: Int = 4) {
            for i in 0..<length { data[at + i] = UInt8(truncatingIfNeeded: value >> (i * 8)) }
        }
        let block = ArchiveFixture.deflate(archive)
        var payload = Data(count: 2)
        number(&payload, 0, block.count, 2)
        payload += block
        var header = Data(count: 300)
        number(&header, 0, 0x28635349)
        number(&header, 12, 20)
        number(&header, 32, 80)
        number(&header, 60, 1)
        number(&header, 64, 20)
        number(&header, 120, 5, 2)
        number(&header, 122, archive.count)
        number(&header, 130, payload.count)
        number(&header, 178, 120)
        number(&header, 205, 1, 2)
        header.replaceSubrange(220..<229, with: "iw_15.iwd".utf8)
        let index = first.appendingPathComponent("data1.hdr")
        try header.write(to: index)
        for (i, disc) in [first, second].enumerated() {
            var volume = Data(count: 84)
            number(&volume, 0, 0x28635349)
            number(&volume, 32, i)
            let field = i == 0 ? 60 : 36
            number(&volume, field, 84)
            let piece = i == 0 ? payload.prefix(1) : payload.dropFirst()
            number(&volume, field + 16, piece.count)
            volume += piece
            try volume.write(to: disc.appendingPathComponent("data\(i + 1).cab"))
        }
        let partial = try DiscInstall([first])
        expect(partial.missing == ["iw_15.iwd"] && (try? partial.install(in: parent)) == nil, "missing volume refuses install")
        expect(try files.contentsOfDirectory(atPath: parent.path).isEmpty, "no partial folder")
        let drive = scratch.appendingPathComponent("Drive")
        try files.moveItem(at: first, to: drive)
        expect((try? DiscInstall([drive], removable: { _ in true }, available: 0)) == nil, "preflight temporary space")
        let firstDisc = try DiscInstall([drive], removable: { _ in true })
        expect(firstDisc.canEject && !partial.canEject, "only incomplete removable media are kept")
        expect(firstDisc.missing == ["iw_15.iwd"] && firstDisc.needsVolume, "ask for the second disc before the update")
        expect((try? DiscInstall([drive], after: firstDisc, removable: { _ in true })) == nil, "inserting a duplicate keeps the first disc")
        try files.moveItem(at: drive, to: first)
        try files.moveItem(at: second, to: drive)
        let swapped = try DiscInstall([drive], after: firstDisc, removable: { _ in true }, available: 0)
        expect(!swapped.canEject && !swapped.needsVolume, "the last disc installs directly")
        expect(swapped.missing.isEmpty, "one drive retains the first disc after swapping")
        let swappedFolder = scratch.appendingPathComponent("swap")
        try files.createDirectory(at: swappedFolder, withIntermediateDirectories: false)
        let installed = try swapped.install(in: swappedFolder).appendingPathComponent("main/iw_15.iwd")
        expect(try Data(contentsOf: installed) == archive, "the split block crosses an ejected disc")
        try files.moveItem(at: drive, to: second)
        let plan = try DiscInstall([second, first], removable: { _ in true }, available: 0)
        expect(!plan.canEject, "simultaneous sources install without temporary space")
        let target = try plan.install(in: parent)
        expect(try Data(contentsOf: target.appendingPathComponent("main/iw_15.iwd")) == archive, "split cabinet deflated archive")
        expect(try files.contentsOfDirectory(atPath: target.appendingPathComponent("main").path).count == 17, "only recognized archives")
        expect((try? plan.install(in: parent)) == nil, "never replace an existing game")
        number(&header, 178, Int(UInt32.max))
        try header.write(to: index)
        expect((try? DiscInstall([first, second])) == nil, "invalid cabinet offset refused")
        try files.createSymbolicLink(at: removed, withDestinationURL: target.appendingPathComponent("main/iw_15.iwd"))
        expect((try? DiscInstall([first])) == nil, "disc links are not followed")
    }
}
