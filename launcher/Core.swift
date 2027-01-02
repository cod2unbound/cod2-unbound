import Foundation
import Carbon
import Darwin
import CryptoKit
import Security
import os

struct LauncherError: LocalizedError, Sendable {
    var message: String
    var errorDescription: String? { message }
}

struct ColorRun: Equatable, Sendable { var text: String; var code: Int }
enum QuakeColors {
    /// The name up to `limit` characters, in runs of one colour.
    static func runs(_ name: String, limit: Int = 1024) -> [ColorRun] {
        let chars = Array(name.prefix(limit))
        var result: [ColorRun] = [], text = "", code = 7, i = 0
        while i < chars.count {
            if chars[i] == "^", i + 1 < chars.count, let digit = chars[i + 1].wholeNumberValue, digit < 10 {
                if !text.isEmpty { result.append(ColorRun(text: text, code: code)); text = "" }
                code = digit; i += 2
            } else { text.append(chars[i]); i += 1 }
        }
        if !text.isEmpty { result.append(ColorRun(text: text, code: code)) }
        return result
    }
    static func plain(_ name: String) -> String { runs(name).map(\.text).joined() }
    static func plainLine(_ line: String) -> String { runs(line, limit: .max).map(\.text).joined() }
}

struct ServerPlayer: Codable, Sendable, Identifiable {
    var id: Int; var score: Int; var ping: Int; var name: String
}
struct GameServer: Codable, Sendable, Identifiable {
    var address: String
    var fields: [String: String]
    var ping: Int
    var players: [ServerPlayer]
    var observedAt: Date? = nil
    var queryConflicts: [String]? = nil
    var id: String { address }
    var hasReply: Bool { ping >= 0 }
    var name: String { fields["sv_hostname"] ?? fields["hostname"] ?? address }
    var map: String { fields["mapname"] ?? "Unknown" }
    var gametype: String { fields["g_gametype"] ?? fields["gametype"] ?? "—" }
    var maxPlayers: Int { Int(fields["sv_maxclients"] ?? fields["sv_maxClients"] ?? "0") ?? 0 }
    var playerCount: Int { Int(fields["clients"] ?? "") ?? players.count }
    var version: String { fields["shortversion"] ?? (fields["protocol"] == "120" ? "1.4.x" : "1.3") }
    var mod: String { fields["fs_game"] ?? "" }
    var allowsDownload: Bool {
        let values = fields.filter { $0.key.lowercased() == "sv_allowdownload" }.values
        return !(queryConflicts?.contains("sv_allowdownload") ?? false) && !values.isEmpty && values.allSatisfy { $0 == "1" }
    }
    var password: Bool { fields["pswrd"] == "1" || fields["g_password"] == "1" }
    /// Whether the server says that it uses PunkBuster, which this game doesn't include.
    var punkbuster: Bool { Self.punkbusterIsOn(fields["pb"]) || Self.punkbusterIsOn(fields["sv_punkbuster"]) }
    /// The original server writes a one-byte setting as a whole number and leaves the other bytes as they
    /// were: 12962304 is off and 12962305 is on. The game's own menu reads the lowest byte too.
    static func punkbusterIsOn(_ value: String?) -> Bool {
        value.flatMap { Int32($0) }.map { $0 & 255 == 1 } ?? false
    }
    var fps: String { fields["sv_maxfps"] ?? fields["com_maxfps"] ?? fields["g_maxfps"] ?? "Server default" }
    mutating func mergeInfo(_ info: GameServer) {
        var conflicts = Set(queryConflicts ?? [])
        for (key, value) in info.fields {
            let name = key.lowercased()
            // CoD2x getinfo uses the legacy discovery protocol even when getstatus
            // identifies a 1.4 server with its actual join protocol.
            if name == "protocol", value == "118", fields["protocol"] == "120", fields["shortversion"]?.hasPrefix("1.4.") == true { continue }
            if fields.contains(where: { $0.key.lowercased() == name && $0.value != value }) { conflicts.insert(name) }
            fields[key] = value
        }
        queryConflicts = conflicts.isEmpty ? nil : conflicts.sorted()
    }
}

enum WireParser {
    static let marker = Data([255, 255, 255, 255])
    static func master(_ packet: Data) -> [String] {
        let header = marker + Data("getserversResponse".utf8)
        guard packet.count <= 65535, packet.starts(with: header) else { return [] }
        let b = Array(packet)
        var i = header.count, result: [String] = []
        while i < b.count && [0, 10, 13].contains(b[i]) { i += 1 }
        while i + 7 <= b.count && b[i] == 92 {
            if Array(b[(i + 1)..<(i + 4)]) == Array("EOT".utf8) { break }
            let port = Int(b[i + 5]) * 256 + Int(b[i + 6])
            if port > 0 && b[i + 1] > 0 && b[i + 1] < 224 {
                result.append("\(b[i + 1]).\(b[i + 2]).\(b[i + 3]).\(b[i + 4]):\(port)")
            }
            i += 7
        }
        return Array(Set(result)).sorted()
    }
    /// Whether a master's packet closes its list: the end marker stands where the last address would.
    static func masterEnds(_ packet: Data) -> Bool {
        let end = Data("\\EOT".utf8)
        return packet.count <= 65535 && packet.starts(with: marker) && (packet.suffix(7).starts(with: end) || packet.suffix(4) == end)
    }
    /// The address in the list's answer to “getIp”, which comes in quotation marks and with a port. One that only a
    /// network of its own knows is no answer.
    static func ownAddress(_ packet: Data) -> String? {
        guard packet.count <= 256, packet.starts(with: marker) else { return nil }
        let words = String(decoding: packet.dropFirst(4), as: UTF8.self).split(whereSeparator: { " \"\n\r\0".contains($0) })
        guard words.count == 2, words[0] == "getIpResponse" else { return nil }
        let address = String(words[1].split(separator: ":", omittingEmptySubsequences: false)[0])
        guard JoinCode.code(for: address + ":28960") != nil, !JoinCode.isPrivate(address) else { return nil }
        return address
    }
    static func status(_ packet: Data, address: String, ping: Int) throws -> GameServer {
        guard packet.count <= 65535, packet.starts(with: marker) else { throw LauncherError(message: "Invalid server response.") }
        let bytes = packet.dropFirst(4)
        let text = String(data: Data(bytes), encoding: .utf8) ?? String(data: Data(bytes), encoding: .isoLatin1) ?? ""
        let lines = text.components(separatedBy: "\n")
        guard lines.count >= 2, ["statusResponse", "infoResponse"].contains(lines[0].trimmingCharacters(in: .whitespacesAndNewlines)) else {
            throw LauncherError(message: "Invalid server response header.")
        }
        let tokens = lines[1].components(separatedBy: "\\")
        guard tokens.first == "", tokens.count % 2 == 1, tokens.count <= 1025 else { throw LauncherError(message: "Invalid server info fields.") }
        var fields: [String: String] = [:]
        for i in stride(from: 1, to: tokens.count - 1, by: 2) {
            guard tokens[i].count <= 128, tokens[i + 1].count <= 2048 else { throw LauncherError(message: "Oversized server field.") }
            if let previous = fields[tokens[i]], previous != tokens[i + 1] { throw LauncherError(message: "Conflicting server info fields.") }
            fields[tokens[i]] = tokens[i + 1]
        }
        var players: [ServerPlayer] = []
        for line in lines.dropFirst(2).prefix(256) {
            guard let quote = line.firstIndex(of: "\""), let end = line.lastIndex(of: "\""), quote < end else { continue }
            let numbers = line[..<quote].split(separator: " ")
            guard numbers.count == 2, let score = Int(numbers[0]), let ping = Int(numbers[1]) else { continue }
            players.append(ServerPlayer(id: players.count, score: score, ping: ping, name: String(line[line.index(after: quote)..<end].prefix(128))))
        }
        let statusObservation = lines[0].trimmingCharacters(in: .whitespacesAndNewlines) == "statusResponse"
        return GameServer(address: address, fields: fields, ping: ping, players: players, observedAt: statusObservation ? Date() : nil)
    }
}

enum UsageJoinSource: String, Codable, Sendable {
    case list = "from the list", favorite = "from a favourite", link = "from a link", typedAddress = "from a typed address"
}

/// Shared with ServerLink.cs. A separate path keeps older clients from
/// silently joining a server directly when an invitation has ended.
struct PrivateInvitation: Sendable, Equatable {
    let address: String
    let engine: GameEngine
    let id: String
    var environment: String { address + "/" + id }
    var url: String { "cod2x://invite/" + engine.rawValue + "/" + environment }

    init?(address: String, engine: GameEngine, id: String) {
        guard let code = JoinCode.code(for: address), JoinCode.read(code) == .server(address),
              id.utf8.count == 32, id.utf8.allSatisfy({ (48...57).contains($0) || (97...102).contains($0) }) else { return nil }
        self.address = address
        self.engine = engine
        self.id = id
    }

    init?(_ text: String) {
        let prefix = "cod2x://invite/"
        guard text.utf8.count <= 100, text.hasPrefix(prefix) else { return nil }
        let pieces = text.dropFirst(prefix.count).split(separator: "/", omittingEmptySubsequences: false)
        guard pieces.count == 3, let engine = GameEngine(rawValue: String(pieces[0])) else { return nil }
        self.init(address: String(pieces[1]), engine: engine, id: String(pieces[2]))
    }
}

struct LaunchLink: Sendable {
    var invitation: PrivateInvitation?
    var address: String
    var password: String
    var url: String
    var usageSource = UsageJoinSource.link
    /// The player chose Try Anyway for a server that needs PunkBuster.
    var anyway = false
    init(_ url: String) throws {
        guard let parsed = LauncherParseLink(url) else { throw LauncherError(message: "This link is invalid. Only connect and password are accepted.") }
        self.url = url; address = parsed["address"] ?? ""; password = parsed["password"] ?? ""
    }
    static func direct(_ address: String, password: String = "") throws -> LaunchLink {
        let command = "connect \(address) password \"\(password)\""
        let allowed = CharacterSet.alphanumerics.union(CharacterSet(charactersIn: "-._~"))
        guard let encoded = command.addingPercentEncoding(withAllowedCharacters: allowed) else { throw LauncherError(message: "Invalid address.") }
        return try LaunchLink("cod2x://" + encoded)
    }
    static func canonicalAddress(_ address: String) throws -> String {
        let parsed = try direct(address.trimmingCharacters(in: .whitespacesAndNewlines)).address.lowercased()
        return parsed.contains(":") ? parsed : parsed + ":28960"
    }
}

/// A server's IPv4 address and port in a form short enough to say aloud, with a check at the end. It holds nothing
/// else and is made and read without asking anybody. 8 characters on the usual port (address and check), 12 on any
/// other (address, port and check), five bits each, written in fours: `SC07-266Z`. The letters I, L, O and U are never
/// in one; I and L are read as 1 and O as 0. The check catches every single wrong character and every two neighbours
/// that changed places. dotnet/CoD2Unbound.Core/JoinCode.cs and src/web/launcher/src/core/join-code.ts read the same.
enum JoinCode {
    enum Reading: Equatable {
        /// Not in the shape of a code: an address, a name, a link or nothing.
        case none
        /// In the shape of a code, but not one that a server can have.
        case wrong
        case server(String)
    }
    private static let digits = Array("0123456789ABCDEFGHJKMNPQRSTVWXYZ".utf8)
    private static let usualPort: UInt64 = 28960

    /// The code for `a.b.c.d:port`, or nil for a name or an address that can't be a server's.
    static func code(for address: String) -> String? {
        let parts = address.split(separator: ":", omittingEmptySubsequences: false)
        guard parts.count == 2, let host = number(parts[0]), canServe(host), let port = decimal(parts[1], most: 65535), port > 0 else { return nil }
        let short = port == usualPort, held = short ? host : host << 16 | port
        let value = short ? held << 8 | check(held, bits: 32, by: 0x07, width: 8) : held << 12 | check(held, bits: 48, by: 0x80F, width: 12)
        let count = short ? 8 : 12
        let letters = (0..<count).map { String(UnicodeScalar(digits[Int(value >> UInt64(5 * (count - 1 - $0)) & 31)])) }
        return stride(from: 0, to: count, by: 4).map { letters[$0..<$0 + 4].joined() }.joined(separator: "-")
    }
    /// What a typed or pasted text says. Capitals, spaces and dashes don't matter.
    static func read(_ text: String) -> Reading {
        var value: UInt64 = 0, count = 0
        for scalar in text.unicodeScalars {
            switch scalar.value {
            case 0x09, 0x0A, 0x0D, 0x20, 0x2D, 0xA0, 0x2010...0x2015, 0x2212: continue
            default: break
            }
            guard count < 12, let digit = digit(scalar.value) else { return .none }
            value = value << 5 | digit
            count += 1
        }
        let host: UInt64, port: UInt64
        switch count {
        case 8:
            host = value >> 8; port = usualPort
            guard value & 0xFF == check(host, bits: 32, by: 0x07, width: 8) else { return .wrong }
        case 12:
            let held = value >> 12
            host = held >> 16; port = held & 0xFFFF
            // The usual port has the short code only, so that a server has one code.
            guard value & 0xFFF == check(held, bits: 48, by: 0x80F, width: 12), port > 0, port != usualPort else { return .wrong }
        default: return .none
        }
        guard canServe(host) else { return .wrong }
        return .server([24, 16, 8, 0].map { String(host >> UInt64($0) & 255) }.joined(separator: ".") + ":\(port)")
    }
    /// Whether an address, with or without a port, is one that only people on the same network reach.
    static func isPrivate(_ address: String) -> Bool {
        guard let host = address.split(separator: ":", omittingEmptySubsequences: false).first.flatMap(number) else { return false }
        return host >> 24 == 10 || host >> 20 == 0xAC1 || host >> 16 == 0xC0A8 || host >> 16 == 0xA9FE || host >> 22 == 0x191
    }
    /// "This network", this computer, multicast and what lies above it are nobody's server.
    private static func canServe(_ host: UInt64) -> Bool { let first = host >> 24; return first != 0 && first != 127 && first < 224 }
    private static func number(_ host: Substring) -> UInt64? {
        let parts = host.split(separator: ".", omittingEmptySubsequences: false).map { decimal($0, most: 255) }
        guard parts.count == 4 else { return nil }
        return parts.reduce(UInt64?(0)) { sum, part in sum.flatMap { sum in part.map { sum << 8 | $0 } } }
    }
    private static func decimal(_ text: Substring, most: UInt64) -> UInt64? {
        guard (1...5).contains(text.utf8.count), text.utf8.allSatisfy({ (0x30...0x39).contains($0) }), let value = UInt64(text), value <= most else { return nil }
        return value
    }
    private static func digit(_ scalar: UInt32) -> UInt64? {
        guard var letter = UInt8(exactly: scalar) else { return nil }
        if (0x61...0x7A).contains(letter) { letter -= 0x20 }
        switch letter {
        case UInt8(ascii: "I"), UInt8(ascii: "L"): return 1
        case UInt8(ascii: "O"): return 0
        default: return digits.firstIndex(of: letter).map(UInt64.init)
        }
    }
    /// The remainder of a division without carries (a CRC), the highest bit first.
    private static func check(_ value: UInt64, bits: Int, by divisor: UInt64, width: UInt64) -> UInt64 {
        (0..<bits).reversed().reduce(0) { rest, bit in
            let carry = (rest >> (width - 1) ^ value >> UInt64(bit)) & 1
            return (rest << 1 & (1 << width - 1)) ^ (carry == 1 ? divisor : 0)
        }
    }
}

/// A server link sent to a game that is already running, as the Apple event the game takes links by. The game answers
/// that event once it has used the link, which can be minutes later when it is waiting on a question at its start.
enum GameLink {
    struct NotTaken: Error {}
    /// Returns when the game has used the link. Throws when it refuses the link, closes first or can't be reached.
    /// The wait has no useful limit of its own: a game that ends answers or drops the event.
    static func deliver(_ url: String, to pid: pid_t) async throws {
        try await withCheckedThrowingContinuation { (done: CheckedContinuation<Void, Error>) in
            // Waiting for the answer holds a thread, so it is one of its own.
            Thread.detachNewThread {
                done.resume(with: Result {
                    let event = NSAppleEventDescriptor(eventClass: AEEventClass(kInternetEventClass), eventID: AEEventID(kAEGetURL),
                        targetDescriptor: NSAppleEventDescriptor(processIdentifier: pid),
                        returnID: AEReturnID(kAutoGenerateReturnID), transactionID: AETransactionID(kAnyTransactionID))
                    event.setParam(NSAppleEventDescriptor(string: url), forKeyword: AEKeyword(keyDirectObject))
                    let reply = try event.sendEvent(options: .waitForReply, timeout: 24 * 60 * 60)
                    if let error = reply.paramDescriptor(forKeyword: AEKeyword(keyErrorNumber)), error.int32Value != 0 { throw NotTaken() }
                })
            }
        }
    }
}

