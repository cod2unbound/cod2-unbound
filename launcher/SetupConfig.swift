import AppKit
import SwiftUI
import UniformTypeIdentifiers

struct SetupConfigDraft {
    var custom = false
    var reading = false
    var filename = ""
    var error: String?
    var review: ConfigImportReviewModel?
    var accepted: ConfigImportSession?
    var importedName: String?
    var nameBeforeImport = ""
    var shouldCommit = false
}

@MainActor extension LauncherModel {
    func scanSetupProfiles() async {
        guard !dataPath.isEmpty, !LauncherIsBottleDataFolder(dataPath) else {
            setupSuggestedProfile = nil
            return
        }
        let data = URL(fileURLWithPath: dataPath)
        let chosen = setupChosenGameFolder ?? data
        let candidate = await Task.detached(priority: .utility) {
            WindowsProfiles().gameFolderProfile(dataFolder: data, selectedFolder: chosen)
        }.value
        guard !Task.isCancelled, setupStep == .yours, dataPath == data.path,
              (setupChosenGameFolder ?? data) == chosen else { return }
        setupSuggestedProfile = candidate
    }

    func pickSetupConfig() {
        guard let window = launcherWindow ?? NSApp.keyWindow, window.attachedSheet == nil else { return }
        let panel = makeSetupPanel()
        panel.canChooseFiles = true
        panel.canChooseDirectories = true
        panel.allowsMultipleSelection = false
        panel.allowedContentTypes = [UTType(filenameExtension: "cfg") ?? .plainText]
        panel.prompt = "Choose"
        panel.message = "Choose a .cfg file or a Call of Duty 2 player profile folder."
        panel.beginSheetModal(for: window) { [weak self] response in
            guard response == .OK, let url = panel.url else { return }
            Task { await self?.readSetupConfig(url) }
        }
    }

    func useSuggestedSetupProfile() {
        guard let profile = setupSuggestedProfile else { return }
        Task { await readSetupConfig(profile.configURL, profile: profile) }
    }

    func useSetupDefaults() {
        setupConfig.review?.cancel()
        if setupName == setupConfig.importedName { setupName = setupConfig.nameBeforeImport }
        setupConfig = SetupConfigDraft()
        setupConfigReviewPresented = false
        setupNameError = PlayerNameRules.problem(setupName)
    }

    func showSetupConfigReview() {
        guard let review = setupConfig.review else { return }
        if let accepted = setupConfig.accepted { review.install(accepted) }
        review.applyError = nil
        setupConfigReviewPresented = true
    }

