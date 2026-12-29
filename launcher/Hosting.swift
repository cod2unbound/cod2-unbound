import Foundation

// Servers › Hosting: a server the person runs on this Mac, or writes out for another machine. This
// file holds what can be decided without running anything: the saved form, the server.cfg it becomes,
// the launch arguments and the export. The process, downloads and windows are in HostingModel.swift.

struct HostedServer: Codable, Identifiable, Equatable, Sendable {
    /// Who can join: people on the local network (the engine's `dedicated 1`, no heartbeats), or
    /// anyone, with the server listed on the public masters (`dedicated 2`).
    enum Reach: String, Codable, CaseIterable, Sendable {
        case network, listed
        var title: String { self == .network ? "My Network" : "The Internet" }
        var detail: String {
            self == .network ? "Macs and PCs on the same network." : "Listed publicly once your router lets players in."
        }
    }
    enum Rules: String, Codable, CaseIterable, Sendable {
        case open = "public", zpam
        var title: String { self == .open ? "Public" : "Competitive · zPAM" }
        var detail: String { self == .open ? "The game’s own rules, for casual play." : "Match rules, ready-up and strict settings for every player." }
    }
    var id: String
    var name: String
    var engine: GameEngine
    var reach: Reach
    var players: Int
    var joinPassword: String
    var adminPassword: String
    var rules: Rules
    var gameType: String
    var friendlyFire: Bool
    var voiceChat = false
    /// zPAM's own name for the format (`pam_mode`), with the game type it belongs to.
    var matchMode: String
    var maps: [String]
    var port: Int
    /// The mod folder the server starts with (`fs_game`), one the host added in Custom files; empty for none.
    var mod: String = ""
    /// With custom files on the server: whether players who lack them may download them from it.
    var allowDownload: Bool = true
    /// An optional web address players download the custom files from instead (`sv_wwwBaseURL`).
    var downloadAddress: String = ""
    static let defaultPort = 28960
    static func new(id: String = UUID().uuidString.lowercased(), name: String = "My Server", engine: GameEngine = .cod2x) -> HostedServer {
        HostedServer(id: id, name: name, engine: engine, reach: .network, players: 12, joinPassword: "", adminPassword: Self.password(),
                     rules: .open, gameType: "tdm", friendlyFire: false, matchMode: "sd:comp", maps: ["mp_toujane", "mp_carentan", "mp_burgundy"], port: defaultPort)
    }
    /// Sixteen letters and digits from the system's generator, without the ones that read alike.
    static func password() -> String {
        let alphabet = Array("abcdefghjkmnpqrstuvwxyz23456789")
        var generator = SystemRandomNumberGenerator()
        return String((0..<16).map { _ in alphabet.randomElement(using: &generator)! })
    }
    /// zPAM's version for this server's game: 4.x needs CoD2x, 3.36 is the last for the original 1.3.
    var zpamLine: ZPAMLine { engine == .cod2x ? .four : .three }
}

extension HostedServer {
    /// Reads a saved server. Lists saved before custom files (0.5.1 and older) have no mod or download
    /// keys: those servers get no mod, downloads on and no web address, and start as before.
    init(from decoder: Decoder) throws {
        let values = try decoder.container(keyedBy: CodingKeys.self)
        id = try values.decode(String.self, forKey: .id)
        name = try values.decode(String.self, forKey: .name)
        engine = try values.decode(GameEngine.self, forKey: .engine)
        reach = try values.decode(Reach.self, forKey: .reach)
        players = try values.decode(Int.self, forKey: .players)
        joinPassword = try values.decode(String.self, forKey: .joinPassword)
        adminPassword = try values.decode(String.self, forKey: .adminPassword)
        rules = try values.decode(Rules.self, forKey: .rules)
        gameType = try values.decode(String.self, forKey: .gameType)
        friendlyFire = try values.decode(Bool.self, forKey: .friendlyFire)
        voiceChat = try values.decodeIfPresent(Bool.self, forKey: .voiceChat) ?? false
        matchMode = try values.decode(String.self, forKey: .matchMode)
        maps = try values.decode([String].self, forKey: .maps)
        port = try values.decode(Int.self, forKey: .port)
        mod = try values.decodeIfPresent(String.self, forKey: .mod) ?? ""
        allowDownload = try values.decodeIfPresent(Bool.self, forKey: .allowDownload) ?? true
        downloadAddress = try values.decodeIfPresent(String.self, forKey: .downloadAddress) ?? ""
    }
}

extension HostedServer {
    /// The ports the game's own local-network list asks (the engine's CL_LocalServers_f): the original
    /// 1.3 looks at four, CoD2x at thirty-two. A server on any other port is joined by its address.
    var listedPorts: ClosedRange<Int> { engine == .cod2x ? 28960...28991 : 28960...28963 }
    var inLocalList: Bool { listedPorts.contains(port) }
}

