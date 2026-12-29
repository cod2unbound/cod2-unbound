import Foundation
import zlib

// Save Problem Report…: one ZIP with what someone helping needs, saved where the player chooses and sent
// nowhere. This file holds the words, the blanking, the gathering and the ZIP, none of which need a window;
// the sheet is in ProblemReportView.swift. The words are shared with the Windows launcher's core
// (ProblemReportWords.cs), and tests/launcher/core_parity.sh holds the two to the same strings.

// MARK: - Words

enum ProblemReportWords {
    static let action = "Save Problem Report…"
    static let title = "Save a problem report"
    static let message = "One file for whoever is helping you. CoD2 Unbound sends it nowhere; you choose who gets it."
    static let inTitle = "What goes in"
    static let outTitle = "Left out or blanked"
    static let save = "Save…"
    /// `release` and `system` are this copy's own: “CoD2 Unbound 0.5.2 (512)” and “macOS 27.0”.
    static func inRows(release: String, system: String) -> [(title: String, detail: String)] {
        [("Logs", "The game’s last 10 sessions, what led up to its last 5 errors, crashes or freezes, your hosted servers’ last sessions, and any crash or freeze reports."),
         ("Settings", "Launcher settings, each loadout’s game config, and the settings of servers you host."),
         ("Graphics", "Metal or OpenGL, render scale, whether the shaders are original or approximate, and your display."),
         ("Game files", "Checked as you save: which of the 16 game archives are there, and their sizes."),
         ("Versions", "\(release), both game versions, \(system) and your Mac’s model.")]
    }
    static let outRows: [(title: String, detail: String)] = [
        ("CD key", "Never read. A line that looks like a key is left out."),
        ("Passwords", "Server passwords, and the join and admin passwords of servers you host, are blanked."),
        ("Your name", "Your Mac account name in folder paths becomes ~, and your name in the game is blanked."),
    ]
    static let staysIn = "Stays in: the names of servers you joined, and other players’ names and chat in the logs. Addresses in the logs are blanked."

    static let savingTitle = "Saving the problem report…"
    static let savingMessage = "Gathering the logs and settings, then checking the saved file. This takes a few seconds."
    /// The steps under the progress bar, in order.
    static let steps = ["Gathering the logs", "Gathering the settings", "Blanking passwords and names in the logs", "Saving the file", "Checking the saved file"]
    static func step(_ index: Int) -> String { "\(steps[index]) · \(index + 1) of \(steps.count)" }

    static let savedTitle = "Problem report saved"
    /// `folder` is nil on the Desktop. `size` is the launcher's own size label, such as “1.8 MB”.
    static func saved(folder: String?, size: String) -> String {
        (folder.map { "It’s in “\($0)”" } ?? "It’s on your Desktop") + ", \(size). Give it to whoever is helping you, for example as an attachment to a message."
    }
    static let show = "Show in Finder"
    static let done = "Done"

    static let failedTitle = "The problem report couldn’t be saved"
    static let tryAgain = "Try Again…"
    static func noSpace(volume: String, bytes: Int) -> String {
        "There isn’t enough space on “\(volume)”. Free up \(max(1, (bytes + 999_999) / 1_000_000)) MB, or choose another place."
    }
    static func cannotWrite(folder: String) -> String { "CoD2 Unbound can’t save in “\(folder)”. Choose another place, such as your Desktop." }
    static let checkFailed = "The saved file didn’t read back correctly, so it was removed. Try again, or choose another place."

    /// Report a Problem's row that offers this file.
    static let rowTitle = "Logs and settings"
    static let rowDetail = "Save a problem report, then attach the file to the issue."

    /// “2026-12-19 14.02”: a colon can't be in a file name.
    static func stamp(_ date: Date, timeZone: TimeZone = .current) -> String {
        let formatter = DateFormatter()
        formatter.locale = Locale(identifier: "en_US_POSIX"); formatter.calendar = Calendar(identifier: .gregorian)
        formatter.timeZone = timeZone; formatter.dateFormat = "yyyy-MM-dd HH.mm"
        return formatter.string(from: date)
    }
    static func fileName(stamp: String) -> String { "CoD2 Unbound problem report \(stamp).zip" }

    /// `about-this-report.txt`, at the top of the ZIP.
    static let aboutName = "about-this-report.txt"
    static func about(stamp: String, release: String, system: String, contents: ProblemReportContents) -> String {
        func rows(_ rows: [(title: String, detail: String)]) -> [String] { rows.map { "\($0.title): \($0.detail)" } }
        var lines = ["CoD2 Unbound problem report, \(stamp)", message, "", inTitle] + rows(inRows(release: release, system: system))
        lines += ["", outTitle] + rows(outRows) + ["", staysIn, "", "Lines blanked in this report"]
        let counts = contents.blanked
        lines += ["Left out, for a possible key, password or command line: \(counts.leftOut)", "Password blanked: \(counts.passwords)",
                  "Your name in the game blanked: \(counts.names)", "Your account name in a folder path blanked: \(counts.accounts)",
                  "Address blanked: \(counts.addresses)"]
        lines += ["", "Files in this report"] + contents.files
        if !contents.shortened.isEmpty { lines += ["", "Only the end of these logs is in this report"] + contents.shortened }
        if !contents.unread.isEmpty { lines += ["", "Couldn’t be read"] + contents.unread }
        if !contents.withheld.isEmpty { lines += ["", "Left out, because something in it still looked like a CD key"] + contents.withheld }
        return lines.joined(separator: "\n") + "\n"
    }
}

