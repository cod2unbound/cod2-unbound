import Foundation

// The gestures above Join and the ready check's report for one server. The words are ReadyCheckWords.swift; evaluation,
// staging and launch stay in A3 (ConfigReadyCheck, ConfigServerConnection, LauncherModel); this never writes a loadout.

extension ReadyCheckPresentation {
    @MainActor init(report: ConfigReadyReport?, loadout: String, studio: ConfigStudioModel, rules: ConfigRules?) {
        self.init(report: report, loadout: loadout, rules: rules, spec: { studio.spec(named: $0) }, title: { studio.catalog?.setting(named: $0)?.title })
    }
}

/// The card's store: the current report for one server and the three gestures above Launch.
@MainActor final class ServerReadyCheckModel: ObservableObject {
    @Published private(set) var report: ConfigReadyReport?
    @Published private(set) var evaluated = false
    @Published private(set) var checking = false
    private(set) var address: String?
    nonisolated static let rules: ConfigRules? = try? ConfigRules.load()

    /// Reviews the loadout this connection would use: the one chosen for it, or the active one.
    func evaluate(_ model: LauncherModel, address: String) {
        self.address = address
        report = try? model.readyCheck(for: address)
        evaluated = true
    }
    /// Asks this one server again; a failure leaves the check unknown.
    func checkAgain(_ model: LauncherModel, address: String) async {
        checking = true
        defer { checking = false }
        report = try? await model.refreshReadyCheck(for: address)
        self.address = address; evaluated = true
    }
    /// Another saved loadout for this connection only; nil returns to the active loadout.
    func useLoadout(_ id: String?, model: LauncherModel, address: String) {
        do {
            if let id, id != model.studio.activeProfile?.id {
                try model.useLoadoutForServer(id, address: address)
                let name = model.studio.profiles.first { $0.id == id }?.displayName ?? id
                model.studio.announce("Using \(name) for this game only.")
            } else {
                model.serverConnection.clear(); model.objectWillChange.send()
            }
        } catch { model.notice = ConfigImportReviewModel.message(for: error) }
        evaluate(model, address: address)
    }
    /// Stages the report's verified fixes for this connection. No loadout bytes change.
    func fix(_ model: LauncherModel, address: String) {
        do {
            try model.fixForServerOnly(address)
            model.studio.announce("Fixed for this server only. Your loadout is unchanged.")
        } catch { model.notice = ConfigImportReviewModel.message(for: error) }
        evaluate(model, address: address)
    }
    func undo(_ model: LauncherModel, address: String) {
        model.serverConnection.clear(); model.objectWillChange.send()
        evaluate(model, address: address)
    }
    func presentation(_ model: LauncherModel, loadout: String) -> ReadyCheckPresentation {
        ReadyCheckPresentation(report: report, loadout: loadout, studio: model.studio, rules: Self.rules)
    }
}