/// The command line each engine takes. `main` (src/unix/linux_common.c) joins the arguments with spaces.
/// Leave room in the 4,096-byte buffer for the dedicated prefix and other startup text.
/// Original reserves the first slot for text before the first plus sign. CoD2x skips that text.
enum EngineCommandLine {
    struct Limits: Equatable { let commands: Int; let bytes: Int }
    static func limits(for engine: GameEngine) -> Limits {
        Limits(commands: engine == .cod2x ? 32 : 31, bytes: 3899)
    }
    /// What is too long for `engine`, in a sentence with the fix; nil when it fits. inEditor: shown under Extra
    /// launch options itself, so the fix doesn't say where they are.
    static func problem(_ arguments: [String], engine: GameEngine, inEditor: Bool = false) -> String? {
        let text = arguments.joined(separator: " "), limits = limits(for: engine)
        let commands = text.filter { $0 == "+" }.count, bytes = text.utf8.count
        if commands > limits.commands {
            let extra = commands - limits.commands
            return "This start needs \(commands) startup commands and \(engine.versionName) takes \(limits.commands). Remove at least "
                + (extra == 1 ? "one line" : "\(extra) lines") + (inEditor ? "." : " from Extra launch options in Settings › Advanced.")
        }
        if bytes > limits.bytes {
            return "This start’s command line is \(bytes.formatted()) characters and \(engine.versionName) takes \(limits.bytes.formatted()). Shorten or remove lines"
                + (inEditor ? "." : " in Extra launch options in Settings › Advanced.")
        }
        return nil
    }
    static func validate(_ arguments: [String], engine: GameEngine) throws -> [String] {
        if let problem = problem(arguments, engine: engine) { throw LauncherError(message: problem) }
        return arguments
    }
}

struct ConfigStudioLaunch: Sendable {
    let profileID: String
    let chain: String?
    var connectionIsolated = false
    static func validateProfileID(_ id: String) throws {
        guard id.range(of: "\\A[A-Za-z0-9][A-Za-z0-9_.-]{0,40}\\z", options: .regularExpression) != nil else {
            throw LauncherError(message: "The loadout identifier is invalid.")
        }
    }
    static func chainBasename(profileID: String) throws -> String {
        try validateProfileID(profileID)
        // A fixed ASCII basename fits MAX_QPATH even for a 41-byte profile ID.
        // Hash every ID so punctuation substitution cannot alias another profile.
        let digest = SHA256.hash(data: Data(profileID.lowercased().utf8)).prefix(20).map { String(format: "%02x", $0) }.joined()
        return "cs_" + digest + ".cfg"
    }
}

struct ConfigConnectionLaunch: Equatable, Sendable {
    let address: String
    let values: [String: String]
    static let allowedSettings: Set<String> = ["com_maxfps", "rate", "snaps", "cl_maxpackets", "m_filter", "cl_mouseaccel", "r_picmip", "r_picmip_manual"]
    func arguments(for link: LaunchLink?) throws -> [String] {
        guard let link, try LaunchLink.canonicalAddress(link.address) == LaunchLink.canonicalAddress(address),
              Set(values.keys.map { $0.lowercased() }).count == values.count else {
            throw LauncherError(message: "Temporary settings belong to a different connection.")
        }
        return try values.sorted { $0.key < $1.key }.flatMap { name, value in
            guard Self.allowedSettings.contains(name.lowercased()),
                  value.range(of: "^[+-]?([0-9]+([.][0-9]*)?|[.][0-9]+)$", options: .regularExpression) != nil,
                  Double(value)?.isFinite == true, GameSettings.safeValue(value) else {
                throw LauncherError(message: "This temporary setting is not an editable, numeric client option.")
            }
            return ["+set", name.lowercased(), "\"\(value)\""]
        }
    }
}

/// What an engine draws with. The app carries each engine twice: the executable ending in
/// `_metal` draws with Metal, the plain name with OpenGL.
enum GameRenderer: String, Codable, Sendable, CaseIterable { case metal, openGL }

/// Which engine a game starts with. CoD2x is compiled into the engine, so the app carries two:
/// `cod2_macos` with CoD2x and `cod2_macos_stock`, the original 1.3 from the same sources.
enum GameEngine: String, Codable, Sendable, CaseIterable {
    case cod2x, original
    var executableName: String { self == .cod2x ? "cod2_macos" : "cod2_macos_stock" }
    func executableName(_ renderer: GameRenderer) -> String { executableName + (renderer == .metal ? "_metal" : "") }
    /// The version a player picks: “CoD2x” or “Original 1.3”.
    var versionName: String { self == .cod2x ? "CoD2x" : "Original 1.3" }
    /// The engines a game app carries, by their executables.
    static func installed(in gameBundle: URL) -> Set<GameEngine> {
        Set(allCases.filter { FileManager.default.isExecutableFile(atPath: $0.executable(in: gameBundle).path) })
    }
    func executable(in gameBundle: URL, renderer: GameRenderer = .openGL) -> URL {
        gameBundle.appendingPathComponent("Contents/MacOS/" + executableName(renderer))
    }
    /// What a game of this engine draws with: the player's choice when the app carries that build, otherwise OpenGL.
    func renderer(_ chosen: GameRenderer, in gameBundle: URL) -> GameRenderer {
        FileManager.default.isExecutableFile(atPath: executable(in: gameBundle, renderer: chosen).path) ? chosen : .openGL
    }
    /// Whether this engine can play on the server: CoD2x joins both kinds, the original only stock 1.3.
    func canJoin(_ server: GameServer) -> Bool { self == .cod2x || !ServerFacts(server).isCoD2x }
}

struct GameLaunchPlan {
    var arguments: [String]
    var link: LaunchLink?
    /// This launch shows the intro films; once the game has started the launcher records them as played.
    let playsIntroFilms: Bool
    /// The environment variable that carries `configureKeep` to the engine.
    static let configureKeepVariable = "COD2_UNBOUND_CONFIGURE_KEEP"
    /// Original 1.3 asks about safe mode after an unclean end. Home itself says when a game ended that
    /// way, so a start from the launcher goes straight into the game.
    static let safeModeQuestionVariable = "COD2_UNBOUND_SAFE_MODE_QUESTION"
    /// What the original 1.3's first recommended settings set: configure_mp.cfg and the CPU and GPU
    /// columns of configure_mp.csv (the same list as the Windows launcher's).
    static let configureGraphicsDvars = ["fx_sort",
        "r_rendererPreference", "r_mode", "sc_enable", "r_zfeather", "r_glow", "r_distortion", "r_lodscale",
        "r_dlightLimit", "cg_marks", "cg_brass", "r_depthPrepassModels", "r_aaSamples",
        "r_aspectRatio", "r_gamma", "r_picmip_manual", "r_swapInterval", "r_textureMode", "r_multiGpu"]
    /// The ones of those the loadout sets, space-separated, or nil. On a profile's first start the
    /// original 1.3 applies its recommended settings after reading the loadout; the engine leaves
    /// these alone then, so what the player set in the launcher is what the first game starts with.
    let configureKeep: String?
    /// loadout: the value the game's profile config gives a dvar; with it, what that config leaves
    /// unset is supplied from GameSettings.loadoutDefaults.
    /// engine: the one that will start; its command line limits apply (EngineCommandLine). Only
    /// `largestStartProblem` passes nil, to count the arguments itself.
    init(settings: GameSettings, dataPath: String, homePath: String, link: LaunchLink? = nil, demo: String? = nil, demoTime: Int? = nil, forwarded: [String] = [], configStudio: ConfigStudioLaunch? = nil, connection: ConfigConnectionLaunch? = nil,
         loadout: ((String) -> String?)? = nil, metal: Bool = false, engine: GameEngine? = .cod2x) throws {
        if let message = GameDataFolder.pathProblem(dataPath) ?? GameDataFolder.pathProblem(homePath) {
            throw LauncherError(message: message)
        }
        guard GameSettings.safeValue(dataPath), GameSettings.safeValue(homePath) else { throw LauncherError(message: "Game paths contain unsupported characters.") }
        // The engine plays its three intro films when com_introPlayed is false and then records them as
        // played. Only a plain launch to the game menu shows them: a server link, a demo or forwarded
        // engine arguments start straight away and leave the films for the next plain launch.
        playsIntroFilms = !settings.introFilmsPlayed && link == nil && demo == nil && forwarded.isEmpty
        let kept = loadout.map { value in Self.configureGraphicsDvars.filter { value($0) != nil } } ?? []
        configureKeep = kept.isEmpty ? nil : kept.joined(separator: " ")
        let introPlayed = playsIntroFilms ? "0" : "1"
        var args = try settings.launchDvars(migrated: configStudio != nil, metal: metal).flatMap {
            ["+set", $0.0, "\"\($0.0.lowercased() == "com_introplayed" ? introPlayed : $0.1)\""]
        }
        if let loadout {
            args += try settings.loadoutDefaults(migrated: configStudio != nil, loadout: loadout).flatMap { ["+seta", $0.0, "\"\($0.1)\""] }
        }
        args += ["+set", "fs_basepath", "\"\(dataPath)\"", "+set", "fs_homepath", "\"\(homePath)\""]
        if let configStudio {
            try ConfigStudioLaunch.validateProfileID(configStudio.profileID)
            if let chain = configStudio.chain {
                guard chain == (try ConfigStudioLaunch.chainBasename(profileID: configStudio.profileID)) else {
                    throw LauncherError(message: "The loadout's advanced chain filename is invalid.")
                }
                let path = URL(fileURLWithPath: homePath).appendingPathComponent("main/" + chain)
                let values = try? path.resourceValues(forKeys: [.isRegularFileKey, .isSymbolicLinkKey])
                if values?.isRegularFile == true && values?.isSymbolicLink != true { args += ["+exec", chain] }
            }
        }
        if let demo {
            guard DemoName.playable(demo) || demo == DemoPlayback.name else { throw LauncherError(message: DemoName.problem) }
            // From its beginning the recording plays exactly as it always did; a time follows its name.
            args += ["+demo", demo] + (demoTime.map { $0 > 0 ? [String($0)] : [] } ?? [])
        }
        if connection != nil && (configStudio == nil || demo != nil) {
            throw LauncherError(message: "Temporary server settings require a saved loadout and a server connection.")
        }
        if connection?.values.isEmpty == false && configStudio?.connectionIsolated != true {
            throw LauncherError(message: "Temporary server settings require an isolated connection write owner.")
        }
        let line = args + forwarded + (try connection?.arguments(for: link) ?? [])
        arguments = try engine.map { try EngineCommandLine.validate(line, engine: $0) } ?? line
        // Links are delivered as Apple events after startup, never serialized into argv (both engines).
        self.link = link
    }
}

/// The names the game can play a recording by: `+demo` takes one word, so only letters, numbers, dots,
/// underscores and hyphens.
enum DemoName {
    static let problem = "Rename this demo using letters, numbers, dots, underscores or hyphens before playback."
    static func playable(_ name: String) -> Bool { name.range(of: "^[A-Za-z0-9_.-]+$", options: .regularExpression) != nil }
    /// A name the game can play, for a copy of a recording saved under any other: every other character
    /// becomes an underscore (“round (1)” becomes “round__1_”).
    static func playableName(_ name: String) -> String {
        let scalars = name.unicodeScalars.map { scalar -> Character in
            scalar.isASCII && (CharacterSet.alphanumerics.contains(scalar) || "_.-".unicodeScalars.contains(scalar)) ? Character(scalar) : "_"
        }
        let result = String(scalars)
        return result.isEmpty || result.hasPrefix(".") ? "demo" + result : result
    }
}

/// A recording whose name the game can't take (“harbor night”) is watched from a copy. The copy has one place of
/// its own under the demos folder, which Library doesn't list: whatever the player's recordings are called, the
/// launcher only ever writes and removes this one file. It stays while a game runs, since the game opens the
/// recording again to go back in it, and goes when the game ends, or at the next start.
enum DemoPlayback {
    static let folder = ".unbound-watching"
    /// What the game is asked to play.
    static let name = folder + "/recording"
    private static func place(_ home: URL) -> URL { home.appendingPathComponent("main/demos/" + folder) }

    /// The name to play `recording` by: its own, or that of the copy made here.
    static func prepare(_ recording: URL, home: URL) throws -> String {
        let own = recording.deletingPathExtension().lastPathComponent
        if DemoName.playable(own) { return own }
        guard clear(home: home) else { throw LauncherError(message: "This recording couldn’t be prepared for the game. Close the game if it is still open, then try again.") }
        let place = place(home), files = FileManager.default
        try files.createDirectory(at: place, withIntermediateDirectories: true)
        do {
            // A link is followed to its file, so the copy is always a file of its own.
            try files.copyItem(at: recording.resolvingSymlinksInPath(), to: place.appendingPathComponent("recording.dm_1"))
        } catch { clear(home: home); throw error }
        return name
    }
    /// Removes the copy, only while no game runs. False when it is still there.
    @discardableResult static func clear(home: URL) -> Bool {
        let place = place(home), copy = place.appendingPathComponent("recording.dm_1")
        var info = stat()
        guard lstat(place.path, &info) == 0 else { return true }
        // A link in the folder's place isn't the launcher's, and nothing is removed through it.
        guard info.st_mode & S_IFMT == S_IFDIR else { return false }
        if lstat(copy.path, &info) == 0 {
            // A recording locked in Finder makes a locked copy.
            lchflags(copy.path, 0)
            guard unlink(copy.path) == 0 else { return false }
        }
        // Anything else in there isn't the launcher's either: then the folder stays.
        rmdir(place.path)
        return true
    }
}

extension GameLaunchPlan {
    /// Settings › Advanced, when options are saved: whether the largest plain start these settings can make fits
    /// `engine`'s command line. That is a loadout's first game (it sets nothing yet, so every default is
    /// supplied) with, once loadouts are in use, its advanced chain; nil when it fits, else what to shorten.
    static func largestStartProblem(settings: GameSettings, dataPath: String, homePath: String, migrated: Bool,
                                    engine: GameEngine, metal: Bool) -> String? {
        let chain = migrated ? ["+exec", "cs_" + String(repeating: "0", count: 40) + ".cfg"] : []
        do {
            let plan = try GameLaunchPlan(settings: settings, dataPath: dataPath, homePath: homePath,
                                          configStudio: migrated ? ConfigStudioLaunch(profileID: "loadout", chain: nil) : nil,
                                          loadout: { _ in nil }, metal: metal, engine: nil)
            return EngineCommandLine.problem(plan.arguments + chain, engine: engine, inEditor: true)
        } catch { return error.localizedDescription }
    }
}

enum PrivateFile {
    /// The launcher's folder once an uninstall takes it away: nothing may make it again.
    private static let sealed = OSAllocatedUnfairLock<String?>(initialState: nil)
    static func seal(below folder: URL) { sealed.withLock { $0 = folder.standardizedFileURL.path + "/" } }
    static func unseal() { sealed.withLock { $0 = nil } }
    static func write(_ data: Data, to target: URL) throws {
        if let folder = sealed.withLock({ $0 }), target.standardizedFileURL.path.hasPrefix(folder) {
            throw LauncherError(message: "CoD2 Unbound is being uninstalled.")
        }
        try FileManager.default.createDirectory(at: target.deletingLastPathComponent(), withIntermediateDirectories: true, attributes: [.posixPermissions: 0o700])
        let temporary = target.appendingPathExtension(UUID().uuidString)
        let fd = open(temporary.path, O_CREAT | O_EXCL | O_WRONLY, 0o600)
        guard fd >= 0 else { throw LauncherError(message: "Cannot create private settings file.") }
        var succeeded = false
        defer { if !succeeded { unlink(temporary.path) } }
        let written = data.withUnsafeBytes { raw -> Bool in
            var count = 0
            while count < raw.count {
                let n = Darwin.write(fd, raw.baseAddress!.advanced(by: count), raw.count - count)
                if n < 0 && errno == EINTR { continue }
                if n <= 0 { return false }; count += n
            }
            return true
        }
        let synced = fsync(fd) == 0
        let closed = close(fd) == 0
        guard written && synced && closed && rename(temporary.path, target.path) == 0 else { throw LauncherError(message: "Cannot save private settings file.") }
        succeeded = true
    }
}
enum KeyStore {
    static func normalize(_ key: String) -> String { key.replacingOccurrences(of: "-", with: "").replacingOccurrences(of: " ", with: "").uppercased() }
    static func valid(_ key: String) -> Bool { LauncherKeyValid(normalize(key)) }
    static func hasValidKey(at path: URL) -> Bool {
        guard let text = try? String(contentsOf: path, encoding: .utf8) else { return false }
        let found = text.components(separatedBy: "\n").contains { $0.hasPrefix("codkey=") && valid(String($0.dropFirst(7))) }
        if found { chmod(path.path, 0o600) }
        return found
    }
    static func save(_ key: String, at path: URL) throws {
        guard valid(key) else { throw LauncherError(message: "Enter all 20 characters from your licensed copy. The checksum does not match.") }
        let previous = (try? String(contentsOf: path, encoding: .utf8)) ?? ""
        var lines = previous.components(separatedBy: "\n").filter { !$0.isEmpty && !$0.hasPrefix("codkey=") }
        lines.append("codkey=" + normalize(key))
        try PrivateFile.write(Data((lines.joined(separator: "\n") + "\n").utf8), to: path)
    }
}

extension GameEngine {
    enum JoinCheck: Equatable { case go, needsCoD2x, lookUp }
    /// Before a game starts on a server. Original 1.3 joins only stock 1.3 servers; a server not seen
    /// yet is looked up once, and if it doesn't answer the game tries (and reports a version mismatch itself).
    func check(server: GameServer?, lookedUp: Bool) -> JoinCheck {
        guard self == .original else { return .go }
        if let server { return canJoin(server) ? .go : .needsCoD2x }
        return lookedUp ? .go : .lookUp
    }
}

/// A join that waits for the player's answer, with everything it needs to go on.
struct JoinRequest: Identifiable, Sendable {
    var address: String
    var password: String?
    var loadout: String?
    var source = UsageJoinSource.list
    var anyway = false
    var invitation: PrivateInvitation?
    var id: String { address }
}

