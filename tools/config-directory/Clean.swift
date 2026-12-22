import Foundation

/// Prepares a published config for the catalogue with `ConfigClean` (launcher/ConfigClean.swift), the
/// same cleaning Share Your Setup runs in the launcher: the launcher's own import review reads it for
/// both game versions, and lines it blocks, lines that say who the player is, what they typed, a
/// secret, a path or a setting of another game, comments, the settings for hosting a server and keys
/// that run timed steps are left out. The rest keeps its order and bytes. The summary says what was
/// left out and why, and how many keys kept only their main action.
///
/// It refuses a result that clears every key and has none left for moving or firing although the
/// published config had one: whoever took that setup could not play with it.
///
///     clean <published.cfg> <ConfigCatalog.json> <cleaned.cfg>      prints a JSON summary
@main struct DirectoryClean {
    struct Summary: Encodable {
        let kept: Int
        let dropped: Int
        let comments: Int
        /// How many dropped lines carried each reason; a line can carry several.
        let reasons: [String: Int]
        /// The lower-cased names of the settings that were kept, for the entry's facts.
        let settings: [String: String]
        let binds: Int
        /// Keys that kept only their main action.
        let shortened: Int
    }

    /// The commands the config's keys run in the end, through the variables they name.
    static func actions(_ config: Data) -> Set<String> {
        let document = ConfigDocument(data: config, dialect: .stock)
        var keys: [Int: Data] = [:], names: Set<String> = []
        for command in document.commands {
            switch command.kind {
            case .unbindall: keys = [:]
            case .unbind: if command.tokens.count == 2, let key = ConfigDocument.keyNumber(command.tokens[1].text) { keys[key] = nil }
            case .bind:
                if command.tokens.count >= 3, let key = ConfigDocument.keyNumber(command.tokens[1].text) {
                    keys[key] = ConfigImportScript.binding(command, document: document)
                }
            default: break
            }
        }
        var waiting = Array(keys.values), read: Set<Data> = []
        while let script = waiting.popLast() {
            guard read.insert(script).inserted else { continue }
            for step in ConfigDocument(data: script, dialect: .stock).commands {
                guard let name = step.tokens.first?.text.lowercased() else { continue }
                names.insert(name)
                if name == "vstr", step.tokens.count == 2, let value = document.effectiveSetting(named: step.tokens[1].text) { waiting.append(Data(value.utf8)) }
            }
        }
        return names
    }
    static func missingKeys(_ source: Data, _ cleaned: Data) -> [String] {
        guard ConfigDocument(data: cleaned, dialect: .stock).commands.contains(where: { $0.kind == .unbindall }) else { return [] }
        let before = actions(source), after = actions(cleaned)
        return ["+forward", "+back", "+moveleft", "+moveright", "+attack"].filter { before.contains($0) && !after.contains($0) }
    }

    static func main() async throws {
        guard CommandLine.arguments.count == 4 else { throw CocoaError(.fileReadInvalidFileName) }
        let source = try Data(contentsOf: URL(fileURLWithPath: CommandLine.arguments[1]))
        let catalog = try ConfigCatalog(data: Data(contentsOf: URL(fileURLWithPath: CommandLine.arguments[2])))
        let result: ConfigClean.Result
        do { result = try await ConfigClean.clean(source, catalog: ConfigImportCatalogAdapter(catalog: catalog)) }
        catch { throw CocoaError(.fileReadCorruptFile) }
        if ProcessInfo.processInfo.environment["CLEAN_EXPLAIN"] == "1" {
            for line in result.leftOut {
                let text = line.reasons.contains("credential") ? "[credential]" : String(decoding: line.text.prefix(70), as: UTF8.self)
                FileHandle.standardError.write(Data((line.reasons.joined(separator: ",") + "\t" + text + "\n").utf8))
            }
        }
        let missing = missingKeys(source, result.bytes)
        guard missing.isEmpty else {
            FileHandle.standardError.write(Data("Refused: the cleaned setup clears every key and has none left for \(missing.joined(separator: ", ")).\n".utf8))
            exit(1)
        }
        try result.bytes.write(to: URL(fileURLWithPath: CommandLine.arguments[3]))
        let encoder = JSONEncoder(); encoder.outputFormatting = [.sortedKeys]
        let summary = Summary(kept: result.kept, dropped: result.leftOut.count, comments: result.comments, reasons: result.reasons,
                              settings: result.settings, binds: result.binds, shortened: result.shortened.count)
        FileHandle.standardOutput.write(try encoder.encode(summary) + Data([10]))
    }
}
