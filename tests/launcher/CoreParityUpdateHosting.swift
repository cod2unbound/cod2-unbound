import Foundation

@MainActor final class HostedUpdateParity {
    static func build() -> [[String: Any]] {
        let parity = HostedUpdateParity()
        let install = AppUpdate.Offer(version: "9.0.0", archive: AppUpdate.releases, archiveSize: 1, sums: AppUpdate.releases)
        func first(_ players: Int?) -> UpdateHostedServer {
            .init(id: "one", name: "^2Juniper Rifles", players: players)
        }
        func second(_ players: Int?) -> UpdateHostedServer {
            .init(id: "two", name: "Linden Practice", players: players)
        }
        let cases = [[], [first(0)], [first(1)], [first(3)], [first(nil)],
                     [first(0), second(0)], [first(1), second(0)], [first(1), second(2)], [first(2), second(nil)]]
        return cases.map { inputs in
            let servers = inputs.map { UpdateHostedServer(id: $0.id, name: QuakeColors.plain($0.name), players: $0.players) }
            var result: [String: Any] = [
                "servers": inputs.map { ["id": $0.id, "name": $0.name, "players": $0.players as Any? ?? NSNull()] },
                "summaries": servers.map(\.summary),
                "settingsButtonTitle": settingsButtonTitle(servers),
                "homeButtonTitle": homeButtonTitle,
                "hostingNotice": servers.isEmpty ? NSNull() : hostingNotice(servers),
                "confirmation": NSNull()
            ]
            if !servers.isEmpty {
                let question = parity.updateServerConfirmation(servers, offer: install) { _, _ in
                    preconditionFailure("Copy fixtures never fetch update files")
                }
                result["confirmation"] = ["title": question.title, "message": question.message,
                                           "actionTitle": question.actionTitle, "cancelTitle": cancelTitle]
            }
            return result
        }
    }

    func beginUpdate(_ offer: AppUpdate.Offer, stopping: Set<String>, fetch: @escaping AppUpdate.AssetFetch) {
        preconditionFailure("Copy fixtures never start an installation")
    }
}
