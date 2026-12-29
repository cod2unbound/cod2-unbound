import AppKit
import SwiftUI

/// Report a Problem: a form that becomes a public issue on GitHub without an account, the browser's page's form in the
/// Mac's own controls. What is typed is cleaned here before it is shown as public or sent (PlayerReport.swift), and once
/// more by the service that posts it.
struct ReportProblemSheet: View {
    @ObservedObject var model: LauncherModel
    @Environment(\.palette) private var palette
    @State private var typed: PlayerReport
    @State private var stage = Stage.form
    @State private var problems: [PlayerReport.Words: String] = [:]
    @State private var refusal: Refusal?
    @State private var sending: Task<Void, Never>?
    @State private var asked = Asked.no
    @State private var savingLogs = false
    @FocusState private var focus: PlayerReport.Words?

    enum Stage: Equatable { case form, preview(PlayerReport), sent(URL), closed }
    struct Refusal: Equatable { var why: PlayerReportRefusal; var report: PlayerReport }
    enum Asked: Equatable { case no, nothing, asking, failed, found([PlayerReportSender.SimilarIssue]) }

    init(model: LauncherModel) {
        self.model = model
        let shown = model.previewReport
        _typed = State(initialValue: shown?.typed ?? model.reportDraft ?? PlayerReport(facts: model.reportFacts))
        _stage = State(initialValue: shown?.stage ?? .form)
        _refusal = State(initialValue: shown?.refusal)
        _asked = State(initialValue: shown?.asked ?? .no)
        _problems = State(initialValue: shown?.problems ?? [:])
    }

    var body: some View {
        Group {
            switch stage {
            case .form: form
            case .preview(let report): preview(report)
            case .sent(let address): sent(address)
            case .closed: GitHubReportSheet(model: model)
            }
        }
        .interactiveDismissDisabled(sending != nil)
        .task {
            guard stage == .form, model.previewReport == nil else { return }
            focus = .what
            // Nothing written yet: the way that works is shown at once. Otherwise what was written stays.
            if await model.reportSender?.open() == .off, typed.isEmpty { stage = .closed }
        }
    }

    private func close() {
        if case .sent = stage { model.reportDraft = nil } else { model.reportDraft = typed.isEmpty ? nil : typed }
        model.dismissSheet()
    }
    /// The cleaned report, or nil with what is wrong shown beside its text.
    private func checked() -> PlayerReport? {
        let (report, wrong) = typed.cleaned()
        problems = wrong
        guard let first = PlayerReport.Words.allCases.first(where: { wrong[$0] != nil }) else { return report }
        focus = first
        announce(wrong[first] ?? "")
        return nil
    }
    private func send(_ report: PlayerReport) {
        guard sending == nil else { return }
        refusal = nil
        sending = Task {
            let answer = await model.reportSender?.send(report) ?? .refused(.offline)
            sending = nil
            switch answer {
            case .sent(let address): model.reportDraft = nil; stage = .sent(address); announce("Your report is on GitHub.")
            case .refused(let why):
                // The words about it stand on the form.
                stage = .form; refusal = .init(why: why, report: report); announce(why.title)
            }
        }
    }
    private func announce(_ text: String) {
        if #available(macOS 14.0, *) { AccessibilityNotification.Announcement(text).post() }
    }

    // MARK: The form

    private var form: some View {
        let busy = sending != nil
        return SheetScaffold(icon: .symbol("ladybug"), title: "Report a problem",
                             message: "It becomes a public issue on GitHub, where the project works on it. You need no account, and it doesn’t say who you are.",
                             width: 600, scrollHeight: Self.formHeight,
                             actions: [SheetAction(title: "See What’s Public", role: .leading, enabled: !busy) { if let report = checked() { stage = .preview(report) } },
                                       SheetAction(title: "Cancel", role: .cancel, enabled: !busy, action: close)]
                                 + (refusal.map { refused in [SheetAction(title: "Open GitHub", enabled: !busy) { model.openIssue(refused.report) }] } ?? [])
                                 + [SheetAction(title: busy ? "Sending…" : refusal?.why.canRetry == true ? "Try Again" : "Send Report", role: .primary, enabled: !busy) { if let report = checked() { send(report) } }]) {
            ScrollViewReader { scroll in
                VStack(alignment: .leading, spacing: 14) {
                    if let problem = model.lastProblem {
                        Text(problem.reportLine).font(.system(size: 13)).foregroundStyle(palette.secondary).textSelection(.enabled)
                    }
                    words(.what, height: 72)
                    words(.before, height: 54)
                    words(.expected, height: 38)
                    FormGroup {
                        FormRow("Where") {
                            PopUpButton("Where", selection: $typed.place, options: [(nil, "Not sure")] + PlayerReport.Place.allCases.map { ($0, $0.title) })
                        }
                        FormRow("How often") {
                            PopUpButton("How often", selection: $typed.often, options: [(nil, "Not sure")] + PlayerReport.Often.allCases.map { ($0, $0.title) })
                        }
                    }
                    .fixedSize(horizontal: false, vertical: true)
                    details
                    reported
                    if let refusal { refused(refusal).id("refusal") }
                    Text(PlayerReport.privacyNote).font(.system(size: 12)).foregroundStyle(palette.tertiary).padding(.horizontal, 6)
                }
                .disabled(busy)
                .onChange(of: refusal) { _, new in if new != nil { scroll.scrollTo("refusal", anchor: .bottom) } }
                .onAppear { if refusal != nil { scroll.scrollTo("refusal", anchor: .bottom) } }
            }
        }
    }
    private static var formHeight: CGFloat { SheetSpace.height(600) }

