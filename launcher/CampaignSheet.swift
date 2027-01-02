import AppKit
import SwiftUI

/// Only the two display numbers cross into the campaign. The controller
/// does not execute multiplayer configs or read another game's bindings.
struct CampaignTiming: Sendable {
    let frameLimit, swapInterval: Int

    init(settings: GameSettings, loadout: LoadoutChoice?) {
        let values = (try? settings.dvars()) ?? []
        func number(_ name: String, _ range: ClosedRange<Int>) -> Int? {
            guard let raw = values.last(where: { $0.0.lowercased() == name })?.1,
                  let value = Int(raw), range.contains(value) else { return nil }
            return value
        }
        frameLimit = loadout?.frameLimit ?? number("com_maxfps", 0...1000) ?? settings.fps
        swapInterval = loadout?.swapInterval ?? number("r_swapinterval", 0...1) ?? (settings.vsync ? 1 : 0)
    }
}

/// The app selects its own native controller. A mission name from
/// the player's files is display text and never becomes a path or argument.
private struct CampaignJob: Sendable {
    let directory, controller, home: URL
    let game: String
    let timing: CampaignTiming?

    init?(home: URL, game: String, timing: CampaignTiming? = nil) {
        let directory = Bundle.main.bundleURL.appendingPathComponent("Contents/Resources/Campaign")
        let controller = directory.appendingPathComponent("campaign/campaign")
        guard FileManager.default.isExecutableFile(atPath: controller.path) else { return nil }
        self.directory = directory
        self.controller = controller
        self.home = home
        self.game = game
        self.timing = timing
    }

    private func process(_ arguments: [String]) -> Process {
        let child = Process()
        child.executableURL = controller
        child.currentDirectoryURL = directory
        child.arguments = ["--client", directory.appendingPathComponent("campaign_client").path,
                           "--data", game, "--output", home.appendingPathComponent("campaign").path] + arguments
        child.environment = ["PATH": "/usr/bin:/bin", "HOME": home.path, "CFFIXED_USER_HOME": home.path,
                             "COD2_MAC_SHADER_CACHE": home.appendingPathComponent("shaders").path,
                             "LANG": "en_US.UTF-8"]
        if let timing {
            child.environment?["COD2_CAMPAIGN_MAXFPS"] = String(timing.frameLimit)
            child.environment?["COD2_CAMPAIGN_SWAP_INTERVAL"] = String(timing.swapInterval)
        }
        if ProcessInfo.processInfo.environment["SDL_AUDIODRIVER"] == "dummy" {
            child.environment?["SDL_AUDIODRIVER"] = "dummy"
        }
        child.standardInput = FileHandle.nullDevice
        child.standardOutput = FileHandle.nullDevice
        child.standardError = FileHandle.nullDevice
        return child
    }

    func read() -> CampaignAccess {
        let child = process(["--campaign", "status"])
        let pipe = Pipe()
        child.standardOutput = pipe
        do {
            try child.run()
            let data = try pipe.fileHandleForReading.readToEnd() ?? Data()
            child.waitUntilExit()
            guard child.terminationStatus == 0 else { return .unavailable }
            return CampaignAccess.read(data)
        } catch { return .unavailable }
    }

    func play(_ arguments: [String]) -> Int32 {
        let child = process(arguments)
        do {
            try child.run()
            child.waitUntilExit()
            return child.terminationStatus
        } catch { return -1 }
    }
}

struct CampaignSheet: View {
    private enum Page { case home, missions, difficulty, warning }
    @ObservedObject var model: LauncherModel
    @Environment(\.palette) private var palette
    @State private var access: CampaignAccess?
    @State private var page = Page.home
    @State private var mission: Int?
    @State private var difficulty = 1
    @State private var folderError = ""

