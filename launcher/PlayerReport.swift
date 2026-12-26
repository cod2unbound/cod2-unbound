import Foundation

// Report a Problem: what a player sends from the form, and the public issue it becomes. The rules, the limits and the
// words of the issue are the ones of the browser's page and of the service on cod2unbound.com (src/web/launcher/src/core/
// player-report.ts), and tests/browser/player_report_cases.json holds all of them to the same results. What is typed is
// cleaned here before anything leaves the Mac; the service cleans it again and posts exactly that.

struct PlayerReport: Equatable, Sendable {
    enum Place: String, CaseIterable, Sendable {
        case setup, servers, joining, game, library, configs, hosting, other
        var title: String {
            switch self {
            case .setup: "Setup"; case .servers: "Servers"; case .joining: "Joining a server"; case .game: "In the game"
            case .library: "Library"; case .configs: "Configs"; case .hosting: "Hosting"; case .other: "Something else"
            }
        }
    }
    enum Often: String, CaseIterable, Sendable {
        case always, sometimes, once
        var title: String { rawValue.capitalized }
    }
    /// The details that go with a report, in the order they are listed. The service knows these names only; `browser`
    /// is the page's own.
    enum Fact: String, CaseIterable, Sendable {
        case app, games, browser, system, graphics, window
        var title: String {
            switch self {
            case .app: "CoD2 Unbound"; case .games: "Game versions"; case .browser: "Browser"
            case .system: "System"; case .graphics: "Graphics"; case .window: "Picture"
            }
        }
    }
    enum Words: String, CaseIterable, Sendable {
        case what, before, expected
        var limit: Int { self == .expected ? 1000 : 2000 }
        var title: String {
            switch self { case .what: "What happened?"; case .before: "What did you do just before?"; case .expected: "What did you expect?" }
        }
        /// How long the text may be shows when the end is near.
        func note(_ text: String) -> String {
            let length = text.utf16.count
            if Double(length) > Double(limit) * 0.8 { return "\(length.formatted(.number.locale(Locale(identifier: "en")))) of \(limit.formatted(.number.locale(Locale(identifier: "en")))) letters" }
            return self == .what ? "" : "Optional"
        }
    }

    var what = "", before = "", expected = ""
    var place: Place?
    var often: Often?
    var facts: [Fact: String] = [:]
    subscript(words: Words) -> String {
        get { switch words { case .what: what; case .before: before; case .expected: expected } }
        set { switch words { case .what: what = newValue; case .before: before = newValue; case .expected: expected = newValue } }
    }
    var isEmpty: Bool { what.isEmpty && before.isEmpty && expected.isEmpty && place == nil && often == nil }

    /// Nobody fills in the form faster; the service takes nothing sooner after it was opened.
    static let shortestSeconds = 5.0
    static let privacyNote = "CD keys, passwords and addresses are blanked before anything leaves this Mac."

    /// The report as it is sent and shown as public, or what is wrong with each of the texts.
    func cleaned() -> (report: PlayerReport, problems: [Words: String]) {
        var report = self, problems: [Words: String] = [:]
        for words in Words.allCases {
            let text = Self.clean(self[words])
            report[words] = text
            // Blanking makes a text longer; it still has to fit.
            if self[words].utf16.count > words.limit || text.utf16.count > words.limit { problems[words] = "That’s too long. Shorten it a little." }
        }
        if problems[.what] == nil, Self.letters.numberOfMatches(in: report.what, range: Self.all(report.what)) < 3 { problems[.what] = "Say in a few words what went wrong." }
        report.facts = facts.compactMapValues(Self.fact)
        return (report, problems)
    }

    /// One detail as the service takes it: a name and a version, nothing that would have to be blanked.
    static func fact(_ text: String) -> String? {
        let tidy = notInFacts.stringByReplacingMatches(in: text, range: all(text), withTemplate: " ")
        let single = tidy.replacingOccurrences(of: " {2,}", with: " ", options: .regularExpression)
        let short = String(single.trimmingCharacters(in: .whitespaces).prefix(80)).trimmingCharacters(in: .whitespaces)
        return short.isEmpty || short.utf16.count > 80 || clean(short) != short ? nil : short
    }