    func readSetupConfig(_ url: URL, profile: WindowsProfileCandidate? = nil) async {
        guard onboard, setupStep == .yours, url.isFileURL else { return }
        useSetupDefaults()
        setupError = ""
        setupConfig.custom = true
        setupConfig.reading = true
        setupConfig.filename = url.lastPathComponent
        setupConfig.nameBeforeImport = setupName
        let directory = (try? url.resourceValues(forKeys: [.isDirectoryKey]))?.isDirectory == true
        let windows = profile != nil || directory
        let suggestedRoot = profile.map { _ in
            (setupChosenGameFolder ?? URL(fileURLWithPath: dataPath)).resolvingSymlinksInPath().standardizedFileURL
        }
        let provenance = ConfigImportProvenance(source: windows ? "Windows profile" : "File",
            detail: profile.map { "\($0.profileName)/\($0.configURL.lastPathComponent)" } ?? url.lastPathComponent,
            windows: windows, symbol: windows ? "pc" : "doc.text")
        let review = ConfigImportReviewModel(studio: studio, displayName: "Main", provenance: provenance)
        setupConfig.review = review
        do {
            guard let live = studio.session else { throw LauncherError(message: "Your loadouts aren’t available.") }
            studio.loadCatalogNow()
            guard let catalog = studio.catalog else { throw LauncherError(message: "The settings catalog couldn’t be read.") }
            let target: ConfigImportTarget
            if let main = studio.profiles.first(where: { $0.displayName.caseInsensitiveCompare("Main") == .orderedSame }) {
                target = .existing(try live.readImportTarget(id: main.id))
            } else {
                let id = ConfigStudioModel.identifier(for: "Main", existing: studio.profiles.map(\.id))
                target = .newLoadout(id: id, displayName: "Main")
            }
            let adapter = ConfigImportCatalogAdapter(catalog: catalog), dialect = studio.dialect
            await review.start(adapter: adapter, platform: windows ? .windows : .native, origin: nil, target: target) {
                let input: ConfigImportInput
                if directory {
                    let profiles = WindowsProfiles().discover(mountedVolumes: [], selectedFolders: [url]).profiles
                    guard let chosen = profiles.first(where: { !$0.isBackup }) else { throw ConfigImportError.missingEntry }
                    input = .folder(chosen.configURL.deletingLastPathComponent(), entryPath: chosen.configURL.lastPathComponent)
                } else if let suggestedRoot {
                    guard WindowsProfiles.contains(url, in: suggestedRoot) else { throw ConfigImportError.outsideRoot }
                    input = .folder(url.deletingLastPathComponent(), entryPath: url.lastPathComponent)
                } else {
                    guard url.pathExtension.lowercased() == "cfg" else { throw ConfigImportError.missingEntry }
                    input = .file(url)
                }
                return try await ConfigImportLoader(catalog: adapter).load(input, dialect: dialect)
            }.value
            guard setupConfig.review === review, !Task.isCancelled else { return }
            if case .failed(let reason) = review.phase { throw LauncherError(message: reason) }
            guard review.eligibleCount > 0 else {
                throw LauncherError(message: "\(setupConfig.filename) has no settings or key bindings to bring in.")
            }
            setupConfig.reading = false
        } catch {
            guard setupConfig.review === review else { return }
            setupConfig.custom = false
            setupConfig.reading = false
            setupConfig.review = nil
            setupConfig.error = error.localizedDescription
            recordUsage(.errorShown(.importConfig))
        }
    }

    func acceptSetupConfig() {
        guard !setupConfig.reading, let review = setupConfig.review, let selection = review.session else { return }
        do {
            let (document, _) = try selection.preview()
            let hasName = selection.rows.contains {
                guard selection.selectedIDs.contains($0.id) else { return false }
                let command = $0.candidate.command
                let name = command.kind == .setting ? command.tokens.dropFirst().first : command.tokens.first
                return name?.text.lowercased() == "name"
            }
            let name = hasName ? document.effectiveSetting(named: "name") : nil
            if name != setupConfig.importedName {
                if let previous = setupConfig.importedName, setupName == previous { setupName = setupConfig.nameBeforeImport }
                if let name {
                    setupConfig.nameBeforeImport = setupName
                    setupName = name
                }
            }
            setupNameError = PlayerNameRules.problem(setupName)
            setupConfig.importedName = name
            setupConfig.accepted = selection
            setupConfigReviewPresented = false
        } catch { review.applyError = ConfigImportReviewModel.message(for: error) }
    }

    func commitSetupConfig() throws {
        guard setupConfig.shouldCommit, var selection = setupConfig.accepted else { return }
        guard let live = studio.session else { throw LauncherError(message: "Your loadouts aren’t available.") }
        let name = setupName.trimmingCharacters(in: .whitespaces)
        if let problem = PlayerNameRules.problem(name) { throw LauncherError(message: problem) }
        let previous = setupConfig.importedName ?? setupConfig.nameBeforeImport.trimmingCharacters(in: .whitespaces)
        let override = name == previous ? nil : name.isEmpty ? PlayerProfile.unnamed : name
        let receipt = try selection.apply(to: live, setupName: override)
        setupConfig.shouldCommit = false
        if let active = try? live.readActive(), active.profile.id == receipt.profileID {
            playerName = active.document.effectiveSetting(named: "name") ?? PlayerProfile.unnamed
        }
    }
}