/// Whether a public server shows up in the public list. It proves that the list reached the server, not that
/// everybody can, and the words say no more than that. The list also shows which port the router gives the
/// server, which can be another one than its own.
struct HostingLookup: Equatable, Sendable {
    enum State: String, Sendable { case looking, seen, notSeen, noAnswer }
    var state: State = .looking
    /// When the list was last asked.
    var at: Date?
    /// The address on the internet, once known. Without one there is nothing to look for, and no code to give.
    var address: String?

    /// The page looks again this often, and a server that hasn't run this long yet may still be on its way in.
    static let interval: TimeInterval = 180

    /// What the lists said. `own` is this computer's address on the internet, `others` the ports of its other
    /// servers, whose entries say nothing about this one. `answered` is whether a list came whole.
    static func result(own: String?, port: Int, others: Set<Int>, listed: [String], answered: Bool, runningFor: TimeInterval, at: Date) -> HostingLookup {
        guard let own else { return HostingLookup(state: .noAnswer, at: at) }
        if let found = find(own: own, port: port, others: others, in: listed) { return HostingLookup(state: .seen, at: at, address: found) }
        guard answered else { return HostingLookup(state: .noAnswer, at: at) }
        return HostingLookup(state: runningFor < interval ? .looking : .notSeen, at: at, address: "\(own):\(port)")
    }
    /// The entry of this server: its own port, or the one other port at this address that no other server here has.
    /// With several such ports the list doesn't say which is whose.
    static func find(own: String, port: Int, others: Set<Int>, in listed: [String]) -> String? {
        let ports = Set(listed.compactMap { entry -> Int? in
            let parts = entry.split(separator: ":")
            return parts.count == 2 && parts[0] == own ? Int(parts[1]) : nil
        })
        if ports.contains(port) { return "\(own):\(port)" }
        let left = ports.subtracting(others)
        return left.count == 1 ? "\(own):\(left.first!)" : nil
    }

    func title(time: String) -> String {
        switch state {
        case .looking: "Looking in the public list…"
        case .seen: "Seen in the public list at \(time)"
        case .notSeen: "Not seen in the public list at \(time)"
        case .noAnswer: "The public list didn’t answer at \(time)"
        }
    }
    func detail(port: Int) -> String {
        switch state {
        case .looking: "A server that has just started can take a few minutes to appear. Only the list is asked."
        case .seen: "The list reached your server. That doesn’t mean every friend can: ask one to try."
        case .notSeen: "Friends on the internet may not get in. Look at these first:"
        case .noAnswer: "That says nothing about your server. Your internet address and its code appear here when the list answers. Your router has to pass UDP port \(port) to this Mac."
        }
    }
    /// What a host can look at when the server isn't in the list. The first one has the guide's link.
    static func steps(port: Int, local: String?) -> [String] {
        ["Your router has to pass UDP port \(port) to this Mac\(local.map { ", \($0)" } ?? "").",
         "If macOS asks whether the server may accept incoming connections, choose Allow.",
         "A server that has just started can take a few minutes to appear."]
    }
    static let networkTitle = "Only on your network"
    static let networkDetail = "This server isn’t in the public list, so there is nothing to look up. To let friends in over the internet, choose The Internet under Who can join."
}

/// Where an address of a server holds, and what VoiceOver calls the buttons that copy it and its code.
enum HostingPlace: CaseIterable {
    case internet, network
    private var name: String { self == .internet ? "the internet" : "your network" }
    func copyCode(_ code: String) -> String { "Copy the join code for \(name), \(code)" }
    func copyAddress(_ address: String) -> String { "Copy the address on \(name), \(address)" }
}