/// A CoD2x server joined while Original 1.3 is chosen; the launcher asks whether to turn CoD2x on and join.
struct EngineRequest: Identifiable, Sendable {
    let link: LaunchLink
    /// The join that still has to ask for the server's password.
    var join: JoinRequest?
    var id: String { link.address }
}

/// The reports either engine writes into the app home (its fs_homepath) when it crashes
/// (`cod2_crash_<pid>.txt`) or its main thread stalls (`cod2_freeze_<pid>.txt`).
/// Folder paths as the launcher shows them: “~/Games/CoD2”.
enum PathDisplay {
    /// The account's home folder as the system records it. The launcher's own idea of home can point
    /// somewhere else (a test run, a redirected home), and a folder in the real one is still “~/…”.
    static let accountHome: String? = {
        guard let record = getpwuid(getuid()), let folder = record.pointee.pw_dir else { return nil }
        return String(cString: folder)
    }()
    static func short(_ path: String, homes: [String?] = [NSHomeDirectory(), accountHome]) -> String {
        for home in homes.compactMap({ $0 }) where home.count > 1 {
            if path == home { return "~" }
            if path.hasPrefix(home.hasSuffix("/") ? home : home + "/") { return "~/" + path.dropFirst(home.count).drop { $0 == "/" } }
        }
        return path
    }
}

/// The game data folder the launcher starts with: the one found (the remembered folder when it is still
/// there, else a usual place). A player who finished setup keeps the remembered one even when it isn't there
/// now, because its drive isn't connected or it moved: Home then says so and offers Choose Folder…, rather
/// than first-run setup starting over and offering to download the game again.
enum GameDataFolder {
    // FS_BuildOSPath_Internal allows 1,023 bytes. Reserve two slashes, the longest
    // built-in search directory (devraw_shared/taiwanese, 23 bytes), and 70 bytes
    // for the original game's longest archive member path. Startup's generated
    // localization and config names fit in 64-byte buffers, including their NUL.
    static let maximumPathBytes = 1023 - 2 - 23 - 70
    static let pathTooLongMessage = "This folder’s path is too long for the game. Move or copy the Call of Duty 2 folder to a shorter path, such as your home folder."

    static func pathProblem(_ path: String) -> String? {
        path.utf8.count > maximumPathBytes ? pathTooLongMessage : nil
    }

    static func rememberedCopy(_ path: String?, setupComplete: Bool) -> String? {
        guard setupComplete, let path, !path.isEmpty else { return nil }
        return LauncherSteamDataArchives(path)
    }

    static func atStart(found: String?, remembered: String?, setupComplete: Bool) -> String {
        if let found { return found }
        guard setupComplete, let remembered = remembered?.trimmingCharacters(in: .whitespacesAndNewlines) else { return "" }
        return remembered
    }
}

/// How a game ended, as the launcher tells it. `code` is the exit status of a game this launcher started;
/// nil for one it reconnected to (after Quit Launcher Only or a force-quit), whose status it can't see.
enum GameExit {
    /// unexpected: Home says the game closed unexpectedly; report: the file Show Game Log opens.
    /// others: a game the launcher only found running was open beside its own. That one has no exit status, so a
    /// normal end of the launcher's game says nothing about it: its report does.
    static func outcome(code: Int32?, others: Bool = false, sessionLog: () -> URL?, crashReport: () -> URL?) -> (unexpected: Bool, report: URL?) {
        // 1 is Exit in CoD2x's machine identity dialog, a normal close.
        let normal = code == 0 || code == 1
        if normal && !others { return (false, nil) }
        if code != nil && !normal { return (true, sessionLog() ?? crashReport()) }
        // Unknown status: only a crash or freeze report written during this game says something went wrong.
        // The newest session log exists after every game, so it says nothing either way.
        guard let report = crashReport() else { return (false, nil) }
        return (true, report)
    }
    /// A game that ended normally within seconds of a join from the launcher: the player gets a way to join again.
    /// Not after a crash, which has its own notice, and not when the player quit it in the launcher.
    static func leftEarly(joined: Date?, ended: Date, unexpected: Bool, quitHere: Bool) -> Bool {
        guard let joined, !unexpected, !quitHere else { return false }
        return (0...15).contains(ended.timeIntervalSince(joined))
    }
    static func leftEarlyNotice(server: String) -> String { "The game closed a few seconds after it joined “\(server)”." }
}

enum CrashReports {
    /// The newest report written since `since`.
    static func latest(in home: URL, since: Date) -> URL? {
        func modified(_ url: URL) -> Date { (try? url.resourceValues(forKeys: [.contentModificationDateKey]).contentModificationDate) ?? .distantPast }
        return ((try? FileManager.default.contentsOfDirectory(at: home, includingPropertiesForKeys: [.contentModificationDateKey])) ?? [])
            .filter { url in
                // The original engine writes cod2_crash_<pid>.txt; CoD2x builds use CoD2x's names, cod2x_crash.<time>.<pid>.log.
                let name = url.lastPathComponent
                let original = ["cod2_crash_", "cod2_freeze_"].contains(where: name.hasPrefix) && url.pathExtension == "txt"
                let cod2x = ["cod2x_crash.", "cod2x_freeze."].contains(where: name.hasPrefix) && url.pathExtension == "log"
                return (original || cod2x) && modified(url) >= since
            }
            .max { modified($0) < modified($1) }
    }
    /// Every report written since `since`, oldest first.
    static func all(in home: URL, since: Date) -> [URL] {
        func modified(_ url: URL) -> Date { (try? url.resourceValues(forKeys: [.contentModificationDateKey]).contentModificationDate) ?? .distantPast }
        let all = ((try? FileManager.default.contentsOfDirectory(at: home, includingPropertiesForKeys: [.contentModificationDateKey])) ?? [])
            .filter { url in
                let name = url.lastPathComponent
                return ((["cod2_crash_", "cod2_freeze_"].contains(where: name.hasPrefix) && url.pathExtension == "txt")
                    || (["cod2x_crash.", "cod2x_freeze."].contains(where: name.hasPrefix) && url.pathExtension == "log")) && modified(url) >= since
            }
        return all.sorted { (modified($0), $0.lastPathComponent) < (modified($1), $1.lastPathComponent) }
    }
}

/// After the launcher's own update: what the version before kept for the first opening of the new one. Written
/// beside launcher-settings.json once the new app is in place, read and removed at the next opening, so Home says
/// once that the update went in (never after a first install) and Settings › Updates says it for that opening.
/// Nothing in it leaves this Mac.
struct UpdateInstalledRecord: Codable, Equatable, Sendable {
    static let fileName = "launcher-update.json"
    /// The version that installed the update, and the one it installed.
    var from: String
    var to: String
    /// The hosted servers the update stopped (their ids, in the Hosting list's order). They stay stopped.
    var stoppedServers: [String] = []

    init(from: String, to: String, stoppedServers: [String] = []) {
        self.from = from; self.to = to; self.stoppedServers = stoppedServers
    }
    init(from decoder: Decoder) throws {
        let c = try decoder.container(keyedBy: CodingKeys.self)
        from = try c.decode(String.self, forKey: .from)
        to = try c.decode(String.self, forKey: .to)
        stoppedServers = (try? c.decodeIfPresent([String].self, forKey: .stoppedServers)) ?? []
    }
    /// Whether the record belongs to this opening: it names this version (the release number or the build's own).
    func applies(to version: String, release: String) -> Bool {
        !from.isEmpty && !to.isEmpty && (to == version || to == release) && from != to
    }
    /// The record's bytes, keys sorted so the same record always reads the same.
    func encoded() throws -> Data {
        let encoder = JSONEncoder(); encoder.outputFormatting = [.sortedKeys]
        return try encoder.encode(self)
    }
    func save(home: URL) throws {
        try PrivateFile.write(encoded(), to: home.appendingPathComponent(Self.fileName))
    }
    /// Reads the record the version before left and removes it, so it is used by one opening only. Nil when
    /// there is none, it can't be read, or it was left for another version.
    static func take(home: URL, version: String, release: String) -> UpdateInstalledRecord? {
        let url = home.appendingPathComponent(fileName)
        guard let data = try? Data(contentsOf: url) else { return nil }
        try? FileManager.default.removeItem(at: url)
        guard data.count <= 64 * 1024, let record = try? JSONDecoder().decode(Self.self, from: data),
              record.applies(to: version, release: release) else { return nil }
        return record
    }
}

/// The update words Home and Settings › Updates share, after an update went in and after one that couldn't be
/// installed because a hosted server didn't stop. The Windows core says the same (UpdateInstalledNotice and
/// UpdateStopFailure in dotnet/CoD2Unbound.Core); tests/launcher/core_parity.sh holds the two to the same strings.
enum UpdateWords {
    /// Home's line and the Settings card's title after the launcher's own update.
    static func updated(_ version: String) -> String { "Updated to CoD2 Unbound \(version)" }
    /// The servers the update stopped, which stay stopped; nil when it stopped none (or all run again).
    static func stillStopped(_ names: [String]) -> String? {
        switch names.count {
        case 0: nil
        case 1: names[0].isEmpty ? "Your server is still stopped." : "“\(names[0])” is still stopped."
        default: "Your \(names.count) servers are still stopped."
        }
    }
    /// Home's whole line: the title, and the stopped servers when there are any.
    static func updatedLine(_ version: String, stopped names: [String]) -> String {
        guard let stopped = stillStopped(names) else { return updated(version) }
        return updated(version) + ". " + stopped
    }
    static func startServers(_ count: Int) -> String { count == 1 ? "Start Server" : "Start Servers" }
    /// The Settings card's second line begins with the version before; the last-checked line follows it.
    static func before(_ version: String) -> String { "You had \(version) before." }
    static func updatedDetail(before version: String, checked: String) -> String { before(version) + " " + checked }
    /// The card's pair, and Home's whole line, when an install failed.
    static let installFailed = "Couldn’t install the update"
    static func unchanged(_ version: String) -> String { "You still have \(version), unchanged." }
    /// The reason when servers the player agreed to stop were still running when the wait ran out.
    static func didNotStop(_ names: [String]) -> String {
        let after = "so nothing was installed. Try again, or stop"
        if names.count == 1 {
            return names[0].isEmpty ? "Your server didn’t stop in time, \(after) it in Servers › Hosting first."
                : "“\(names[0])” didn’t stop in time, \(after) it in Servers › Hosting first."
        }
        return "Your \(names.count) servers didn’t stop in time, \(after) them in Servers › Hosting first."
    }
    /// Install asked for the list again, and the version is gone from it.
    static func withdrawn(_ version: String) -> String {
        "Version \(version) is no longer offered, so nothing was installed. Your current version keeps working."
    }
    static let whatsNew = "What’s New"
    static let dismiss = "Dismiss"
    static let details = "Details"
    static let checkNow = "Check Now"
    static let tryAgain = "Try Again"
}

/// Install Update: the release the update check offered, installed only when the player clicks. The
/// archive and SHA256SUMS come from this project's releases; the archive must match both its listed
/// size and its line in SHA256SUMS. It is unpacked beside the app (same volume), and the app inside must
/// be this app (bundle identifier), the offered version, pass `codesign --verify --deep --strict`, and,
/// when this app is signed with a Team ID, carry the same one. Then it takes the app's place in one
/// swap, the old app goes to the Trash, and the launcher starts again.
enum AppUpdate {
    static let releases = URL(string: "https://github.com/cod2unbound/cod2-unbound/releases")!
    static let downloads = "https://github.com/cod2unbound/cod2-unbound/releases/download/"
    static let mirrorDownloads = "https://cod2unbound.com/releases/"
    /// Where a release's files may come from. GitHub reports the repository's current owner and name in every
    /// download address, so the list also holds the two addresses this project had before it took its
    /// place in the organisation.
    static let downloadRoots = [downloads, "https://github.com/cod2unbound/cod2-silicon/releases/download/",
                                "https://github.com/STiXzoOR/cod2-silicon/releases/download/", mirrorDownloads]
    static let archiveLimit = 1 << 30
    static let sumsLimit = 64 * 1024

    struct Offer: Equatable, Sendable {
        let version: String
        let archive: URL
        let archiveSize: Int
        let sums: URL
        var listedByGitHub = true
        var archiveName: String { AppUpdate.archiveName(version) }
    }
    static func archiveName(_ version: String) -> String { "CoD2-Unbound-\(version)-macos-arm64.zip" }
    /// The release's archive for this Mac and its SHA256SUMS, each listed once and served from this project's releases.
    static func offer(version: String, assets: [ReleaseAsset], listedByGitHub: Bool = true) -> Offer? {
        guard version.range(of: "\\A[0-9]+\\.[0-9]+\\.[0-9]+\\z", options: .regularExpression) != nil else { return nil }
        func asset(_ name: String) -> ReleaseAsset? {
            let found = assets.filter { $0.name == name }
            // A root is only a prefix: an address that climbs back out of it ("..", plain or percent-encoded) is refused.
            guard found.count == 1, let one = found.first, one.url.user == nil, one.url.password == nil,
                  one.url.query == nil, one.url.fragment == nil, !one.url.path.contains(".."),
                  downloadRoots.contains(where: one.url.absoluteString.hasPrefix) else { return nil }
            return one
        }
        guard let archive = asset(archiveName(version)), (1...archiveLimit).contains(archive.size), let sums = asset("SHA256SUMS") else { return nil }
        return Offer(version: version, archive: archive.url, archiveSize: archive.size, sums: sums.url, listedByGitHub: listedByGitHub)
    }

    typealias FeedFetch = @Sendable (URLRequest) async throws -> (Data, URLResponse)
    typealias AssetFetch = @Sendable (URLSession, URLRequest) async throws -> (URL, URLResponse)
    static func fetchFeed(_ request: URLRequest) async throws -> (Data, URLResponse) {
        try await URLSession.shared.data(for: request, delegate: Redirects(download: false))
    }

    private final class Redirects: NSObject, URLSessionTaskDelegate {
        let download: Bool
        init(download: Bool) { self.download = download }

        func urlSession(_ session: URLSession, task: URLSessionTask, willPerformHTTPRedirection response: HTTPURLResponse,
                        newRequest request: URLRequest) async -> URLRequest? {
            // GitHub and the website both redirect assets to separate file storage hosts. The
            // roots apply to the listed URLs. Size, SHA-256, bundle ID, version, code signature
            // and Team ID checks protect installation after the HTTPS transfer.
            download && request.url?.scheme == "https" ? request : nil
        }
    }

    enum Failure: LocalizedError, Equatable {
        case gameRunning, serversRunning, notWritable, readOnly, download, mismatch, notThisApp, signature, developer, install
        /// Servers the player agreed to stop were still running when the wait ran out (their names).
        case serversDidNotStop([String])
        /// The release list no longer has the version the player chose to install.
        case withdrawn(String)
        var errorDescription: String? {
            switch self {
            case .gameRunning: "Quit the game before installing the update."
            case .serversRunning: "Stop your servers in Servers › Hosting before installing the update. Restarting would disconnect everyone on them."
            case .serversDidNotStop(let names): UpdateWords.didNotStop(names)
            case .withdrawn(let version): UpdateWords.withdrawn(version)
            case .notWritable: "CoD2 Unbound can’t replace itself in this folder, so the Releases page opened instead."
            case .readOnly: "CoD2 Unbound can’t replace itself where it’s running from, so the Releases page opened instead. Move the app to your Applications folder to update it here next time."
            case .download: "Couldn’t download the update. Check your connection and try again."
            case .mismatch: "The download didn’t match the release, so it wasn’t installed."
            case .notThisApp: "The download isn’t this app’s update, so it wasn’t installed."
            case .signature: "The update’s signature isn’t valid, so it wasn’t installed."
            case .developer: "The update isn’t signed by this app’s developer, so it wasn’t installed."
            case .install: "Couldn’t install the update. This version is unchanged."
            }
        }
        /// Where the app can't replace itself, the Releases page is the way to update, as before.
        var opensReleases: Bool { self == .notWritable || self == .readOnly }
    }
    static func message(_ error: Error) -> String { ((error as? Failure) ?? .install).errorDescription ?? "" }
    enum Message {
        static func downloading(_ version: String) -> String { "Downloading version \(version)…" }
        static let checking = "Checking the update…"
        static func installing(_ version: String) -> String { "Installing version \(version)…" }
        static let restarting = "Restarting CoD2 Unbound…"
    }

    /// Why the app at `app` can't replace itself now, if it can't: a game or a hosted server is running
    /// (the restart would stop it), it runs from a read-only volume or where macOS moved it (App
    /// Translocation), or its folder isn't writable.
    static func refusal(app: URL, gameRunning: Bool, serversRunning: Bool = false) -> Failure? {
        if gameRunning { return .gameRunning }
        if serversRunning { return .serversRunning }
        if app.resolvingSymlinksInPath().path.contains("/AppTranslocation/") { return .readOnly }
        if (try? app.resourceValues(forKeys: [.volumeIsReadOnlyKey]).volumeIsReadOnly) == true { return .readOnly }
        if access(app.deletingLastPathComponent().path, W_OK) != 0 || access(app.path, W_OK) != 0 { return .notWritable }
        return nil
    }