    /// One of the three texts. How long it may be shows when the end is near.
    private func words(_ words: PlayerReport.Words, height: CGFloat) -> some View {
        let shape = RoundedRectangle(cornerRadius: 12, style: .continuous), problem = problems[words]
        return VStack(alignment: .leading, spacing: 6) {
            HStack(alignment: .firstTextBaseline) {
                Text(words.title).font(.system(size: 13, weight: .semibold)).foregroundStyle(palette.secondary)
                Spacer(minLength: 12)
                Text(words.note(typed[words])).font(.system(size: 12)).monospacedDigit().foregroundStyle(palette.tertiary)
            }
            .padding(.horizontal, 6).accessibilityHidden(true)
            TextEditor(text: Binding(get: { typed[words] }, set: { typed[words] = $0 }))
                .font(.system(size: 13)).scrollContentBackground(.hidden).foregroundStyle(palette.text)
                .focused($focus, equals: words)
                .padding(.horizontal, 7).padding(.vertical, 8)
                .frame(height: height)
                .background(palette.field, in: shape)
                .overlay(shape.strokeBorder(problem != nil ? palette.negative : focus == words ? palette.accent.opacity(0.75) : palette.wellStroke, lineWidth: problem != nil || focus == words ? 2 : 1))
                .accessibilityLabel(words.title)
                .accessibilityHint([problem ?? "", words.note(typed[words])].filter { !$0.isEmpty }.joined(separator: " "))
                // A box of several lines types Tab; here it goes on to the next control.
                .onKeyPress(keys: [.tab, KeyEquivalent("\u{19}")]) { press in
                    guard let window = NSApp.currentEvent?.window ?? NSApp.keyWindow else { return .ignored }
                    if press.modifiers.contains(.shift) { window.selectPreviousKeyView(nil) } else { window.selectNextKeyView(nil) }
                    return .handled
                }
            if let problem {
                Label(problem, systemImage: "exclamationmark.triangle").font(.system(size: 12, weight: .semibold)).foregroundStyle(palette.negative)
                    .padding(.leading, 6).accessibilityAddTraits(.isStaticText)
            }
        }
    }
    private var details: some View {
        let facts = PlayerReport.Fact.allCases.filter { model.reportFacts[$0] != nil }
        return VStack(alignment: .leading, spacing: 8) {
            Text("Sent with it. Clear what you want to leave out.").font(.system(size: 13, weight: .semibold)).foregroundStyle(palette.secondary)
            ForEach(facts, id: \.self) { fact in
                let text = model.reportFacts[fact] ?? ""
                Checkbox(fact == .app ? "CoD2 Unbound \(text)" : fact == .window ? "Picture \(text)" : text,
                         isOn: Binding(get: { typed.facts[fact] != nil }, set: { typed.facts[fact] = $0 ? text : nil }))
            }
        }
        .padding(.horizontal, 6)
    }

    // MARK: Has this been reported?