    var body: some View {
        Group {
            switch access {
            case .none:
                SheetScaffold(icon: .symbol("person.fill"), title: "Single-player",
                              actions: [.cancel { model.dismissSheet() }]) {
                    ProgressView("Checking campaign files…")
                }
            case .missing:
                SheetScaffold(icon: .symbol("folder"), title: "Choose your game folder",
                              message: "We couldn’t find the campaign files. Choose the folder that contains your original game’s main folder. Your saved progress stays on this Mac.",
                              actions: [.cancel { model.dismissSheet() }, .primary("Choose Folder", chooseFolder)]) {
                    if !folderError.isEmpty { Text(folderError).foregroundStyle(palette.negative) }
                }
            case .unavailable:
                SheetScaffold(icon: .symbol("exclamationmark.triangle"), title: "Single-player isn’t ready on this system",
                              message: "You can still play multiplayer. Choose Launch on Home to open the game menu.",
                              actions: [.cancel("Close") { model.dismissSheet() }]) { EmptyView() }
            case .damaged, .version, .content:
                let reason = switch access {
                case .version: "Your last checkpoint uses a different save format."
                case .content: "Your last checkpoint was made with different game files."
                default: "We couldn’t read your last checkpoint."
                }
                SheetScaffold(icon: .symbol("exclamationmark.triangle"), title: "Checkpoint unavailable",
                              message: reason + " Load a saved game or start a new one. We’ll keep a copy of the old checkpoint.",
                              actions: [.cancel("Close") { model.dismissSheet() },
                                        .primary("Open Game Menu") { play(["--menu"]) }]) { EmptyView() }
            case .ready(let progress):
                pages(progress)
            }
        }
        .task(id: model.dataPath) { await refresh() }
    }

    private func refresh() async {
        access = nil
        guard model.campaignEnabled, !model.snapshot else { access = .unavailable; return }
        guard !model.dataPath.isEmpty else { access = .missing; return }
        guard let job = CampaignJob(home: model.home, game: model.dataPath) else { access = .unavailable; return }
        let result = await Task.detached(priority: .userInitiated) { job.read() }.value
        guard !Task.isCancelled else { return }
        if case .ready(let progress) = result {
            guard !model.approximate, !model.shaderBusy else { access = .unavailable; return }
            difficulty = progress.skill
        }
        access = result
    }

    private func chooseFolder() {
        guard let window = NSApp.keyWindow, !model.snapshot else { return }
        let panel = NSOpenPanel()
        panel.canChooseDirectories = true
        panel.canChooseFiles = false
        panel.treatsFilePackagesAsDirectories = true
        panel.prompt = "Choose Folder"
        panel.beginSheetModal(for: window) { response in
            guard response == .OK, let url = panel.url else { return }
            let previous = model.dataPath
            guard model.chooseData(url) else { folderError = model.dataError; return }
            do { try model.rememberData() }
            catch { model.dataPath = previous; folderError = error.localizedDescription; return }
            folderError = ""
            if previous == model.dataPath { Task { await refresh() } }
        }
    }

    private func start(_ progress: CampaignProgress, _ choice: CampaignChoice) {
        guard let arguments = progress.arguments(choice) else { access = .unavailable; return }
        if progress.requiresWarning(choice), page != .warning { page = .warning; return }
        play(arguments)
    }

    private func play(_ arguments: [String]) {
        guard model.campaignEnabled, model.canNavigate, !model.snapshot, !model.shaderBusy, !model.approximate,
              let job = CampaignJob(home: model.home, game: model.dataPath,
                                    timing: CampaignTiming(settings: model.settings,
                                        loadout: model.usesLoadouts ? model.loadoutPresentation.active : nil)) else { access = .unavailable; return }
        model.campaignRunning = true
        model.dismissSheet()
        Task { [model] in
            let result = await Task.detached(priority: .userInitiated) { job.play(arguments) }.value
            model.campaignRunning = false
            if model.quitAfterCampaign {
                model.quitAfterCampaign = false
                NSApp.terminate(nil)
            }
            switch result {
            case 0: break
            case 27: model.notice = "Your checkpoint changed. Open single-player again to review it."
            case 28: model.notice = "Single-player is already running."
            default: model.notice = "Single-player stopped. Check your game files and try again."
            }
        }
    }

    private var choice: CampaignChoice {
        if let mission { return .mission(mission, difficulty) }
        return .new(difficulty)
    }

