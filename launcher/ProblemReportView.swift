import AppKit
import SwiftUI
import UniformTypeIdentifiers

// Save Problem Report… (SheetReport boards): one sheet in four states, with the system's save panel between
// the first two. What goes in, the blanking and the file are in ProblemReport.swift.

enum ProblemReportPhase: Equatable, Sendable {
    case ready, saving(step: Int), saved(URL, bytes: Int), failed(ProblemReportFailure)
}

@MainActor final class ProblemReportSaver: ObservableObject {
    @Published private(set) var phase: ProblemReportPhase
    /// Saving, also in the first second, before the sheet says so.
    @Published private(set) var busy = false
    private var step = 0
    private var job: Task<Int, any Error>?
    private var target: URL?
    init(phase: ProblemReportPhase = .ready) { self.phase = phase }

    /// The system's save panel over the sheet: the Desktop and a dated name, or where the last try was meant to go.
    func choose(in window: NSWindow?, panel: NSSavePanel, input: @escaping @MainActor () -> ProblemReportInput?) {
        guard !busy else { return }
        panel.allowedContentTypes = [.zip]
        panel.isExtensionHidden = false
        panel.directoryURL = target?.deletingLastPathComponent() ?? FileManager.default.urls(for: .desktopDirectory, in: .userDomainMask).first
        panel.nameFieldStringValue = target?.lastPathComponent ?? ProblemReportWords.fileName(stamp: ProblemReportWords.stamp(Date()))
        let chosen: (NSApplication.ModalResponse) -> Void = { [weak self] response in
            guard response == .OK, let url = panel.url, let input = input() else { return }
            self?.save(input, to: url)
        }
        if let window { panel.beginSheetModal(for: window, completionHandler: chosen) } else { panel.begin(completionHandler: chosen) }
    }
    func save(_ input: ProblemReportInput, to url: URL) {
        guard !busy else { return }
        busy = true; step = 0; target = url
        let job = Task.detached(priority: .userInitiated) { [weak self] in
            try ProblemReportBuilder.save(input, to: url, progress: { step in Task { @MainActor in self?.advance(to: step) } })
        }
        self.job = job
        Task {
            let reveal = Task {
                try await Task.sleep(for: .seconds(1))
                if busy { phase = .saving(step: step) }
            }
            let result = await job.result
            reveal.cancel()
            busy = false; self.job = nil
            switch result {
            case .success(let bytes): finish(.saved(url, bytes: bytes), ProblemReportWords.savedTitle)
            case .failure(is CancellationError): phase = .ready
            case .failure(let error):
                finish(.failed(error as? ProblemReportFailure ?? .cannotWrite(folder: FileManager.default.displayName(atPath: url.deletingLastPathComponent().path))),
                       ProblemReportWords.failedTitle)
            }
        }
    }
    /// Stops the save; the unfinished file is removed.
    func cancel() { job?.cancel() }
    private func advance(to step: Int) {
        self.step = max(self.step, step)
        if case .saving = phase { phase = .saving(step: self.step) }
    }
    private func finish(_ phase: ProblemReportPhase, _ announcement: String) {
        self.phase = phase
        NSAccessibility.post(element: NSApp as Any, notification: .announcementRequested, userInfo: [.announcement: announcement])
    }
}

struct ProblemReportSheet: View {
    @ObservedObject var model: LauncherModel
    /// Closes this sheet only: it can rise over Report a Problem or The game couldn't start.
    var close: () -> Void
    @StateObject private var saver: ProblemReportSaver
    @Environment(\.palette) private var palette
    init(model: LauncherModel, close: @escaping () -> Void) {
        self.model = model; self.close = close
        _saver = StateObject(wrappedValue: ProblemReportSaver(phase: model.previewProblemReport ?? .ready))
    }
    var body: some View {
        Group {
            switch saver.phase {
            case .ready: ready
            case .saving(let step): saving(step)
            case .saved(let url, let bytes): saved(url, bytes)
            case .failed(let failure): failed(failure)
            }
        }
        .onDisappear { saver.cancel() }
        .task {
            // The review harness's picture of the save panel over the sheet.
            guard model.previewProblemReportPanel else { return }
            try? await Task.sleep(for: .milliseconds(400))
            choose()
        }
    }
    private func choose() {
        saver.choose(in: NSApp.keyWindow, panel: model.makeExportPanel()) { model.snapshot ? nil : model.problemReportInput() }
    }
    private func cancel() { saver.cancel(); close() }