    /// GitHub is asked when the button is pressed, never before.
    private var reported: some View {
        let issues: [PlayerReportSender.SimilarIssue] = { if case .found(let issues) = asked { issues } else { [] } }()
        let said: String = switch asked {
        case .no: "Asks GitHub for open issues with the same words, only when you press this."
        case .nothing: "Write what happened first."
        case .asking: "Asking GitHub…"
        case .failed: "GitHub didn’t answer. You can send your report anyway."
        case .found(let issues):
            "\(["No open issue has", "One open issue has", "Two open issues have", "Three open issues have"][min(3, issues.count)]) similar words in the title."
                + (issues.isEmpty ? "" : " If one says the same, the project knows it already.")
        }
        return FormGroup {
            FormRow("Has this been reported?", detail: said) {
                Button("Look on GitHub", action: look).glassAction().controlSize(.large).disabled(asked == .asking)
            }
            ForEach(issues) { issue in
                FormRow(issue.title) {
                    SymbolButton("arrow.up.right", label: "Open “\(issue.title)” on GitHub", help: "Open on GitHub") { NSWorkspace.shared.open(issue.address) }
                }
            }
        }
        .fixedSize(horizontal: false, vertical: true)
    }
    private func look() {
        guard !typed.what.trimmingCharacters(in: .whitespacesAndNewlines).isEmpty else { asked = .nothing; return }
        asked = .asking
        let report = typed
        Task { asked = await model.reportSender?.similarIssues(report).map(Asked.found) ?? .failed }
    }

    @ViewBuilder private func refused(_ refusal: Refusal) -> some View {
        let whole = refusal.report.githubForm().whole
        Banner(.error, title: refusal.why.title, message: refusal.why.text + (whole ? "" : " Your text is too long to be filled in on GitHub. Copy it first.")) {
            if !whole { CopyButton(title: "Copy Text", text: refusal.report.written) }
        }
    }

    // MARK: What becomes public, and what became of it

    private func preview(_ report: PlayerReport) -> some View {
        let busy = sending != nil, issue = report.issue, shape = RoundedRectangle(cornerRadius: 16, style: .continuous)
        return SheetScaffold(icon: .symbol("eye"), title: "What becomes public", message: "This is the whole issue. Everybody can read it, and it can’t be taken back from here.",
                             width: 600, scrollHeight: Self.formHeight,
                             actions: [SheetAction(title: "Back", role: .leading, enabled: !busy) { stage = .form },
                                       SheetAction(title: "Cancel", role: .cancel, enabled: !busy, action: close),
                                       SheetAction(title: busy ? "Sending…" : "Send Report", role: .primary, enabled: !busy) { send(report) }]) {
            VStack(alignment: .leading, spacing: 12) {
                Text(issue.title).font(.system(size: 15, weight: .semibold)).foregroundStyle(palette.heading).fixedSize(horizontal: false, vertical: true).accessibilityAddTraits(.isHeader)
                Text(issue.intro).font(.system(size: 13)).foregroundStyle(palette.secondary).fixedSize(horizontal: false, vertical: true)
                ForEach(issue.parts, id: \.title) { part in
                    VStack(alignment: .leading, spacing: 6) {
                        Text(part.title).font(.system(size: 13, weight: .semibold)).foregroundStyle(palette.text).accessibilityAddTraits(.isHeader)
                        Text(part.text).font(.typewriter(12)).foregroundStyle(palette.secondary).lineSpacing(3).fixedSize(horizontal: false, vertical: true)
                            .frame(maxWidth: .infinity, alignment: .leading).padding(.horizontal, 12).padding(.vertical, 10)
                            .background(palette.field, in: RoundedRectangle(cornerRadius: 10, style: .continuous))
                            .overlay(RoundedRectangle(cornerRadius: 10, style: .continuous).strokeBorder(palette.wellStroke, lineWidth: 1))
                    }
                }
            }
            .textSelection(.enabled)
            .frame(maxWidth: .infinity, alignment: .leading)
            .padding(16)
            .background(palette.well, in: shape).overlay(shape.strokeBorder(palette.wellStroke, lineWidth: 1))
        }
    }

    private func sent(_ address: URL) -> some View {
        let shape = RoundedRectangle(cornerRadius: 12, style: .continuous)
        return SheetScaffold(icon: .symbol("checkmark.circle", positive: true), title: "Thank you. Your report is on GitHub",
                             message: "Keep the link: answers and questions appear there, and CoD2 Unbound can’t tell you about them.", width: 600,
                             actions: [SheetAction(title: "Open on GitHub") { NSWorkspace.shared.open(address) },
                                       SheetAction(title: "Done", role: .primary, initialFocus: true, action: close)]) {
            VStack(alignment: .leading, spacing: 12) {
                Text(address.absoluteString).font(.typewriter(13, bold: true)).foregroundStyle(palette.address).textSelection(.enabled)
                    .frame(maxWidth: .infinity, alignment: .leading).padding(.horizontal, 14).padding(.vertical, 12)
                    .background(palette.well, in: shape).overlay(shape.strokeBorder(palette.wellStroke, lineWidth: 1))
                FormGroup {
                    FormRow("Keep the logs too", detail: "Somebody may ask in the issue for a saved problem report: one file with the logs, names and passwords blanked.") {
                        Button(ProblemReportWords.action) { savingLogs = true }.glassAction().controlSize(.large)
                    }
                }
                .fixedSize(horizontal: false, vertical: true)
            }
        } note: { CopyButton(title: "Copy Link", text: address.absoluteString) }
        .sheet(isPresented: $savingLogs) { ProblemReportSheet(model: model) { savingLogs = false }.sheetShapeAudit() }
    }
}