    /// The archive's line in SHA256SUMS as `shasum -a 256` writes it (`<hex>  <name>`, or ` *<name>`): exactly one.
    static func checksum(_ sums: Data, name: String) throws -> String {
        guard sums.count <= sumsLimit, let text = String(data: sums, encoding: .utf8) else { throw Failure.mismatch }
        var found: [String] = []
        for raw in text.components(separatedBy: "\n") {
            let line = Array(raw.hasSuffix("\r") ? String(raw.dropLast()) : raw)
            guard line.count > 66, line[64] == " ", line[65] == " " || line[65] == "*" else { continue }
            let hex = String(line[0..<64])
            guard hex.unicodeScalars.allSatisfy({ CharacterSet(charactersIn: "0123456789abcdefABCDEF").contains($0) }) else { continue }
            if String(line[66...]) == name { found.append(hex.lowercased()) }
        }
        guard found.count == 1 else { throw Failure.mismatch }
        return found[0]
    }
    /// The archive matches the listed size and its SHA-256 in SHA256SUMS.
    static func verify(_ file: URL, size: Int, sha256: String) throws {
        guard let values = try? file.resourceValues(forKeys: [.fileSizeKey, .isRegularFileKey]), values.isRegularFile == true, values.fileSize == size,
              let handle = try? FileHandle(forReadingFrom: file) else { throw Failure.mismatch }
        defer { try? handle.close() }
        var hasher = SHA256()
        while let chunk = try? handle.read(upToCount: 1 << 20), !chunk.isEmpty { hasher.update(data: chunk) }
        guard hasher.finalize().map({ String(format: "%02x", $0) }).joined() == sha256.lowercased() else { throw Failure.mismatch }
    }

    /// Downloads SHA256SUMS and the archive into a new folder on the same volume as `app`, in a private
    /// session with a generic User-Agent. Returns the folder (the caller removes it), the archive and its expected SHA-256.
    static func download(_ offer: Offer, beside app: URL,
                         fetch: AssetFetch = { try await $0.download(for: $1) }
    ) async throws -> (folder: URL, archive: URL, sha256: String) {
        let folder: URL
        do { folder = try FileManager.default.url(for: .itemReplacementDirectory, in: .userDomainMask, appropriateFor: app, create: true) }
        catch { throw Failure.install }
        let session = URLSession(configuration: .ephemeral, delegate: Redirects(download: true), delegateQueue: nil)
        defer { session.finishTasksAndInvalidate() }
        func fetchFile(_ url: URL) async throws -> URL {
            var request = URLRequest(url: url)
            request.timeoutInterval = 60
            request.setValue("CoD2-Unbound-Launcher", forHTTPHeaderField: "User-Agent")
            let result: (URL, URLResponse)
            do { result = try await fetch(session, request) } catch { throw Failure.download }
            guard (result.1 as? HTTPURLResponse)?.statusCode == 200 else {
                try? FileManager.default.removeItem(at: result.0)
                throw Failure.download
            }
            return result.0
        }
        func get(_ url: URL, named name: String, limit: Int) async throws -> URL {
            let file: URL
            do { file = try await fetchFile(url) }
            catch {
                try Task.checkCancellation()
                guard offer.listedByGitHub, url.host == "github.com" else { throw error }
                let mirror = URL(string: "\(mirrorDownloads)v\(offer.version)/\(name)")!
                file = try await fetchFile(mirror)
            }
            let target = folder.appendingPathComponent(UUID().uuidString)
            try FileManager.default.moveItem(at: file, to: target)
            guard let size = try? target.resourceValues(forKeys: [.fileSizeKey]).fileSize, size <= limit else { throw Failure.mismatch }
            return target
        }
        do {
            let sums = try await get(offer.sums, named: "SHA256SUMS", limit: sumsLimit)
            let expected = try checksum(try Data(contentsOf: sums), name: offer.archiveName)
            let archive = folder.appendingPathComponent(offer.archiveName)
            try FileManager.default.moveItem(at: try await get(offer.archive, named: offer.archiveName, limit: offer.archiveSize), to: archive)
            return (folder, archive, expected)
        } catch {
            try? FileManager.default.removeItem(at: folder)
            throw error as? Failure ?? Failure.download
        }
    }
    /// Unpacks the archive with ditto, which keeps the signature, into `folder`; it must hold one app.
    static func unpack(_ archive: URL, in folder: URL) throws -> URL {
        let target = folder.appendingPathComponent("unpacked")
        guard run("/usr/bin/ditto", ["-x", "-k", archive.path, target.path]) == 0 else { throw Failure.mismatch }
        let items = ((try? FileManager.default.contentsOfDirectory(at: target, includingPropertiesForKeys: nil)) ?? []).filter { $0.lastPathComponent != "__MACOSX" }
        guard items.count == 1, let app = items.first, app.pathExtension == "app",
              let values = try? app.resourceValues(forKeys: [.isDirectoryKey, .isSymbolicLinkKey]), values.isDirectory == true, values.isSymbolicLink != true
        else { throw Failure.notThisApp }
        return app
    }
    /// The unpacked app is this app's update: same bundle identifier, the offered version, a valid signature,
    /// and this app's Team ID when it has one.
    static func check(_ candidate: URL, bundleID: String, version: String, team: String?) throws {
        guard let data = try? Data(contentsOf: candidate.appendingPathComponent("Contents/Info.plist")),
              let info = try? PropertyListSerialization.propertyList(from: data, format: nil) as? [String: Any],
              !bundleID.isEmpty, info["CFBundleIdentifier"] as? String == bundleID, info["CFBundleShortVersionString"] as? String == version
        else { throw Failure.notThisApp }
        guard run("/usr/bin/codesign", ["--verify", "--deep", "--strict", candidate.path]) == 0 else { throw Failure.signature }
        if let team, teamIdentifier(of: candidate) != team { throw Failure.developer }
    }
    /// The Team ID an app is signed with; nil when ad hoc or unsigned.
    static func teamIdentifier(of app: URL) -> String? {
        var code: SecStaticCode?
        guard SecStaticCodeCreateWithPath(app as CFURL, [], &code) == errSecSuccess, let code else { return nil }
        var information: CFDictionary?
        guard SecCodeCopySigningInformation(code, SecCSFlags(rawValue: kSecCSSigningInformation), &information) == errSecSuccess,
              let values = information as? [String: Any] else { return nil }
        return values[kSecCodeInfoTeamIdentifier as String] as? String
    }
    /// Puts `candidate` where `app` is in one atomic swap (two renames where the volume can't swap). The old
    /// app stays whole until the new one is in place, then goes to the Trash (`discard`). On failure the old
    /// app is where it was.
    static func swap(_ app: URL, with candidate: URL,
                     discard: (URL) throws -> Void = { try FileManager.default.trashItem(at: $0, resultingItemURL: nil) }) throws {
        guard FileManager.default.fileExists(atPath: app.path), FileManager.default.fileExists(atPath: candidate.path) else { throw Failure.install }
        if renamex_np(candidate.path, app.path, UInt32(RENAME_SWAP)) == 0 {
            try? discard(candidate)  // where the old app now is
            return
        }
        let aside = candidate.deletingLastPathComponent().appendingPathComponent("previous-" + app.lastPathComponent)
        guard rename(app.path, aside.path) == 0 else { throw Failure.install }
        guard rename(candidate.path, app.path) == 0 else { _ = rename(aside.path, app.path); throw Failure.install }
        try? discard(aside)
    }
    @discardableResult static func run(_ tool: String, _ arguments: [String]) -> Int32 {
        let process = Process()
        process.executableURL = URL(fileURLWithPath: tool); process.arguments = arguments
        process.standardOutput = FileHandle.nullDevice; process.standardError = FileHandle.nullDevice
        do { try process.run() } catch { return -1 }
        process.waitUntilExit()
        return process.terminationStatus
    }
}

/// A Sentry project's address (its DSN), a value the release build writes into the launcher's
/// Info.plist as `CoD2SentryDSN`. HTTPS only, except a stand-in on this Mac for tests.
struct SentryDSN: Equatable, Sendable {
    let text: String
    let publicKey: String
    let secretKey: String?
    let envelopeURL: URL
    init?(_ text: String) {
        let trimmed = text.trimmingCharacters(in: .whitespacesAndNewlines)
        guard let parts = URLComponents(string: trimmed), let scheme = parts.scheme?.lowercased(), let host = parts.host?.lowercased(), !host.isEmpty,
              let key = parts.user, key.range(of: "\\A[A-Za-z0-9]{1,64}\\z", options: .regularExpression) != nil,
              parts.query == nil, parts.fragment == nil else { return nil }
        let loopback = ["127.0.0.1", "localhost", "::1"].contains(host)
        guard scheme == "https" || (scheme == "http" && loopback) else { return nil }
        var path = parts.path.split(separator: "/").map(String.init)
        guard let project = path.popLast(), project.range(of: "\\A[0-9]{1,20}\\z", options: .regularExpression) != nil else { return nil }
        var endpoint = URLComponents()
        endpoint.scheme = scheme; endpoint.host = parts.host; endpoint.port = parts.port
        endpoint.path = "/" + (path + ["api", project, "envelope"]).joined(separator: "/") + "/"
        guard let url = endpoint.url else { return nil }
        self.text = trimmed; publicKey = key; envelopeURL = url
        secretKey = parts.password.flatMap { $0.isEmpty ? nil : $0 }
    }
    /// The X-Sentry-Auth header (Sentry's transport authentication, protocol version 7).
    func authorization(client: String) -> String {
        "Sentry sentry_version=7, sentry_client=\(client), sentry_key=\(publicKey)" + (secretKey.map { ", sentry_secret=" + $0 } ?? "")
    }
}

/// Crash reports leave the Mac only when the player turns sending on in Settings › Privacy.
/// A fault inside CoD2x's own code is CoD2x's: the CoD2x engine writes `<log>.pending.json`
/// beside its log and, only when COD2_UNBOUND_COD2X_REPORTS is 1, sends it to the CoD2x project
/// at its next start (cod2x_report.c). Every other report is ours: the launcher sends it once to the
/// project's Sentry, shortened and checked first, and never to CoD2x.
enum CrashReporting {
    static let consentVariable = "COD2_UNBOUND_COD2X_REPORTS"
    static let infoKey = "CoD2SentryDSN"
    static let sizeLimit = 1 << 20
    static let ledgerName = "crash-reports-sent.json"

    /// The engine's switch for CoD2x's own reports: on only for a CoD2x game the player agreed for.
    static func applyConsent(to environment: inout [String: String], engine: GameEngine, cod2xReports: Bool) {
        if engine == .cod2x && cod2xReports { environment[consentVariable] = "1" } else { environment.removeValue(forKey: consentVariable) }
    }

    enum Owner: Equatable, Sendable { case cod2x, ours }
    /// A CoD2x log with its pending report beside it belongs to CoD2x; everything else is ours.
    static func owner(of log: URL) -> Owner {
        let pending = log.deletingLastPathComponent().appendingPathComponent(log.lastPathComponent + ".pending.json")
        return log.lastPathComponent.hasPrefix("cod2x_") && FileManager.default.fileExists(atPath: pending.path) ? .cod2x : .ours
    }

    enum Refusal: Error, Equatable, Sendable { case unreadable, tooLarge, key, offline, refused }
    enum Status: Equatable, Sendable {
        case sent, notSent(Refusal), cod2x
        var message: String {
            switch self {
            case .sent: "Report sent."
            case .cod2x: "The CoD2x project gets this report the next time you play CoD2x."
            case .notSent(let refusal):
                "Report not sent: " + {
                    switch refusal {
                    case .unreadable: "it couldn’t be read."
                    case .tooLarge: "it was too large."
                    case .key: "it might contain your CD key, so it stayed on this Mac."
                    case .offline: "couldn’t reach the report service. Check your connection."
                    case .refused: "the report service didn’t accept it."
                    }
                }()
            }
        }
    }
    static let sending = "Sending report…"

    /// What goes with a report besides the log.
    struct Facts: Sendable {
        var release: String
        var macOS: String
        var model: String
        static func current(release: String) -> Facts {
            let os = ProcessInfo.processInfo.operatingSystemVersion
            var size = 0
            var model = "Mac"
            if sysctlbyname("hw.model", nil, &size, nil, 0) == 0, size > 1 {
                var bytes = [CChar](repeating: 0, count: size)
                if sysctlbyname("hw.model", &bytes, &size, nil, 0) == 0 { model = String(decoding: bytes.prefix { $0 != 0 }.map { UInt8(bitPattern: $0) }, as: UTF8.self) }
            }
            return Facts(release: release, macOS: "\(os.majorVersion).\(os.minorVersion).\(os.patchVersion)", model: model)
        }
    }

