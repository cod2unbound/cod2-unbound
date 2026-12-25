import Foundation

/// The ready check beside a server in plain words. A match is scoped to the cited rules; unknown is never a pass. The
/// Windows launcher's ServerReadyWords says the same, checked by core_parity.sh.
struct ReadyCheckPresentation {
    enum Kind: String, Equatable { case unavailable, unknown, needsChange, serverSets, matches }
    /// `id` is the setting's console name, in small letters.
    struct Line: Identifiable, Equatable { let id: String; let text: String }
    let kind: Kind
    let title: String
    let message: String?
    /// What the player would have to change.
    let changes: [Line]
    /// “The server sets your rate and snaps when you join.”
    let serverSets: String?
    /// What “Fix for this server only” would use, in words: “Frame rate cap 250 fps instead of 333 fps”.
    let fixes: [String]
    /// Details: the cited rules, console names, sources and what isn't checked.
    let exact: [String]
    var canFix: Bool { kind == .needsChange && !fixes.isEmpty }

    static let serverSetsNote = "This server sets some of your settings when you join. Some of them can stay that way after you leave."
    static func ready(_ loadout: String) -> String { "Your “\(loadout)” loadout is ready for this server" }

    init(report: ConfigReadyReport?, loadout: String, rules: ConfigRules?, spec: (String) -> ConfigSettingSpec?, title settingTitle: (String) -> String?) {
        guard let report else {
            kind = .unavailable; title = "We can’t check this server"
            message = "Configs aren’t available, so your loadout can’t be compared with this server’s rules."
            changes = []; serverSets = nil; fixes = []; exact = []
            return
        }
        func name(_ setting: String) -> String { spec(setting)?.title ?? settingTitle(setting) ?? "A setting" }
        func shown(_ setting: String, _ value: String?) -> String {
            guard let value else { return "not set" }
            return spec(setting).map { ConfigValues.display($0, value) } ?? value
        }
        let matched = report.rulesetIDs.flatMap { rules?.resolvedRules(id: $0) ?? [] }
        func allowed(_ setting: String) -> String {
            for rule in matched where rule.setting.lowercased() == setting && !rule.advisory {
                let c = rule.constraint, unit = spec(setting)?.unit.map { " " + $0 } ?? ""
                switch c.kind {
                case .range:
                    if let low = c.minimum, let high = c.maximum { return " This server allows \(ConfigValues.format(low))–\(ConfigValues.format(high))\(unit)." }
                case .exact:
                    if let value = c.value { return " This server uses \(shown(setting, value))." }
                case .forbiddenValues:
                    if let values = c.forbiddenValues, !values.isEmpty { return " This server doesn’t allow \(values.map { shown(setting, $0) }.joined(separator: " or "))." }
                default: continue
                }
            }
            return ""
        }
        var changes: [Line] = [], sets: Set<String> = []
        for detail in report.details {
            let setting = detail.setting.lowercased()
            if setting == "wait" {
                changes.append(.init(id: setting, text: "Binds that pause between commands won’t work here, because this server turns pauses off. Review those binds before you join."))
            } else if detail.serverOwned {
                if detail.status != .ok || detail.value == nil { sets.insert(name(setting).lowercased()) }
            } else {
                switch detail.status {
                case .violation: changes.append(.init(id: setting, text: "\(name(setting)) is \(shown(setting, detail.value)) in this loadout." + allowed(setting)))
                case .conflict: changes.append(.init(id: setting, text: "The listed rules disagree about \(name(setting).lowercased()), so check it before you join."))
                case .warning: changes.append(.init(id: setting, text: "\(name(setting)) is \(shown(setting, detail.value)). This server’s rules advise against it."))
                case .ok, .unknown: break
                }
            }
        }
        // Name a few; Details lists every one.
        let names = sets.sorted(), few = names.count > 3 ? names.prefix(2) + ["\(names.count - 2) other settings"] : names[...]
        let serverSets = few.last.map { last in "The server sets your " + (few.count == 1 ? "" : few.dropLast().joined(separator: ", ") + " and ") + last + " when you join." }

        let titles = report.rulesetIDs.map { id in rules?.ruleset(id: id)?.title ?? id }
        var exact: [String] = []
        if !titles.isEmpty { exact.append("Rules: " + zip(titles, report.rulesetIDs).map { "\($0) (\($1))" }.joined(separator: ", ")) }
        for detail in report.details {
            var line = "\(detail.setting) \"\(detail.value ?? "not set")\" · \(detail.status.rawValue)\(detail.serverOwned ? " · set by the server" : ""): \(detail.reason)"
            if let source = detail.sources.first { line += " Source: \(source.sourceURL), \(Self.sourceDate(source.sourceDate))." }
            exact.append(line)
        }
        exact += report.limitations
        if !report.facts.isEmpty { exact.append("Advertised: " + report.facts.keys.sorted().map { "\($0) \"\(report.facts[$0]!)\"" }.joined(separator: ", ")) }
        self.exact = exact
        fixes = report.fixes.keys.sorted().map { setting in
            let current = report.details.first { $0.setting.lowercased() == setting.lowercased() }?.value
            return "\(name(setting)) \(shown(setting, report.fixes[setting])) instead of \(shown(setting, current))"
        }
        switch report.status {
        case .unknown:
            kind = .unknown; title = "We don’t know this server’s rules"
            message = "League and competitive servers often limit your frame rate cap and connection settings. If you keep a loadout for those servers, choose it for this game."
            self.changes = []; self.serverSets = nil
        case .needsChanges where !changes.isEmpty:
            kind = .needsChange
            title = "Your “\(loadout)” loadout needs \(changes.count == 1 ? "one change" : "\(changes.count) changes") here"
            message = nil
            self.changes = changes; self.serverSets = serverSets
        case .needsChanges:
            kind = .serverSets; title = Self.ready(loadout)
            message = "Your loadout doesn’t need to change. Some of these settings can stay that way after you leave."
            self.changes = []; self.serverSets = serverSets
        case .matchesKnownRules:
            kind = .matches; title = Self.ready(loadout)
            message = "Your saved settings match the rules listed for \(titles.joined(separator: " and ")). Only those settings are checked."
            self.changes = []; self.serverSets = serverSets
        }
    }

    /// “Frame rate cap 250 fps, …”: the values a fix uses.
    static func values(_ overrides: [String: String], spec: (String) -> ConfigSettingSpec?) -> String {
        overrides.keys.sorted().map { setting in
            "\(spec(setting)?.title ?? "A setting") \(spec(setting).map { ConfigValues.display($0, overrides[setting]) } ?? overrides[setting] ?? "")"
        }.joined(separator: ", ")
    }

    static func sourceDate(_ text: String) -> String {
        let formatter = DateFormatter()
        formatter.locale = Locale(identifier: "en_US_POSIX"); formatter.dateFormat = "yyyy-MM-dd"; formatter.timeZone = .current
        guard let date = formatter.date(from: String(text.prefix(10))) else { return text }
        return "checked " + StencilDate.day(date) + " " + String(Calendar.current.component(.year, from: date))
    }
}