/// The stock game types, and zPAM's match formats as its server.cfg names them.
enum HostingCatalog {
    static let gameTypes: [(id: String, title: String)] = [("tdm", "Team Deathmatch"), ("dm", "Deathmatch"), ("sd", "Search & Destroy"),
                                                           ("ctf", "Capture the Flag"), ("hq", "Headquarters")]
    /// A stock game type's name, or a mod's own made readable from its script's name.
    static func gameTypeTitle(_ id: String) -> String { gameTypes.first { $0.id == id }?.title ?? (id.isEmpty ? id : HostingCustom.tidy(id)) }
    /// `gametype:pam_mode`, in the order the menu shows them.
    static let matchModes: [(id: String, title: String)] = [
        ("sd:comp", "Search & Destroy · match"), ("sd:comp_mr15", "Search & Destroy · first to 16"), ("sd:comp_mr10", "Search & Destroy · first to 11"),
        ("sd:comp_2v2", "Search & Destroy · 2 v 2"), ("sd:comp_rifle", "Search & Destroy · rifles only"), ("sd:comp_lan", "Search & Destroy · LAN"),
        ("tdm:comp", "Team Deathmatch · match"), ("dm:comp", "Deathmatch · match"), ("ctf:comp", "Capture the Flag · match"), ("hq:comp", "Headquarters · match"),
        ("sd:pub", "Search & Destroy · public rules")]
    static func matchModeTitle(_ id: String) -> String { matchModes.first { $0.id == id }?.title ?? id }
    /// The server guide's part about letting players in from the internet.
    static let portGuide = URL(string: "https://github.com/cod2unbound/cod2-unbound/blob/main/docs/server.md#letting-players-in-from-the-internet")!
    /// The server guide's part about custom maps, mods and the web address for downloads.
    static let customGuide = URL(string: "https://github.com/cod2unbound/cod2-unbound/blob/main/docs/server.md#custom-maps-and-mods")!
    /// The server guide's part about Wi-Fi pauses.
    static let wifiGuide = URL(string: "https://github.com/cod2unbound/cod2-unbound/blob/main/docs/server.md#wi-fi-players-who-freeze-and-jump")!
    /// zPAM plays its own corrected copies of stock maps, named like `mp_toujane_fix`; this is the stock name.
    static func stockMap(_ name: String) -> String { name.hasSuffix("_fix") ? String(name.dropLast(4)) : name }
    /// The maps both versions ship with.
    static let maps = ["mp_breakout", "mp_brecourt", "mp_burgundy", "mp_carentan", "mp_dawnville", "mp_decoy", "mp_downtown", "mp_farmhouse",
                       "mp_harbor", "mp_leningrad", "mp_matmata", "mp_railyard", "mp_rhine", "mp_toujane", "mp_trainstation"]
}

/// The two lines of zPAM, each with the release asset that carries it.
enum ZPAMLine: String, Codable, Sendable {
    case four, three
    /// `zpam412.zip`, `zpam336.zip`: the digits are the version.
    var assetPattern: String { self == .four ? #"^zpam4\d{2}\.zip$"# : #"^zpam3\d{2}\.zip$"# }
    var game: String { self == .four ? "CoD2x" : "the original 1.3" }
    /// “zpam412.zip” → “4.12”.
    static func version(asset: String) -> String? {
        let digits = asset.filter(\.isNumber)
        guard asset.lowercased().hasPrefix("zpam"), digits.count == 3 else { return nil }
        return "\(digits.prefix(1)).\(digits.dropFirst())"
    }
}

/// One downloadable zPAM, as GitHub's release listing describes it.
struct ZPAMRelease: Equatable, Sendable {
    let version: String
    let asset: String
    let url: URL
    let bytes: Int
    /// Lower-case hex SHA-256 from the release's own `digest`.
    let sha256: String

    static let releasesURL = URL(string: "https://api.github.com/repos/eyza-cod2/zpam3/releases?per_page=30")!
    static let projectURL = URL(string: "https://github.com/eyza-cod2/zpam3")!
    /// The newest release that carries this line's archive with a published checksum. Anything
    /// without a checksum, or served from somewhere other than GitHub's release downloads, is skipped.
    static func newest(_ line: ZPAMLine, in listing: Data) -> ZPAMRelease? {
        guard let releases = try? JSONSerialization.jsonObject(with: listing) as? [[String: Any]] else { return nil }
        for release in releases where release["draft"] as? Bool != true && release["prerelease"] as? Bool != true {
            for asset in release["assets"] as? [[String: Any]] ?? [] {
                guard let name = asset["name"] as? String, name.range(of: line.assetPattern, options: .regularExpression) != nil,
                      let version = ZPAMLine.version(asset: name),
                      let link = (asset["browser_download_url"] as? String).flatMap(URL.init(string:)),
                      link.scheme == "https", link.host == "github.com", link.path.hasPrefix("/eyza-cod2/zpam3/releases/download/"),
                      let bytes = asset["size"] as? Int, (1...1_073_741_824).contains(bytes),
                      let digest = asset["digest"] as? String, digest.hasPrefix("sha256:") else { continue }
                let hex = String(digest.dropFirst(7)).lowercased()
                guard hex.count == 64, hex.allSatisfy({ $0.isHexDigit }) else { continue }
                return ZPAMRelease(version: version, asset: name, url: link, bytes: bytes, sha256: hex)
            }
        }
        return nil
    }
}

enum HostingConfig {
    /// The file the launcher writes and the server runs. The game looks for a config in the mod's folder
    /// before main, and many mods carry a sample server.cfg: a name of the launcher's own keeps the
    /// host's settings the ones the server runs.
    static let configName = "unbound_server.cfg"

    // Publish the effective setting in the server's status response as well as applying it.
    private static func setCommand(_ name: String, _ command: String = "set") -> String {
        name == "sv_allowDownload" ? "sets" : command
    }

