import AppKit
import SwiftUI

/// Settings › Advanced › Uninstall… (SetUninstall board): what stays and what goes, then the removal and how it ended.
struct UninstallSheet: View {
    @ObservedObject var model: LauncherModel
    @Environment(\.palette) private var palette
    private static let width: CGFloat = 560

    var body: some View {
        Group {
            if let state = model.uninstall {
                switch state.phase {
                case .asking: asking(state)
                case .working(let progress, let label): working(progress, label)
                case .failed(let failures): failed(failures)
                case .appStayed: appStayed
                case .done: done(state)
                }
            }
        }
        .interactiveDismissDisabled(model.uninstalling)
        .confirmationAlert($model.uninstallConfirmation)
    }

    private func asking(_ state: UninstallSheetState) -> some View {
        let servers = model.uninstallServers
        let unclear = state.sizes?.gameUnclear == true
        return SheetScaffold(icon: .symbol("trash"), title: UninstallWords.title, message: UninstallWords.message(state.sizes), width: Self.width, actions: [
            .cancel("Cancel", model.cancelUninstall),
            SheetAction(title: servers.isEmpty ? "Uninstall" : UninstallWords.stopAction(servers.count) + "…", role: .destructive,
                        enabled: !model.gameRunning, action: model.requestUninstall)
        ]) {
            if model.gameRunning { Banner(.neutral, message: UninstallWords.gameRunning) } else {
                if let problem = state.problem { Banner(.error, message: problem) }
                if !servers.isEmpty { Banner(.neutral, message: UninstallWords.serversBanner(servers)) }
            }
            FormGroup {
                RadioRow("Keep my files", isOn: !state.choice.files) { model.uninstall?.choice.files = false } detail: {
                    let size = state.sizes.map { " (\(SettingsText.bytes($0.files)))" } ?? ""
                    Text("Loadouts, settings, demos, screenshots, logs and hosted servers stay in \(path(PathDisplay.short(model.home.path)))\(size), ready if you install the app again.")
                } more: { EmptyView() }
                RadioRow("Move my files to the Trash too", isOn: state.choice.files) { model.uninstall?.choice.files = true } detail: {
                    Text(unclear ? UninstallWords.gameUnclear : "You can put them back until you empty the Trash.")
                } more: {
                    if state.choice.files, let sizes = state.sizes {
                        list(UninstallWords.lines(sizes))
                        if let left = UninstallWords.otherGames(sizes.otherGames) {
                            Text(left).font(.system(size: 12)).foregroundStyle(palette.text).fixedSize(horizontal: false, vertical: true).padding(.top, 5)
                        }
                    }
                }
                .disabled(unclear)
            }
            if let ending = state.keyEnding {
                FormGroup {
                    FormRow("Remove my CD key from this Mac", detail: UninstallWords.cdKeyDetail(ending: ending, removed: state.choice.cdKey), symbol: "key",
                            isOn: Binding(get: { model.uninstall?.choice.cdKey ?? false }, set: { model.uninstall?.choice.cdKey = $0 }))
                }
            }
            if !model.dataPath.isEmpty {
                Text("Your Call of Duty 2 game folder, \(path(PathDisplay.short(model.dataPath))), isn’t touched.")
                    .font(.system(size: 12)).foregroundStyle(palette.tertiary).fixedSize(horizontal: false, vertical: true).padding(.horizontal, 6)
            }
        } note: {
            if state.sizes == nil { Text("Reading sizes…") }
        }
    }
    private func path(_ text: String) -> Text { Text(text).font(.typewriter(11.5)).foregroundStyle(palette.address) }
    private func list(_ lines: [(name: String, value: String)]) -> some View {
        VStack(spacing: 5) {
            ForEach(lines, id: \.name) { line in
                HStack(alignment: .firstTextBaseline, spacing: 12) {
                    Text(line.name).foregroundStyle(palette.text)
                    Spacer(minLength: 8)
                    Text(line.value).foregroundStyle(palette.secondary).monospacedDigit()
                }
                .font(.system(size: 12)).accessibilityElement(children: .combine)
            }
        }
        .padding(.top, 7)
    }