    @ViewBuilder private func pages(_ progress: CampaignProgress) -> some View {
        switch page {
        case .home:
            SheetScaffold(icon: .symbol("person.fill"), title: progress.homeTitle,
                          message: progress.resume == nil
                              ? "Start with the Soviet campaign. The game saves your progress at checkpoints."
                              : "Resume your campaign on this Mac.", actions: homeActions(progress)) {
                if let index = progress.resume {
                    let date = Date(timeIntervalSince1970: TimeInterval(progress.saved))
                    let chapter = progress.missions.indices.contains(index) ? progress.missions[index].chapter + " · " : ""
                    summary(progress, index, chapter + CampaignProgress.difficulties[progress.skill] + " · " +
                            date.formatted(date: .abbreviated, time: .shortened))
                } else {
                    summary(progress, 0, progress.missions[0].chapter + " · First mission")
                }
            }
        case .missions:
            SheetScaffold(icon: .symbol("list.bullet"), title: "Choose a mission",
                          message: "Finish missions to unlock the next chapter.", scrollHeight: SheetSpace.height(440),
                          actions: [.cancel("Back") { page = .home },
                                    .primary("Choose Difficulty", enabled: mission != nil) { page = .difficulty }]) {
                VStack(spacing: 0) {
                    ForEach(progress.missions.indices, id: \.self) { index in
                        let item = progress.missions[index]
                        Button { mission = index } label: {
                            HStack {
                                Image(systemName: item.unlocked ? (index == mission ? "checkmark.circle.fill" : "circle") : "lock")
                                    .foregroundStyle(index == mission ? palette.accent : palette.secondary)
                                    .frame(width: 24)
                                summary(progress, index, item.chapter)
                                Spacer()
                                if item.rank > 0 { Text(CampaignProgress.difficulties[item.rank-1]).font(.caption) }
                            }.contentShape(Rectangle()).padding(.vertical, 8)
                        }.buttonStyle(.plain).disabled(!item.unlocked)
                            .accessibilityAddTraits(index == mission ? .isSelected : [])
                        if index < progress.missions.count-1 { Divider() }
                    }
                }
            }
        case .difficulty:
            SheetScaffold(icon: .symbol("scope"), title: "Choose a difficulty",
                          message: "Your choice applies to this campaign.",
                          actions: [.cancel("Back") { page = mission == nil ? .home : .missions },
                                    .primary("Start") { start(progress, choice) }]) {
                Picker("Difficulty", selection: $difficulty) {
                    ForEach(CampaignProgress.difficulties.indices, id: \.self) { index in
                        VStack(alignment: .leading, spacing: 3) {
                            Text(CampaignProgress.difficulties[index]).fontWeight(.semibold)
                            Text(CampaignProgress.descriptions[index]).foregroundStyle(palette.secondary)
                        }.padding(.vertical, 5).tag(index)
                    }
                }.pickerStyle(.radioGroup).labelsHidden()
            }
        case .warning:
            SheetScaffold(icon: .symbol("arrow.counterclockwise"),
                          title: mission == nil ? "Start a new game?" : "Start this mission again?",
                          message: "Starting over replaces your last checkpoint. The missions you’ve unlocked stay available.",
                          actions: [.cancel { page = .difficulty },
                                    SheetAction(title: "Start Over", role: .destructive) { start(progress, choice) }]) {
                let skills = CampaignProgress.difficulties
                summary(progress, mission ?? 0, progress.skill == difficulty ? skills[difficulty]
                        : "Change from " + skills[progress.skill] + " to " + skills[difficulty])
            }
        }
    }

    private func homeActions(_ progress: CampaignProgress) -> [SheetAction] {
        var actions: [SheetAction] = [.cancel { model.dismissSheet() }]
        if progress.resume != nil || progress.missions.dropFirst().contains(where: { $0.unlocked }) {
            actions.append(SheetAction(title: CampaignProgress.missionSelectLabel) {
                mission = progress.resume.flatMap { index in
                    progress.missions.indices.contains(index) && progress.missions[index].unlocked ? index : nil
                } ?? 0
                page = .missions
            })
        }
        if progress.resume != nil {
            actions.append(SheetAction(title: CampaignProgress.newGameLabel) { mission = nil; page = .difficulty })
            actions.append(.primary("Continue") { start(progress, .resume) })
        } else {
            actions.append(.primary("Choose Difficulty") { mission = nil; page = .difficulty })
        }
        return actions
    }

    private func summary(_ progress: CampaignProgress, _ index: Int, _ detail: String) -> some View {
        VStack(alignment: .leading, spacing: 4) {
            Text(verbatim: progress.missions.indices.contains(index) ? progress.missions[index].title : "Credits")
                .font(.headline)
            Text(verbatim: detail).foregroundStyle(palette.secondary).font(.subheadline)
        }.fixedSize(horizontal: false, vertical: true)
    }
}