    /// Another port for this server: the first free one the game's local list asks, so friends still
    /// see it there; when none is free, the first free one above its own.
    static func otherPort(for server: HostedServer, free: (Int) -> Bool) -> Int {
        server.listedPorts.first { $0 != server.port && free($0) } ?? (server.port + 1...server.port + 50).first(where: free) ?? server.port + 1
    }
    /// A value as it can stand between quotes in a config: no quotes, semicolons, line breaks or
    /// control characters, and nothing that would start a comment.
    static func safe(_ value: String, limit: Int = 128) -> String {
        var text = String(value.unicodeScalars.filter { $0.value >= 32 && $0.value != 127 && $0 != "\"" && $0 != ";" && $0.value < 256 })
        while text.contains("//") { text = text.replacingOccurrences(of: "//", with: "/") }
        return String(text.trimmingCharacters(in: .whitespaces).prefix(limit))
    }
    /// A password as the game can take it on one line: also without spaces, which end a console word.
    static func password(_ value: String) -> String { safe(value, limit: 32).filter { $0 != " " } }
    static func validMap(_ name: String) -> Bool {
        !name.isEmpty && name.count <= 64 && name.allSatisfy { $0.isASCII && ($0.isLetter || $0.isNumber || $0 == "_") }
    }
    /// The mod a server starts with: the one chosen, under the game's own rules, when its folder is there.
    /// zPAM rules decide the mod themselves.
    static func activeMod(_ server: HostedServer, _ content: HostedContent) -> HostedFile? {
        server.rules == .open ? content.mod(server.mod) : nil
    }
    /// The mod chosen for a server isn't in its folder any more: the server can't start with it.
    static func modMissing(_ server: HostedServer, _ content: HostedContent) -> Bool {
        server.rules == .open && !server.mod.isEmpty && content.mod(server.mod) == nil
    }
    /// The maps of the custom files that this server can play: every map archive's, and the mod's own.
    static func customMaps(_ server: HostedServer, _ content: HostedContent) -> [(map: String, file: String)] {
        let sources = content.mapArchives + (activeMod(server, content).map { [$0] } ?? [])
        var seen = Set(HostingCatalog.maps), result: [(String, String)] = []
        for file in sources { for map in file.maps where seen.insert(map.lowercased()).inserted { result.append((map, file.name)) } }
        return result
    }
    /// The rotation as the server plays it: names the game can take, and, once the server's files are
    /// known, only maps it has (a custom map whose archive was removed is left out).
    static func maps(_ server: HostedServer, content: HostedContent? = nil) -> [String] {
        var maps = server.maps.filter(validMap)
        if let content {
            let known = Set(HostingCatalog.maps + customMaps(server, content).map { $0.map.lowercased() })
            maps = maps.filter { known.contains($0.lowercased()) || known.contains(HostingCatalog.stockMap($0.lowercased())) }
        }
        return maps.isEmpty ? ["mp_toujane"] : maps
    }
    /// The game types a server offers: the stock five, then the running mod's own.
    static func gameTypes(_ server: HostedServer, _ content: HostedContent) -> [String] {
        HostingCatalog.gameTypes.map(\.id) + (activeMod(server, content)?.gameTypes ?? [])
    }
    static func gameType(_ server: HostedServer, content: HostedContent = .none) -> String {
        let type = server.rules == .zpam ? String(server.matchMode.split(separator: ":").first ?? "sd") : server.gameType
        return gameTypes(server, content).contains(type) ? type : "tdm"
    }
    static func pamMode(_ server: HostedServer) -> String {
        let mode = server.matchMode.split(separator: ":").dropFirst().first.map(String.init) ?? "comp"
        return mode.allSatisfy { $0.isASCII && ($0.isLetter || $0.isNumber || $0 == "_") } && !mode.isEmpty ? mode : "comp"
    }