    // MARK: The issue

    struct Issue: Equatable, Sendable {
        var title: String
        var intro: String
        var parts: [Part]
        struct Part: Equatable, Sendable { var title: String; var text: String }
    }
    /// The whole issue. What the sheet shows as public is this.
    var issue: Issue {
        var details: [String] = []
        if let place { details.append("Where: \(place.title)") }
        if let often { details.append("How often: \(often.title)") }
        for fact in Fact.allCases { if let text = facts[fact] { details.append("\(fact.title): \(text)") } }
        let from = place.flatMap { $0 == .other ? nil : ", " + $0.title.prefix(1).lowercased() + $0.title.dropFirst() } ?? ""
        return Issue(title: "From a player\(from): \(Self.shortTitle(what))",
                     intro: "Sent by a player with the form in CoD2 Unbound, without a GitHub account. The blocks hold the player’s own words, with keys, passwords and addresses blanked.",
                     parts: [.init(title: "What happened", text: what), .init(title: "Just before", text: before),
                             .init(title: "What the player expected", text: expected), .init(title: "Details", text: details.joined(separator: "\n"))].filter { !$0.text.isEmpty })
    }
    /// The first words, without the signs that mean something on GitHub.
    private static func shortTitle(_ what: String) -> String {
        var line = what.replacingOccurrences(of: "[", with: "(").replacingOccurrences(of: "]", with: ")")
        line = notInTitles.stringByReplacingMatches(in: line, range: all(line), withTemplate: " ")
        line = line.replacingOccurrences(of: " {2,}", with: " ", options: .regularExpression).trimmingCharacters(in: .whitespacesAndNewlines)
        guard line.count > 70 else { return line }
        let start = String(line.prefix(70)).replacingOccurrences(of: " [^ ]*$", with: "", options: .regularExpression)
        return start.replacingOccurrences(of: "[ .,:;(-]+$", with: "", options: .regularExpression) + "…"
    }

    // MARK: Cleaning

    private static let keyMark = "[CD key omitted]", passwordMark = "[password omitted]", idMark = "[ID omitted]", emailMark = "[e-mail address omitted]"
    private static func expression(_ pattern: String, _ options: NSRegularExpression.Options = []) -> NSRegularExpression { try! NSRegularExpression(pattern: pattern, options: options) }
    private static func all(_ text: String) -> NSRange { NSRange(location: 0, length: text.utf16.count) }

