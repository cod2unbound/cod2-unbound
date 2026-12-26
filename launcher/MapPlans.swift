import CryptoKit
import Foundation

// The maps of recordings from above. Each is drawn from the player's own game files by the program mapplan, once, and
// kept in the launcher's own folder, never in the game's: a drawing belongs to the archives it came from, and is made
// again when they change. The drawing itself is read in RecordingPlaces.swift.

struct MapPlans: Sendable {
    var tool: URL
    /// nil keeps nothing.
    var cache: URL?
    /// What servers sent, the newest first.
    var downloads: @Sendable () -> [URL] = { [] }

    /// Where the program lies in the game app, beside the one that reads recordings.
    static func tool(in gameBundle: URL) -> URL { gameBundle.appendingPathComponent("Contents/Helpers/mapplan") }
    /// Its place in the launcher's own folder.
    static let folder = "map-plans-v1"
    /// A drawing takes up to half a megabyte.
    static let mostKept = 40
    /// As many archives as the program takes (MOST_ARCHIVES in tools/mapplan/mapplan.c).
    static let mostArchives = 200

    /// By the name its server gave. nil when the map isn't on this Mac or can't be drawn.
    func plan(_ map: String, dataPath: String) async -> MapPlan? {
        guard !dataPath.isEmpty, map.range(of: #"^[A-Za-z0-9_-]{1,56}$"#, options: .regularExpression) != nil else { return nil }
        let map = map.lowercased()
        let (archives, kept) = await Task.detached(priority: .userInitiated) { () -> ([URL], URL?) in
            let archives = self.archives(dataPath)
            return (archives, self.file(for: map, archives))
        }.value
        guard !archives.isEmpty, !Task.isCancelled else { return nil }
        if let kept, let plan = await Task.detached(priority: .userInitiated, operation: { Self.read(kept) }).value { return plan }
        guard let answer = await RecordingProgram.ask(tool, ["maps/mp/\(map).d3dbsp"] + archives.map(\.path)) else { return nil }
        return await Task.detached(priority: .userInitiated) {
            let plan = MapPlan(answer)
            if plan != nil, let kept { self.keep(answer.output, at: kept) }
            return plan
        }.value
    }

    /// In the order the game searches its main folder, the last by name first and the ones of a language after all others.
    /// The game's own come before those of servers, so no download can stand in for a map of the game.
    func archives(_ dataPath: String) -> [URL] {
        let main = URL(fileURLWithPath: dataPath).appendingPathComponent("main", isDirectory: true)
        let names = ((try? FileManager.default.contentsOfDirectory(atPath: main.path)) ?? []).filter { name in
            let lower = name.lowercased()
            return lower.hasSuffix(".iwd") && !lower.hasPrefix(".") && (!lower.hasPrefix("localized_") || lower.hasPrefix("localized_english_iw"))
        }
        func language(_ name: String) -> Int { name.lowercased().hasPrefix("localized_") ? 1 : 0 }
        let own = names.sorted { language($0) != language($1) ? language($0) < language($1) : $0.uppercased() > $1.uppercased() }
        return Array((own.map { main.appendingPathComponent($0) } + downloads()).prefix(Self.mostArchives))
    }

    // MARK: What is kept

    /// The name a drawing is kept under: the map, and which files it was looked for in.
    private func file(for map: String, _ archives: [URL]) -> URL? {
        guard let cache else { return nil }
        var identity = map
        for archive in archives {
            let values = try? archive.resourceValues(forKeys: [.fileSizeKey, .contentModificationDateKey])
            identity += "|\(archive.path):\(values?.fileSize ?? 0):\(values?.contentModificationDate?.timeIntervalSince1970 ?? 0)"
        }
        return cache.appendingPathComponent(SHA256.hash(data: Data(identity.utf8)).map { String(format: "%02x", $0) }.joined() + ".json")
    }
    private static func read(_ url: URL) -> MapPlan? {
        guard let values = try? url.resourceValues(forKeys: [.fileSizeKey, .isRegularFileKey, .isSymbolicLinkKey]),
              values.isRegularFile == true, values.isSymbolicLink != true, (values.fileSize ?? .max) <= RecordingProgram.Limits().bytes,
              let data = try? Data(contentsOf: url) else { return nil }
        return MapPlan(.init(output: data, status: 0))
    }
    /// Without room for it the map is only drawn again the next time.
    private func keep(_ data: Data, at url: URL) {
        let folder = url.deletingLastPathComponent(), manager = FileManager.default
        try? manager.createDirectory(at: folder, withIntermediateDirectories: true, attributes: [.posixPermissions: 0o700])
        guard let values = try? folder.resourceValues(forKeys: [.isDirectoryKey, .isSymbolicLinkKey]), values.isDirectory == true, values.isSymbolicLink != true,
              (try? data.write(to: url, options: .atomic)) != nil else { return }
        try? manager.setAttributes([.posixPermissions: 0o600], ofItemAtPath: url.path)
        let all = ((try? manager.contentsOfDirectory(at: folder, includingPropertiesForKeys: [.contentModificationDateKey])) ?? []).filter { $0.pathExtension == "json" }
        guard all.count > Self.mostKept else { return }
        func date(_ url: URL) -> Date { (try? url.resourceValues(forKeys: [.contentModificationDateKey]).contentModificationDate) ?? .distantPast }
        for old in all.map({ (url: $0, date: date($0)) }).sorted(by: { $0.date > $1.date }).dropFirst(Self.mostKept) { try? manager.removeItem(at: old.url) }
    }
}