    /// The lines this server decides, each with the comment that explains it. `passwords` false
    /// writes CHANGE_ME where a password goes, for a file that will be handed to someone else.
    /// `content` is what the server has on disk; without it the server is written as having no custom files.
    static func lines(_ server: HostedServer, passwords: Bool = true, content: HostedContent = .none) -> [(name: String, value: String, comment: String)] {
        let type = gameType(server, content: content), maps = maps(server, content: content)
        let join = passwords ? password(server.joinPassword) : (password(server.joinPassword).isEmpty ? "" : "CHANGE_ME")
        let admin = passwords ? password(server.adminPassword) : "CHANGE_ME"
        var lines: [(String, String, String)] = [
            ("sv_hostname", safe(server.name, limit: 64), "The name players see in the server list"),
            ("sv_maxclients", String(min(64, max(2, server.players))), "How many players can be on the server at once"),
            ("sv_voice", server.engine == .original && server.voiceChat ? "1" : "0", "Voice chat for Original 1.3 players"),
            ("g_password", join, "Password to join, empty for an open server"),
            ("rcon_password", admin, "Admin password, for controlling the server from inside the game. Empty turns that off"),
            ("g_gametype", type, "Game type: \(HostingCatalog.gameTypeTitle(type))"),
        ]
        if server.rules == .zpam {
            lines.append(("pam_mode", pamMode(server), "zPAM’s match format: \(HostingCatalog.matchModeTitle(server.matchMode))"))
            lines.append(("sv_wwwDownload", "1", "Players’ games fetch zPAM and its maps over the web"))
            lines.append(("sv_wwwBaseURL", "http://cod2x.me/zpam", "Where they fetch them from, zPAM’s own default"))
            // The host's own files: a player's game asks zPAM's address first, then falls back to this server.
            if !content.isEmpty {
                lines.append(("sv_allowDownload", server.allowDownload ? "1" : "0",
                              server.allowDownload ? "Players who lack this server’s custom files download them from it" : "The server doesn’t send its custom files to players"))
            }
        } else {
            lines.append(("scr_friendlyfire", server.friendlyFire ? "1" : "0", "Friendly fire: 1 on, 0 off"))
            lines.append(("sv_pure", "1", "Players must have the same game files as the server"))
            if content.isEmpty {
                lines.append(("sv_allowDownload", "0", "The server doesn’t send files to players"))
            } else if server.allowDownload {
                lines.append(("sv_allowDownload", "1", "Players who lack this server’s custom files download them from it"))
                if let address = HostingDownloads.check(server.downloadAddress).address {
                    lines.append(("sv_wwwDownload", "1", "Players’ games fetch the custom files from a web address"))
                    lines.append(("sv_wwwBaseURL", address, "The address. Each file is under it in its own folder, as main/name.iwd"))
                } else {
                    lines.append(("sv_wwwDownload", "0", "The server sends the custom files itself"))
                }
            } else {
                lines.append(("sv_allowDownload", "0", "The server doesn’t send its custom files to players"))
                lines.append(("sv_wwwDownload", "0", "Nor does it send players to a web address for them"))
            }
        }
        lines.append(("sv_maprotation", maps.map { server.rules == .zpam ? "map \($0)" : "gametype \(type) map \($0)" }.joined(separator: " "), "Maps, in order"))
        lines.append(("g_log", "games_mp.log", "The game’s own log of joins, kills and rounds"))
        return lines
    }

    /// A complete server.cfg for a server with public rules.
    static func serverConfig(_ server: HostedServer, passwords: Bool = true, content: HostedContent = .none) -> String {
        var text = "// \(safe(server.name, limit: 64)): written by CoD2 Unbound. Lines starting with // are comments.\n"
        for line in lines(server, passwords: passwords, content: content) { text += "// \(line.comment)\n\(setCommand(line.name)) \(line.name) \"\(line.value)\"\n" }
        // Starting through the rotation, so Next Map goes on to the second map instead of repeating the first.
        text += "// Start on the first map of the rotation\nmap_rotate\n"
        return text
    }

    /// zPAM's own server.cfg with this server's values put on the lines that set them. Everything
    /// else in the template (its rules for public mode, weapons, ready-up) stays as zPAM ships it.
    static func serverConfig(_ server: HostedServer, zpamTemplate: String, passwords: Bool = true, content: HostedContent = .none) -> String {
        let managed = Dictionary(lines(server, passwords: passwords, content: content).map { ($0.name.lowercased(), $0) }, uniquingKeysWith: { first, _ in first })
        var pending = managed
        var output: [String] = [], startedMap = false
        for raw in zpamTemplate.components(separatedBy: "\n") {
            let line = raw.hasSuffix("\r") ? String(raw.dropLast()) : raw
            let words = line.split(whereSeparator: { $0 == " " || $0 == "\t" })
            if words.count >= 2, ["set", "seta", "sets"].contains(words[0].lowercased()), let mine = managed[words[1].lowercased()] {
                guard pending.removeValue(forKey: words[1].lowercased()) != nil else { continue }
                output.append("\(setCommand(mine.name, String(words[0]))) \(mine.name) \"\(mine.value)\"  // \(mine.comment)")
            } else if words.count == 2, words[0].lowercased() == "map" {
                // The template ends by starting a map; start on this server's rotation instead.
                if !startedMap { output.append("map_rotate"); startedMap = true }
            } else {
                output.append(line)
            }
        }
        // Anything the template didn't set goes before the map starts, or at the end when it never starts one.
        let extra = lines(server, passwords: passwords, content: content).filter { pending[$0.name.lowercased()] != nil }.map { "\(setCommand($0.name)) \($0.name) \"\($0.value)\"  // \($0.comment)" }
        if !extra.isEmpty {
            if let index = output.lastIndex(of: "map_rotate") { output.insert(contentsOf: extra, at: index) } else { output.append(contentsOf: extra) }
        }
        if !startedMap { output.append("map_rotate") }
        return output.joined(separator: "\n") + (output.last == "" ? "" : "\n")
    }

