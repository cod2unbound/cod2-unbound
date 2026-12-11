import Foundation

@main struct LaunchSetupTests {
    @MainActor static func main() async throws {
        precondition(NSHomeDirectory() == ProcessInfo.processInfo.environment["CFFIXED_USER_HOME"])
        try gameDataPathBoundary()
        try await bottleDiscovery()
        try launchAndJoin()
        try profileScope()
        try await setupImport()
        if let standIn = ProcessInfo.processInfo.environment["COD2_TEST_UPDATE_FEED"],
           let fixture = ProcessInfo.processInfo.environment["COD2_TEST_HOSTING_GAME_BUNDLE"] {
            try await updateWithHostedServer(feed: URL(string: standIn)!, game: URL(fileURLWithPath: fixture))
        }
    }

    @MainActor private static func updateWithHostedServer(feed: URL, game: URL) async throws {
        precondition(feed.scheme == "http" && feed.host == "127.0.0.1")
        let model = LauncherModel()
        model.hosting.gameBundle = game
        let fixtureData = ProcessInfo.processInfo.environment["COD2_TEST_HOSTING_GAME_DATA"]
        let home = NSHomeDirectory()
        let data = URL(fileURLWithPath: fixtureData ?? home + "/" + String(repeating: "h", count: 198 - home.utf8.count - 1))
        if fixtureData == nil {
            try FileManager.default.createDirectory(at: data.appendingPathComponent("main"), withIntermediateDirectories: true)
            try Data().write(to: data.appendingPathComponent("main/iw_00.iwd"))
        }
        model.dataPath = data.path
        defer { model.hosting.stopAllAndWait() }
        func startServer(_ name: String) async throws -> HostedServer {
            var fixture = HostedServer.new(name: name, engine: .original)
            guard let available = (40000...40100).first(where: { HostingModel.portFree($0) }) else {
                fatalError("No loopback fixture port available")
            }
            fixture.port = available
            model.hosting.draft = fixture
            guard let saved = model.hosting.saveDraft() else { fatalError("Fixture server did not save") }
            model.hosting.start(saved)
            for _ in 0..<80 {
                if model.hosting.statuses[saved.id] != nil { return saved }
                try await Task.sleep(for: .milliseconds(100))
            }
            fatalError("Fixture server did not report its player count")
        }
        let saved = try await startServer("Juniper Rifles")
        let players = fixtureData == nil ? 2 : 0
        precondition(model.updateHostedServers.first?.summary == "“Juniper Rifles” · \(players) players")
        model.checkUpdates(automatic: false, using: { request in
            let path = request.url == ReleaseNotes.url ? "releases.json" : "news.json"
            return try await AppUpdate.fetchFeed(URLRequest(url: feed.appendingPathComponent(path)))
        })
        await model.updateTask?.value
        precondition(model.updateOffer?.version == "9.0.0", "the loopback feed must offer an installable update")
        let port = saved.port
        let asset: AppUpdate.AssetFetch = { session, _ in
            let stopped = await MainActor.run { HostingModel.portFree(port) }
            precondition(stopped, "the first update request must follow server shutdown")
            return try await session.download(from: feed.appendingPathComponent("unavailable"))
        }
        model.gameRunning = true
        model.requestUpdateInstallation(fetch: asset)
        precondition(model.confirmation == nil && !model.installingUpdate && !HostingModel.portFree(port))
        model.gameRunning = false
        model.requestUpdateInstallation(fetch: asset)
        guard let warning = model.confirmation else { fatalError("Install Update did not ask") }
        let playerMessage = players == 0 ? "Nobody is playing right now." : "2 players will be disconnected."
        precondition(warning.title == "Stop “Juniper Rifles” and install the update?"
                     && warning.message.hasPrefix(playerMessage) && !model.installingUpdate)
        print("PASS: loopback feed offered 9.0.0; \(warning.title) \(warning.message)")
        model.confirmation = nil  // Cancel.
        precondition(!HostingModel.portFree(port))
        model.requestUpdateInstallation(fetch: asset)
        model.confirmation?.action()
        model.confirmation = nil
        await model.updateTask?.value
        precondition(model.updateError && HostingModel.portFree(port) && model.hosting.running.isEmpty)
        print("PASS: a running game blocked the request; Cancel kept the server running; confirmation stopped it before the asset request and it stayed stopped after the local feed refused the download")

        _ = try await startServer("Juniper Practice")
        model.requestUpdateInstallation(fetch: asset)
        precondition(model.confirmation?.message.hasPrefix("Nobody is playing right now. The launcher will reopen and your server will stay stopped.") == true,
                     "A single server with a known empty player list must say nobody is playing")
        model.confirmation = nil
        _ = try await startServer("Linden Practice")
        model.requestUpdateInstallation(fetch: asset)
        guard let emptyWarning = model.confirmation else { fatalError("Install Update did not ask") }
        precondition(emptyWarning.title == "Stop 2 servers and install the update?"
                     && emptyWarning.message.contains("“Juniper Practice” · 0 players")
                     && emptyWarning.message.contains("“Linden Practice” · 0 players")
                     && emptyWarning.message.hasSuffix("Nobody is playing right now. The launcher will reopen and your servers will stay stopped."),
                     "Multiple known empty servers must say nobody is playing")
        print("PASS: the confirmation says nobody is playing for one or two known empty servers")
    }

