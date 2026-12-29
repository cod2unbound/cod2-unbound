import Foundation
import Metal

/// The completion file is also read by older versions, which check only that it exists.
/// Never persist key text. The live files take precedence over a previous check after repair.
struct SetupProgress: Equatable, Codable {
    enum Stage: String, Codable { case game, key, shaders }
    let gameFolder: String
    let shadersReady: Bool
    let keySaved: Bool
    var through: Stage?
    var needsSetup: Bool { gameFolder.isEmpty || !shadersReady || !keySaved }

    static func read(_ file: URL) -> Self? {
        guard let data = try? Data(contentsOf: file) else { return nil }
        return decode(data)
    }

    private static func decode(_ data: Data) -> Self? {
        guard let record = try? JSONDecoder().decode(Self.self, from: data), !record.gameFolder.isEmpty else { return nil }
        return record
    }

    static func completed(_ file: URL) -> Bool {
        guard let data = try? Data(contentsOf: file) else { return false }
        if data.isEmpty || data == Data("prepared\n".utf8) { return true }
        guard let record = decode(data) else { return false }
        return record.through == nil
    }
}

struct SetupCheck: Equatable {
    let problem: String?
    var language: String?
    var detail: String {
        problem ?? "This Mac is ready." + (language.map { " Game language: \($0)." } ?? "")
    }

    /// Check the nearest existing folder without creating a test file or changing the game folder.
    static func destination(_ destination: URL, bytes: Int64, download: Bool) -> String? {
        var folder = destination.standardizedFileURL
        let files = FileManager.default
        var directory: ObjCBool = false
        while !files.fileExists(atPath: folder.path, isDirectory: &directory) {
            let parent = folder.deletingLastPathComponent()
            if parent == folder { return "Choose a folder on a connected drive." }
            folder = parent
        }
        guard directory.boolValue, files.isWritableFile(atPath: folder.path), files.isExecutableFile(atPath: folder.path) else {
            return download ? "Choose a folder where you can save the game." : "Allow changes in the launcher’s data folder."
        }
        let volume = try? folder.resourceValues(forKeys: [.volumeAvailableCapacityForImportantUsageKey, .volumeAvailableCapacityKey])
        guard let room = volume?.volumeAvailableCapacityForImportantUsage ?? volume?.volumeAvailableCapacity.map(Int64.init) else {
            return "Check the free space on the selected drive."
        }
        if room < bytes {
            return download ? "Choose a drive with enough room for the game." : "Make room on the drive that holds the launcher’s data."
        }
        return nil
    }

    static func inspect(home: URL, game: String?, metal: Bool) -> Self {
        guard ProcessInfo.processInfo.isOperatingSystemAtLeast(.init(majorVersion: 26, minorVersion: 0, patchVersion: 0)) else {
            return Self(problem: "This version needs macOS 26 or later.")
        }
        if metal && MTLCreateSystemDefaultDevice() == nil { return Self(problem: "Metal isn’t available on this Mac.") }
        if let problem = destination(home, bytes: 1_048_576, download: false) { return Self(problem: problem) }
        guard let game else { return Self(problem: nil) }
        guard !game.isEmpty, let look = try? GameFilesCheck.look(game), look.missing.isEmpty, look.damaged.isEmpty,
              look.files.filter({ $0.name.lowercased().hasPrefix("main/iw_") }).allSatisfy({
                  FileManager.default.isReadableFile(atPath: URL(fileURLWithPath: game).appendingPathComponent($0.name).path)
              }) else { return Self(problem: "Choose a folder with all 16 readable game archives.") }
        let languages = Set(look.files.compactMap { file -> String? in
            let name = file.name.lowercased()
            guard name.hasPrefix("main/localized_") else { return nil }
            return name.split(separator: "_").dropFirst().first.map { $0.capitalized }
        })
        return Self(problem: nil, language: languages.count == 1 ? languages.first : nil)
    }
}
