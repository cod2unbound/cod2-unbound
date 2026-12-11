import Foundation

@main struct LaunchSetupTests {
    @MainActor static func main() async throws {
        precondition(NSHomeDirectory() == ProcessInfo.processInfo.environment["CFFIXED_USER_HOME"])
        try await bottleDiscovery()
        try launchAndJoin()
        try profileScope()
        try await setupImport()
    }

    @MainActor private static func bottleDiscovery() async throws {
        let home = URL(fileURLWithPath: NSHomeDirectory())
        let whisky = home.appendingPathComponent("Library/Containers/com.isaacmarovitz.Whisky/Bottles/Juniper/drive_c/Program Files/Activision/Call of Duty 2")
        let copies = [
            home.appendingPathComponent("Library/Application Support/CrossOver/Bottles/Juniper/drive_c/Program Files (x86)/Activision/Call of Duty 2"),
            home.appendingPathComponent(".wine/drive_c/Program Files/Steam/steamapps/common/Call of Duty 2"),
        ]
        func makeCopy(_ copy: URL) throws {
            let main = copy.appendingPathComponent("main")
            try FileManager.default.createDirectory(at: main, withIntermediateDirectories: true)
            for index in 0..<16 {
                try Data().write(to: main.appendingPathComponent(String(format: "iw_%02d.iwd", index)))
            }
            let profiles = main.appendingPathComponent("players/Juniper")
            try FileManager.default.createDirectory(at: profiles, withIntermediateDirectories: true)
            try Data().write(to: profiles.appendingPathComponent("config_mp.cfg"))
        }
        try makeCopy(whisky)
        precondition(LauncherFindData(nil) != whisky.path, "Setup must skip the protected Whisky location")
        for copy in copies {
            try makeCopy(copy)
            precondition(LauncherFindData(nil) == copy.path, "Setup must find the bottle copy")
            let model = LauncherModel()
            precondition(model.dataPath == copy.path && model.onboard)
            model.setupStep = .yours
            await model.scanSetupProfiles()
            precondition(model.setupSuggestedProfile == nil && !model.keyVerified)
            print("PASS: Setup offered \(copy.path.replacingOccurrences(of: home.path, with: "~"))")
            // A linked install must not be followed by the automatic scan.
            let moved = home.appendingPathComponent("Documents/Juniper")
            try FileManager.default.createDirectory(at: moved.deletingLastPathComponent(), withIntermediateDirectories: true)
            try FileManager.default.moveItem(at: copy, to: moved)
            try FileManager.default.createSymbolicLink(at: copy, withDestinationURL: moved)
            precondition(LauncherFindData(nil) != copy.path, "Setup must skip linked installs")
            try FileManager.default.removeItem(at: copy)
            try FileManager.default.removeItem(at: moved)
        }
    }

    private static func profileScope() throws {
        let root = URL(fileURLWithPath: NSHomeDirectory())
        let game = root.appendingPathComponent("install")
        let players = game.appendingPathComponent("main/players")
        for name in ["Alice", "Bob"] {
            let profile = players.appendingPathComponent(name)
            try FileManager.default.createDirectory(at: profile, withIntermediateDirectories: true)
            try Data([0, 1, 2]).write(to: profile.appendingPathComponent("config_mp.cfg"))
        }
        try Data("Bob".utf8).write(to: players.appendingPathComponent("active.txt"))
        let source = WindowsProfiles().gameFolderProfile(dataFolder: game, selectedFolder: game)
        precondition(source?.profileName == "Bob", "Discovery offers the active profile before its config is read")
        let unrelated = root.appendingPathComponent("other")
        try FileManager.default.createDirectory(at: unrelated, withIntermediateDirectories: true)
        precondition(WindowsProfiles().gameFolderProfile(dataFolder: game, selectedFolder: unrelated) == nil)
        print("PASS: Setup finds the active profile within the selected game folder without parsing config contents.")
    }