    /// What the dedicated server is started with. Paths are quoted for the engine's own parser, which
    /// can't take quotes, plus signs or semicolons inside them.
    /// The mod goes on the command line: the game reads `fs_game` once, when its files start.
    static func arguments(_ server: HostedServer, dataPath: String, home: String, bind: String = "0.0.0.0", content: HostedContent = .none) throws -> [String] {
        for path in [dataPath, home] where path.contains(where: { "\"+;\n\r".contains($0) }) || !path.hasPrefix("/") {
            throw LauncherError(message: "The game or server folder has a quote, plus sign or semicolon in its path, which the game can’t read. Move it and try again.")
        }
        let mod = activeMod(server, content).map { ["+set", "fs_game", $0.name] } ?? []
        // The revision is chosen on the command line only: the engine registers it once, before any config runs.
        return ["+set", "fs_basepath", "\"\(dataPath)\"", "+set", "fs_homepath", "\"\(home)\"", "+set", "net_ip", bind,
                "+set", "net_port", String(server.port), "+set", "dedicated", server.reach == .listed ? "2" : "1"]
            + mod + ["+exec", configName]
    }

    // MARK: Export for another machine

    static func fileName(_ server: HostedServer) -> String {
        let base = String(server.name.lowercased().map { $0.isASCII && ($0.isLetter || $0.isNumber) ? $0 : "-" })
            .split(separator: "-").joined(separator: "-")
        return base.isEmpty ? "cod2-server" : String(base.prefix(48))
    }
    /// The files of an export, by name. Game files and zPAM's archives are never among them.
    static func export(_ server: HostedServer, zpamTemplate: String?, zpam: ZPAMRelease?, passwords: Bool, matchSettings: Bool, content: HostedContent = .none) -> [String: String] {
        var server = server
        if server.rules == .zpam && !matchSettings {
            // The same game type, with the game's own rules.
            let type = gameType(server)
            server.rules = .open; server.gameType = type
        }
        let config = server.rules == .zpam && zpamTemplate != nil ? serverConfig(server, zpamTemplate: zpamTemplate!, passwords: passwords, content: content)
                                                                 : serverConfig(server, passwords: passwords, content: content)
        let cfg = configName
        let mode = server.reach == .listed ? "2" : "1"
        let mod = activeMod(server, content)
        let options = "+set net_port \(server.port) +set dedicated \(mode)\(mod.map { " +set fs_game \($0.name)" } ?? "") +exec \(cfg)"
        let linux = "./cod2_lnxded"
        // The Linux server keeps `dedicated` at 2 whatever it is given (it answers "dedicated is read only"),
        // so it always reports to the public master. Checked on the original 1.3 Linux server.
        let linuxNote = server.reach == .listed ? "" : "# The Linux server lists itself on the public master servers whatever \"dedicated\" says. README.txt has the way round it.\n"
        var files = [cfg: config,
                     "start-linux.sh": "#!/bin/sh\n# Run from the game folder, beside main/. \(cfg) goes into main/.\n\(linuxNote)\(linux) \(options)\n",
                     "start-windows.bat": "@echo off\r\nrem Run from the game folder, beside main\\. \(cfg) goes into main\\.\r\nCoD2MP_s.exe \(options)\r\n"]
        var readme = """
        \(safe(server.name, limit: 64)): server files written by CoD2 Unbound

        1. Copy \(cfg) into the main folder of a Call of Duty 2 install on the server, patched to 1.3\(server.engine == .cod2x ? " with CoD2x installed (https://github.com/callofduty2x/CoD2x)" : "").
        2. Start the server with start-linux.sh or start-windows.bat from the game folder.
        3. Open UDP port \(server.port) to the server.

        Game files are not included: use your own licensed copy.

        """
        if server.engine == .cod2x { readme += "Who can join is decided by the CoD2x on that machine: a CoD2x server takes players on its own version or a newer one.\n\n" }
        if !passwords { readme += "Passwords are not included. Replace every CHANGE_ME in \(cfg) before starting.\n\n" }
        if !content.isEmpty {
            // The host's own files aren't copied into the export: the read-me names each and where it goes.
            let archives = content.mapArchives.map(\.name)
            if !archives.isEmpty { readme += "Custom maps, not included: copy \(archives.joined(separator: ", ")) into main/ beside \(cfg).\n" }
            if let mod { readme += "The mod \(mod.displayName), not included: copy its folder \(mod.name) beside main/, with \(mod.archives.joined(separator: ", ")) in it. The start commands load it.\n" }
            readme += server.allowDownload ? "Players who lack these files download them from the server. Keep them on that machine as they are here.\n\n"
                                           : "Players need these files already to join.\n\n"
        }
        if server.rules == .zpam {
            readme += "This server uses zPAM\(zpam.map { " \($0.version)" } ?? ""), which is not included. Download \(zpam?.asset ?? "its archive") from \(ZPAMRelease.projectURL.absoluteString)/releases and copy its .iwd files into main/ beside \(cfg).\n"
                + "A zPAM server asks CoD2x’s update service for newer versions, and players’ games fetch zPAM’s maps from cod2x.me.\n\n"
        }
        if server.reach == .listed {
            readme += "The server lists itself on the public master servers. On Windows, change dedicated to 1 in start-windows.bat to keep it unlisted. A Linux server always lists itself: see below.\n\n"
        } else {
            readme += "On Windows this server stays unlisted: nothing is announced.\n\n"
        }
        readme += """
        On Linux the game's server program ignores the dedicated setting and always reports to the public master server, so the server shows in everyone's server list. To keep a Linux server unlisted, add this line to /etc/hosts on that machine before you start it:

        127.0.0.1 cod2master.activision.com

        \(server.engine == .cod2x ? "A CoD2x server also reports to CoD2x's own master, master.cod2x.me.\n" : "")
        """
        files["README.txt"] = readme
        return files
    }
}

/// What the engine's `getstatus` answer says about a hosted server.
struct HostedStatus: Equatable, Sendable {
    /// `id` is the player's line in the answer; `name` holds the game's own bytes, one character each.
    struct Player: Equatable, Sendable, Identifiable {
        var id: Int; var name: String; var score: Int; var ping: Int
        /// The name to show, without colour codes. Some clients send UTF-8.
        var shown: String { QuakeColors.plain(name.data(using: .isoLatin1).flatMap { String(data: $0, encoding: .utf8) } ?? name) }
    }
    var map: String
    var gameType: String
    var maxPlayers: Int
    var players: [Player]
    /// zPAM's own line about the match (“Round 0 | MR15 Ready-up”, or “Ready-up” from zPAM 3), when the server runs it.
    var matchInfo: String? = nil