private struct CopyButton: View {
    var title: String
    var text: String
    @State private var copied = false
    var body: some View {
        Button(copied ? "Copied" : title) {
            NSPasteboard.general.clearContents()
            NSPasteboard.general.setString(text, forType: .string)
            copied = true
        }
        .glassAction().controlSize(.large).fixedSize()
        .task(id: copied) { if copied { try? await Task.sleep(for: .seconds(2)); copied = false } }
    }
}

extension LauncherModel {
    /// The review harness's state of Report a Problem.
    struct ReportPreview {
        var typed: PlayerReport
        var stage = ReportProblemSheet.Stage.form
        var refusal: ReportProblemSheet.Refusal?
        var asked = ReportProblemSheet.Asked.no
        var problems: [PlayerReport.Words: String] = [:]
    }

    /// The service that takes reports. The harness has none, and a run without a person only the one it names.
    static func reportSender(snapshot: Bool) -> PlayerReportSender? {
        if snapshot { return nil }
        let environment = ProcessInfo.processInfo.environment
        if let address = environment["COD2_REPORT_URL"].flatMap(URL.init(string:)) { return PlayerReportSender(service: address, search: address.appendingPathComponent("search")) }
        return environment["COD2_SETUP_NONINTERACTIVE"] == "1" ? nil : PlayerReportSender()
    }
    /// The details that go with a report, each one a line the player can leave out.
    var reportFacts: [PlayerReport.Fact: String] {
        let details = reportDetails
        let texts: [PlayerReport.Fact: String] = [
            .app: details.lines[0].replacingOccurrences(of: "CoD2 Unbound ", with: "") + " for Mac", .games: details.engines.joined(separator: " · "),
            .system: "macOS \(details.macOS) · \(details.model)",
            .graphics: "\(snapshot || chosenEngine.renderer(settings.renderer, in: gameBundle) == .metal ? "Metal" : "OpenGL"), \(details.shaders) shaders", .window: details.display,
        ]
        return texts.compactMapValues(PlayerReport.fact)
    }
    /// The project's bug form on GitHub with what the player wrote. The person decides whether to post it.
    func openIssue(_ report: PlayerReport) {
        if let url = report.githubForm().address, !snapshot { NSWorkspace.shared.open(url) }
    }

    /// Preview states of Report a Problem for the review harness.
    func previewReport(_ screen: String) -> Bool {
        guard screen.hasPrefix("sheet-report") else { return false }
        var typed = PlayerReport(what: "The map stops loading when I join a server that needs a download.", before: "I joined 203.0.113.9:28960 from Favorites.",
                                 expected: "The map loads.", place: .joining, often: .sometimes, facts: reportFacts)
        let report = typed.cleaned().report
        var preview = ReportPreview(typed: typed)
        switch screen {
        case "sheet-report-empty":
            typed = PlayerReport(facts: reportFacts); preview.typed = typed
        case "sheet-report-problem":
            typed.what = ""; preview = ReportPreview(typed: typed); preview.problems = typed.cleaned().problems
        case "sheet-report-found":
            preview.asked = .found([.init(title: "Loading stops at a server’s download", address: PlayerReportSender.issueLink(12)), .init(title: "A map from a server never finishes loading", address: PlayerReportSender.issueLink(34))])
        case "sheet-report-public": preview.stage = .preview(report)
        case "sheet-report-offline": preview.refusal = .init(why: .offline, report: report)
        case "sheet-report-limit":
            var long = report; long.what = String(repeating: "Что-то не так. ", count: 100)
            preview.refusal = .init(why: .hour, report: long)
        case "sheet-report-sent": preview.stage = .sent(PlayerReportSender.issueLink(1234))
        case "sheet-report-closed": preview.stage = .closed
        case "sheet-report": break
        default: return false
        }
        previewReport = preview
        sheet = .reportProblem
        return true
    }
}
