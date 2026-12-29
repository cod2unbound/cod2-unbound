import AppKit

struct DiscSelection {
    var sources: [URL] = []
    var plan: DiscInstall?
    var destination: URL?
    var busy = false
}

@MainActor extension LauncherModel {
    func pickDisc(destination: Bool = false) {
        guard let window = launcherWindow ?? NSApp.keyWindow, window.attachedSheet == nil, discs?.busy != true else { return }
        let panel = makeSetupPanel()
        panel.canChooseDirectories = true
        panel.canChooseFiles = false
        panel.allowsMultipleSelection = !destination
        panel.canCreateDirectories = false
        panel.prompt = destination ? "Choose Folder" : "Add Disc"
        panel.message = destination ? "Setup will add a new Call of Duty 2 folder here." : "Choose the DVD or folders you copied from your CDs."
        panel.beginSheetModal(for: window) { [weak self] response in
            guard let self, response == .OK, let url = panel.url else { return }
            setupError = ""
            if destination { discs?.destination = url; return }
            let sources = (discs?.sources ?? []) + panel.urls
            if discs == nil { discs = DiscSelection() }
            discs?.busy = true
            Task {
                defer { discs?.busy = false }
                do {
                    let plan = try await Task.detached(priority: .userInitiated) { try DiscInstall(sources) }.value
                    discs?.plan = plan
                    discs?.sources = sources
                } catch { setupError = error.localizedDescription }
            }
        }
    }

    func installDiscs() {
        guard let selection = discs, !selection.busy, let plan = selection.plan, let parent = selection.destination else { return }
        let path = parent.appendingPathComponent(DiscInstall.folderName).path
        if let problem = gameFolderProblem(path) ?? SetupCheck.inspect(home: home, game: nil, metal: settings.renderer == .metal).problem {
            setupError = problem
            return
        }
        guard GameSettings.safeValue(path) else { setupError = "Choose a simpler folder name."; return }
        setupError = ""
        discs?.busy = true
        Task {
            defer { discs?.busy = false }
            do {
                let game = try await Task.detached(priority: .userInitiated) { try plan.install(in: parent) }.value
                discs = nil
                chooseData(game)
            } catch { setupError = error.localizedDescription }
        }
    }
}