    /// Parses `statusResponse`: a line of `\key\value` pairs, then one `score ping "name"` line per player.
    static func parse(_ response: String) -> HostedStatus? {
        let lines = response.components(separatedBy: "\n")
        guard lines.count >= 2, lines[0].hasSuffix("statusResponse") else { return nil }
        let parts = lines[1].split(separator: "\\", omittingEmptySubsequences: false).dropFirst().map(String.init)
        var fields: [String: String] = [:]
        var index = 0
        while index + 1 < parts.count { fields[parts[index].lowercased()] = parts[index + 1]; index += 2 }
        var players: [Player] = []
        for (slot, line) in lines.dropFirst(2).enumerated() where !line.isEmpty {
            let words = line.split(separator: " ", maxSplits: 2).map(String.init)
            guard words.count == 3, let score = Int(words[0]), let ping = Int(words[1]) else { continue }
            // Only the quotes the server puts around it: the name may have some of its own.
            var name = Substring(words[2])
            if name.first == "\"" { name.removeFirst() }
            if name.last == "\"" { name.removeLast() }
            players.append(Player(id: slot, name: String(name), score: score, ping: ping))
        }
        // zPAM 4 calls it _match_info, zPAM 3 _match_round.
        let match = (fields["_match_info"] ?? fields["_match_round"]).map { safeText($0) }.flatMap { $0.isEmpty ? nil : $0 }
        return HostedStatus(map: fields["mapname"] ?? "", gameType: fields["g_gametype"] ?? "", maxPlayers: Int(fields["sv_maxclients"] ?? "") ?? 0, players: players, matchInfo: match)
    }
    /// Text from a server, for display: without the game's colour codes or control characters, and not longer than a line.
    private static func safeText(_ value: String) -> String {
        let plain = value.replacingOccurrences(of: #"\^[0-9]"#, with: "", options: .regularExpression)
        return String(String(plain.unicodeScalars.filter { $0.value >= 32 && $0.value != 127 }).trimmingCharacters(in: .whitespaces).prefix(60))
    }
}

/// Kick on a running server. A player goes by number: a name can hold anything, `all` and a made-up row included.
/// `tempBanClient` is the engine's `kick` with a number: the player is out, and stays out for `sv_kickBanTime`,
/// 5 minutes, when the server knows who comes back. A CoD2x server always does, by the number each player's machine
/// sends. An Original 1.3 server knows players by their CD key, which nobody checks on the local network.
enum HostedKick {
    enum Outcome: String, Sendable { case kicked, gone, alike, changed, noAnswer }
    enum Match: Equatable, Sendable { case number(Int), gone, alike, changed }

    /// When a kicked player can join again, as the end of a sentence.
    static func joinAgain(_ server: HostedServer) -> String {
        "can join again" + (server.engine == .cod2x || server.reach == .listed ? " after 5 minutes" : "")
    }

    /// What the host is told; nothing when the player was kicked.
    static func notice(_ outcome: Outcome) -> String? {
        switch outcome {
        case .kicked: nil
        case .gone: "That player left or changed their name. Nobody was kicked."
        case .alike: "Players with the same name can’t be told apart right now. Nobody was kicked."
        case .changed: "The players on the server just changed. Nobody was kicked. Try again."
        case .noAnswer: "The server didn’t answer. Nobody was kicked."
        }
    }