    /// The report as it may leave the Mac: home folder names become `~`, addresses are hidden, lines that carry the
    /// game's command line, a password or the computer's own numbers are dropped, and anything that looks like
    /// a CD key stops it. The preferences file that holds the key is never read; a key is recognised by its checksum.
    static func redact(_ text: String, home: String = NSHomeDirectory()) throws(Refusal) -> String {
        guard !containsKey(text), !containsKey(GameSessionLog.withoutColours(text)) else { throw .key }
        var result = text
        if !home.isEmpty && home != "/" { result = result.replacingOccurrences(of: home, with: "~") }
        result = result.replacingOccurrences(of: "/Users/[^/\\s\"'<>:]+", with: "~", options: [.regularExpression, .caseInsensitive])
        let commandKey = try? NSRegularExpression(pattern: "^\\s*(command|command ?line|cmdline|arguments|argv|args)\\s*[:=]", options: .caseInsensitive)
        let commandText = try? NSRegularExpression(pattern: "\\+(set|seta|exec|connect|password|demo)\\b", options: .caseInsensitive)
        result = result.components(separatedBy: "\n").filter { line in
            let range = NSRange(line.startIndex..., in: line)
            return commandKey?.firstMatch(in: line, range: range) == nil && commandText?.firstMatch(in: line, range: range) == nil
                && !carriesConnectionDetails(line)
        }.map(GameSessionLog.hidingAddresses).joined(separator: "\n")
        guard !containsKey(result) else { throw .key }
        return result
    }
    /// The whole line counts, however long it is: a password can stand at its end.
    static func carriesConnectionDetails(_ line: String) -> Bool {
        let plain = QuakeColors.plainLine(line).lowercased()
        return sensitiveWords.contains(where: plain.contains)
            || (identifierMarks.contains(where: plain.contains) && identifiers.firstMatch(in: plain, range: NSRange(plain.startIndex..., in: plain)) != nil)
    }
    /// The computer's own numbers, named as whole words; the Windows launcher drops the same lines.
    private static let identifiers = try! NSRegularExpression(pattern: #"\b(hwid\d*|serial(?:[ _-]*number)?|machine[ _-]*guid)\b"#)
    /// Every line `identifiers` finds holds one of these.
    static let identifierMarks = ["hwid", "serial", "machine"]
    // showpackets can echo an authorization packet containing a key without its checksum.
    static let sensitiveWords = ["password", "passwd", "cdkey", "cd_key", "codkey", "cd key", "cd-key", "rcon", "login", "token",
                                 "secret", "cl_hwid", "apikey", "api_key", "authorization", "getkeyauthorize", "getchallenge", "userinfo", "cod2x://", "cod2://"]
    /// Twenty key characters, together or in the game's groups of four, that pass the game's key checksum.
    static func containsKey(_ text: String) -> Bool {
        if text.range(of: "codkey", options: .caseInsensitive) != nil { return true }
        guard let pattern = try? NSRegularExpression(pattern: "(?<![A-Za-z0-9])(?=((?:[A-Za-z0-9]{4}[- ]?){4}[A-Fa-f0-9]{4})(?![A-Za-z0-9]))") else { return true }
        return pattern.matches(in: text, range: NSRange(text.startIndex..., in: text)).contains { match in
            Range(match.range(at: 1), in: text).map { KeyStore.valid(String(text[$0])) } ?? false
        }
    }
    /// The report's first reason line: `crash :` in the original engine's report, `Reason:` or `Signal:` in CoD2x's.
    static func reason(_ text: String, name: String) -> String {
        for line in text.components(separatedBy: "\n") {
            let parts = line.split(separator: ":", maxSplits: 1).map { $0.trimmingCharacters(in: .whitespaces) }
            if parts.count == 2, ["crash", "reason", "signal"].contains(parts[0].lowercased()), !parts[1].isEmpty { return String(parts[1].prefix(200)) }
        }
        return name.contains("freeze") ? "The game stopped responding" : "The game crashed"
    }

    /// One Sentry envelope: a fatal event and the shortened log as its attachment.
    static func envelope(log name: String, text: String, occurred: Date, facts: Facts, dsn: SentryDSN, eventID: String, sentAt: Date) -> Data {
        let engine = name.hasPrefix("cod2x_") ? "cod2x" : "original"
        let event: [String: Any] = [
            "event_id": eventID, "timestamp": Int(occurred.timeIntervalSince1970), "platform": "native", "level": "fatal",
            "logentry": ["formatted": reason(text, name: name)], "release": facts.release,
            "tags": ["engine": engine, "macos": facts.macOS, "mac_model": facts.model],
            "contexts": ["os": ["type": "os", "name": "macOS", "version": facts.macOS], "device": ["type": "device", "model": facts.model]],
            // No user, and Sentry is told never to take the address the report came from.
            "sdk": ["name": "cod2-unbound.launcher", "version": facts.release, "settings": ["infer_ip": "never"]],
        ]
        let formatter = ISO8601DateFormatter()
        formatter.formatOptions = [.withInternetDateTime]
        func json(_ value: [String: Any]) -> Data {
            (try? JSONSerialization.data(withJSONObject: value, options: [.sortedKeys, .withoutEscapingSlashes])) ?? Data("{}".utf8)
        }
        let body = json(event), attachment = Data(text.utf8)
        var envelope = json(["event_id": eventID, "dsn": dsn.text, "sent_at": formatter.string(from: sentAt)])
        envelope += Data("\n".utf8) + json(["type": "event", "length": body.count]) + Data("\n".utf8) + body + Data("\n".utf8)
        envelope += json(["type": "attachment", "length": attachment.count, "filename": name, "content_type": "text/plain"]) + Data("\n".utf8) + attachment + Data("\n".utf8)
        return envelope
    }
    static func request(_ envelope: Data, dsn: SentryDSN, release: String) -> URLRequest {
        var request = URLRequest(url: dsn.envelopeURL)
        request.httpMethod = "POST"; request.httpBody = envelope; request.timeoutInterval = 15
        request.setValue("application/x-sentry-envelope", forHTTPHeaderField: "Content-Type")
        request.setValue(dsn.authorization(client: "cod2-unbound-launcher/" + release), forHTTPHeaderField: "X-Sentry-Auth")
        request.setValue("CoD2-Unbound-Launcher", forHTTPHeaderField: "User-Agent")
        request.setValue("en", forHTTPHeaderField: "Accept-Language")  // not the Mac's own languages
        return request
    }

    /// Reports of ours already sent, by the SHA-256 of the log, so none is ever sent twice.
    static func sentDigests(home: URL) -> Set<String> {
        guard let data = try? Data(contentsOf: home.appendingPathComponent(ledgerName)), let list = try? JSONDecoder().decode([String].self, from: data) else { return [] }
        return Set(list)
    }
    private static func recordSent(_ digest: String, home: URL) {
        let url = home.appendingPathComponent(ledgerName)
        var list = (try? JSONDecoder().decode([String].self, from: Data(contentsOf: url))) ?? []
        list.append(digest)
        if let data = try? JSONEncoder().encode(Array(list.suffix(500))) { try? PrivateFile.write(data, to: url) }
    }

    /// After a game: CoD2x's own reports are left to the CoD2x engine; ours go to Sentry once each, and
    /// only with sending on and a DSN in this build. nil when there is nothing to say about sending.
    /// `owners`, when given, is the classification made as the game ended.
    static func report(logs: [URL], owners: [Owner]? = nil, home: URL, sendOurs: Bool, cod2xReports: Bool, dsn: SentryDSN?, facts: Facts,
                       session: URLSession = URLSession(configuration: .ephemeral)) async -> Status? {
        defer { session.finishTasksAndInvalidate() }
        let owners = owners ?? logs.map(owner)
        let ours = zip(logs, owners).filter { $0.1 == .ours }.map(\.0)
        guard sendOurs, let dsn, !ours.isEmpty else { return ours.count < logs.count && cod2xReports ? .cod2x : nil }
        var status: Status?
        for log in ours {
            let result = await send(log, home: home, dsn: dsn, facts: facts, session: session)
            if status == nil || status == .sent { status = result }
        }
        return status
    }
    private static func send(_ log: URL, home: URL, dsn: SentryDSN, facts: Facts, session: URLSession) async -> Status? {
        guard let values = try? log.resourceValues(forKeys: [.isRegularFileKey, .isSymbolicLinkKey, .fileSizeKey, .contentModificationDateKey]),
              values.isRegularFile == true, values.isSymbolicLink != true, let raw = try? Data(contentsOf: log) else { return .notSent(.unreadable) }
        guard raw.count <= sizeLimit else { return .notSent(.tooLarge) }
        let digest = CoD2xFiles.sha256(raw)
        if sentDigests(home: home).contains(digest) { return nil }
        let text: String
        do { text = try redact(String(decoding: raw, as: UTF8.self)) } catch { return .notSent(error) }
        let eventID = UUID().uuidString.replacingOccurrences(of: "-", with: "").lowercased()
        let body = envelope(log: log.lastPathComponent, text: text, occurred: values.contentModificationDate ?? Date(), facts: facts, dsn: dsn, eventID: eventID, sentAt: Date())
        let response: URLResponse
        do { (_, response) = try await session.data(for: request(body, dsn: dsn, release: facts.release)) } catch { return .notSent(.offline) }
        guard let code = (response as? HTTPURLResponse)?.statusCode, (200..<300).contains(code) else { return .notSent(.refused) }
        recordSent(digest, home: home)
        return .sent
    }
}

/// CoD2x's own menus and icons: the archive `iw_CoD2x_01.iwd` that CoD2x carries inside its Windows
/// `mss32.dll`. CoD2x has no licence, so the app ships neither. Only when the player asks, the launcher
/// downloads the pinned official release, or reads the `mss32.dll` of a Windows game folder with CoD2x,
/// and keeps the archive alone in `<app home>/cod2x`. Before each game it goes into `<app home>/main`
/// (the engines' fs_homepath) for CoD2x and is taken away for the original 1.3. The game data folder
/// is only ever read.
enum CoD2xFiles {
    /// The one release this build uses, pinned by size and SHA-256 next to its version. Never "latest".
#if COD2_CODX_147
    static let version = "1.4.7.1-test.3"
#else
    static let version = "1.4.6.8"
#endif
    /// The CoD2x version the bundled engine runs as and announces to servers: `COD2X_RELEASE` in
    /// src/PC/qcommon/cod2x.h, which CoreTests reads and compares. It is CoD2x's latest stable
    /// release, the same one whose menus and icons are downloaded.
    static let engineRelease = version
    static let engineTitle = "CoD2x \(engineRelease)"
#if COD2_CODX_147
    static let releaseURL = URL(string: "https://github.com/callofduty2x/CoD2x/releases/download/v\(version)/CoD2x_\(version)_windows.zip")!
    static let releaseSize = 6_732_605
    static let releaseSHA256 = "25669c06b3eba20a8abdff6aa0967fc3aafdd656d0b730e2460b3baad1e600a6"
#else
    static let releaseURL = URL(string: "https://github.com/callofduty2x/CoD2x/releases/download/v1.4.6.8/CoD2x_1.4.6.8_windows.zip")!
    static let releaseSize = 2_577_745
    static let releaseSHA256 = "c33f52037e67eaa948746a93967d27d8c70ab58623abab48d07803600a6a8555"
#endif
    /// The archive inside that release's mss32.dll, which tells it apart from a copy of another version.
    static let archiveSHA256 = "fcb20f972cea3ed57eb2479976626fbe34bc1a58cea2d626135e379b51c2fa16"
    static let archiveName = "iw_CoD2x_01.iwd"
    /// The engine's limits (cod2x_features.c): the mss32.dll it reads, and the archive and its contents.
    static let dllLimit = 256 * 1024 * 1024
    static let archiveLimit = 64 * 1024 * 1024

    enum Message {
        static let notInstalled = "Not installed"
        static let installed = "Installed · \(CoD2xFiles.version)"
        static let fromFolder = "Installed · from your CoD2x folder"
        static let gameFolder = "Found in your game folder"
        static let downloading = "Downloading…"
        static let copying = "Copying…"
    }
    enum Failure: LocalizedError, Equatable {
        case download, mismatch, noCoD2x, unreadable, save, remove
        var errorDescription: String? {
            switch self {
            case .download: "Couldn’t download. Check your connection and try again."
            case .mismatch: "The download didn’t match CoD2x \(CoD2xFiles.version), so it wasn’t used."
            case .noCoD2x: "This folder doesn’t have CoD2x installed."
            case .unreadable: "Couldn’t read that folder."
            case .save: "Couldn’t save the files on this Mac."
            case .remove: "Couldn’t remove the files."
            }
        }
    }
    static func message(_ error: Error) -> String { ((error as? Failure) ?? .save).errorDescription ?? "" }

#if COD2_CODX_147
    enum Placement: Equatable { case gameFolder, placed, inPlace, removed, none, failed }
    struct Pin: Sendable {
        let name: String
        let size: Int
        let hash: String
        func matches(_ data: Data?) -> Bool {
            guard let data, data.count == size else { return false }
            return sha256(data) == hash
        }
    }
    static let menus = MenuSet(pins: [
        Pin(name: archiveName, size: 11907, hash: archiveSHA256),
        Pin(name: "iw_CoD2x_02.iwd", size: 576953, hash: "6744682e5e2a03c9dc2c290c9650f4d03fe23966b6fc0c72acc39ba2ac19210c"),
        Pin(name: "localized_CoD2x_01.iwd", size: 2118222, hash: "df720c0d8c64cd0ecfd291703a8d332e3ef347c61b49c5b4bd5de387241400ff")
    ])
    struct MenuSet: Sendable {
        let pins: [Pin]
        private static let lock = NSLock()

        /// Locate each exact ZIP independently of DLL section order. Never use a path from the archive.
        func extract(_ dll: Data) throws -> [Data] {
            guard (64...dllLimit).contains(dll.count) else { throw Failure.noCoD2x }
            let b = [UInt8](dll)
            let pe = le32(b, 60)
            guard le16(b, 0) == 0x5a4d, pe <= b.count - 4, le32(b, pe) == 0x4550 else { throw Failure.noCoD2x }
            var result = [Data?](repeating: nil, count: pins.count)
            var budget = archiveLimit
            for i in 0...(b.count - 22) where b[i] == 0x50 && le32(b, i) == 0x06054b50 {
                let start = i - le32(b, i + 12) - le32(b, i + 16)
                let end = i + 22 + le16(b, i + 20)
                guard start >= 0, end <= b.count, le32(b, start) == 0x04034b50,
                      pins.contains(where: { $0.size == end - start }) else { continue }
                budget -= end - start
                guard budget >= 0 else { throw Failure.noCoD2x }
                let candidate = Data(b[start..<end])
                guard let index = pins.firstIndex(where: { $0.matches(candidate) }) else { continue }
                guard result[index] == nil else { throw Failure.noCoD2x }
                result[index] = candidate
            }
            return try result.map { guard let data = $0 else { throw Failure.noCoD2x }; return data }
        }

        private func folder(_ name: String, home: URL) throws -> URL {
            let parent = home.resolvingSymlinksInPath().standardizedFileURL
            let child = parent.appendingPathComponent(name)
            guard (try? FileManager.default.destinationOfSymbolicLink(atPath: child.path)) == nil,
                  child.resolvingSymlinksInPath().standardizedFileURL.path == child.path else { throw Failure.save }
            return child
        }

        private func load(_ directory: URL) -> [Data]? {
            let bytes = pins.compactMap { regularFile(directory.appendingPathComponent($0.name)) }
            guard bytes.count == pins.count, zip(pins, bytes).allSatisfy({ $0.matches($1) }) else { return nil }
            return bytes
        }

        /// Stage missing files first. Publish without replacing a preexisting file, even if it appeared
        /// after validation. On failure roll back only links that this call created.
        private func publish(_ bytes: [Data], to directory: URL) throws -> Placement {
            var staged: [(URL, URL)] = [], linked: [(URL, URL)] = []
            defer { for (temporary, _) in staged { unlink(temporary.path) } }
            do {
                for (pin, data) in zip(pins, bytes) {
                    let target = directory.appendingPathComponent(pin.name)
                    if pin.matches(regularFile(target)) { continue }
                    let temporary = directory.appendingPathComponent("." + UUID().uuidString)
                    try PrivateFile.write(data, to: temporary)
                    staged.append((temporary, target))
                }
                for (temporary, target) in staged {
                    guard link(temporary.path, target.path) == 0 else { throw Failure.save }
                    linked.append((temporary, target))
                }
                guard load(directory) != nil else { throw Failure.save }
                return staged.isEmpty ? .inPlace : .placed
            } catch {
                for (temporary, target) in linked {
                    var a = stat(), b = stat()
                    if lstat(temporary.path, &a) == 0, lstat(target.path, &b) == 0,
                       a.st_dev == b.st_dev, a.st_ino == b.st_ino { unlink(target.path) }
                }
                throw Failure.save
            }
        }

        func install(_ dll: Data, home: URL) throws {
            let bytes = try extract(dll)
            try Self.lock.withLock { _ = try publish(bytes, to: folder("cod2x", home: home)) }
        }

        func installed(_ home: URL) -> Bool {
            Self.lock.withLock { (try? load(folder("cod2x", home: home))) != nil }
        }

        private func clear(_ directory: URL) throws -> Placement {
            var removed = false
            for pin in pins {
                let target = directory.appendingPathComponent(pin.name)
                guard pin.matches(regularFile(target)) else { continue }
                guard unlink(target.path) == 0 else { throw Failure.remove }
                removed = true
            }
            return removed ? .removed : .none
        }

        func remove(_ home: URL) throws {
            try Self.lock.withLock {
                _ = try clear(folder("main", home: home))
                _ = try clear(folder("cod2x", home: home))
            }
        }

        func prepare(_ engine: GameEngine, home: URL, dataPath: String) -> Placement {
            guard !dataPath.isEmpty else { return .none }
            do {
                return try Self.lock.withLock {
                    let main = try folder("main", home: home)
                    let data = URL(fileURLWithPath: dataPath).appendingPathComponent("main").resolvingSymlinksInPath()
                    guard main.path != data.standardizedFileURL.path else { return .none }
                    if engine == .original { return try clear(main) }
                    guard let bytes = load(try folder("cod2x", home: home)) else { return try clear(main) }
                    return try publish(bytes, to: main)
                }
            } catch { return .failed }
        }
    }
    static func status(home: URL, dataPath: String) -> (installed: Bool, message: String) {
        menus.installed(home) ? (true, Message.installed) : (false, Message.notInstalled)
    }

#else
    static func stored(home: URL) -> URL { home.appendingPathComponent("cod2x").appendingPathComponent(archiveName) }
    static func placed(home: URL) -> URL { home.appendingPathComponent("main").appendingPathComponent(archiveName) }
    /// A Windows install with CoD2x already has the archive in the game data folder's main.
    static func inGameFolder(dataPath: String) -> Bool {
        !dataPath.isEmpty && FileManager.default.fileExists(atPath: URL(fileURLWithPath: dataPath).appendingPathComponent("main/" + archiveName).path)
    }
    /// Settings: whether an archive is kept, and what to say about it.
    static func status(home: URL, dataPath: String) -> (installed: Bool, message: String) {
        if let kept = regularFile(stored(home: home)) { return (true, sha256(kept) == archiveSHA256 ? Message.installed : Message.fromFolder) }
        return (false, inGameFolder(dataPath: dataPath) ? Message.gameFolder : Message.notInstalled)
    }

#endif
    /// The release, fetched only when the player asks: a plain request in a private session (no cookies,
    /// cache or headers of ours), its size checked before it is read. The temporary file is deleted.
    static func download() async throws -> Data {
        let session = URLSession(configuration: .ephemeral)
        defer { session.finishTasksAndInvalidate() }
        let result: (URL, URLResponse)
        do { result = try await session.download(from: releaseURL) } catch { throw Failure.download }
        defer { try? FileManager.default.removeItem(at: result.0) }
        guard (result.1 as? HTTPURLResponse)?.statusCode == 200 else { throw Failure.download }
        guard (try? result.0.resourceValues(forKeys: [.fileSizeKey]).fileSize) == releaseSize else { throw Failure.mismatch }
        do { return try Data(contentsOf: result.0) } catch { throw Failure.download }
    }
#if COD2_CODX_147
    static func install(release zip: Data, home: URL) throws {
        do { try menus.install(dll(fromRelease: zip), home: home) }
        catch Failure.noCoD2x { throw Failure.mismatch }
    }
    static func install(folder: URL, home: URL) throws {
        let file = folder.appendingPathComponent("mss32.dll")
        guard let info = try? file.resourceValues(forKeys: [.isRegularFileKey, .isSymbolicLinkKey, .fileSizeKey]),
              info.isRegularFile == true, info.isSymbolicLink != true, let size = info.fileSize, size <= dllLimit else { throw Failure.noCoD2x }
        guard let data = try? Data(contentsOf: file) else { throw Failure.unreadable }
        try menus.install(data, home: home)
    }
    static func remove(home: URL) throws { try menus.remove(home) }
    static func prepare(for engine: GameEngine, home: URL, dataPath: String) -> Placement {
        menus.prepare(engine, home: home, dataPath: dataPath)
    }

#else
    /// Keeps the archive from the release. The release and its mss32.dll stay in memory only.
    static func install(release zip: Data, home: URL, size: Int = releaseSize, sha256 expected: String = releaseSHA256) throws {
        let archive: Data
        do { archive = try Self.archive(fromDLL: try dll(fromRelease: zip, size: size, sha256: expected)) } catch { throw Failure.mismatch }
        try keep(archive, home: home)
    }
    /// Reads (never changes) a Windows game folder's mss32.dll and keeps its CoD2x archive.
    static func install(folder: URL, home: URL) throws {
        let dll = folder.appendingPathComponent("mss32.dll").resolvingSymlinksInPath()
        guard let values = try? dll.resourceValues(forKeys: [.isRegularFileKey, .fileSizeKey]), values.isRegularFile == true,
              (values.fileSize ?? 0) <= dllLimit else { throw Failure.noCoD2x }
        let data: Data
        do { data = try Data(contentsOf: dll) } catch { throw Failure.unreadable }
        try keep(try archive(fromDLL: data), home: home)
    }
    private static func keep(_ archive: Data, home: URL) throws {
        do { try PrivateFile.write(archive, to: stored(home: home)) } catch { throw Failure.save }
    }
    /// Removes the kept archive, and the copy in the app home's main when it is that archive.
    static func remove(home: URL) throws {
        let kept = stored(home: home), target = placed(home: home)
        if let data = regularFile(kept), regularFile(target) == data, (try? FileManager.default.removeItem(at: target)) == nil { throw Failure.remove }
        if FileManager.default.fileExists(atPath: kept.path), (try? FileManager.default.removeItem(at: kept)) == nil { throw Failure.remove }
    }