/// What `about-this-report.txt` lists.
struct ProblemReportContents: Equatable, Sendable {
    /// How many lines were blanked, by kind. A line can count under more than one.
    struct Blanked: Equatable, Sendable { var leftOut = 0, passwords = 0, names = 0, accounts = 0, addresses = 0 }
    var blanked = Blanked()
    var files: [String] = []
    var shortened: [String] = []
    var unread: [String] = []
    var withheld: [String] = []
}

// MARK: - Blanking

/// Takes out of the report's files what must not leave the Mac. Whatever is blanked here, `carriesKey` has
/// the last word on every file: one that still holds something key-shaped doesn't go in.
struct ProblemReportBlanker {
    static let nameMark = "[name omitted]", passwordMark = "[password omitted]", lineMark = "[Private connection or key details omitted]"
    private(set) var counts = ProblemReportContents.Blanked()
    private let home: String
    private let secrets: NSRegularExpression?, names: NSRegularExpression?
    private let scan: LineScan

    init(home: String, secrets: Set<String>, names: Set<String>) {
        self.home = home
        self.secrets = GameSessionLog.secretWords(secrets)
        // Names always as whole words: “Al” must not empty every “Allies”.
        let names = Set(names.map { QuakeColors.plain($0).trimmingCharacters(in: .whitespaces) })
        self.names = GameSessionLog.anyOf(names, wholeWords: { _ in true })
        scan = LineScan(words: [home] + secrets.filter { $0.count > 2 } + names)
    }
    private static func found(_ expression: NSRegularExpression?, in text: String) -> Bool {
        expression?.firstMatch(in: text, range: NSRange(text.startIndex..., in: text)) != nil
    }
    private static func plain(_ text: String) -> String {
        text.contains("^") ? text.replacingOccurrences(of: "\\^[0-9]", with: "", options: .regularExpression) : text
    }

    // MARK: What must be looked for

