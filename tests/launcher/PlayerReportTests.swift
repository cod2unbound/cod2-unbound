import Foundation

// Report a Problem: the same cleaning, the same issue and the same request as the browser's page and the service. The
// cases are the page's own (tests/browser/player_report_cases.json); the service is a stand-in on 127.0.0.1.

@main struct PlayerReportTests {
    nonisolated(unsafe) static var failures = 0
    static func check(_ condition: Bool, _ message: String) {
        print((condition ? "PASS: " : "FAIL: ") + message)
        if !condition { failures += 1 }
    }
    /// As the service writes it for GitHub.
    static func body(_ issue: PlayerReport.Issue) -> String {
        ([issue.intro] + issue.parts.map { "### \($0.title)\n\n```text\n\($0.text)\n```" }).joined(separator: "\n\n") + "\n"
    }
    static func same(_ one: String, _ other: String) -> Bool { Array(one.utf16) == Array(other.utf16) }

    static func rules(_ path: String) throws {
        let cases = try JSONSerialization.jsonObject(with: Data(contentsOf: URL(fileURLWithPath: path))) as! [String: Any]
        for row in cases["cleaned"] as! [[String]] {
            let clean = PlayerReport.clean(row[1])
            check(same(clean, row[2]) && same(PlayerReport.clean(row[2]), row[2]), "cleaning: \(row[0])")
        }
        var wrong = 0
        let random = cases["random"] as! [[String: Any]]
        for row in random {
            let sent = row["sent"] as! [String: Any], facts = sent["facts"] as! [String: Any]
            var typed = PlayerReport(what: sent["what"] as! String, before: sent["before"] as! String, expected: sent["expected"] as! String,
                                     place: (sent["place"] as? String).flatMap(PlayerReport.Place.init), often: (sent["often"] as? String).flatMap(PlayerReport.Often.init))
            for fact in PlayerReport.Fact.allCases { typed.facts[fact] = facts[fact.rawValue] as? String }
            let (report, problems) = typed.cleaned()
            if !(problems.isEmpty && report.cleaned().report == report && same(report.issue.title, row["title"] as! String) && same(body(report.issue), row["body"] as! String)) {
                wrong += 1; print(problems, report.issue.title, "|", row["title"]!)
            }
        }
        check(random.count == 30 && wrong == 0, "thirty random reports become the issues the service posts (\(wrong) don't)")
    }