    enum Placement: Equatable { case gameFolder, placed, inPlace, removed, none, failed }
    /// Before a game: CoD2x finds the kept archive in `<home>/main`, the original 1.3 doesn't. A game data
    /// folder with CoD2x's own copy keeps it in charge, so only the app's copy is taken away (fs_homepath
    /// comes after fs_basepath in the search order, so it would win). Only a copy identical to the kept
    /// archive is ever removed, nothing is written outside the app home, and nothing stops a game.
    static func prepare(for engine: GameEngine, home: URL, dataPath: String) -> Placement {
        let main = home.appendingPathComponent("main").resolvingSymlinksInPath().standardizedFileURL
        guard !dataPath.isEmpty,
              main.path != URL(fileURLWithPath: dataPath).appendingPathComponent("main").resolvingSymlinksInPath().standardizedFileURL.path else { return .none }
        let kept = regularFile(stored(home: home)), target = placed(home: home), current = regularFile(target)
        let ownCopy = inGameFolder(dataPath: dataPath)
        if engine == .original || ownCopy {
            guard let kept, current == kept else { return ownCopy ? .gameFolder : .none }
            guard (try? FileManager.default.removeItem(at: target)) != nil else { return .failed }
            return ownCopy ? .gameFolder : .removed
        }
        guard let kept else { return .none }
        if current == kept { return .inPlace }
        let temporary = main.appendingPathComponent(".\(archiveName).\(UUID().uuidString)")
        do {
            try FileManager.default.createDirectory(at: main, withIntermediateDirectories: true)
            try FileManager.default.copyItem(at: stored(home: home), to: temporary)  // a clone on APFS
            guard rename(temporary.path, target.path) == 0 else { throw Failure.save }
            return .placed
        } catch {
            try? FileManager.default.removeItem(at: temporary)
            return .failed
        }
    }

#endif
    /// The release's mss32.dll, once the release matches its pinned size and SHA-256.
    static func dll(fromRelease zip: Data, size: Int = releaseSize, sha256 expected: String = releaseSHA256) throws -> Data {
        guard zip.count == size, sha256(zip) == expected else { throw Failure.mismatch }
        let b = [UInt8](zip)
        var eocd = b.count - 22
        while eocd >= max(0, b.count - 22 - 65_535) && le32(b, eocd) != 0x06054b50 { eocd -= 1 }
        guard eocd >= 0, eocd >= b.count - 22 - 65_535 else { throw Failure.mismatch }
        let count = le16(b, eocd + 10), directory = le32(b, eocd + 16)
        guard directory + le32(b, eocd + 12) <= eocd else { throw Failure.mismatch }
        var position = directory
        var entry: (method: Int, flags: Int, compressed: Int, expanded: Int, offset: Int)?
        for _ in 0..<count {
            guard position + 46 <= eocd, le32(b, position) == 0x02014b50 else { throw Failure.mismatch }
            let nameLength = le16(b, position + 28)
            guard position + 46 + nameLength <= eocd else { throw Failure.mismatch }
            let name = String(decoding: b[(position + 46)..<(position + 46 + nameLength)], as: UTF8.self)
            if name.split(whereSeparator: { $0 == "/" || $0 == "\\" }).last?.lowercased() == "mss32.dll" {
                guard entry == nil else { throw Failure.mismatch }
                entry = (le16(b, position + 10), le16(b, position + 8), le32(b, position + 20), le32(b, position + 24), le32(b, position + 42))
            }
            position += 46 + nameLength + le16(b, position + 30) + le16(b, position + 32)
        }
        guard let entry, entry.flags & 1 == 0, entry.expanded <= dllLimit, entry.offset + 30 <= directory,
              le32(b, entry.offset) == 0x04034b50 else { throw Failure.mismatch }
        let start = entry.offset + 30 + le16(b, entry.offset + 26) + le16(b, entry.offset + 28)
        guard start + entry.compressed <= directory else { throw Failure.mismatch }
        let payload = Data(b[start..<(start + entry.compressed)])
        let dll: Data
        switch entry.method {
        case 0: dll = payload
        case 8:  // raw DEFLATE, which is what the Compression framework calls zlib
            guard let expanded = try? (payload as NSData).decompressed(using: .zlib) as Data else { throw Failure.mismatch }
            dll = expanded
        default: throw Failure.mismatch
        }
        guard dll.count == entry.expanded else { throw Failure.mismatch }
        return dll
    }

#if !COD2_CODX_147
    /// The engine's rule (Cod2x_IwdFromDll in cod2x_features.c): a Windows executable holding exactly one
    /// ZIP, found from its end-of-central-directory record, whose directory names CoD2x's main menu and
    /// radar arrow and expands to 64 MB at most. A stock Miles mss32.dll holds none.
    static func archive(fromDLL data: Data) throws -> Data {
        let b = [UInt8](data)
        guard b.count >= 64, b.count <= dllLimit, b[0] == 0x4d, b[1] == 0x5a, le32(b, 60) <= b.count - 4,
              b[le32(b, 60)..<(le32(b, 60) + 4)].elementsEqual([0x50, 0x45, 0, 0]) else { throw Failure.noCoD2x }
        var found: Range<Int>?
        var position = 0
        while position + 22 <= b.count {
            defer { position += 1 }
            guard b[position] == 0x50, le32(b, position) == 0x06054b50 else { continue }
            let directorySize = le32(b, position + 12), directory = le32(b, position + 16), end = position + 22 + le16(b, position + 20)
            guard le16(b, position + 4) == 0, le16(b, position + 6) == 0, le16(b, position + 8) == le16(b, position + 10),
                  directorySize + directory <= position, end <= b.count else { continue }
            let begin = position - directorySize - directory
            guard le32(b, begin) == 0x04034b50, end - begin <= archiveLimit,
                  isArchive(b, begin: begin, end: end, directory: directory, directorySize: directorySize, count: le16(b, position + 10)) else { continue }
            guard found == nil else { throw Failure.noCoD2x }  // two: not a CoD2x release
            found = begin..<end
        }
        guard let found else { throw Failure.noCoD2x }
        return Data(b[found])
    }
    /// Cod2x_IwdArchive: names compared lowercased with forward slashes, up to a NUL as C compares them.
    private static func isArchive(_ b: [UInt8], begin: Int, end: Int, directory: Int, directorySize: Int, count: Int) -> Bool {
        let last = directory + directorySize
        var position = directory, expanded = 0, menu = false, arrow = false
        for _ in 0..<count {
            guard position + 46 <= last, last <= end - begin, le32(b, begin + position) == 0x02014b50 else { return false }
            expanded += le32(b, begin + position + 24)
            let nameLength = le16(b, begin + position + 28)
            guard position + 46 + nameLength <= last else { return false }
            if nameLength < 256 {
                let bytes = b[(begin + position + 46)..<(begin + position + 46 + nameLength)].prefix { $0 != 0 }
                let name = String(decoding: bytes.map { (c: UInt8) -> UInt8 in c == 0x5c ? 0x2f : (c >= 0x41 && c <= 0x5a ? c + 32 : c) }, as: UTF8.self)
                menu = menu || name == "ui_mp/main.menu"
                arrow = arrow || name == "materials/radar_player_arrow"
            }
            position += 46 + nameLength + le16(b, begin + position + 30) + le16(b, begin + position + 32)
        }
        return menu && arrow && expanded <= archiveLimit
    }
#endif
    private static func le16(_ b: [UInt8], _ i: Int) -> Int { Int(b[i]) | Int(b[i + 1]) << 8 }
    private static func le32(_ b: [UInt8], _ i: Int) -> Int { le16(b, i) | le16(b, i + 2) << 16 }
    static func sha256(_ data: Data) -> String { SHA256.hash(data: data).map { String(format: "%02x", $0) }.joined() }
    private static func regularFile(_ url: URL) -> Data? {
        guard let values = try? url.resourceValues(forKeys: [.isRegularFileKey, .isSymbolicLinkKey, .fileSizeKey]),
              values.isRegularFile == true, values.isSymbolicLink != true, (values.fileSize ?? 0) <= archiveLimit else { return nil }
        return try? Data(contentsOf: url)
    }
}

/// The launcher stores the answer with its other preferences. Older settings have no answer.
enum UsageConsent: String, Codable, Sendable {
    case notAsked, yes, no
}

struct GameSettings: Codable, Sendable, Equatable {
    /// What CoD2 Unbound sets at every launch: the display mode, which the game has no control for,
    /// and what must be decided before it starts. Resolution and vertical sync are not here: they
    /// belong to each loadout, and the game's own Graphics menu changes them too.
    static let machineDvarNames: Set<String> = ["r_fullscreen", "r_borderless", "r_renderer", "r_renderscale", "r_metalfx", "r_hdr", "com_introplayed", "logfile", "developer", "fs_basepath", "fs_homepath", "fs_game", "fs_cdpath", "fs_copyfiles", "fs_restrict", "loc_language", "dedicated", "com_hunkmegs", "net_port", "cl_matchsummaries"]
    var resolution = "1920x1080"
    var fullscreen = "borderless"
    /// com_maxfps: 0 (no cap) to 1000, the engine dvar's range.
    var fps = 250
    var vsync = false
    var rawMouse = true
    var sensitivity = 5.0
    var dpi = 800.0
    var volume = 0.8
    var anisotropy = 8
    var advanced = ""
    var matchSummariesEnabled = true
    /// CoD2x unless the player chose the original 1.3 in Settings.
    var engine = GameEngine.cod2x
    /// Metal unless the player chose OpenGL.
    var renderer = GameRenderer.metal
    /// Settings › Display › Render scale: the share of the display's pixels the Metal game draws its 3D
    /// picture with, in percent (`r_renderScale`). 100 is full size; OpenGL always draws at full size.
    var renderScale = 100
    // Omit these Mac-only options from the shared settings format until enabled.
    private var metalFX: Bool?
    private var hdr: Bool?
    var sharperScaling: Bool {
        get { metalFX == true }
        set { metalFX = newValue ? true : nil }
    }
    var hdrEnabled: Bool {
        get { hdr == true }
        set { hdr = newValue ? true : nil }
    }
    /// Settings › Privacy: crash reports to this project's Sentry, and CoD2x's own to CoD2x. Off until turned on.
    var sendCrashReports = false
    var sendCoD2xReports = false
#if COD2_CODX_147
    private(set) var translationInstallId: UUID?
    var shareCoD2xTranslations = false {
        didSet {
            translationInstallId = shareCoD2xTranslations ? (translationInstallId ?? UUID()) : nil
        }
    }

