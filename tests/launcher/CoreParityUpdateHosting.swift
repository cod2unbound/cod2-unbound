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

    /// After the launcher's own update, and after servers that didn't stop: the shared words (UpdateWords and the
    /// failure's reason) and which records left by the version before apply to an opening.
    static func installed() -> [String: Any] {
        let stopped: [[String]] = [[], ["^2Sunday Rifles · Scrim"], [""], ["Sunday Rifles · Scrim", "Juniper Practice"],
                                   ["Sunday Rifles · Scrim", "Juniper Practice", "Linden"]]
        let checked = ["Last checked today at 09:12.", "Not checked yet."]
        let notices: [[String: Any]] = stopped.map { raw in
            let names = raw.map(QuakeColors.plain)
            return ["version": "0.5.2", "previous": "0.5.1", "stopped": raw,
                    "title": UpdateWords.updated("0.5.2"), "stillStopped": UpdateWords.stillStopped(names) as Any? ?? NSNull(),
                    "homeText": UpdateWords.updatedLine("0.5.2", stopped: names),
                    "startServersTitle": names.isEmpty ? NSNull() : UpdateWords.startServers(names.count),
                    "previousLine": UpdateWords.before("0.5.1"),
                    "settingsDetails": checked.map { ["checked": $0, "detail": UpdateWords.updatedDetail(before: "0.5.1", checked: $0)] }]
        }
        let failures: [[String: Any]] = [["Sunday Rifles · Scrim"], [""], ["Sunday Rifles · Scrim", "Juniper Practice"]].map { names in
            ["version": "0.5.1", "servers": names, "title": UpdateWords.installFailed, "detail": UpdateWords.unchanged("0.5.1"),
             "reason": AppUpdate.message(AppUpdate.Failure.serversDidNotStop(names))]
        }
        let encoded = String(decoding: (try? UpdateInstalledRecord(from: "0.5.1", to: "0.5.2", stoppedServers: ["scrim", "practice"]).encoded()) ?? Data(), as: UTF8.self)
        let inputs: [(json: String, version: String, release: String)] = [
            (encoded, "0.5.2", "0.5.2"),
            (#"{"from":"0.5.1","to":"0.5.2"}"#, "0.5.2+3.g1234abcd", "0.5.2"),
            (#"{"from":"0.5.1","to":"0.5.2","stoppedServers":null}"#, "0.5.2", "0.5.2"),
            (#"{"from":"0.5.1","to":"0.5.2","stoppedServers":["scrim",4]}"#, "0.5.2", "0.5.2"),
            (#"{"from":"0.5.1","to":"0.5.2","stoppedServers":["scrim"],"later":true}"#, "0.5.2", "0.5.2"),
            (#"{"from":"0.5.1","to":"0.5.3"}"#, "0.5.2", "0.5.2"),
            (#"{"from":"0.5.2","to":"0.5.2"}"#, "0.5.2", "0.5.2"),
            (#"{"from":"","to":"0.5.2"}"#, "0.5.2", "0.5.2"),
            (#"{"from":5,"to":"0.5.2"}"#, "0.5.2", "0.5.2"),
            (#"{"to":"0.5.2"}"#, "0.5.2", "0.5.2"),
            (#"["0.5.1","0.5.2"]"#, "0.5.2", "0.5.2"),
            ("not json", "0.5.2", "0.5.2")
        ]
        let records: [[String: Any]] = inputs.map { input in
            let record = try? JSONDecoder().decode(UpdateInstalledRecord.self, from: Data(input.json.utf8))
            var row: [String: Any] = ["json": input.json, "version": input.version, "release": input.release, "record": NSNull(),
                                      "applies": record?.applies(to: input.version, release: input.release) ?? false]
            if let record { row["record"] = ["from": record.from, "to": record.to, "stoppedServers": record.stoppedServers] }
            return row
        }
        return ["notices": notices, "failures": failures, "records": records, "fileName": UpdateInstalledRecord.fileName,
                "buttons": ["whatsNew": UpdateWords.whatsNew, "dismiss": UpdateWords.dismiss, "details": UpdateWords.details,
                            "checkNow": UpdateWords.checkNow, "tryAgain": UpdateWords.tryAgain, "withdrawn": UpdateWords.withdrawn("0.5.3")]]
    }

    func beginUpdate(_ offer: AppUpdate.Offer, stopping: Set<String>, fetch: @escaping AppUpdate.AssetFetch) {
        preconditionFailure("Copy fixtures never start an installation")
    }
}