    private static let letters = expression(#"[\p{L}\p{N}]"#)
    private static let notInFacts = expression(#"[^\p{L}\p{N} .,()×·+/-]"#)
    private static let notInTitles = expression(#"[^\p{L}\p{M}\p{N} .,'’!?:;%+()-]"#)
    // Nothing that turns text around, hides in it or can't be seen, and no fence that a reader could take for the end
    // of the block it stands in.
    private static let beforeComposing: [(NSRegularExpression, String)] = [
        (expression(#"\r\n?|[\u0085\u2028\u2029]"#), "\n"), (expression(#"[\t\p{Zs}]"#), " "),
        (expression(#"(?!\n)[\p{Cc}\p{Cf}\p{Co}\p{Default_Ignorable_Code_Point}]"#), ""),
    ]
    private static let afterComposing: [(NSRegularExpression, String)] = [
        (expression(#"(\p{M}{4})\p{M}+"#), "$1"), (expression("`{3,}"), "''"), (expression("~{3,}"), "--"),
        (expression(" +$", .anchorsMatchLines), ""), (expression(#"\n{3,}"#), "\n\n"),
    ]
    private static func plain(_ text: String) -> String {
        func each(_ rules: [(NSRegularExpression, String)], _ text: String) -> String {
            rules.reduce(text) { $1.0.stringByReplacingMatches(in: $0, range: all($0), withTemplate: $1.1) }
        }
        return each(afterComposing, each(beforeComposing, text).precomposedStringWithCanonicalMapping).trimmingCharacters(in: .whitespacesAndNewlines)
    }

    private static let keyShaped = expression(#"(?<![A-Za-z0-9])(?=((?:[A-Za-z0-9]{4}[-‐‑‒–—_. ]?){4}[A-Za-z0-9]{4})(?![A-Za-z0-9]))"#)
    /// A key with a typing mistake is still nearly a key, so its shape is enough unless it reads as five words.
    private static func isKey(_ text: String) -> Bool {
        let separators = text.filter { "-‐‑‒–—_.".contains($0) }.count
        return KeyStore.valid(text.filter { !"-‐‑‒–—_. ".contains($0) }) || separators >= 4
            || (text == text.uppercased() && text.contains { ("0"..."9").contains($0) } && text.contains { ("A"..."Z").contains($0) })
    }
    private static func withoutKeys(_ line: String) -> String {
        let source = line as NSString
        var result = "", end = 0
        // Looked for from every place, so that a word in front can't hide a key.
        for match in keyShaped.matches(in: line, range: all(line)) {
            let range = match.range(at: 1)
            guard match.range.location >= end, isKey(source.substring(with: range)) else { continue }
            result += source.substring(with: NSRange(location: end, length: match.range.location - end)) + keyMark
            end = match.range.location + range.length
        }
        return result + source.substring(from: end)
    }

    private static let setting = expression(#"[_\\]|privatePassword|rconPassword|\s+login"#, .caseInsensitive)
    private static let passwords = expression(
        #"(?<![\p{L}\p{N}])(g_password|sv_privatePassword|rcon[_ ]?password|rcon\s+login|rcon|password|passwd|passcode|pw)"# +
        #"("?\s*[:=]\s*|"?\\|\s+(?:is|was)\s+|"?\s+)(?!\[[^\]\n]* omitted\])("[^"\n]*"|“[^”\n]*”|'[^'\n]+'(?!\p{L})|[^\s]+)"#, .caseInsensitive)
    private static let said = expression(#"[:=\\]"#), isOrWas = expression(#"\s(?:is|was)\s"#, .caseInsensitive), quoted = expression(#"^["“]"#)
    private static let edges = expression(#"^[\p{P}\p{S}]+|[\p{P}\p{S}]+$"#), notInWords = expression(#"[^\p{L}\p{M}'’-]"#)
    private static let ordinary = Set(("a again already always and asked at but by correct different empty enabled for from gone good if in incorrect invalid it kept missing "
        + "needed never no not off on ok or remembered required right saved set short shown still that the there this to too unknown visible when with wrong").split(separator: " ").map(String.init))
    private static func found(_ expression: NSRegularExpression, _ text: String) -> Bool { expression.firstMatch(in: text, range: all(text)) != nil }
    /// What follows the word is a password when it is written like one: after a sign, in quotes, after the game's own
    /// setting, or with a digit or a sign in it. “The password isn’t kept” stays as it is.
    private static func withoutPasswords(_ line: String) -> String {
        let source = line as NSString
        var result = "", end = 0
        for match in passwords.matches(in: line, range: all(line)) {
            let name = source.substring(with: match.range(at: 1)), between = source.substring(with: match.range(at: 2)), value = source.substring(with: match.range(at: 3))
            let word = edges.stringByReplacingMatches(in: value, range: all(value), withTemplate: "")
            let isPassword = found(said, between) || found(quoted, value) || found(setting, name) || found(notInWords, word)
                || (found(isOrWas, between) && !word.isEmpty && !ordinary.contains(word.lowercased()))
            result += source.substring(with: NSRange(location: end, length: match.range.location - end)) + (isPassword ? name + between + passwordMark : source.substring(with: match.range))
            end = match.range.location + match.range.length
        }
        return result + source.substring(from: end)
    }

    // The log's rules leave an address alone that touches a letter. In a player's own words it may: “IP203.0.113.9”.
    private static let gluedAddresses = [
        expression(#"(?<![0-9.])(?![0-9]\.[0-9]\.[0-9]\.[0-9](?!\.?[0-9]))[0-9]{1,3}(?:\.[0-9]{1,3}){3}(?::[0-9]{1,5})?(?!\.?[0-9])"#),
        expression(#"(?:[0-9A-Fa-f]{1,4}:){7}[0-9A-Fa-f]{1,4}|(?=[0-9A-Fa-f:]*[0-9])(?:[0-9A-Fa-f]{1,4}:){1,7}:(?:[0-9A-Fa-f]{1,4}(?::[0-9A-Fa-f]{1,4}){0,6})?"#),
    ]
    private static let homes = [
        expression(#"(?:[A-Z]:|\\\\[^\\/\s]+[\\/][^\\/\s]+)[\\/]+Users[\\/]+[^\\/\r\n"'<>:]+"#, .caseInsensitive),
        expression(#"/(?:Users|home)/[^/\s"'<>:]+"#, .caseInsensitive),
    ]
    private static let numbers: [(NSRegularExpression, String)] = [
        (expression(#"(?<![0-9A-Za-z])(?:0x)?[0-9A-Fa-f]{32,}(?![0-9A-Za-z])"#), idMark),
        (expression(#"(?<![0-9A-Za-z_])(hwid[0-9]*|guid|serial(?: number)?)("?(?:\s+is\s+|\s*[:=#]\s*|\s+)"?)(?=[^\s";,]*[0-9])[^\s";,\[\]]{4,}"#, .caseInsensitive), "$1$2" + idMark),
        (expression(#"[^\s@<>()\[\]{}"',;:]{1,64}@[^\s@<>()\[\]{}"',;:]{1,190}\.\p{L}{2,24}"#), emailMark),
    ]
    private static func blanked(_ line: String) -> String {
        func each(_ expressions: [NSRegularExpression], with mark: String, in text: String) -> String {
            expressions.reduce(text) { $1.stringByReplacingMatches(in: $0, range: all($0), withTemplate: mark) }
        }
        let addresses = each(gluedAddresses, with: "[address omitted]", in: GameSessionLog.hidingAddresses(each(homes, with: "~", in: line)))
        let text = numbers.reduce(withoutPasswords(withoutKeys(addresses))) { $1.0.stringByReplacingMatches(in: $0, range: all($0), withTemplate: $1.1) }
        // The log's rule has the last word on keys: it also sees one with colour codes in it.
        return CrashReporting.containsKey(text) || CrashReporting.containsKey(GameSessionLog.withoutColours(text)) ? keyMark : text
    }
    /// A player's words as everybody may read them.
    static func clean(_ text: String) -> String {
        var clean = plain(text)
        // What is blanked can uncover the edge of something else, so it is done until nothing changes.
        for _ in 0..<8 {
            let next = plain(clean.components(separatedBy: "\n").map(blanked).joined(separator: "\n"))
            if next == clean { break }
            clean = next
        }
        return clean
    }

    private static let common = Set(("about after again also been before could does doesn from game have into just like more only page says server something than that "
        + "their them then there they this very want what when where which while will with would your").split(separator: " ").map(String.init))
    private static let marked = expression(#"\[[^\]\n]* omitted\]"#), word = expression(#"\p{L}{4,24}"#)
    /// The words an open issue about the same thing could have in its title, for GitHub's search.
    var searchWords: [String] {
        let clean = Self.clean(what), text = Self.marked.stringByReplacingMatches(in: clean, range: Self.all(clean), withTemplate: " ").lowercased()
        var words: [String] = []
        for match in Self.word.matches(in: text, range: Self.all(text)) {
            let word = (text as NSString).substring(with: match.range)
            if !words.contains(word), !Self.common.contains(word) { words.append(word) }
        }
        return Array(words.prefix(5))
    }

    // MARK: GitHub's own form

    /// GitHub answers nothing for an address much longer than this.
    private static let longestAddress = 6000
    /// The project's bug form with what the player wrote. `whole` is false when that is too long for an address and was
    /// left out. The person decides whether to post it.
    func githubForm() -> (address: URL?, whole: Bool) {
        let system = facts[.system]?.components(separatedBy: " · ") ?? []
        let details = [facts[.games].map { "Game versions: \($0)" }, facts[.graphics].map { "Graphics: \($0)" }, facts[.window].map { "Picture: \($0)" }].compactMap { $0 }.joined(separator: "\n")
        func form(steps: String, expected: String) -> URL? {
            var parts = URLComponents(string: "https://github.com/cod2unbound/cod2-unbound/issues/new")
            let fields = [("version", facts[.app] ?? ""), ("macos", system.first?.replacingOccurrences(of: "macOS ", with: "") ?? ""), ("model", system.dropFirst().joined(separator: " · ")),
                          ("steps", steps), ("expected", expected)]
            parts?.queryItems = [URLQueryItem(name: "template", value: "bug_report.yml")] + fields.filter { !$0.1.isEmpty }.map { URLQueryItem(name: $0.0, value: $0.1) }
            return parts?.url
        }
        let written = form(steps: [details, before].filter { !$0.isEmpty }.joined(separator: "\n\n"),
                           expected: [what, expected.isEmpty ? "" : "Expected: \(expected)"].filter { !$0.isEmpty }.joined(separator: "\n\n"))
        if let written, written.absoluteString.utf8.count <= Self.longestAddress { return (written, true) }
        return (form(steps: details, expected: ""), false)
    }
    /// What the player wrote, to copy when GitHub's form can't take it.
    var written: String { [what, before, expected].filter { !$0.isEmpty }.joined(separator: "\n\n") }
}

// MARK: - Sending

/// Why a report wasn't posted, in words. `hour`, `network` and `day` are the service's limits: three an hour and ten a day
/// from one connection, and what the project takes from everybody in a day.
enum PlayerReportRefusal: Equatable, Sendable {
    case offline, busy, hour, network, day, off, refused
    var title: String {
        switch self {
        case .offline: "cod2unbound.com didn’t answer, so your report may not have arrived."
        case .busy: "cod2unbound.com couldn’t pass your report on to GitHub."
        case .hour: "Three reports came from your connection in the last hour, so this one wasn’t sent."
        case .network: "Ten reports came from your connection today, so this one wasn’t sent."
        case .day: "The project has had as many reports as it takes in a day, so this one wasn’t sent."
        case .off: "The form is switched off at the moment, so your report wasn’t sent."
        case .refused: "cod2unbound.com didn’t take this report, so nothing was sent."
        }
    }
    var text: String {
        switch self {
        case .offline: "Check your internet connection, then try again. The same report isn’t posted twice."
        case .busy: "Try again in a few minutes. What you wrote stays here."
        case .hour: "Everyone who shares your connection counts. Send it later, or post it on GitHub with an account there."
        case .network: "Everyone who shares your connection counts. Send it tomorrow, or post it on GitHub with an account there."
        case .day: "Send it tomorrow, or post it on GitHub with an account there."
        case .off: "You can post it on GitHub with an account there."
        case .refused: "You can post it on GitHub with an account there. A newer version of CoD2 Unbound may be able to send it."
        }
    }
    var canRetry: Bool { self == .offline || self == .busy }
}

/// Sends a report to the project's own service, which posts it as an issue on GitHub. The service is asked when the form
/// opens, whether it takes reports, and when the player presses Send Report. GitHub itself is asked only for “Has this
/// been reported?”. No request carries a cookie.
actor PlayerReportSender {
    enum Answer: Equatable, Sendable { case sent(URL), refused(PlayerReportRefusal) }
    struct SimilarIssue: Equatable, Sendable, Identifiable { var title: String; var address: URL; var id: URL { address } }

    static let service = URL(string: "https://cod2unbound.com/api/reports")!
    private static let search = URL(string: "https://api.github.com/search/issues")!
    static func issueLink(_ number: Int) -> URL { URL(string: "https://github.com/cod2unbound/cod2-unbound/issues/\(number)")! }

    private let service: URL, search: URL
    private let session: URLSession
    private var ticket: (text: String, since: ContinuousClock.Instant)?

    init(service: URL = PlayerReportSender.service, search: URL = PlayerReportSender.search) {
        self.service = service; self.search = search
        let configuration = URLSessionConfiguration.ephemeral
        configuration.timeoutIntervalForRequest = 20; configuration.timeoutIntervalForResource = 20
        configuration.httpShouldSetCookies = false; configuration.httpCookieAcceptPolicy = .never
        configuration.requestCachePolicy = .reloadIgnoringLocalCacheData
        session = URLSession(configuration: configuration, delegate: NoRedirects(), delegateQueue: nil)
    }
    deinit { session.finishTasksAndInvalidate() }

    private final class NoRedirects: NSObject, URLSessionTaskDelegate {
        func urlSession(_ session: URLSession, task: URLSessionTask, willPerformHTTPRedirection response: HTTPURLResponse, newRequest request: URLRequest) async -> URLRequest? { nil }
    }
    private struct Reply: Decodable, Sendable { var open: Bool?; var ticket: String?; var number: Int?; var error: String?; var scope: String? }
    private func ask(_ request: URLRequest) async throws -> (status: Int, reply: Reply?) {
        let (data, response) = try await session.data(for: request)
        return ((response as? HTTPURLResponse)?.statusCode ?? 0, try? JSONDecoder().decode(Reply.self, from: data))
    }

    /// Whether the service takes reports. Without an answer the form stays, and sending says what is wrong.
    func open() async -> PlayerReportRefusal? {
        guard let (status, reply) = try? await ask(URLRequest(url: service)) else { return .offline }
        guard status == 200, reply?.open == true, let text = reply?.ticket, text.count <= 100 else { return reply?.error == "off" ? .off : .busy }
        ticket = (text, .now)
        return nil
    }

    /// `report` is a cleaned one.
    func send(_ report: PlayerReport) async -> Answer {
        for again in [true, false] {
            if ticket == nil, let why = await open() { return .refused(why) }
            guard let ticket else { return .refused(.busy) }
            try? await Task.sleep(until: ticket.since + .milliseconds(Int(PlayerReport.shortestSeconds * 1000) + 250), clock: .continuous)
            var request = URLRequest(url: service)
            request.httpMethod = "POST"
            request.setValue("application/json", forHTTPHeaderField: "Content-Type")
            request.httpBody = Self.body(report, ticket: ticket.text)
            guard let (status, reply) = try? await ask(request) else { return .refused(.offline) }
            if status == 201, let number = reply?.number, (1...9_999_999).contains(number) { return .sent(Self.issueLink(number)) }
            if reply?.error == "ticket", again {
                // The form was open for more than a day.
                self.ticket = nil
                continue
            }
            if status == 429 { return .refused(reply?.scope == "hour" ? .hour : reply?.scope == "network" ? .network : .day) }
            if reply?.error == "off" { return .refused(.off) }
            return .refused(status >= 500 ? .busy : .refused)
        }
        return .refused(.refused)
    }
    static func body(_ report: PlayerReport, ticket: String) -> Data {
        var facts: [String: Any] = [:]
        for fact in PlayerReport.Fact.allCases { facts[fact.rawValue] = report.facts[fact] ?? NSNull() }
        let body: [String: Any] = ["v": 1, "ticket": ticket, "subject": "", "what": report.what, "before": report.before, "expected": report.expected,
                                   "place": report.place?.rawValue ?? NSNull(), "often": report.often?.rawValue ?? NSNull(), "facts": facts]
        return (try? JSONSerialization.data(withJSONObject: body, options: [.sortedKeys, .withoutEscapingSlashes])) ?? Data()
    }

    /// Up to three open issues with one of the report's words in the title, or nil without an answer.
    func similarIssues(_ report: PlayerReport) async -> [SimilarIssue]? {
        struct Found: Decodable { var items: [Item]; struct Item: Decodable { var number: Int; var title: String } }
        let words = report.searchWords
        if words.isEmpty { return [] }
        var parts = URLComponents(url: search, resolvingAgainstBaseURL: false)
        parts?.queryItems = [URLQueryItem(name: "q", value: "repo:cod2unbound/cod2-unbound is:issue is:open in:title (\(words.joined(separator: " OR ")))"), URLQueryItem(name: "per_page", value: "3")]
        guard let url = parts?.url else { return nil }
        var request = URLRequest(url: url)
        request.setValue("application/vnd.github+json", forHTTPHeaderField: "Accept")
        guard let (data, response) = try? await session.data(for: request), (response as? HTTPURLResponse)?.statusCode == 200,
              let found = try? JSONDecoder().decode(Found.self, from: data) else { return nil }
        return found.items.prefix(3).filter { (1...9_999_999).contains($0.number) }.map { SimilarIssue(title: $0.title, address: Self.issueLink($0.number)) }
    }
}