    func applyTranslationConsent(to environment: inout [String: String], engine: GameEngine, home: URL,
                                 language: String? = Locale.current.language.languageCode?.identifier) {
        let id = engine == .cod2x && shareCoD2xTranslations ? translationInstallId : nil
        environment["COD2_UNBOUND_COD2X_LANGUAGES"] = id == nil ? nil : "1"
        environment["COD2_UNBOUND_LANGUAGE_INSTALL_ID"] = id?.uuidString.lowercased()
        environment["COD2_UNBOUND_LANGUAGE_SETTINGS"] = id == nil ? nil : home.appendingPathComponent("launcher-settings.json").path
        environment["COD2_UNBOUND_SYSTEM_LANGUAGE"] = id == nil ? nil : language
    }
#endif
    /// The player has answered “Send crash reports?” (Setup's sixth step, or the one-time sheet for
    /// people set up before the question existed). Until then nothing is sent and the question is owed.
    var crashReportsAsked = false
    var usageConsent = UsageConsent.notAsked
    // MARK: - ship-settings (launcher preferences other units read; decoded below)
    /// General › Hide CoD2 Unbound while the game is running. On by default; the launcher comes back when the game quits.
    var hideWhilePlaying = true
    /// General › Appearance: Match System, Light or Dark, applied to every window at once.
    var appearance = LauncherAppearance.system
    /// General › Refresh the server list when Servers opens. Off by default: nothing is contacted until Refresh.
    var refreshServersOnOpen = false
    /// nil follows the system. "off" disables capture. A device UID stays on this Mac.
    var microphone: String?
    var microphoneEnvironment: String? {
        guard let microphone else { return nil }
        return microphone.hasPrefix("uid:") && microphone.utf8.count > 4 && microphone.utf8.count <= 4096 &&
            !microphone.utf8.contains(0) ? microphone : "off"
    }
    /// Updates › Check for updates automatically: once a day while the launcher is open.
    var checkUpdatesAutomatically = true
    /// “Don’t ask again” choices by key (`DismissibleWarning`); Advanced › Reset Warnings clears them.
    var dismissedWarnings: Set<String> = []
    /// The publisher, studio and game intro films play once, on the first launch to the game menu, as in
    /// the original. False only for a new player; settings saved before this key existed count as played.
    var introFilmsPlayed = false
    // MARK: - end ship-settings
    /// Settings › Advanced › Reset Settings: `defaults` for everything the Settings window shows, keeping what it
    /// doesn't: whether the intro films have played. Keep the crash question marker and usage consent.
    func reset(to defaults: GameSettings) -> GameSettings {
        var reset = defaults
        reset.introFilmsPlayed = introFilmsPlayed; reset.crashReportsAsked = crashReportsAsked
        reset.usageConsent = usageConsent
        return reset
    }
    static let anisotropyLevels = [2, 4, 8, 16]
    /// The render scales Settings › Display offers, largest first. Anything else reads as full size.
    static let renderScales = [100, 85, 75, 67, 50]
    var cm360: Double? { MouseMath.centimetresPer360(dpi: dpi, sensitivity: sensitivity) }
    init() {}
    // Settings saved by older launchers lack newer keys; keep their values and default the rest.
    init(from decoder: Decoder) throws {
        let c = try decoder.container(keyedBy: CodingKeys.self)
        let d = GameSettings()
        resolution = try c.decodeIfPresent(String.self, forKey: .resolution) ?? d.resolution
        fullscreen = try c.decodeIfPresent(String.self, forKey: .fullscreen) ?? d.fullscreen
        fps = try c.decodeIfPresent(Int.self, forKey: .fps) ?? d.fps
        vsync = try c.decodeIfPresent(Bool.self, forKey: .vsync) ?? d.vsync
        rawMouse = try c.decodeIfPresent(Bool.self, forKey: .rawMouse) ?? d.rawMouse
        sensitivity = try c.decodeIfPresent(Double.self, forKey: .sensitivity) ?? d.sensitivity
        dpi = try c.decodeIfPresent(Double.self, forKey: .dpi) ?? d.dpi
        volume = try c.decodeIfPresent(Double.self, forKey: .volume) ?? d.volume
        anisotropy = try c.decodeIfPresent(Int.self, forKey: .anisotropy) ?? d.anisotropy
        advanced = try c.decodeIfPresent(String.self, forKey: .advanced) ?? d.advanced
        matchSummariesEnabled = try c.decodeIfPresent(Bool.self, forKey: .matchSummariesEnabled) ?? d.matchSummariesEnabled
        // An engine this version doesn't know (from a newer launcher) falls back without losing the rest.
        engine = (try? c.decodeIfPresent(GameEngine.self, forKey: .engine)) ?? d.engine
        renderer = (try? c.decodeIfPresent(GameRenderer.self, forKey: .renderer)) ?? d.renderer
        renderScale = (try? c.decodeIfPresent(Int.self, forKey: .renderScale)).flatMap { Self.renderScales.contains($0) ? $0 : nil } ?? d.renderScale
        metalFX = (try? c.decodeIfPresent(Bool.self, forKey: .metalFX)) == true ? true : nil
        hdr = (try? c.decodeIfPresent(Bool.self, forKey: .hdr)) == true ? true : nil
        sendCrashReports = (try? c.decodeIfPresent(Bool.self, forKey: .sendCrashReports)) ?? d.sendCrashReports
        sendCoD2xReports = (try? c.decodeIfPresent(Bool.self, forKey: .sendCoD2xReports)) ?? d.sendCoD2xReports
#if COD2_CODX_147
        if (try? c.decodeIfPresent(Bool.self, forKey: .shareCoD2xTranslations)) == true,
           let id = try? c.decodeIfPresent(UUID.self, forKey: .translationInstallId) {
            translationInstallId = id
            shareCoD2xTranslations = true
        }
#endif
        crashReportsAsked = (try? c.decodeIfPresent(Bool.self, forKey: .crashReportsAsked)) ?? d.crashReportsAsked
        usageConsent = (try? c.decodeIfPresent(UsageConsent.self, forKey: .usageConsent)) ?? d.usageConsent
        // ship-settings: launcher preferences; a value this version doesn't know keeps the default.
        hideWhilePlaying = (try? c.decodeIfPresent(Bool.self, forKey: .hideWhilePlaying)) ?? d.hideWhilePlaying
        appearance = (try? c.decodeIfPresent(LauncherAppearance.self, forKey: .appearance)) ?? d.appearance
        do { microphone = try c.decodeIfPresent(String.self, forKey: .microphone) }
        catch { microphone = "off" }
        refreshServersOnOpen = (try? c.decodeIfPresent(Bool.self, forKey: .refreshServersOnOpen)) ?? d.refreshServersOnOpen
        checkUpdatesAutomatically = (try? c.decodeIfPresent(Bool.self, forKey: .checkUpdatesAutomatically)) ?? d.checkUpdatesAutomatically
        dismissedWarnings = (try? c.decodeIfPresent(Set<String>.self, forKey: .dismissedWarnings)) ?? d.dismissedWarnings
        // A file without the key was saved by a launcher that always skipped the films: an existing player.
        introFilmsPlayed = (try? c.decodeIfPresent(Bool.self, forKey: .introFilmsPlayed)) ?? true
    }
    /// One advanced line as (name, value): `dvar value` as typed in the console, or `dvar=value`.
    static func advancedPair(_ line: String) -> (String, String)? {
        var trimmed = line.trimmingCharacters(in: .whitespaces)
        // ship-settings: a line copied from a game shortcut or the console may begin with +set, +seta, set or seta.
        for prefix in ["+seta ", "+set ", "seta ", "set "] where trimmed.lowercased().hasPrefix(prefix) {
            trimmed = String(trimmed.dropFirst(prefix.count)).trimmingCharacters(in: .whitespaces)
            break
        }
        let equals = trimmed.firstIndex(of: "="), space = trimmed.firstIndex(where: { $0 == " " || $0 == "\t" })
        guard let split = [equals, space].compactMap({ $0 }).min() else { return nil }
        let name = String(trimmed[..<split]).trimmingCharacters(in: .whitespaces)
        var value = String(trimmed[trimmed.index(after: split)...]).trimmingCharacters(in: .whitespaces)
        if split == space, value.hasPrefix("=") { value = String(value.dropFirst()).trimmingCharacters(in: .whitespaces) }
        return (name, value)
    }
    static func safeValue(_ value: String) -> Bool {
        value.utf8.count <= (value.hasPrefix("/") ? GameDataFolder.maximumPathBytes : 512)
            && !value.unicodeScalars.contains { $0.value < 32 || $0.value == 127 || "\";\\+".unicodeScalars.contains($0) }
    }
    func dvars() throws -> [(String, String)] {
        guard DisplayResolution(resolution) != nil, ["exclusive", "borderless", "spaces", "windowed"].contains(fullscreen),
              (0...1000).contains(fps), sensitivity.isFinite, (0.01...100).contains(sensitivity), volume.isFinite, (0...1).contains(volume),
              Self.anisotropyLevels.contains(anisotropy) else {
            throw LauncherError(message: "Choose a valid resolution, frame cap (0–1000, where 0 is no cap), sensitivity, volume and filtering level.")
        }
        var pairs = [("r_mode", resolution), ("r_fullscreen", fullscreen == "windowed" ? "0" : "1"),
            ("r_borderless", fullscreen == "borderless" ? "1" : "0"), ("com_maxfps", String(fps)),
            ("r_swapInterval", vsync ? "1" : "0"), ("in_rawmouse", rawMouse ? "1" : "0"), ("m_rinput", rawMouse ? "1" : "0"),
            ("sensitivity", String(sensitivity)), ("snd_volume", String(volume)), ("r_anisotropy", String(anisotropy)), ("m_filter", "0"), ("cl_mouseAccel", "0"),
            ("logfile", "0"), ("developer", "0"), ("com_introPlayed", "1"), ("cl_matchSummaries", matchSummariesEnabled ? "1" : "0")]
        for line in advanced.components(separatedBy: "\n") where !line.trimmingCharacters(in: .whitespaces).isEmpty {
            let pair = Self.advancedPair(line)
            let name = pair?.0 ?? ""
            guard let pair, name.range(of: "^[A-Za-z_][A-Za-z0-9_]{0,63}$", options: .regularExpression) != nil,
                  !["r_mode", "fs_basepath", "fs_homepath", "password", "cl_cdkey", "cdkey", "dpi", "r_renderer", "r_renderscale", "r_metalfx", "r_hdr", "cl_matchsummaries"].contains(name.lowercased()),
                  !name.lowercased().contains("password"), !name.lowercased().contains("codkey") else {
                throw LauncherError(message: "Advanced options use one “dvar value” per line. Paths, passwords and the renderer’s settings are managed separately.")
            }
            let value = pair.1
            guard value.utf8.count <= 512, Self.safeValue(value) else { throw LauncherError(message: "Dvar values cannot contain quotes, separators or control characters.") }
            pairs.removeAll { $0.0 == name }; pairs.append((name, value))
        }
        guard pairs.reduce(0, { $0 + $1.0.utf8.count + $1.1.utf8.count + 12 }) < 2500 else { throw LauncherError(message: "Advanced options exceed the engine's startup limit.") }
        return pairs
    }
    /// The first picture: what the game's recommended settings (configure_mp.csv) give its best
    /// graphics cards, with glow, heat distortion, soft smoke and shadows on. The table does not
    /// know Apple graphics, so the stock first run takes its fallback row and turns the four off,
    /// and CoD2x builds never apply recommended settings at all. The launcher supplies these while
    /// the loadout does not set them, so both engines start with the same full picture.
    static let firstRunPicture: [(String, String)] = [("r_glow", "1"), ("r_distortion", "1"), ("r_rendererPreference", "none"),
        ("r_zfeather", "1"), ("sc_enable", "1"), ("r_dlightLimit", "4"), ("fx_sort", "1"), ("r_depthPrepassModels", "0")]
    /// Startup values for what neither these settings nor the loadout set: the frame cap and raw
    /// mouse, which CoD2x registers as 85 and 0, a resolution chosen for this display with vertical
    /// sync off, and the stock first-run picture. They are archived (seta), as the recommended
    /// settings were, so the loadout keeps them from then on and the launcher never sets them again.
    func loadoutDefaults(migrated: Bool, loadout: (String) -> String?) throws -> [(String, String)] {
        let launched = Set(try launchDvars(migrated: migrated).map { $0.0.lowercased() })
        var values = Self.firstRunPicture
        if migrated {
            let own = Dictionary(try dvars().map { ($0.0.lowercased(), $0.1) }, uniquingKeysWith: { $1 })
            let raw = loadout("in_rawmouse").map { $0 == "0" ? "0" : "1" } ?? own["m_rinput"] ?? "1"
            values = [("com_maxfps", own["com_maxfps"] ?? String(fps)), ("m_rinput", raw),
                      ("r_mode", own["r_mode"] ?? resolution), ("r_swapInterval", own["r_swapinterval"] ?? (vsync ? "1" : "0"))] + values
        }
        return values.filter { !launched.contains($0.0.lowercased()) && loadout($0.0) == nil }
    }
    func config() throws -> String { try dvars().map { "seta \($0.0) \"\($0.1)\"" }.joined(separator: "\n") + "\n" }
    func arguments() throws -> [String] { try dvars().flatMap { ["+set", $0.0, "\"\($0.1)\""] } }
    /// metal: the game about to start draws with Metal. Only then, and only below full size, is the render
    /// scale passed; a Full or OpenGL start gets exactly the command line it had before the setting existed.
    /// launcher.cfg is written without it (`launchConfig` passes false): the scale belongs to one start of
    /// one renderer, never to a file the game might execute and archive.
    func launchDvars(migrated: Bool, metal: Bool = false) throws -> [(String, String)] {
        let values = try dvars()
        return (migrated ? values.filter { Self.machineDvarNames.contains($0.0.lowercased()) } : values) + metalDvars(metal: metal)
    }
    func metalDvars(metal: Bool) -> [(String, String)] {
        guard metal else { return [] }
        var values: [(String, String)] = []
        if renderScale != 100 && Self.renderScales.contains(renderScale) {
            values.append(("r_renderScale", String(renderScale)))
            if sharperScaling { values.append(("r_metalFX", "1")) }
        }
        if hdrEnabled { values.append(("r_hdr", "1")) }
        return values
    }
    func launchConfig(migrated: Bool) throws -> String {
        try launchDvars(migrated: migrated).map { "seta \($0.0) \"\($0.1)\"" }.joined(separator: "\n") + "\n"
    }
}

enum ServerSort: String {
    case ping, players, name
    func sorted(_ servers: [GameServer], ascending: Bool) -> [GameServer] {
        // A comparison by name reads it without its colour codes; each name loses them once, not once per comparison.
        guard self == .name else { return servers.sorted { before($0, $1, ascending: ascending) } }
        return servers.map { ($0, QuakeColors.plain($0.name)) }
            .sorted { ascending ? Self.nameBefore($0, $1) : Self.nameBefore($1, $0) }.map(\.0)
    }
    private static func nameBefore(_ a: (GameServer, String), _ b: (GameServer, String)) -> Bool {
        let order = a.1.localizedStandardCompare(b.1)
        return order == .orderedSame ? a.0.address < b.0.address : order == .orderedAscending
    }
    func before(_ lhs: GameServer, _ rhs: GameServer, ascending: Bool) -> Bool {
        // Without a reply there are no players or ping to compare: those rows come last in either direction.
        if self != .name, lhs.hasReply != rhs.hasReply { return lhs.hasReply }
        let a = ascending ? lhs : rhs, b = ascending ? rhs : lhs
        switch self {
        case .players: if a.playerCount != b.playerCount { return a.playerCount < b.playerCount }
        case .name: return Self.nameBefore((a, QuakeColors.plain(a.name)), (b, QuakeColors.plain(b.name)))
        case .ping: if a.ping != b.ping { return a.ping < b.ping }
        }
        return a.address < b.address
    }
}

/// The newer release the last check found, kept so that the next opening offers it again without asking. Only the
/// list's own facts are kept: what can be installed is worked out again from them, and Install asks for the list
/// before anything is fetched, so a release taken back since is never installed. The Windows core keeps the same.
struct FoundUpdate: Codable, Equatable, Sendable {
    var version: String
    var link: String?
    var listedByGitHub = true
    /// Its file for this Mac and its checksums.
    var assets: [ReleaseAsset] = []
    var notes: [ReleaseNoteItem] = []

    /// nil when the list has nothing newer than `current`.
    init?(_ feed: ReleaseNotes.Feed, newerThan current: String) {
        guard let latest = feed.latestVersion, ReleaseNotes.isNewer(latest, than: current) else { return nil }
        version = latest; link = feed.latestURL?.absoluteString; listedByGitHub = feed.listedByGitHub; notes = feed.latestNotes
        assets = feed.latestAssets.filter { [AppUpdate.archiveName(latest), "SHA256SUMS"].contains($0.name) }
    }
    var offer: AppUpdate.Offer? { AppUpdate.offer(version: version, assets: assets, listedByGitHub: listedByGitHub) }
    var page: URL { ReleaseNotes.releaseLink(link).flatMap(URL.init(string:)) ?? AppUpdate.releases }
}

struct LauncherLibrary: Codable {
    var favorites: Set<String> = []
    var recent: [String] = []
    var cache: [GameServer] = []
    var cachedAt: Date? = nil
    // Addresses with no usable reply on the last completed public-list refresh.
    var silentAddresses: Set<String> = []
    var dispatches: [Dispatch] = []
    var dispatchesCheckedAt: Date? = nil
    /// The project’s news file as last fetched (NewsFeed), and its “what comes next” line.
    var news: [Dispatch] = []
    var newsNext: Dispatch? = nil
    var foundUpdate: FoundUpdate? = nil
    /// ship-home-library: when each recent server was last joined (Home's “Played yesterday at 21:14”).
    var played: [String: Date] = [:]
    // Keep the last name when a completed refresh drops an unanswered recent server from the public cache.
    var recentServerNames: [String: String] = [:]
    init() {}
    init(from decoder: Decoder) throws {
        let c = try decoder.container(keyedBy: CodingKeys.self)
        favorites = try c.decodeIfPresent(Set<String>.self, forKey: .favorites) ?? []
        recent = try c.decodeIfPresent([String].self, forKey: .recent) ?? []
        cache = try c.decodeIfPresent([GameServer].self, forKey: .cache) ?? []
        cachedAt = try c.decodeIfPresent(Date.self, forKey: .cachedAt)
        silentAddresses = (try? c.decodeIfPresent(Set<String>.self, forKey: .silentAddresses)) ?? []
        dispatches = Array((try c.decodeIfPresent([Dispatch].self, forKey: .dispatches) ?? []).prefix(5))
        dispatchesCheckedAt = try c.decodeIfPresent(Date.self, forKey: .dispatchesCheckedAt)
        news = Array(((try? c.decodeIfPresent([Dispatch].self, forKey: .news)) ?? []).prefix(5))
        newsNext = (try? c.decodeIfPresent(Dispatch.self, forKey: .newsNext)) ?? nil
        foundUpdate = (try? c.decodeIfPresent(FoundUpdate.self, forKey: .foundUpdate)) ?? nil
        // Older libraries have no dates; a damaged entry loses only the dates, never the library.
        let recent = recent
        played = ((try? c.decodeIfPresent([String: Date].self, forKey: .played)) ?? [:]).filter { recent.contains($0.key) }
        recentServerNames = ((try? c.decodeIfPresent([String: String].self, forKey: .recentServerNames)) ?? [:])
            .filter { recent.contains($0.key) && !$0.value.isEmpty }
    }
    mutating func joined(_ address: String) {
        recent.removeAll { $0 == address }; recent.insert(address, at: 0); recent = Array(recent.prefix(30))
        played[address] = Date(); played = played.filter { recent.contains($0.key) }
        recentServerNames = recentServerNames.filter { recent.contains($0.key) }
    }
    mutating func rememberRecentServerNames(_ observations: [GameServer]) {
        let addresses = Set(recent)
        for server in observations where addresses.contains(server.address) && server.hasReply {
            let name = server.name
            if name != server.address && !QuakeColors.plain(name).trimmingCharacters(in: .whitespacesAndNewlines).isEmpty {
                recentServerNames[server.address] = name
            }
        }
    }
    /// One server asked on its own answered. A saved one keeps the reply, so it still shows after a relaunch.
    mutating func recordReply(_ server: GameServer) {
        rememberRecentServerNames([server])
        silentAddresses.remove(server.address)
        if let index = cache.firstIndex(where: { $0.address == server.address }) { cache[index] = server }
        else if favorites.contains(server.address) || recent.contains(server.address) { cache.append(server) }
    }
    /// One server asked on its own didn't answer. An earlier reply, if any, stays.
    mutating func recordMissingReply(_ address: String) { silentAddresses.insert(address) }
    /// What a saved server's row says when there is no reply to show.
    func savedServerStatus(_ server: GameServer) -> String? {
        guard !server.hasReply else { return nil }
        if silentAddresses.contains(server.address) { return "Didn’t answer" }
        return recent.contains(server.address) ? "Joined by address" : "Not refreshed yet"
    }
    /// The details panel's sentence for the same server.
    func savedServerHelp(_ server: GameServer) -> String? {
        guard !server.hasReply else { return nil }
        return silentAddresses.contains(server.address) ? "It may be offline or busy. Join still tries to connect."
            : "Its name, map and players show here once it answers."
    }
}

/// Whom one refresh asks, and in which order: the saved servers, then each one a master names, and last the
/// servers that stayed silent the time before. Nobody is asked twice.
struct ServerRefreshQueue {
    /// Servers asked at the same time, and the least time between two of them. A server gets two short questions.
    static let window = 32
    static let spacing = Duration.milliseconds(15)
    private static let discoveredLimit = 2048
    private let silent: Set<String>
    private var next: [String] = [], last: [String] = []
    private var discovered = 0
    private(set) var addresses: Set<String> = []
    init(_ library: LauncherLibrary, shown: [GameServer]) {
        silent = library.silentAddresses
        add(library.favorites.union(library.recent).union((shown + library.cache).map(\.address)))
    }
    private mutating func add(_ found: Set<String>) {
        let new = found.subtracting(addresses).sorted()
        addresses.formUnion(new)
        next += new.filter { !silent.contains($0) }; last += new.filter { silent.contains($0) }
    }
    mutating func discover(_ found: [String]) {
        let new = Set(found).subtracting(addresses).sorted().prefix(Self.discoveredLimit - discovered)
        discovered += new.count
        add(Set(new))
    }
    /// `silentToo`: a master has answered (or none will), so the servers it names had their turn first.
    mutating func take(silentToo: Bool) -> String? {
        if !next.isEmpty { return next.removeFirst() }
        return silentToo && !last.isEmpty ? last.removeFirst() : nil
    }
}

// MARK: - ship-play: display-derived render sizes
/// Pixel dimensions, independent of AppKit points and the desktop's scaled backing.
struct DisplayResolution: Hashable, Comparable, Sendable {
    let width: Int
    let height: Int
    init(_ width: Int, _ height: Int) { self.width = width; self.height = height }
    init?(_ value: String) {
        let parts = value.split(separator: "x", omittingEmptySubsequences: false)
        guard parts.count == 2, let width = Int(parts[0]), let height = Int(parts[1]),
              (640...32768).contains(width), (480...32768).contains(height), value == "\(width)x\(height)" else { return nil }
        self.init(width, height)
    }
    var value: String { "\(width)x\(height)" }
    func fits(_ size: Self) -> Bool { width <= size.width && height <= size.height }
    static func < (lhs: Self, rhs: Self) -> Bool { lhs.width == rhs.width ? lhs.height < rhs.height : lhs.width < rhs.width }
}

enum DisplayResolutions {
    /// Matches MacPlatform_BuildModeNames. Mode sizes are display coordinates (as SDL reports them),
    /// while native is the native-flagged CoreGraphics mode's pixel size, never its scaled backing.
    static func offered(native: DisplayResolution, modes: [DisplayResolution]) -> [DisplayResolution] {
        let standard = [(640,480), (800,600), (1024,768), (1280,720), (1920,1080), (2560,1440),
                        (3008,1692), (3840,2160), (5120,2880), (6016,3384)].map(DisplayResolution.init)
        return Set(standard + modes + [native]).filter {
            $0.width >= 640 && $0.height >= 480 && $0.fits(native)
        }.sorted()
    }
    static func fitting(_ saved: String, in sizes: [DisplayResolution]) -> String {
        guard let requested = DisplayResolution(saved) else { return sizes.first?.value ?? "640x480" }
        return sizes.last(where: { $0.fits(requested) })?.value ?? sizes.first?.value ?? "640x480"
    }
    static func initial(native: DisplayResolution) -> String {
        native.fits(DisplayResolution(3840, 2160)) ? native.value : DisplayResolution(native.width / 2, native.height / 2).value
    }
}

// MARK: - ship-play: private, bounded game output
/// A serial reader drains both game streams without blocking the UI. Only complete, filtered lines reach disk.
/// A game's log is `logs/game-<time>-<id>.log` in the launcher's home; a hosted server's is
/// `logs/server-<time>-<id>.log` in that server's folder. The same limits hold for both.
/// Mutable state and the file handle belong to `queue`; the pipe is configured before Process.run().
final class GameSessionLog: @unchecked Sendable {
    static let sessionLimit = 10
    static let fileLimit = 4 * 1024 * 1024
    static let totalLimit = 20 * 1024 * 1024
    let url: URL
    let pipe = Pipe()
    private let queue = DispatchQueue(label: "CoD2Unbound.game-log", qos: .utility)
    private let handle: FileHandle
    private var source: DispatchSourceRead?
    private var pending = Data()
    private var droppingLine = false
    private var written = 0
    private var finished = false
    private var secrets: Set<String>
    /// Passwords read from lines of this log, and what finds them in the lines after.
    private var typed: Set<String> = [], typedWords: NSRegularExpression?