    private func working(_ progress: Double, _ label: String) -> some View {
        SheetScaffold(icon: .symbol("trash"), title: "Uninstalling CoD2 Unbound…", message: "This takes a few seconds.", width: Self.width, actions: []) {
            VStack(alignment: .leading, spacing: 8) {
                ProgressBar(label, value: progress)
                Text(label).font(.system(size: 12)).foregroundStyle(palette.tertiary)
            }
        }
    }

    private func failed(_ failures: [UninstallFailure]) -> some View {
        SheetScaffold(icon: .symbol("exclamationmark.triangle", negative: true), title: UninstallWords.failedTitle,
                      message: "Everything else you chose is in the Trash. The app is still installed, so you can try again.", width: Self.width, actions: [
            SheetAction(title: "Quit", action: model.quitUninstalled),
            SheetAction(title: "Try Again", role: .destructive, action: model.retryUninstall)
        ]) {
            FormGroup {
                ForEach(failures) { failure in
                    FormRow(PathDisplay.short(failure.path), detail: UninstallWords.reason(failure), pathTitle: failure.reason != .keychain) {
                        if failure.reason != .keychain {
                            Button("Show in Finder") { model.showUninstallFailure(failure) }.glassAction().controlSize(.large)
                        }
                    }
                }
            }
        }
    }
    private var appStayed: some View {
        let folder = PathDisplay.short(model.snapshot ? "/Applications" : Bundle.main.bundleURL.deletingLastPathComponent().path)
        return SheetScaffold(icon: .symbol("exclamationmark.triangle", negative: true), title: UninstallWords.appStayedTitle,
                             message: "macOS didn’t let the app move itself. Drag it from \(folder) to the Trash; Finder may ask for an administrator’s password. Your files are as you chose.",
                             messagePath: folder, width: Self.width, actions: [
            SheetAction(title: "Quit", action: model.quitUninstalled),
            .primary("Quit and Show in Finder", model.quitAndShowApp)
        ]) { EmptyView() }
    }
    private func done(_ state: UninstallSheetState) -> some View {
        SheetScaffold(icon: .symbol("checkmark.circle", positive: true), title: UninstallWords.doneTitle,
                      message: UninstallWords.done(state.choice, hadKey: state.keyEnding != nil, freed: state.freed, otherGames: state.sizes?.otherGames ?? []), width: Self.width,
                      actions: [.primary("Quit", model.quitUninstalled)]) { EmptyView() }
    }
}

/// One of a few answers in a form group: the native mark on the left, the answer, and what it means.
struct RadioRow<Detail: View, More: View>: View {
    var title: String
    var isOn: Bool
    var choose: () -> Void
    @ViewBuilder var detail: Detail
    @ViewBuilder var more: More
    @Environment(\.palette) private var palette
    @Environment(\.formContext) private var context
    @Environment(\.isEnabled) private var isEnabled
    init(_ title: String, isOn: Bool, choose: @escaping () -> Void, @ViewBuilder detail: () -> Detail, @ViewBuilder more: () -> More) {
        self.title = title; self.isOn = isOn; self.choose = choose; self.detail = detail(); self.more = more()
    }
    var body: some View {
        Button(action: choose) {
            HStack(alignment: .firstTextBaseline, spacing: 14) {
                Image(systemName: isOn ? "largecircle.fill.circle" : "circle").font(.system(size: 15))
                    .foregroundStyle(isOn ? palette.control : palette.tertiary).opacity(isEnabled ? 1 : 0.45).accessibilityHidden(true)
                VStack(alignment: .leading, spacing: 3) {
                    Text(title).font(.system(size: 14)).foregroundStyle(palette.text).opacity(isEnabled ? 1 : 0.45)
                    detail.font(.system(size: 12)).foregroundStyle(palette.tertiary).lineSpacing(1.5).fixedSize(horizontal: false, vertical: true)
                    more
                }
                .frame(maxWidth: .infinity, alignment: .leading)
            }
            .padding(.horizontal, FormMetrics.rowInset(context)).padding(.vertical, 10)
            .contentShape(Rectangle())
        }
        .radioAction()
        .overlay(alignment: .top) { Rectangle().fill(palette.separator).frame(height: 1) }
        .accessibilityAddTraits(isOn ? .isSelected : [])
    }
}