    /// Asks for the numbers, compares with who is there right before the kick, and starts over once when someone came
    /// or left in between. `command` runs on the admin channel and keeps its pace; `status` is the open `getstatus`.
    static func run(_ player: HostedStatus.Player, shown: [HostedStatus.Player], command: (String) async -> String?,
                    status: () async -> String?) async -> Outcome {
        var outcome = Outcome.noAnswer
        for _ in 0..<2 {
            guard let console = await command("status"), let now = await status() else { outcome = .noAnswer; continue }
            switch match(player, shown: shown, now: now, console: console) {
            case .number(let number): return await command("tempBanClient \(number)") == nil ? .noAnswer : .kicked
            case .gone: return .gone
            case .alike: return .alike
            case .changed: outcome = .changed
            }
        }
        return outcome
    }

    /// The number of the player whose row was clicked. `shown` is the list it was clicked in, `now` the answer to
    /// `getstatus`, `console` the one to `status`.
    static func match(_ player: HostedStatus.Player, shown: [HostedStatus.Player], now: String, console: String) -> Match {
        guard let place = shown.firstIndex(where: { $0.id == player.id && $0.name == player.name }) else { return .gone }
        guard let players = HostedStatus.parse(now)?.players else { return .changed }
        let before = shown.filter { $0.name == player.name }, after = players.filter { $0.name == player.name }
        guard !after.isEmpty else { return .gone }
        let row: HostedStatus.Player
        if before.count == 1, after.count == 1 {
            row = after[0]
        } else if players.map(\.name) == shown.map(\.name) {
            row = players[place]
        } else {
            // Equal names in a list that changed: the score tells them apart, or nothing does. Pings move too much.
            let score = shown[place].score, same = after.filter { $0.score == score }
            guard before.filter({ $0.score == score }).count == 1, same.count == 1 else { return .alike }
            row = same[0]
        }
        return numbers(now: now, console: console)?[row.id].map(Match.number) ?? .changed
    }

    /// The player number behind each line of `getstatus`, or nil when the two answers don't fit together. Either one
    /// alone can be led astray by a name with quotes, line breaks or a whole row in it, so they are read side by side:
    /// a name ends only where it ends in both.
    static func numbers(now: String, console: String) -> [Int: Int]? {
        var lines = now.unicodeScalars.split(separator: "\n", omittingEmptySubsequences: false).dropFirst(2).map { String($0) }
        if lines.last == "" { lines.removeLast() }
        let text = console as NSString, header = text.range(of: ruler)
        guard header.location != NSNotFound else { return nil }
        var at = NSMaxRange(header), line = 0, result: [Int: Int] = [:]
        func take(_ pattern: NSRegularExpression, from start: Int) -> NSTextCheckingResult? {
            pattern.firstMatch(in: console, options: .anchored, range: NSRange(location: start, length: text.length - start))
        }
        while let start = take(rowStart, from: at), let number = Int(text.substring(with: start.range(at: 1))) {
            let name = NSMaxRange(start.range)
            if text.substring(with: start.range(at: 2)) == "ZMBI" {
                // Already leaving: `getstatus` doesn't list it.
                guard let end = take(leaving, from: name) else { return nil }
                at = NSMaxRange(end.range); continue
            }
            var fits: (next: Int, line: Int)?
            for last in line..<max(line, lines.count) {
                let joined = lines[line...last].joined(separator: "\n") as NSString
                guard let open = statusStart.firstMatch(in: joined as String, options: .anchored, range: NSRange(location: 0, length: joined.length)) else { return nil }
                let from = NSMaxRange(open.range)
                guard joined.length > from, joined.hasSuffix("\"") else { continue }
                let candidate = joined.substring(with: NSRange(location: from, length: joined.length - from - 1)) as NSString
                guard text.length - name >= candidate.length, text.compare(candidate as String, options: .literal, range: NSRange(location: name, length: candidate.length)) == .orderedSame,
                      let end = take(rowEnd, from: name + candidate.length) else { continue }
                fits = (NSMaxRange(end.range), last); break
            }
            guard let fits else { return nil }
            for index in line...fits.line { result[index] = number }
            at = fits.next; line = fits.line + 1
        }
        return line == lines.count && text.substring(from: at) == "\n" ? result : nil
    }
    // The engine's own columns (SV_Status_f): number, score, ping or state, guid and one space, then the name.
    private static let ruler = "--- ----- ---- ------ --------------- ------- --------------------- ----- -----\n"
    private static let rowStart = try! NSRegularExpression(pattern: #" {0,2}([0-9]{1,3}) +-?[0-9]+ +(CNCT|ZMBI|-?[0-9]+) +-?[0-9]+ "#)
    private static let rowEnd = try! NSRegularExpression(pattern: rowEndPattern)
    private static let leaving = try! NSRegularExpression(pattern: #"[\s\S]*?"# + rowEndPattern)
    private static let rowEndPattern = #"\^7 *-?[0-9]+ +[^ \n]+ +-?[0-9]+ +-?[0-9]+\n"#
    private static let statusStart = try! NSRegularExpression(pattern: #"-?[0-9]+ -?[0-9]+ ""#)
}