    /// The game's own log, in the launcher's home.
    convenience init(home: URL, password: String? = nil, now: Date = Date()) throws {
        try self.init(folder: home.appendingPathComponent("logs", isDirectory: true), prefix: "game", secrets: [password].compactMap { $0 }, now: now)
    }
    /// A log named `<prefix>-<time>-<id>.log` in `folder`. A line that holds one of `secrets` is not written.
    init(folder: URL, prefix: String, secrets: [String], now: Date = Date()) throws {
        self.secrets = Set(secrets.filter { !$0.isEmpty })
        try FileManager.default.createDirectory(at: folder.deletingLastPathComponent(), withIntermediateDirectories: true)
        if mkdir(folder.path, 0o700) != 0 && errno != EEXIST { throw NSError(domain: NSPOSIXErrorDomain, code: Int(errno)) }
        let directory = open(folder.path, O_RDONLY | O_DIRECTORY | O_NOFOLLOW)
        guard directory >= 0 else { throw NSError(domain: NSPOSIXErrorDomain, code: Int(errno)) }
        defer { close(directory) }
        guard fchmod(directory, 0o700) == 0 else { throw NSError(domain: NSPOSIXErrorDomain, code: Int(errno)) }
        let formatter = ISO8601DateFormatter()
        formatter.formatOptions = [.withInternetDateTime, .withFractionalSeconds]
        let timestamp = formatter.string(from: now).replacingOccurrences(of: ":", with: "-")
        let name = "\(prefix)-\(timestamp)-\(UUID().uuidString.prefix(8)).log"
        url = folder.appendingPathComponent(name)
        let fd = openat(directory, name, O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0o600)
        guard fd >= 0 else { throw NSError(domain: NSPOSIXErrorDomain, code: Int(errno)) }
        handle = FileHandle(fileDescriptor: fd, closeOnDealloc: true)
        Self.prune(folder: folder, prefix: prefix, keeping: url)
        // Foundation resets signal dispositions on spawn. This descriptor flag survives dup/exec:
        // quitting or force-quitting the launcher must not kill the game with SIGPIPE.
        guard fcntl(pipe.fileHandleForWriting.fileDescriptor, F_SETNOSIGPIPE, 1) == 0 else {
            throw NSError(domain: NSPOSIXErrorDomain, code: Int(errno))
        }
        let input = pipe.fileHandleForReading.fileDescriptor
        _ = fcntl(input, F_SETFL, fcntl(input, F_GETFL) | O_NONBLOCK)
        let reader = DispatchSource.makeReadSource(fileDescriptor: input, queue: queue)
        source = reader
        reader.setEventHandler { [weak self] in self?.drain() }
        reader.resume()
    }
    /// Call immediately after Process.run(), also on its failure path, so EOF isn't held open by the launcher.
    func closeParentWriter() { try? pipe.fileHandleForWriting.close() }
    func protect(password: String?) {
        guard let password, !password.isEmpty else { return }
        queue.sync { _ = secrets.insert(password) }
    }
    func finish() {
        closeParentWriter()
        queue.sync {
            guard !finished else { return }
            drain()
            if !pending.isEmpty && !droppingLine { writeLine(pending) }
            pending.removeAll(); finished = true
            source?.cancel(); source = nil
            try? pipe.fileHandleForReading.close()
            try? handle.close()
        }
    }
    deinit { finish() }
    private func drain() {
        guard !finished else { return }
        var bytes = [UInt8](repeating: 0, count: 8192)
        while true {
            let count = read(pipe.fileHandleForReading.fileDescriptor, &bytes, bytes.count)
            if count <= 0 { return }
            for byte in bytes.prefix(count) {
                if byte == 10 {
                    if droppingLine { writeLine(Data("[Long output line omitted]".utf8)) }
                    else { writeLine(pending) }
                    pending.removeAll(keepingCapacity: true); droppingLine = false
                } else if !droppingLine {
                    if pending.count < 16_384 { pending.append(byte) }
                    else { pending.removeAll(keepingCapacity: true); droppingLine = true }
                }
            }
        }
    }
    private func writeLine(_ bytes: Data) {
        guard written < Self.fileLimit else { return }
        let text = String(decoding: bytes, as: UTF8.self)
        let found = Self.passwords(setIn: text).subtracting(typed)
        // More than any player types; only a server's chat could ask for more.
        if !found.isEmpty, typed.count < 200 {
            typed.formUnion(found)
            typedWords = Self.secretWords(typed)
        }
        let known = [text, Self.withoutColours(text)].contains { line in
            typedWords?.firstMatch(in: line, range: NSRange(line.startIndex..., in: line)) != nil
        }
        let line = (known ? Self.privateMark : Self.filtered(text, secrets: secrets)) + "\n"
        let data = Data(line.utf8)
        if written + data.count > Self.fileLimit - 64 {
            try? handle.write(contentsOf: Data("[Session log reached its 4 MiB limit; later output omitted.]\n".utf8))
            written = Self.fileLimit
        } else {
            try? handle.write(contentsOf: data); written += data.count
        }
    }
    private static let privateMark = "[Private connection or key details omitted]"
    private static let settingPassword: [NSRegularExpression] = {
        let name = "(?:g_password|rcon_password|rconPassword|sv_privatePassword|password)"
        let value = #"(?:"([^"]*)"|([^\s;"][^;"]*))"#
        return [#"\bset[asu]?\s+\#(name)\s+\#(value)"#,
                #"\brcon\s+login\s+(?:"([^"]*)"|([^\s;"]+))"#,
                // What the player types follows a "]"; the setting's name alone is a command.
                #"(?:^\]|^\].*?[;"])\s*[/\\]?\#(name)\s+\#(value)"#,
                // What the game answers when only the name is typed.
                #""\#(name)" is:\s*"(.*?)(?:\^7)?" default:"#].map { try! NSRegularExpression(pattern: $0, options: .caseInsensitive) }
    }()
    /// The passwords a log line sets or shows. The Windows launcher's GameSessionLog.PasswordsSetIn has the same patterns.
    static func passwords(setIn line: String) -> Set<String> {
        guard ["password", "login"].contains(where: { line.range(of: $0, options: .caseInsensitive) != nil }) else { return [] }
        var result: Set<String> = []
        for pattern in settingPassword {
            for match in pattern.matches(in: line, range: NSRange(line.startIndex..., in: line)) {
                for group in 1..<match.numberOfRanges {
                    guard let range = Range(match.range(at: group), in: line) else { continue }
                    let value = line[range].trimmingCharacters(in: .whitespaces)
                    if !value.isEmpty { result.insert(value) }
                }
            }
        }
        return result
    }
    /// A one- or two-letter password would take half a log with it and gives nothing away on its own; one of
    /// up to five letters counts as a whole word.
    static func secretWords(_ secrets: Set<String>) -> NSRegularExpression? { anyOf(secrets.filter { $0.count > 2 }, wholeWords: { $0.count < 6 }) }
    /// Any of `words`, in any case, longest first. The engine writes a letter outside ASCII as one Windows
    /// byte, which a log read as UTF-8 shows as a replacement mark, so those match too.
    static func anyOf(_ words: Set<String>, wholeWords: (String) -> Bool) -> NSRegularExpression? {
        let patterns = words.filter { !$0.isEmpty }.sorted { ($0.count, $0) > ($1.count, $1) }.map { word -> String in
            let body = word.map { $0.isASCII ? NSRegularExpression.escapedPattern(for: String($0)) : "(?:\(NSRegularExpression.escapedPattern(for: String($0)))|\\x{FFFD}+)" }.joined()
            guard wholeWords(word) else { return body }
            func edge(_ character: Character?) -> Bool { character.map { $0.isLetter || $0.isNumber } ?? false }
            return (edge(word.first) ? "(?<![\\p{L}\\p{N}])" : "") + body + (edge(word.last) ? "(?![\\p{L}\\p{N}])" : "")
        }
        return patterns.isEmpty ? nil : try? NSRegularExpression(pattern: patterns.joined(separator: "|"), options: .caseInsensitive)
    }
    static func filtered(_ line: String, secrets: Set<String> = []) -> String {
        // Colour codes can sit inside a password, key or address; look at the text without them too.
        let plain = withoutColours(line)
        if CrashReporting.carriesConnectionDetails(line) || secrets.contains(where: { line.contains($0) || plain.contains($0) })
            || CrashReporting.containsKey(line) || CrashReporting.containsKey(plain) {
            return privateMark
        }
        return (try? CrashReporting.redact(line)) ?? "[Private details omitted]"
    }
    static func withoutColours(_ text: String) -> String {
        text.contains("^") ? text.replacingOccurrences(of: "\\^[0-9]", with: "", options: .regularExpression) : text
    }
    /// The line without its addresses. One split by colour codes counts, and its line then loses them.
    static func hidingAddresses(_ line: String) -> String {
        let plain = withoutColours(line), hidden = withoutAddresses(plain)
        return hidden == plain ? line : hidden
    }
    /// Server, master and local addresses and links become "[address omitted]"; the connection lines
    /// around them stay, so a map change or join can still be followed in the log.
    /// Four single digits (CoD2x 1.4.6.8) are a version number, not an address.
    static func withoutAddresses(_ text: String) -> String {
        let omitted = "[address omitted]"
        var result = text
        let patterns = [
            "[A-Za-z][A-Za-z0-9+.-]*://[^\\s\"'<>]+",
            "^[^\\s]+(?= resolved to )",
            "\\[[0-9A-Fa-f:.]*:[0-9A-Fa-f:.]*(?:%[A-Za-z0-9]+)?\\](?::[0-9]{1,5})?",
            "(?<![0-9A-Za-z.])[0-9]{1,3}(?:\\.[0-9]{1,3}){3}:[0-9]{1,5}(?![0-9])",
            "(?<![0-9A-Za-z.])(?![0-9]\\.[0-9]\\.[0-9]\\.[0-9](?!\\.?[0-9]))[0-9]{1,3}(?:\\.[0-9]{1,3}){3}(?!\\.?[0-9])",
            // An IPv6 address without brackets: eight groups, or fewer around a "::" with a digit somewhere. A time of day is neither.
            "(?<![\\w:])(?:(?:[0-9A-Fa-f]{1,4}:){7}[0-9A-Fa-f]{1,4}|(?=[0-9A-Fa-f:]*[0-9])(?:[0-9A-Fa-f]{1,4}:){1,7}:(?:[0-9A-Fa-f]{1,4}(?::[0-9A-Fa-f]{1,4}){0,6})?)(?:%[A-Za-z0-9]+)?(?![\\w:])",
        ]
        for pattern in patterns {
            result = result.replacingOccurrences(of: pattern, with: omitted, options: .regularExpression)
        }
        return result
    }
    static func files(home: URL) -> [URL] { files(folder: home.appendingPathComponent("logs"), prefix: "game") }
    /// The logs with this prefix, newest first.
    static func files(folder: URL, prefix: String) -> [URL] {
        guard let facts = try? folder.resourceValues(forKeys: [.isSymbolicLinkKey]), facts.isSymbolicLink != true else { return [] }
        return ((try? FileManager.default.contentsOfDirectory(at: folder, includingPropertiesForKeys: [.isRegularFileKey, .isSymbolicLinkKey, .fileSizeKey])) ?? []).filter {
            guard $0.lastPathComponent.hasPrefix(prefix + "-"), $0.pathExtension == "log",
                  let facts = try? $0.resourceValues(forKeys: [.isRegularFileKey, .isSymbolicLinkKey]) else { return false }
            return facts.isRegularFile == true && facts.isSymbolicLink != true
        }.sorted { $0.lastPathComponent > $1.lastPathComponent }
    }
    static func latest(home: URL) -> URL? { files(home: home).first }
    static func latest(folder: URL, prefix: String) -> URL? { files(folder: folder, prefix: prefix).first }
    private static func prune(folder: URL, prefix: String, keeping current: URL) {
        var count = 1, bytes = fileLimit // Reserve the new session's full allowance while it is running.
        for file in files(folder: folder, prefix: prefix) where file.lastPathComponent != current.lastPathComponent {
            let size = (try? file.resourceValues(forKeys: [.fileSizeKey]).fileSize) ?? 0
            if count >= sessionLimit || size > totalLimit - bytes { try? FileManager.default.removeItem(at: file) }
            else { count += 1; bytes += size }
        }
    }
}

// MARK: - Local campaign

enum CampaignChoice: Sendable {
    case resume
    case new(Int)
    case mission(Int, Int)
}

struct CampaignProgress: Decodable, Sendable {
    struct Mission: Decodable, Sendable {
        let title, chapter: String
        let unlocked: Bool
        let rank: Int
    }
    let missions: [Mission]
    let resume: Int?
    let skill: Int
    let saved: Int64
    let checkpoint: Bool
    let revision: Int64?

    static let newGameLabel = "New Game"
    static let missionSelectLabel = "Mission Select"
    var homeTitle: String { resume == nil ? Self.newGameLabel : "Continue your campaign" }

    static let difficulties = ["Recruit", "Regular", "Hardened", "Veteran"]
    static let descriptions = ["For your first campaign.", "For a steady challenge.",
                               "For experienced players.", "The toughest fights."]

    var valid: Bool {
        guard missions.count == 27, missions[0].unlocked, Self.difficulties.indices.contains(skill),
              (0...253402300799).contains(saved), !checkpoint || resume != nil, checkpoint == (revision != nil),
              resume.map({ (0...missions.count).contains($0) }) ?? true else { return false }
        if let revision, revision < 0 || revision / 1_000_000_000 != saved { return false }
        return missions.allSatisfy {
            (0...4).contains($0.rank) && !$0.title.isEmpty && !$0.chapter.isEmpty &&
            $0.title.utf8.count <= 512 && $0.chapter.utf8.count <= 512
        }
    }

    func arguments(_ choice: CampaignChoice) -> [String]? {
        var confirmation: [String] = []
        if requiresWarning(choice) {
            guard let revision else { return nil }
            confirmation = ["--replace", String(revision)]
        }
        switch choice {
        case .resume:
            return resume == nil ? nil : ["--campaign", "continue"]
        case .new(let difficulty):
            guard Self.difficulties.indices.contains(difficulty) else { return nil }
            return ["--campaign", "new", "--skill", String(difficulty)] + confirmation
        case .mission(let index, let difficulty):
            guard missions.indices.contains(index), missions[index].unlocked,
                  Self.difficulties.indices.contains(difficulty) else { return nil }
            return ["--campaign", "select", "--mission", String(index), "--skill", String(difficulty)] + confirmation
        }
    }

    func requiresWarning(_ choice: CampaignChoice) -> Bool {
        if case .resume = choice { return false }
        return checkpoint
    }
}

enum CampaignAccess: Sendable {
    case ready(CampaignProgress), missing, damaged, version, content, unavailable
    private struct Header: Decodable { let version: Int; let state: String }

    static func enabled(_ environment: [String: String]) -> Bool {
        environment["COD2_UNBOUND_CAMPAIGN"] == "1"
    }

    static func read(_ data: Data) -> Self {
        let decoder = JSONDecoder()
        guard data.count <= 65536, let header = try? decoder.decode(Header.self, from: data),
              header.version == 1 else { return .unavailable }
        switch header.state {
        case "missing": return .missing
        case "damaged": return .damaged
        case "version": return .version
        case "content": return .content
        case "ready":
            guard let progress = try? decoder.decode(CampaignProgress.self, from: data),
                  progress.valid else { return .unavailable }
            return .ready(progress)
        default: return .unavailable
        }
    }

    var state: String {
        switch self {
        case .ready: "ready"
        case .missing: "missing"
        case .damaged: "damaged"
        case .version: "version"
        case .content: "content"
        case .unavailable: "unavailable"
        }
    }
}