    @MainActor private static func launchAndJoin() throws {
        let model = LauncherModel(snapshot: true)
        let server = GameServer(address: "192.0.2.10:28960", fields: [:], ping: 20, players: [])
        model.onboard = false
        model.servers = [server]
        model.page = .servers
        model.selectedServer = server.address
        precondition(model.selected?.address == server.address && !model.canRejoinLastServer)

        model.library.recent = ["203.0.113.77:28960"]
        model.joinSelectedServer()
        precondition(model.pendingLink?.address == server.address)
        model.matchEngine = (server.address, .original)
        model.fastPlay = true
        model.launch()
        precondition(model.pendingLink == nil && model.matchEngine == nil && !model.fastPlay && model.serverConnection.address == nil)
        let jumpLaunch = JumpIndex.items(model, query: "Launch").first { $0.keys == "⌘↩" }
        precondition(jumpLaunch?.title == "Launch")
        model.rejoinLastServer()
        precondition(model.pendingLink?.address == model.library.recent.first && model.pendingLink?.usageSource == .list)
        print("PASS: Launch opens the menu despite a selection, pending connection or history. Rejoin also works for an uncached address.")
    }

    @MainActor private static func setupImport() async throws {
        let root = URL(fileURLWithPath: NSHomeDirectory())
        let live = try ConfigStudioSession(home: root.appendingPathComponent("loadouts"), dialect: .cod2x)
        try live.initialize(settings: GameSettings())
        let model = LauncherModel(snapshot: true)
        model.studio.attach(live)
        model.onboard = true
        model.dataPath = root.appendingPathComponent("game").path
        model.setupStep = .yours
        let source = root.appendingPathComponent("my.cfg")
        try Data("seta name \"^3Morrow\"\nseta sensitivity \"2.35\"\nseta r_mode \"999x999\"\nquit\n".utf8).write(to: source)
        let original = try live.readImportTarget(id: "Main").version

        await model.readSetupConfig(source)
        precondition(!model.setupCanContinue, "A loaded file must be accepted in the review")
        acceptName(in: model)
        precondition(model.setupCanContinue && model.setupName == "^3Morrow")
        model.nextSetup()
        let beforeDefaults = try live.readImportTarget(id: "Main").version
        precondition(beforeDefaults == original)
        model.backSetup()
        precondition(model.setupStep == .yours)
        model.useSetupDefaults()
        precondition(model.setupName != "^3Morrow" && model.setupConfig.accepted == nil)
        let afterDefaults = try live.readImportTarget(id: "Main").version
        precondition(afterDefaults == original)

        await model.readSetupConfig(source)
        acceptName(in: model)
        model.alternateSetup()
        precondition(model.setupConfig.accepted == nil)
        let afterSkip = try live.readImportTarget(id: "Main").version
        precondition(afterSkip == original)

        model.setupStep = .yours
        await model.readSetupConfig(source)
        acceptName(in: model)
        model.setupName = "^2Edited"
        model.nextSetup()
        if model.setupStep == .crash { model.alternateSetup() }
        precondition(model.setupStep == .ready)
        precondition(model.setupPlayerSummary.contains("Edited"))
        model.nextSetup()
        precondition(!model.onboard && model.page == .home)
        let imported = try live.readImportTarget(id: "Main")
        precondition(imported.document.effectiveSetting(named: "name") == "^2Edited")
        precondition(imported.document.effectiveSetting(named: "sensitivity") == "2.35")
        precondition(imported.document.effectiveSetting(named: "r_mode") != "999x999")
        precondition(!imported.document.commands.contains { $0.tokens.first?.text == "quit" })

        let refused = root.appendingPathComponent("notes.cfg")
        try Data("// no changes\nseta password \"fixture\"\n".utf8).write(to: refused)
        model.restartSetup(at: .yours)
        await model.readSetupConfig(refused)
        precondition(model.setupConfig.error != nil && model.setupConfig.accepted == nil && model.setupCanContinue)
        let afterRefusal = try live.readImportTarget(id: "Main").version
        precondition(afterRefusal == imported.version)
        print("PASS: Setup reviews before accepting, fills and edits the name, saves Main on completion, and preserves defaults on Skip or refusal.")
    }

    @MainActor private static func acceptName(in model: LauncherModel) {
        guard let review = model.setupConfig.review,
              let name = review.session?.rows.first(where: { $0.candidate.command.tokens.dropFirst().first?.text == "name" }) else {
            preconditionFailure("The local config should offer its name in the review")
        }
        precondition(name.canSelect && !review.session!.selectedIDs.contains(name.id), "Name changes require the player's OK")
        review.toggle(name.id)
        model.acceptSetupConfig()
    }
}