    private static let setPassword = expression(#"\bset[asu]?\s+(?:g_password|rcon_password|rconPassword|sv_privatePassword|password)\s+(?:"([^"]*)"|([^\s;"]+))"#)
    private static let rconLogin = expression(#"\brcon\s+login\s+"?([^\s;"]+)"#)
    private static let setName = expression(#"\bset[asu]?\s+name\s+(?:"([^"]*)"|([^\s;"]+))"#)
    private static func expression(_ pattern: String) -> NSRegularExpression { try! NSRegularExpression(pattern: pattern, options: .caseInsensitive) }
    private static func values(_ expressions: [NSRegularExpression], in text: String) -> Set<String> {
        var result: Set<String> = []
        for expression in expressions {
            for match in expression.matches(in: text, range: NSRange(text.startIndex..., in: text)) {
                for group in 1..<match.numberOfRanges {
                    if let range = Range(match.range(at: group), in: text), !range.isEmpty { result.insert(String(text[range])) }
                }
            }
        }
        return result
    }
    /// The passwords a config or the extra launch options set.
    static func passwords(inConfig text: String) -> Set<String> { values([setPassword, rconLogin], in: text) }
    /// The passwords typed in the console, or shown there, that a log written without the launcher's filter still holds.
    static func passwords(inLog text: String) throws -> Set<String> {
        let scan = LineScan(only: ["password", "login"])
        var result: Set<String> = []
        for (number, line) in Array(text.utf8).split(separator: 10).enumerated() {
            if number % 1000 == 999 { try Task.checkCancellation() }
            if scan.holdsWord(line) { result.formUnion(GameSessionLog.passwords(setIn: String(decoding: line, as: UTF8.self))) }
        }
        return result
    }
    /// The in-game names a config sets, also in a bind. One saved as UTF-8 is looked for as it reads, too.
    static func names(inConfig text: String) -> Set<String> {
        let names = values([setName], in: text)
        return names.union(names.compactMap { $0.data(using: .isoLatin1).flatMap { String(data: $0, encoding: .utf8) } })
    }
    static func carriesKey(_ text: String) -> Bool {
        LineScan.mayHoldKey(Array(text.utf8)[...]) && (CrashReporting.containsKey(text) || CrashReporting.containsKey(plain(text)))
    }
    /// A long line is checked piece by piece, each piece overlapping the one before it.
    private static func carriesDetails(_ line: String) -> Bool {
        guard line.utf8.count > 1000 else { return CrashReporting.carriesConnectionDetails(line) }
        let letters = Array(plain(line))
        return stride(from: 0, to: letters.count, by: 900).contains { CrashReporting.carriesConnectionDetails(String(letters[$0..<min($0 + 1000, letters.count)])) }
    }

    // MARK: Files

    /// A game, server, crash or console log: the launcher's own log filter again (older logs were written
    /// before it, or before it covered addresses), then the passwords and names it didn't know.
    mutating func log(_ text: String) throws -> String {
        let bytes = Array(text.utf8)
        var result: [UInt8] = [], start = 0, number = 0
        result.reserveCapacity(bytes.count)
        while start <= bytes.count {
            number += 1
            if number % 1000 == 0 { try Task.checkCancellation() }
            let end = bytes[start...].firstIndex(of: 10) ?? bytes.count
            // Most lines of a log hold nothing the rules below look at, and those rules are slow.
            if scan.needsRules(bytes[start..<end]) { result += Array(line(String(decoding: bytes[start..<end], as: UTF8.self)).utf8) }
            else { result += bytes[start..<end] }
            if end < bytes.count { result.append(10) }
            start = end + 1
        }
        return String(decoding: result, as: UTF8.self)
    }
    /// Whether the scan sends a line to the rules; the tests hold it to every line the rules would change.
    func scans(_ line: String) -> Bool { scan.needsRules(Array(line.utf8)[...]) }
    mutating func line(_ line: String) -> String {
        if line.isEmpty || line == Self.lineMark { return line }
        let plain = Self.plain(line)
        guard !Self.found(secrets, in: line), !Self.found(secrets, in: plain), line.utf8.count <= 1000 || !Self.carriesDetails(line) else { counts.leftOut += 1; return Self.lineMark }
        let filtered = GameSessionLog.filtered(line)
        // The filter drops a line that holds the game's command line.
        guard filtered != Self.lineMark, !filtered.isEmpty else { counts.leftOut += 1; return Self.lineMark }
        if filtered != line {
            let mark = "[address omitted]"
            if filtered.components(separatedBy: mark).count > line.components(separatedBy: mark).count { counts.addresses += 1 }
            if hasAccount(line) { counts.accounts += 1 }
        }
        return scrub(filtered, paths: false)
    }
    private func hasAccount(_ text: String) -> Bool {
        (home.count > 1 && text.contains(home)) || text.range(of: "/Users/", options: .caseInsensitive) != nil
    }
    private static let linkSecret = expression(#"(?<=://)[^/@\s"';]+@|(?<=://)([^\s"';?#]+)[?#][^\s"';]*"#)
    /// The player's name; and, for text that isn't a log, folder paths and what a web address carries besides
    /// its place (a sign-in name and password, or what follows a “?”).
    private mutating func scrub(_ text: String, paths: Bool = true) -> String {
        var result = text
        if paths, result.contains("://") {
            result = Self.linkSecret.stringByReplacingMatches(in: result, range: NSRange(result.startIndex..., in: result), withTemplate: "$1")
            // The first match may have been the sign-in part, with the rest of the same address after it.
            result = Self.linkSecret.stringByReplacingMatches(in: result, range: NSRange(result.startIndex..., in: result), withTemplate: "$1")
            if result != text { counts.passwords += 1 }
        }
        if paths, hasAccount(text) {
            result = result.components(separatedBy: "\n").map { line in
                guard hasAccount(line) else { return line }
                var line = line
                if home.count > 1 { line = line.replacingOccurrences(of: home, with: "~") }
                let short = line.replacingOccurrences(of: "/Users/[^/\\r\\n\"'<>:]+", with: "~", options: [.regularExpression, .caseInsensitive])
                counts.accounts += 1
                return short
            }.joined(separator: "\n")
        }
        guard names != nil else { return result }
        let plain = Self.plain(result)
        guard Self.found(names, in: plain) else { return result }
        return result.components(separatedBy: "\n").map { line in
            let plain = Self.plain(line)
            guard let names, Self.found(names, in: plain) else { return line }
            counts.names += 1
            return names.stringByReplacingMatches(in: plain, range: NSRange(plain.startIndex..., in: plain), withTemplate: Self.nameMark)
        }.joined(separator: "\n")
    }
    mutating func text(_ text: String) -> String { scrub(text) }

    /// A loadout's config: a line about a password, remote control or a key goes; so does the name's value.
    mutating func config(_ text: String) -> String {
        text.components(separatedBy: "\n").map { line in
            guard !isPrivate(line) else { counts.leftOut += 1; return "// " + Self.lineMark }
            return scrub(line)
        }.joined(separator: "\n")
    }
    private func isPrivate(_ line: String) -> Bool {
        Self.carriesDetails(line) || Self.carriesKey(line) || Self.found(secrets, in: line) || Self.found(secrets, in: Self.plain(line))
    }

    private static let serverPassword = expression(#"\b(set[asu]?\s+\w*(?:password|passwd|secret|token)\w*\s+)(?:"[^"]+"|[^\s;"]+)"#)
    /// The config the launcher writes for a hosted server: the value of each password goes, and the setting stays.
    mutating func serverConfig(_ text: String) -> String {
        text.components(separatedBy: "\n").map { line in
            let blanked = Self.serverPassword.stringByReplacingMatches(in: line, range: NSRange(line.startIndex..., in: line), withTemplate: "$1\"\(Self.passwordMark)\"")
            if blanked != line { counts.passwords += 1 }
            // The launcher's comments name the passwords; what isn't a comment and still does is dropped.
            let rest = blanked.replacingOccurrences(of: #"\bset[asu]?\s+\w+\s+"(?:\[password omitted\])?""#, with: "", options: [.regularExpression, .caseInsensitive])
            let command = rest.components(separatedBy: "//")[0]
            guard !Self.carriesKey(blanked), !Self.carriesDetails(command), !Self.found(secrets, in: Self.plain(blanked)) else {
                counts.leftOut += 1; return "// " + Self.lineMark
            }
            return scrub(blanked)
        }.joined(separator: "\n")
    }

    /// The launcher's own JSON, blanked value by value, so it stays JSON.
    mutating func json(_ data: Data) throws -> String {
        let blanked = value(try JSONSerialization.jsonObject(with: data), key: "")
        return String(decoding: try JSONSerialization.data(withJSONObject: blanked, options: [.prettyPrinted, .sortedKeys, .withoutEscapingSlashes]), as: UTF8.self) + "\n"
    }
    private mutating func value(_ value: Any, key: String) -> Any {
        if let list = value as? [Any] { return list.map { self.value($0, key: key) } }
        if let object = value as? [String: Any] {
            // In one order, so the same settings always give the same file and counts.
            return Dictionary(uniqueKeysWithValues: object.keys.sorted().map { ($0, self.value(object[$0]!, key: $0)) })
        }
        guard let text = value as? String, !text.isEmpty else { return value }
        if key.lowercased() == "microphone" { counts.names += 1; return Self.nameMark }
        if key.range(of: "password|token|secret", options: [.regularExpression, .caseInsensitive]) != nil { counts.passwords += 1; return Self.passwordMark }
        return text.components(separatedBy: "\n").map { line in
            // A name such as “No password” is only words; an option that sets one is not.
            let sets = key == "advanced" && Self.carriesDetails(line)
            guard !sets, !Self.carriesKey(line), !Self.found(secrets, in: Self.plain(line)) else { counts.leftOut += 1; return Self.lineMark }
            return scrub(line)
        }.joined(separator: "\n")
    }

    /// A server's or loadout's name as one folder name in the ZIP. A name that gives something away is blanked like a line.
    func component(_ name: String, fallback: String) -> String {
        var copy = self
        guard !isPrivate(name) else { return fallback }
        let safe = String(copy.scrub(name).map { "/\\:".contains($0) || $0.unicodeScalars.contains { $0.value < 32 || $0.value == 127 } ? "-" : $0 })
            .trimmingCharacters(in: CharacterSet(charactersIn: " ."))
        return safe.isEmpty ? fallback : String(safe.prefix(64))
    }
}

/// One pass over a line's bytes that says whether any blanking rule could apply. It may say yes too often,
/// never no wrongly: a line with a letter outside ASCII always goes to the rules.
private struct LineScan {
    /// By first byte, in lower case.
    private var words: [[[UInt8]]] = Array(repeating: [], count: 256)
    init(words extra: [String]) {
        let fixed = CrashReporting.sensitiveWords + CrashReporting.identifierMarks + ["://", " resolved to ", "/users/", "command", "cmdline", "arguments", "argv", "args",
                                                     "+set", "+exec", "+connect", "+demo"]
        self.init(only: fixed + extra.map { $0.lowercased() })
    }
    init(only words: [String]) {
        for word in Set(words) {
            let bytes = Array(word.utf8)
            if let first = bytes.first, bytes.allSatisfy({ $0 < 128 }) { self.words[Int(first)].append(bytes) }
        }
    }
    /// Whether one of the words is in the line; colours inside a word are not looked through.
    func holdsWord(_ line: ArraySlice<UInt8>) -> Bool { found(line.map { $0 >= 65 && $0 <= 90 ? $0 + 32 : $0 }[...]) }
    func needsRules(_ line: ArraySlice<UInt8>) -> Bool {
        var lower: [UInt8] = []
        lower.reserveCapacity(line.count)
        var coloured = false
        for byte in line {
            if byte >= 128 || byte == 91 { return true }  // “[” can open an address
            if byte == 94 { coloured = true }
            lower.append(byte >= 65 && byte <= 90 ? byte + 32 : byte)
        }
        if holds(lower[...]) { return true }
        return coloured && holds(Self.withoutColours(lower)[...])
    }
    private static func withoutColours(_ bytes: [UInt8]) -> [UInt8] {
        var result: [UInt8] = [], index = 0
        while index < bytes.count {
            if bytes[index] == 94, index + 1 < bytes.count, (48...57).contains(bytes[index + 1]) { index += 2 } else { result.append(bytes[index]); index += 1 }
        }
        return result
    }
    private func holds(_ line: ArraySlice<UInt8>) -> Bool { found(line) || Self.mayHoldKey(line) || Self.mayHoldAddress(line) }
    private func found(_ line: ArraySlice<UInt8>) -> Bool {
        for index in line.indices {
            for word in words[Int(line[index])] where index + word.count <= line.endIndex && line[index..<(index + word.count)].elementsEqual(word) { return true }
        }
        return false
    }
    private static func isWord(_ byte: UInt8) -> Bool { (48...57).contains(byte) || (65...90).contains(byte) || (97...122).contains(byte) }
    /// Three numbers with dots between them, as in an address or a version, or two colons in a row or seven in the line.
    private static func mayHoldAddress(_ line: ArraySlice<UInt8>) -> Bool {
        var dots = 0, digits = 0, colons = 0, before: UInt8 = 0
        for byte in line {
            if byte == 58 { colons += 1; if before == 58 || colons == 7 { return true } }
            before = byte
            if (48...57).contains(byte) { digits += 1; if dots == 2 { return true } }
            else if byte == 46, digits > 0 { dots += 1; digits = 0 }
            else { dots = 0; digits = 0 }
        }
        return false
    }
    /// Five groups of four letters and digits, together or with a space or hyphen between them.
    static func mayHoldKey(_ text: ArraySlice<UInt8>) -> Bool {
        let coloured = text.contains(94)
        if coloured, shape(withoutColours(Array(text))[...]) { return true }
        return shape(text)
    }
    private static let marker = Array("codkey".utf8)
    private static func shape(_ text: ArraySlice<UInt8>) -> Bool {
        var before = false  // whether the byte before is part of the same word
        for index in text.indices {
            let byte = text[index], word = isWord(byte)
            if byte | 32 == 99, index + 6 <= text.endIndex, text[index..<(index + 6)].elementsEqual(marker, by: { $0 | 32 == $1 }) { return true }
            if word, !before {
                var at = index, groups = 0
                while groups < 5, at + 4 <= text.endIndex, text[at..<(at + 4)].allSatisfy(isWord) {
                    at += 4; groups += 1
                    if groups < 5, at < text.endIndex, text[at] == 45 || text[at] == 32 { at += 1 }
                }
                if groups == 5, at == text.endIndex || !isWord(text[at]) { return true }
            }
            before = word
        }
        return false
    }
}

// MARK: - Gathering and saving

/// What the launcher knows that the gatherer can't read from a file.
struct ProblemReportInput: Sendable {
    /// The launcher's own folder: logs, hosting, main/players and launcher-settings.json.
    var home: URL
    /// The Mac account's home folder, which becomes ~ in every file.
    var userHome = NSHomeDirectory()
    var dataPath: String
    var archives: [String]
    var details: ReportDetails
    var renderer: String
    var renderScale: Int
    var menusInstalled: Bool
    var keyStored: Bool
    var lastProblem: String? = nil
}

enum ProblemReportFailure: Error, Equatable, Sendable {
    case noSpace(volume: String, bytes: Int), cannotWrite(folder: String), checkFailed
    var message: String {
        switch self {
        case .noSpace(let volume, let bytes): ProblemReportWords.noSpace(volume: volume, bytes: bytes)
        case .cannotWrite(let folder): ProblemReportWords.cannotWrite(folder: folder)
        case .checkFailed: ProblemReportWords.checkFailed
        }
    }
}

/// Runs off the main actor. Files are read and blanked one at a time and only blanked text is kept, so
/// nothing unblanked is ever written anywhere, and the ZIP's exact size is known before it is saved.
enum ProblemReportBuilder {
    /// The most that is read of one log: a session log's own limit. Older console logs had none.
    static let logLimit = GameSessionLog.fileLimit
    static let settingsLimit = 4 * 1024 * 1024

    /// Gathers, blanks, writes and checks the report. Returns the saved file's size. The unfinished file is
    /// beside `target` under another name and is removed on failure or cancellation; a file already at
    /// `target` is replaced only by a report that read back correctly.
    static func save(_ input: ProblemReportInput, to target: URL, now: Date = Date(),
                     freeSpace: (URL) -> Int64? = freeSpace, readBack: (URL) throws -> Data = readBack,
                     progress: (Int) -> Void = { _ in }) throws -> Int {
        let archive = try gather(input, now: now, progress: progress)
        progress(3)
        try write(archive, to: target, freeSpace: freeSpace, readBack: readBack, progress: progress)
        return archive.count
    }

    // MARK: The files that go in

    private struct Log { var path: String; var file: URL }

    static func gather(_ input: ProblemReportInput, now: Date = Date(), progress: (Int) -> Void = { _ in }) throws -> Data {
        let files = FileManager.default, home = input.home
        progress(0)
        // What must be blanked is read first: every loadout's name and every password in a config.
        let servers = hostedServers(home)
        let players = home.appendingPathComponent("main/players")
        let profiles = ((try? files.contentsOfDirectory(at: players, includingPropertiesForKeys: [.isDirectoryKey, .isSymbolicLinkKey])) ?? [])
            .filter { let facts = try? $0.resourceValues(forKeys: [.isDirectoryKey, .isSymbolicLinkKey]); return facts?.isDirectory == true && facts?.isSymbolicLink != true }
            .sorted { $0.lastPathComponent < $1.lastPathComponent }
        let configs = profiles.map { ($0.lastPathComponent, $0.appendingPathComponent("config_mp.cfg")) }.filter { exists($0.1) }
        let serverConfigs = servers.map { ($0, home.appendingPathComponent("hosting/servers/\($0.id)/main/unbound_server.cfg")) }.filter { exists($0.1) }
        var names: Set<String> = [], secrets = Set(servers.flatMap(\.passwords))
        for file in configs.map(\.1) + serverConfigs.map(\.1) + [home.appendingPathComponent("main/config_mp.cfg")] where exists(file) {
            guard let text = configText(file) else { continue }
            secrets.formUnion(ProblemReportBlanker.passwords(inConfig: text))
            if file.lastPathComponent == "config_mp.cfg" { names.formUnion(ProblemReportBlanker.names(inConfig: text)) }
        }
        let settingsFile = home.appendingPathComponent("launcher-settings.json")
        if let data = read(settingsFile, limit: settingsLimit), let object = try? JSONSerialization.jsonObject(with: data) as? [String: Any],
           let advanced = object["advanced"] as? String {
            secrets.formUnion(ProblemReportBlanker.passwords(inConfig: advanced)); names.formUnion(ProblemReportBlanker.names(inConfig: advanced))
        }
        // The logs there are now; a game or server that is running keeps writing its own.
        let gameLogs = GameSessionLog.files(home: home).prefix(GameSessionLog.sessionLimit)
        let serverLogs = servers.map { GameSessionLog.files(folder: home.appendingPathComponent("hosting/servers/\($0.id)/logs"), prefix: "server").prefix(GameSessionLog.sessionLimit) }
        let otherLogs = (CrashReports.all(in: home, since: .distantPast) + [home.appendingPathComponent("main/console_mp.log")]).filter(exists)
        // What the game kept of the minute before an error, a crash or a freeze (src/PC/qcommon/last_minute.c).
        let lastMinutes = GameSessionLog.files(folder: home.appendingPathComponent("logs"), prefix: "last-minute")
        for file in gameLogs + lastMinutes + serverLogs.joined() + otherLogs {
            try Task.checkCancellation()
            if let (text, _) = logText(file) { secrets.formUnion(try ProblemReportBlanker.passwords(inLog: text)) }
        }
        var blanker = ProblemReportBlanker(home: input.userHome, secrets: secrets, names: names)
        var contents = ProblemReportContents(), zip = ProblemReportZip(), used: Set<String> = [ProblemReportWords.aboutName]
        /// A path no other entry has: two servers may share a name.
        func unique(_ path: String) -> String {
            var result = path, number = 2
            let ending = (path as NSString).pathExtension, stem = (path as NSString).deletingPathExtension
            while !used.insert(result.lowercased()).inserted { result = "\(stem) \(number)" + (ending.isEmpty ? "" : "." + ending); number += 1 }
            return result
        }
        func add(_ path: String, _ text: String, date: Date = now) throws {
            try Task.checkCancellation()
            let path = unique(path)
            guard !ProblemReportBlanker.carriesKey(text) else { contents.withheld.append(path); return }
            try zip.add(path, Data(text.utf8), date: date)
            contents.files.append(path)
        }

        var logs = gameLogs.map { Log(path: "logs/game/" + $0.lastPathComponent, file: $0) }
        // One folder name for each server, for its logs and its config.
        var folders: [String: String] = [:]
        for (server, files) in Swift.zip(servers, serverLogs) {
            let base = blanker.component(server.name, fallback: "Server")
            var folder = base, number = 2
            while folders.values.contains(where: { $0.caseInsensitiveCompare(folder) == .orderedSame }) { folder = "\(base) \(number)"; number += 1 }
            folders[server.id] = folder
            logs += files.map { Log(path: "logs/servers/\(folder)/" + $0.lastPathComponent, file: $0) }
        }
        logs += lastMinutes.map { Log(path: "logs/last-minute/" + $0.lastPathComponent, file: $0) }
        logs += otherLogs.map { Log(path: "logs/crash/" + $0.lastPathComponent, file: $0) }
        try Task.checkCancellation()

        progress(1)
        try add("facts.txt", blanker.text(facts(input)))
        if exists(settingsFile) { try addJSON(settingsFile, "settings/launcher-settings.json") }
        for (profile, file) in configs {
            let path = "settings/loadouts/\(blanker.component(profile, fallback: "Loadout"))/config_mp.cfg"
            if let text = configText(file) { try add(path, blanker.config(text), date: modified(file)) } else { contents.unread.append(unique(path)) }
        }
        let list = home.appendingPathComponent("hosting/servers.json")
        if exists(list) { try addJSON(list, "settings/hosting/servers.json") }
        for (server, file) in serverConfigs {
            let path = "settings/hosting/\(folders[server.id] ?? server.id)/unbound_server.cfg"
            if let text = configText(file) { try add(path, blanker.serverConfig(text), date: modified(file)) } else { contents.unread.append(unique(path)) }
        }
        func addJSON(_ file: URL, _ path: String) throws {
            guard let data = read(file, limit: settingsLimit), let text = try? blanker.json(data) else { contents.unread.append(unique(path)); return }
            try add(path, text, date: modified(file))
        }

        progress(2)
        for log in logs {
            try Task.checkCancellation()
            guard let (text, cut) = logText(log.file) else { contents.unread.append(unique(log.path)); continue }
            try add(log.path, try blanker.log(text), date: modified(log.file))
            if cut, contents.files.last == log.path { contents.shortened.append(log.path) }
        }
        contents.blanked = blanker.counts
        let about = ProblemReportWords.about(stamp: ProblemReportWords.stamp(now), release: input.details.lines[0],
                                             system: "macOS " + input.details.macOS, contents: contents)
        try zip.add(ProblemReportWords.aboutName, Data(about.utf8), date: now)
        return try zip.finish()
    }

    /// `facts.txt`: what Copy Version Info copies, then the graphics and the game files as they are now.
    static func facts(_ input: ProblemReportInput) -> String {
        var lines = input.details.lines
        if let problem = input.lastProblem { lines.append(problem) }
        lines += ["Renderer: \(input.renderer) · Render scale: \(input.renderScale)%", "CoD2x menus and icons installed: \(input.menusInstalled ? "yes" : "no")",
                  "CD key stored: \(input.keyStored ? "yes" : "no")", ""]
        let main = URL(fileURLWithPath: input.dataPath).appendingPathComponent("main")
        let sizes = input.archives.map { name -> (String, Int?) in
            // The game follows a linked archive, so its size is the file's own.
            let facts = input.dataPath.isEmpty ? nil : try? main.appendingPathComponent(name).resolvingSymlinksInPath().resourceValues(forKeys: [.isRegularFileKey, .fileSizeKey])
            return (name, facts?.isRegularFile == true ? facts?.fileSize ?? 0 : nil)
        }
        lines.append("Game folder: " + (input.dataPath.isEmpty ? "not chosen" : input.dataPath))
        lines.append("Game archives: \(sizes.filter { $0.1 != nil }.count) of \(sizes.count)")
        lines += sizes.map { "main/\($0.0): " + ($0.1.map { "\($0) bytes" } ?? "missing") }
        return lines.joined(separator: "\n") + "\n"
    }

    private struct Server { var id: String; var name: String; var passwords: [String] }
    private static func hostedServers(_ home: URL) -> [Server] {
        guard let data = read(home.appendingPathComponent("hosting/servers.json"), limit: settingsLimit),
              let list = try? JSONSerialization.jsonObject(with: data) as? [[String: Any]] else { return [] }
        return list.compactMap { server in
            guard let id = server["id"] as? String, !id.isEmpty, id != ".", id != "..", !id.contains("/") else { return nil }
            let saved = ["joinPassword", "adminPassword"].compactMap { server[$0] as? String }
            // The config holds a password without its spaces and quotes, so both forms are looked for.
            return Server(id: id, name: server["name"] as? String ?? "", passwords: saved + saved.map { $0.filter { !" \";".contains($0) } })
        }
    }

    // MARK: Reading

    private static func exists(_ file: URL) -> Bool {
        guard let facts = try? file.resourceValues(forKeys: [.isRegularFileKey, .isSymbolicLinkKey]) else { return false }
        return facts.isRegularFile == true && facts.isSymbolicLink != true
    }
    private static func modified(_ file: URL) -> Date { (try? file.resourceValues(forKeys: [.contentModificationDateKey]))?.contentModificationDate ?? Date() }
    private static func read(_ file: URL, limit: Int) -> Data? {
        guard exists(file), let handle = try? FileHandle(forReadingFrom: file) else { return nil }
        defer { try? handle.close() }
        guard let data = try? handle.read(upToCount: limit + 1) ?? Data(), data.count <= limit else { return nil }
        return data
    }
    /// The engine writes its configs in Windows' Latin letters.
    private static func configText(_ file: URL) -> String? { read(file, limit: settingsLimit).flatMap { String(data: $0, encoding: .isoLatin1) } }
    /// A log's last `logLimit` bytes, from a whole line on, and whether something before them was left out.
    private static func logText(_ file: URL) -> (String, Bool)? {
        guard let handle = try? FileHandle(forReadingFrom: file) else { return nil }
        defer { try? handle.close() }
        guard let size = try? handle.seekToEnd() else { return nil }
        let start = size > UInt64(logLimit) ? size - UInt64(logLimit) : 0
        guard (try? handle.seek(toOffset: start)) != nil, var data = try? handle.read(upToCount: logLimit) ?? Data() else { return nil }
        if start > 0 { data = data.firstIndex(of: 10).map { Data(data[($0 + 1)...]) } ?? Data() }
        return (String(decoding: data, as: UTF8.self), start > 0)
    }

    // MARK: Saving

    static func freeSpace(_ folder: URL) -> Int64? {
        guard let values = try? folder.resourceValues(forKeys: [.volumeAvailableCapacityKey, .volumeAvailableCapacityForImportantUsageKey]) else { return nil }
        // Only the system's own disk has a figure for important files; other disks say 0 there.
        return values.volumeAvailableCapacity.map { max(Int64($0), values.volumeAvailableCapacityForImportantUsage ?? 0) }
    }
    /// The file as the disk has it, not as memory remembers it.
    static func readBack(_ file: URL) throws -> Data {
        let handle = try FileHandle(forReadingFrom: file)
        defer { try? handle.close() }
        _ = fcntl(handle.fileDescriptor, F_NOCACHE, 1)
        return try handle.readToEnd() ?? Data()
    }
    static func failure(code: Int32, target: URL, bytes: Int) -> ProblemReportFailure {
        let folder = target.deletingLastPathComponent()
        guard code == ENOSPC || code == EDQUOT else { return .cannotWrite(folder: FileManager.default.displayName(atPath: folder.path)) }
        let volume = (try? folder.resourceValues(forKeys: [.volumeLocalizedNameKey]))?.volumeLocalizedName ?? FileManager.default.displayName(atPath: folder.path)
        return .noSpace(volume: volume, bytes: bytes)
    }
    static func write(_ archive: Data, to target: URL, freeSpace: (URL) -> Int64? = freeSpace, readBack: (URL) throws -> Data = readBack,
                      progress: (Int) -> Void = { _ in }) throws {
        let folder = target.deletingLastPathComponent()
        if let free = freeSpace(folder), free < Int64(archive.count) { throw failure(code: ENOSPC, target: target, bytes: archive.count) }
        let partial = folder.appendingPathComponent(".problem-report-\(UUID().uuidString).partial")
        let fd = open(partial.path, O_CREAT | O_EXCL | O_WRONLY | O_CLOEXEC, 0o600)
        guard fd >= 0 else { throw failure(code: errno, target: target, bytes: archive.count) }
        var kept = false
        defer { if !kept { unlink(partial.path) } }
        var code: Int32 = 0, offset = 0
        archive.withUnsafeBytes { bytes in
            while offset < bytes.count, code == 0, !Task.isCancelled {
                let count = Darwin.write(fd, bytes.baseAddress! + offset, min(bytes.count - offset, 1 << 20))
                if count > 0 { offset += count } else if count == 0 { code = EIO } else if errno != EINTR { code = errno }
            }
        }
        if code == 0, !Task.isCancelled, fsync(fd) != 0 { code = errno }
        if close(fd) != 0, code == 0 { code = errno }
        try Task.checkCancellation()
        guard code == 0 else { throw failure(code: code, target: target, bytes: archive.count) }
        progress(4)
        guard let saved = try? readBack(partial), saved == archive, ProblemReportZip.reads(saved) else { throw ProblemReportFailure.checkFailed }
        try Task.checkCancellation()
        guard rename(partial.path, target.path) == 0 else { throw failure(code: errno, target: target, bytes: archive.count) }
        kept = true
    }
}

// MARK: - ZIP

/// A plain ZIP: deflated entries with UTF-8 names, their sizes and checksums in each header.
struct ProblemReportZip {
    struct Failure: Error {}
    private var body = Data(), directory = Data(), count = 0
    private static func le(_ value: Int, _ bytes: Int) -> Data { Data((0..<bytes).map { UInt8((value >> ($0 * 8)) & 0xff) }) }
    private static func checksum(_ data: Data) -> Int { data.withUnsafeBytes { Int(crc32(0, $0.bindMemory(to: Bytef.self).baseAddress, uInt($0.count))) } }

    mutating func add(_ name: String, _ data: Data, date: Date) throws {
        let packed = try Self.deflated(data), nameBytes = Data(name.utf8), offset = body.count
        let day = Calendar(identifier: .gregorian).dateComponents([.year, .month, .day, .hour, .minute, .second], from: date)
        let time = (day.hour ?? 0) << 11 | (day.minute ?? 0) << 5 | (day.second ?? 0) / 2
        let stamp = max(0, min(127, (day.year ?? 1980) - 1980)) << 9 | (day.month ?? 1) << 5 | (day.day ?? 1)
        // Version 2.0, UTF-8 names, deflate; the same fields open the local header and the directory's entry.
        let fields = Self.le(20, 2) + Self.le(0x800, 2) + Self.le(8, 2) + Self.le(time, 2) + Self.le(stamp, 2) + Self.le(Self.checksum(data), 4)
            + Self.le(packed.count, 4) + Self.le(data.count, 4) + Self.le(nameBytes.count, 2) + Self.le(0, 2)
        body += Self.le(0x04034b50, 4) + fields + nameBytes + packed
        directory += Self.le(0x02014b50, 4) + Self.le(20, 2) + fields + Self.le(0, 2) + Self.le(0, 2) + Self.le(0, 2) + Self.le(0, 4) + Self.le(offset, 4) + nameBytes
        count += 1
        guard body.count < Int(UInt32.max), count < 0xffff else { throw Failure() }
    }
    func finish() throws -> Data {
        guard body.count + directory.count < Int(UInt32.max) else { throw Failure() }
        return body + directory + Self.le(0x06054b50, 4) + Self.le(0, 2) + Self.le(0, 2) + Self.le(count, 2) + Self.le(count, 2)
            + Self.le(directory.count, 4) + Self.le(body.count, 4) + Self.le(0, 2)
    }
    private static func deflated(_ data: Data) throws -> Data {
        var stream = z_stream()
        guard deflateInit2_(&stream, Z_DEFAULT_COMPRESSION, Z_DEFLATED, -MAX_WBITS, 8, Z_DEFAULT_STRATEGY, zlibVersion(), Int32(MemoryLayout<z_stream>.size)) == Z_OK else { throw Failure() }
        defer { deflateEnd(&stream) }
        var output = Data(count: Int(deflateBound(&stream, uLong(data.count))))
        let done = data.withUnsafeBytes { source in
            output.withUnsafeMutableBytes { target in
                stream.next_in = UnsafeMutablePointer(mutating: source.bindMemory(to: Bytef.self).baseAddress)
                stream.avail_in = uInt(source.count)
                stream.next_out = target.bindMemory(to: Bytef.self).baseAddress
                stream.avail_out = uInt(target.count)
                return deflate(&stream, Z_FINISH)
            }
        }
        guard done == Z_STREAM_END else { throw Failure() }
        output.count = Int(stream.total_out)
        return output
    }

    /// Unpacks every entry through the directory at the end and checks its size and checksum.
    static func reads(_ archive: Data) -> Bool { (try? entries(archive)) != nil }
    static func entries(_ archive: Data) throws -> [(name: String, data: Data)] {
        let data = Data(archive)  // from index 0
        func word(_ offset: Int, _ bytes: Int) throws -> Int {
            guard offset >= 0, offset + bytes <= data.count else { throw Failure() }
            return (0..<bytes).reduce(0) { $0 | Int(data[offset + $1]) << ($1 * 8) }
        }
        let end = data.count - 22
        guard try word(end, 4) == 0x06054b50 else { throw Failure() }
        var offset = try word(end + 16, 4), result: [(String, Data)] = []
        guard offset + (try word(end + 12, 4)) == end else { throw Failure() }
        for _ in 0..<(try word(end + 10, 2)) {
            guard try word(offset, 4) == 0x02014b50 else { throw Failure() }
            let packed = try word(offset + 20, 4), size = try word(offset + 24, 4), nameSize = try word(offset + 28, 2), local = try word(offset + 42, 4)
            guard offset + 46 + nameSize <= end, try word(local, 4) == 0x04034b50 else { throw Failure() }
            let name = data[(offset + 46)..<(offset + 46 + nameSize)]
            let start = local + 30 + (try word(local + 26, 2)) + (try word(local + 28, 2))
            guard start + packed <= end, data[(local + 30)..<(local + 30 + nameSize)] == name else { throw Failure() }
            let expanded = try inflated(Data(data[start..<(start + packed)]), size: size)
            guard checksum(expanded) == (try word(offset + 16, 4)) else { throw Failure() }
            result.append((String(decoding: name, as: UTF8.self), expanded))
            offset += 46 + nameSize
        }
        guard offset == end else { throw Failure() }
        return result
    }
    private static func inflated(_ data: Data, size: Int) throws -> Data {
        var stream = z_stream()
        guard inflateInit2_(&stream, -MAX_WBITS, zlibVersion(), Int32(MemoryLayout<z_stream>.size)) == Z_OK else { throw Failure() }
        defer { inflateEnd(&stream) }
        var output = Data(count: max(1, size))
        let done = data.withUnsafeBytes { source in
            output.withUnsafeMutableBytes { target in
                stream.next_in = UnsafeMutablePointer(mutating: source.bindMemory(to: Bytef.self).baseAddress)
                stream.avail_in = uInt(source.count)
                stream.next_out = target.bindMemory(to: Bytef.self).baseAddress
                stream.avail_out = uInt(target.count)
                return inflate(&stream, Z_FINISH)
            }
        }
        guard done == Z_STREAM_END, stream.total_out == size, stream.total_in == data.count else { throw Failure() }
        output.count = size
        return output
    }
}