    private var ready: some View {
        let details = model.reportDetails
        return SheetScaffold(icon: .symbol("ladybug"), title: ProblemReportWords.title, message: ProblemReportWords.message, width: 600,
                             actions: [.cancel { cancel() },
                                       SheetAction(title: ProblemReportWords.save, role: .primary, enabled: !saver.busy, initialFocus: true) { choose() }]) {
            VStack(alignment: .leading, spacing: 16) {
                group(ProblemReportWords.inTitle, ProblemReportWords.inRows(release: details.lines[0], system: "macOS " + details.macOS))
                group(ProblemReportWords.outTitle, ProblemReportWords.outRows)
                Text(ProblemReportWords.staysIn).font(.system(size: 12)).foregroundStyle(palette.tertiary).lineSpacing(1.5)
                    .fixedSize(horizontal: false, vertical: true).padding(.horizontal, 6)
            }
        }
    }
    private func group(_ title: String, _ rows: [(title: String, detail: String)]) -> some View {
        VStack(alignment: .leading, spacing: 6) {
            Text(title).font(.system(size: 12, weight: .semibold)).foregroundStyle(palette.secondary).padding(.leading, 4).accessibilityAddTraits(.isHeader)
            FormGroup {
                ForEach(rows, id: \.title) { row in
                    HStack(alignment: .firstTextBaseline, spacing: 14) {
                        Text(row.title).font(.system(size: 13, weight: .semibold)).foregroundStyle(palette.text).frame(width: 120, alignment: .leading)
                        Text(row.detail).font(.system(size: 12)).foregroundStyle(palette.tertiary).lineSpacing(1.5)
                            .frame(maxWidth: .infinity, alignment: .leading).fixedSize(horizontal: false, vertical: true)
                    }
                    .padding(.horizontal, 16).padding(.vertical, 10)
                    .overlay(alignment: .top) { Rectangle().fill(palette.separator).frame(height: 1) }
                    .accessibilityElement(children: .combine).accessibilityAddTraits(.isStaticText)
                }
            }
        }
    }
    private func saving(_ step: Int) -> some View {
        SheetScaffold(icon: .symbol("ladybug"), title: ProblemReportWords.savingTitle, message: ProblemReportWords.savingMessage, width: 600,
                      actions: [SheetAction(title: "Cancel", role: .cancel, initialFocus: true) { cancel() }]) {
            VStack(alignment: .leading, spacing: 8) {
                ProgressBar("Saving the problem report", value: Double(step + 1) / Double(ProblemReportWords.steps.count))
                Text(ProblemReportWords.step(step)).font(.system(size: 12)).monospacedDigit().foregroundStyle(palette.tertiary)
            }
            .padding(.horizontal, 4)
        }
    }
    private func saved(_ url: URL, _ bytes: Int) -> some View {
        let folder = url.deletingLastPathComponent().standardizedFileURL
        let desktop = FileManager.default.urls(for: .desktopDirectory, in: .userDomainMask).first?.standardizedFileURL
        return SheetScaffold(icon: .symbol("checkmark.circle", positive: true), title: ProblemReportWords.savedTitle,
                             message: ProblemReportWords.saved(folder: folder.path == desktop?.path ? nil : FileManager.default.displayName(atPath: folder.path),
                                                               size: MediaFacts.sizeLabel(bytes)), width: 600,
                             actions: [SheetAction(title: ProblemReportWords.show, role: .leading) { NSWorkspace.shared.activateFileViewerSelecting([url]) },
                                       SheetAction(title: ProblemReportWords.done, role: .primary, initialFocus: true) { close() }]) {
            Text(url.lastPathComponent).font(.typewriter(12)).foregroundStyle(palette.address).textSelection(.enabled)
                .fixedSize(horizontal: false, vertical: true).frame(maxWidth: .infinity, alignment: .leading)
                .padding(.horizontal, 14).padding(.vertical, 12)
                .background(palette.well, in: RoundedRectangle(cornerRadius: 16, style: .continuous))
                .overlay(RoundedRectangle(cornerRadius: 16, style: .continuous).strokeBorder(palette.wellStroke, lineWidth: 1))
                .shapeAudit(.inset, .rounded(16), "report file name")
        }
    }
    private func failed(_ failure: ProblemReportFailure) -> some View {
        SheetScaffold(icon: .symbol("exclamationmark.triangle", negative: true), title: ProblemReportWords.failedTitle, message: failure.message, width: 600,
                      actions: [.cancel { cancel() },
                                SheetAction(title: ProblemReportWords.tryAgain, role: .primary, initialFocus: true) { choose() }]) { EmptyView() }
    }
}

@MainActor extension LauncherModel {
    /// Help › Save Problem Report… and Settings › About.
    func saveProblemReport() { present(.problemReport) }
    /// What the report's gatherer can't read from a file, as it is now.
    func problemReportInput() -> ProblemReportInput {
        flushSettings()
        return ProblemReportInput(home: home, dataPath: dataPath, archives: GameArchives.names, details: reportDetails,
                                  renderer: settings.renderer == .metal ? "Metal" : "OpenGL", renderScale: settings.renderer == .metal ? settings.renderScale : 100,
                                  menusInstalled: CoD2xFiles.status(home: home, dataPath: dataPath).installed, keyStored: keyVerified)
    }
    #if COD2_LAUNCHER_SNAPSHOTS
    /// The review harness's states of the sheet (SheetReport boards), over Home.
    func previewProblemReport(_ screen: String) -> Bool {
        let desktop = FileManager.default.urls(for: .desktopDirectory, in: .userDomainMask).first ?? home
        switch screen {
        case "sheet-problem-report": break
        case "sheet-problem-report-panel": previewProblemReportPanel = true
        case "sheet-problem-report-saving": previewProblemReport = .saving(step: 2)
        case "sheet-problem-report-saved": previewProblemReport = .saved(desktop.appendingPathComponent("CoD2 Unbound problem report 2026-12-19 14.02.zip"), bytes: 1_800_000)
        case "sheet-problem-report-failed": previewProblemReport = .failed(.noSpace(volume: "Macintosh HD", bytes: 1_800_000))
        case "sheet-problem-report-failed-write": previewProblemReport = .failed(.cannotWrite(folder: "Shared"))
        case "sheet-problem-report-failed-check": previewProblemReport = .failed(.checkFailed)
        default: return false
        }
        page = .home; sheet = .problemReport
        return true
    }
    #endif
}