    @MainActor private static func gameDataPathBoundary() throws {
        let home = URL(fileURLWithPath: NSHomeDirectory())
        let message = "This folder’s path is too long for the game. Move or copy the Call of Duty 2 folder to a shorter path, such as your home folder."
        let prefix = home.appendingPathComponent("Library/Application Support/CrossOver/Bottles")
        let suffix = "drive_c/Program Files/Call of Duty 2"
        let longer = prefix.appendingPathComponent(String(repeating: "b", count: 218 - prefix.path.utf8.count - suffix.utf8.count - 2))
            .appendingPathComponent(suffix)
        func atLength(_ length: Int, ending: String) -> URL {
            home.appendingPathComponent(String(repeating: "x", count: length - home.path.utf8.count - ending.utf8.count - 1) + ending)
        }
        let limit = atLength(160, ending: "a")
        let over = atLength(161, ending: "界")
        let savedBand = atLength(190, ending: "a")
        let startupLimit = atLength(198, ending: "a")
        let startupOver = atLength(199, ending: "界")
        precondition(limit.path.utf8.count == 160 && over.path.utf8.count == 161 && over.path.count < 161)
        precondition(savedBand.path.utf8.count == 190)
        precondition(startupLimit.path.utf8.count == 198 && startupOver.path.utf8.count == 199 && startupOver.path.count < 199)
        let files = FileManager.default
        let folders = [limit, over, longer, savedBand, startupLimit, startupOver]
        for folder in folders {
            let main = folder.appendingPathComponent("main")
            try files.createDirectory(at: main, withIntermediateDirectories: true)
            for archive in GameArchives.names { try Data().write(to: main.appendingPathComponent(archive)) }
        }
        defer { for folder in folders + [prefix] { try? files.removeItem(at: folder) } }
        let model = LauncherModel()
        let saved = model.home.appendingPathComponent("data-path.txt")
        let complete = model.home.appendingPathComponent(".launcher-setup-complete")
        defer { try? files.removeItem(at: saved); try? files.removeItem(at: complete) }
        model.setupStep = .data
        precondition(model.attemptedDataPath == longer.path && model.dataArchivesFound == 16
                     && model.dataError == message && model.dataPath.isEmpty && !model.setupCanContinue,
                     "A complete automatic match at 218 bytes must appear in Setup's error state")
        model.nextSetup()
        precondition(!files.fileExists(atPath: saved.path) && !files.fileExists(atPath: complete.path))
        precondition(model.chooseData(limit) && model.setupCanContinue, "A complete 160-byte path must be accepted")
        precondition(!model.chooseData(over) && model.dataError == message && !model.setupCanContinue,
                     "Setup must refuse 161 UTF-8 bytes even when the path has fewer characters")
        precondition(model.chooseData(limit))
        model.nextSetup()
        let expected = try Data(contentsOf: saved)
        precondition(expected == Data((limit.path + "\n").utf8))
        model.useGameData(over)
        precondition(model.dataChangeError == message && model.dataPath == limit.path)
        let afterRefusal = try Data(contentsOf: saved)
        precondition(afterRefusal == expected, "Settings must keep the previous folder on disk")

        model.setupStep = .data
        model.offerSteam()
        let destination = model.steam.folder
        model.chooseSteamFolder(over)
        precondition(model.steam.folder == destination && model.setupError == message)

        let savedForSetup = Data((savedBand.path + "\n").utf8)
        try savedForSetup.write(to: saved)
        let unfinishedSetup = LauncherModel()
        unfinishedSetup.setupStep = .data
        precondition(unfinishedSetup.dataPath == savedBand.path && unfinishedSetup.setupCanContinue,
                     "A saved 190-byte folder must still be offered before Setup has finished")
        try Data().write(to: complete)
        let setupAgain = LauncherModel()
        precondition(!setupAgain.onboard && setupAgain.dataPath == savedBand.path)
        setupAgain.restartSetup()
        precondition(setupAgain.setupStep == .data && setupAgain.setupCanContinue && setupAgain.dataError.isEmpty,
                     "Set Up Again must offer the saved 190-byte folder")
        setupAgain.nextSetup()
        let afterContinue = try Data(contentsOf: saved)
        precondition(setupAgain.setupStep == .key && afterContinue == savedForSetup,
                     "Continuing in Set Up Again must keep the saved folder and reach the CD key step")
        setupAgain.setupStep = .data
        precondition(!setupAgain.chooseData(over) && setupAgain.dataError == message
                     && setupAgain.dataPath == savedBand.path && !setupAgain.setupCanContinue,
                     "Choosing a different folder in Set Up Again must enforce 160 bytes")
        precondition(setupAgain.chooseData(limit) && setupAgain.setupCanContinue)
        setupAgain.nextSetup()
        let afterReplacement = try Data(contentsOf: saved)
        precondition(setupAgain.setupStep == .key && afterReplacement == expected,
                     "Set Up Again must save an eligible replacement folder")

        let existing = Data((startupLimit.path + "\n").utf8)
        try existing.write(to: saved)
        let installed = LauncherModel()
        precondition(!installed.onboard && installed.dataPath == startupLimit.path)
        installed.launch()
        precondition(installed.launchProblem == .helperMissing,
                     "A saved 198-byte path must pass the path guard and reach the helper check")
        let afterLaunch = try Data(contentsOf: saved)
        precondition(afterLaunch == existing, "Launch must keep the saved folder")

        try Data((startupOver.path + "\n").utf8).write(to: saved)
        let tooLong = LauncherModel()
        precondition(!tooLong.onboard && tooLong.dataPath == startupOver.path)
        tooLong.launch()
        precondition(tooLong.launchProblem == .dataPathTooLong(startupOver.path)
                     && tooLong.launchProblem?.message == message && tooLong.launchProblem?.fixTitle == "Choose Folder…"
                     && tooLong.engine == nil, "Launch must offer to replace a saved 199-byte path before starting the game")
        let hosted = HostedServer.new(name: "Juniper", engine: .original)
        tooLong.hosting.start(hosted)
        precondition(tooLong.hosting.phase(hosted.id) == .failed(message), "Hosting must refuse a saved 199-byte path")
        tooLong.restartSetup(at: .key)
        precondition(tooLong.setupStep == .data && tooLong.dataError == message && !tooLong.setupCanContinue,
                     "Set Up Again must redirect to the game-folder error for a saved 199-byte path")
        tooLong.useGameData(limit)
        precondition(tooLong.dataPath == limit.path && tooLong.dataChangeError == nil)
        print("PASS: Setup and Settings enforce the 160-byte selection limit. Set Up Again keeps a saved 190-byte folder. Launch accepts a saved 198-byte path and Launch, Hosting and Set Up Again refuse 199 bytes.")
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
            precondition(model.onboard)
            if copy.path.utf8.count <= 160 {
                precondition(model.dataPath == copy.path)
            } else {
                precondition(model.attemptedDataPath == copy.path && model.dataArchivesFound == 16 && model.dataPath.isEmpty)
            }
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