    static let typed = PlayerReport(what: "The map stops loading.", before: "I joined 203.0.113.9 from Favorites.", expected: "", place: .joining, often: .sometimes,
                                    facts: [.app: "0.6.1 (513) for Mac", .games: "CoD2x 1.4.6.8 · Original 1.3", .system: "macOS 27.0 · MacBook Pro, Apple M4 Pro", .graphics: "Metal, original shaders", .window: "2560 x 1600, Full Screen"])
    static func limits() {
        func problem(_ change: (inout PlayerReport) -> Void) -> [PlayerReport.Words: String] { var report = typed; change(&report); return report.cleaned().problems }
        check(problem { _ in }.isEmpty && problem { $0.what = String(repeating: "x", count: 2000) }.isEmpty, "a report that fits is taken")
        check(problem { $0.what = "" }[.what] == "Say in a few words what went wrong." && problem { $0.what = " \u{200b}\n." }[.what] != nil, "a report says what went wrong")
        check(problem { $0.what = String(repeating: "x", count: 2001) }[.what] == "That’s too long. Shorten it a little." && problem { $0.expected = String(repeating: "x", count: 1001) }[.expected] != nil, "each text has its limit")
        check(problem { $0.what = String(repeating: "a@b.co ", count: 250) }[.what] != nil, "blanking makes a text longer, and it still has to fit")
        let report = typed.cleaned().report
        check(report.facts == typed.facts && report.facts.values.allSatisfy { PlayerReport.fact($0) == $0 }, "this Mac's details pass as they are")
        check(PlayerReport.fact("a\nb [x](y)") == "a b x (y)" && PlayerReport.fact("203.0.113.9") == nil && PlayerReport.fact("") == nil && PlayerReport.fact(String(repeating: "x", count: 90))?.count == 80, "a detail is one plain line, or left out")
        check(report.issue.title == "From a player, joining a server: The map stops loading." && report.issue.parts.map(\.title) == ["What happened", "Just before", "Details"]
              && report.issue.parts[1].text == "I joined [address omitted] from Favorites." && report.issue.parts[2].text.hasPrefix("Where: Joining a server\nHow often: Sometimes\nCoD2 Unbound: 0.6.1 (513) for Mac\nGame versions: "), "the issue holds what was typed, blanked")
        check(PlayerReport(what: "The loading stops when I join 203.0.113.9 with password hunter22, always black screen forever").searchWords == ["loading", "stops", "join", "password", "always"], "GitHub is asked for a few cleaned words only")
    }
    static func forms(_ template: String) throws {
        let form = try String(contentsOfFile: template, encoding: .utf8)
        func fields(_ report: PlayerReport) -> [String: String] {
            Dictionary(uniqueKeysWithValues: URLComponents(url: report.githubForm().address!, resolvingAgainstBaseURL: false)!.queryItems!.map { ($0.name, $0.value ?? "") })
        }
        let report = typed.cleaned().report, filled = fields(report)
        check(filled.keys.allSatisfy { $0 == "template" || form.contains("    id: \($0)\n") }, "GitHub's own form has these fields")
        check(filled["version"] == "0.6.1 (513) for Mac" && filled["macos"] == "27.0" && filled["model"] == "MacBook Pro, Apple M4 Pro" && filled["expected"] == "The map stops loading."
              && filled["steps"]?.contains("Graphics: Metal, original shaders\nPicture: 2560 x 1600, Full Screen") == true && filled["steps"]?.hasSuffix("I joined [address omitted] from Favorites.") == true && report.githubForm().whole, "and gets what was typed, blanked")
        var long = report; long.what = String(repeating: "я", count: 2000)
        check(!long.githubForm().whole && fields(long)["expected"] == nil && fields(long)["version"] != nil, "a text too long for an address is left out and said so")
        var bare = report; bare.facts = [:]
        check(fields(bare)["version"] == nil && fields(bare)["macos"] == nil, "a detail that was left out isn't in it")
    }
    static func sending(_ base: String) async throws {
        let report = typed.cleaned().report
        func sender(_ how: String) -> PlayerReportSender { PlayerReportSender(service: URL(string: base + "/" + how)!, search: URL(string: base + "/search")!) }
        let cases: [(String, PlayerReportSender.Answer)] = [
            ("sent", .sent(PlayerReportSender.issueLink(1234))), ("hour", .refused(.hour)), ("network", .refused(.network)), ("day", .refused(.day)), ("switched", .refused(.off)),
            ("busy", .refused(.busy)), ("broken", .refused(.busy)), ("invalid", .refused(.refused)), ("forbidden", .refused(.refused)), ("odd", .refused(.refused)),
            ("late", .sent(PlayerReportSender.issueLink(7))), ("never", .refused(.refused)), ("closed", .refused(.off)), ("moved", .refused(.busy)),
        ]
        let start = ContinuousClock.now
        await withTaskGroup(of: (String, Bool).self) { group in
            for (how, expected) in cases { group.addTask { let answer = await sender(how).send(report); return ("\(how): \(answer)", answer == expected) } }
            for await (name, good) in group { check(good, name) }
        }
        check(ContinuousClock.now - start >= .milliseconds(5250), "nothing is sent sooner than the service takes it")
        check(await PlayerReportSender(service: URL(string: "http://127.0.0.1:9/")!).send(report) == .refused(.offline), "no answer at all is said as such")
        check(await sender("sent").open() == nil, "a service that takes reports is open")
        let closed = await sender("closed").open(), found = await sender("sent").similarIssues(report)
        check(closed == .off, "one that is switched off says so when the form opens")
        check(found?.map(\.address) == [5, 6, 7].map(PlayerReportSender.issueLink), "three open issues, with links built here")
    }
    static func main() async throws {
        let args = CommandLine.arguments
        try rules(args[1]); limits(); try forms(args[2])
        try await sending(String(contentsOfFile: args[3], encoding: .utf8))
        print(failures == 0 ? "All passed" : "\(failures) failed")
        exit(failures == 0 ? 0 : 1)
    }
}
