import Foundation

private final class GameProbe: @unchecked Sendable {
    private let lock = NSLock()
    private var pids: Set<Int32> = []
    func set(_ pids: Set<Int32>) { lock.lock(); self.pids = pids; lock.unlock() }
    func get() -> Set<Int32> { lock.lock(); defer { lock.unlock() }; return pids }
}
private enum InjectedFailure: Error { case write }

@main struct ConfigLaunchTests {
    static func require(_ condition: Bool, _ message: String = "config launch contract", line: Int = #line) {
        if !condition { fatalError("FAIL: \(message) (line \(line))") }
    }
    @MainActor static func main() throws {
        let scratch = URL(fileURLWithPath: ProcessInfo.processInfo.environment["TMPDIR"]!)
        let home = scratch.appendingPathComponent("home")
        let store = try ConfigProfileStore(homeURL: home, dialect: .cod2x)
        let original = Data("// keep\r\nseta sensitivity \"2\"\r\n".utf8)
        try PrivateFile.write(original, to: home.appendingPathComponent("main/config_mp.cfg"))
        var settings = GameSettings()
        settings.advanced = "SENSITIVITY 7\nfs_game mods/test\nnet_port 29971\nr_gamma 1.2"
        let session = try ConfigStudioSession(home: home, dialect: .cod2x)
        try session.initialize(settings: settings)
        require(session.current != nil && !session.launchReserved && !session.isReadOnly)
        let migrated = try session.prepareLaunch(settings: settings)
        require(migrated != nil && session.migrationError == nil)
        let id = try store.activeSelection().profileID!
        let main = try store.read(id: id)
        require(main.document.effectiveSetting(named: "sensitivity") == "7")
        require(main.document.effectiveSetting(named: "r_gamma") == "1.2")
        require(main.metadata.dpi == 800 && main.document.effectiveSetting(named: "dpi") == nil)
        try session.cancelLaunch()
        var personal = main.document
        try personal.setSetting(named: "sensitivity", value: "3")
        _ = try store.update(id: id, document: personal, expected: main.version, summary: "Aim")
        settings.sensitivity = 9
        let ready = try session.prepareLaunch(settings: settings)!
        let plan = try GameLaunchPlan(settings: settings, dataPath: "/Game", homePath: home.path, configStudio: ready)
        require(!plan.arguments.contains("sensitivity") && !plan.arguments.contains("SENSITIVITY"))
        require(!plan.arguments.contains("r_gamma") && !plan.arguments.contains("com_maxfps"))
        for dvar in ["r_fullscreen", "r_borderless", "logfile", "developer", "com_introPlayed", "fs_game", "net_port"] {
            require(plan.arguments.contains(dvar), "missing machine option \(dvar)")
        }
        // Resolution and vertical sync belong to the loadout: never forced, and supplied once, archived,
        // only while the loadout has none.
        require(!plan.arguments.contains("r_mode") && !plan.arguments.contains("r_swapInterval"), "the launcher no longer sets the loadout's resolution or vertical sync")
        func seta(_ plan: GameLaunchPlan, _ name: String) -> String? {
            plan.arguments.indices.first { plan.arguments[$0] == "+seta" && plan.arguments[$0 + 1] == name }.map { plan.arguments[$0 + 2] }
        }
        let unset = try GameLaunchPlan(settings: settings, dataPath: "/Game", homePath: home.path, configStudio: ready, loadout: { _ in nil })
        require(seta(unset, "r_mode") == "\"\(settings.resolution)\"" && seta(unset, "r_swapInterval") == "\"0\"",
                "a loadout without them starts from the size chosen for this display, vertical sync off")
        require(!unset.arguments.indices.contains { unset.arguments[$0] == "+set" && ["r_mode", "r_swapInterval"].contains(unset.arguments[$0 + 1]) })
        let owned = try GameLaunchPlan(settings: settings, dataPath: "/Game", homePath: home.path, configStudio: ready,
                                       loadout: { ["r_mode": "1024x768", "r_swapinterval": "1"][$0.lowercased()] })
        require(!owned.arguments.contains("r_mode") && !owned.arguments.contains("r_swapInterval"), "a loadout's own resolution and vertical sync are left alone")
        require(!GameSettings.machineDvarNames.contains("r_mode") && !GameSettings.machineDvarNames.contains("r_swapinterval"))
        // The original's first recommended settings leave the loadout's own graphics settings alone: the
        // engine is told which of those the loadout sets, and nothing when it sets none.
        require(owned.configureKeep == "r_mode r_swapInterval" && unset.configureKeep == nil && plan.configureKeep == nil,
                "only the configure settings a loadout sets are kept")
        require(try store.read(id: id).document.effectiveSetting(named: "sensitivity") == "3")
        require(!plan.arguments.contains("+exec"))
        // The intro films: once, on a new player's first plain launch; never with a link, a demo or forwarded arguments.
        func introPlayed(_ plan: GameLaunchPlan) -> String? {
            plan.arguments.indices.last { plan.arguments[$0].lowercased() == "com_introplayed" }.map { plan.arguments[$0 + 1] }
        }
        require(!settings.introFilmsPlayed && plan.playsIntroFilms && introPlayed(plan) == "\"0\"", "a new player's first launch plays the intro films")
        var played = settings; played.introFilmsPlayed = true
        let later = try GameLaunchPlan(settings: played, dataPath: "/Game", homePath: home.path, configStudio: ready)
        require(!later.playsIntroFilms && introPlayed(later) == "\"1\"", "later launches skip the intro films")
        let demoPlan = try GameLaunchPlan(settings: settings, dataPath: "/Game", homePath: home.path, demo: "first", configStudio: ready)
        require(!demoPlan.playsIntroFilms && introPlayed(demoPlan) == "\"1\"", "a demo launch leaves the films for a plain launch")
        let forwardedPlan = try GameLaunchPlan(settings: settings, dataPath: "/Game", homePath: home.path, forwarded: ["+set", "developer", "\"1\""], configStudio: ready)
        require(!forwardedPlan.playsIntroFilms && introPlayed(forwardedPlan) == "\"1\"", "forwarded engine arguments leave the films for a plain launch")
        let older = try JSONDecoder().decode(GameSettings.self, from: Data("{\"fps\":250}".utf8))
        let fresh = try JSONDecoder().decode(GameSettings.self, from: JSONEncoder().encode(GameSettings()))
        require(older.introFilmsPlayed && !fresh.introFilmsPlayed, "settings saved before the key count as played; a new player's do not")
        try session.cancelLaunch()
        let other = try store.create(id: "match.one-two", displayName: "Match", document: personal)
        try store.select(id: other.profile.id, expectedActive: store.activeSelection().originalBytes)
        let chain = try ConfigStudioLaunch.chainBasename(profileID: other.profile.id)
        require(chain.range(of: "^cs_[A-Za-z0-9_]+\\.cfg$", options: .regularExpression) != nil)
        require(chain != (try ConfigStudioLaunch.chainBasename(profileID: "match_one_two")))
        try PrivateFile.write(Data("vstr test\n".utf8), to: home.appendingPathComponent("main/" + chain))
        let chained = try session.prepareLaunch(settings: settings)!
        let chainPlan = try GameLaunchPlan(settings: settings, dataPath: "/Game", homePath: home.path, configStudio: chained)
        require(chainPlan.arguments.suffix(2) == ["+exec", chain])
        require((try? ConfigStudioLaunch.chainBasename(profileID: "x+quit")) == nil)
        require((try? ConfigStudioLaunch.chainBasename(profileID: "x\n")) == nil)
        try session.cancelLaunch()
        print("PASS: migration, personal launch ownership, machine/advanced options, safe optional chains and DPI metadata")

        // Failed migration must retain every old command and preserve originals.
        let failedHome = scratch.appendingPathComponent("failed")
        try PrivateFile.write(original, to: failedHome.appendingPathComponent("main/config_mp.cfg"))
        let invalid = settings
        try PrivateFile.write(Data("{}".utf8), to: failedHome.appendingPathComponent("main/players/.studio-migration/migration.json"))
        let failed = try ConfigStudioSession(home: failedHome, dialect: .cod2x)
        let fallback = try failed.prepareLaunch(settings: invalid)
        require(fallback == nil && failed.migrationError != nil)
        let legacy = try GameLaunchPlan(settings: invalid, dataPath: "/Game", homePath: failedHome.path, configStudio: fallback)
        require(legacy.arguments == (try GameLaunchPlan(settings: invalid, dataPath: "/Game", homePath: failedHome.path)).arguments)
        require(legacy.arguments.contains("sensitivity"))
        require(try Data(contentsOf: failedHome.appendingPathComponent("main/config_mp.cfg")) == original)
        try failed.cancelLaunch()
        print("PASS: migration failure keeps the complete legacy launch and original config")

        // A launched engine and another attached engine share a single session.
        _ = try session.prepareLaunch(settings: settings)
        session.gameLaunched(pid: 101)
        try session.reconcileGames([101, 102])
        try session.refresh()
        var draft = session.current!.document
        try draft.setSetting(named: "sensitivity", value: "4")
        session.setDraft(draft)
        for operation in [ { try session.saveDraft(summary: "Aim") }, { try session.selectProfile(id) }, { _ = try session.createProfile(id: "blocked", displayName: "Blocked") } ] {
            do { try operation(); fatalError("accepted running mutation") }
            catch ConfigProfileError.gameRunning {}
        }
        let path = home.appendingPathComponent("main/players/\(other.profile.id)/config_mp.cfg")
        let historyBefore = try store.history(id: other.profile.id).count
        try PrivateFile.write(Data("seta sensitivity \"6\"\n".utf8), to: path)
        try session.reconcileGames([102])
        let stillRunningHistory = try store.history(id: other.profile.id).count
        require(session.isReadOnly && stillRunningHistory == historyBefore)
        try session.reconcileGames([])
        try session.reconcileGames([])
        let history = try store.history(id: other.profile.id)
        require(history.count == historyBefore + 1 && history.first?.source == .gameSession)
        require(history.first?.beforeData == personal.serialized())
        require(session.draft?.effectiveSetting(named: "sensitivity") == "4")
        print("PASS: launched/attached read-only guard, preserved draft, one snapshot after last exit")

        // Idle external conflicts leave the unsaved draft available for explicit recovery.
        try session.discardDraft()
        var next = session.current!.document
        try next.setSetting(named: "sensitivity", value: "8")
        session.setDraft(next)
        try PrivateFile.write(Data("seta sensitivity \"external\"\n".utf8), to: path)
        do { try session.saveDraft(summary: "Aim"); fatalError("overwrote external config") }
        catch ConfigProfileError.conflict {}
        try session.refresh()
        require(session.draft?.effectiveSetting(named: "sensitivity") == "8")
        require(session.current?.document.effectiveSetting(named: "sensitivity") == "external")
        print("PASS: external conflict refresh keeps the user's draft and reads the disk version")

        let probe = GameProbe()
        let observed = try ConfigStudioSession(home: home, dialect: .cod2x, discoverGames: { probe.get() })
        probe.set([103])
        require(observed.isReadOnly)
        do { _ = try observed.createProfile(id: "blocked", displayName: "Blocked"); fatalError("missed discovered process") }
        catch ConfigProfileError.gameRunning {}
        try observed.reconcileGames([103])
        probe.set([])
        try observed.reconcileGames([])
        print("PASS: discovery guard refuses writes before the attachment timer runs")

        try session.discardDraft()
        _ = try session.prepareLaunch(settings: settings)
        session.gameLaunched(pid: 104)
        try PrivateFile.write(Data("seta sensitivity \"restart\"\n".utf8), to: path)
        let restarted = try ConfigStudioSession(home: home, dialect: .cod2x)
        try restarted.reconcileGames([104])
        try restarted.reconcileGames([])
        try restarted.reconcileGames([])
        let restartedHistory = try store.history(id: other.profile.id)
        require(restartedHistory.filter { $0.source == .gameSession }.count == 2)
        require(restartedHistory.first?.beforeData == Data("seta sensitivity \"external\"\n".utf8))
        print("PASS: persistent pre-session archive survives launcher restart and records once")

        let conflictHome = scratch.appendingPathComponent("conflict")
        let marker = scratch.appendingPathComponent("fail-write")
        let interrupted = try ConfigProfileStore(homeURL: conflictHome, dialect: .cod2x, writeFile: { data, url in
            if url.lastPathComponent == "studio.json" && FileManager.default.fileExists(atPath: marker.path) { throw InjectedFailure.write }
            try PrivateFile.write(data, to: url)
        })
        let first = try interrupted.create(id: "daily", displayName: "Daily", document: ConfigDocument(data: original, dialect: .cod2x))
        try interrupted.select(id: "daily", expectedActive: nil)
        let recoverySession = try ConfigStudioSession(home: conflictHome, dialect: .cod2x)
        try recoverySession.refresh()
        var intent = first.document; try intent.setSetting(named: "sensitivity", value: "11")
        recoverySession.setDraft(intent)
        var metadata = first.metadata; metadata.notes["sensitivity"] = "Draft note"
        try PrivateFile.write(Data(), to: marker)
        do { _ = try interrupted.update(id: "daily", document: intent, expected: first.version, metadata: metadata, summary: "Aim"); fatalError("missing injected failure") }
        catch InjectedFailure.write {}
        let conflictPath = conflictHome.appendingPathComponent("main/players/daily/config_mp.cfg")
        let external = Data("seta sensitivity \"outside\"\n".utf8)
        try PrivateFile.write(external, to: conflictPath)
        do { try recoverySession.refresh(); fatalError("ignored conflicting journal") }
        catch ConfigProfileError.conflict {}
        try recoverySession.inspectRecovery(profileID: "daily")
        require(recoverySession.recovery?.current.config == external)
        try recoverySession.keepDiskVersion()
        require(recoverySession.current?.data == external && recoverySession.draft?.effectiveSetting(named: "sensitivity") == "11")
        require(try interrupted.history(id: "daily").count == 1)
        let archivedIntent = try FileManager.default.contentsOfDirectory(at: conflictHome.appendingPathComponent("main/players/daily/recovery"), includingPropertiesForKeys: nil)
        require(archivedIntent.count == 1)
        do { try recoverySession.saveDraft(summary: "Aim"); fatalError("silently rebased draft") }
        catch ConfigProfileError.conflict {}
        try recoverySession.rebaseDraft(on: recoverySession.current!.version)
        try recoverySession.saveDraft(summary: "Reapplied reviewed draft")
        require(recoverySession.current?.document.effectiveSetting(named: "sensitivity") == "11")
        require(try interrupted.history(id: "daily").first?.beforeData == external)
        print("PASS: explicit journal recovery preserves external bytes, archived intent and stale draft")

        for dialect in [ConfigDialect.stock, .cod2x] {
            let freshHome = scratch.appendingPathComponent("fresh-" + dialect.rawValue)
            let fresh = try ConfigStudioSession(home: freshHome, dialect: dialect)
            let freshLaunch = try fresh.prepareLaunch(settings: GameSettings())
            require(freshLaunch?.profileID == "Main")
            try fresh.cancelLaunch()
            let freshStore = try ConfigProfileStore(homeURL: freshHome, dialect: dialect)
            require(try freshStore.read(id: "Main").metadata.origin.source == "New installation")
            let profileHome = scratch.appendingPathComponent("profile-" + dialect.rawValue)
            let profileStore = try ConfigProfileStore(homeURL: profileHome, dialect: dialect)
            _ = try profileStore.create(id: "old", displayName: "Old", document: ConfigDocument(data: original, dialect: dialect))
            try profileStore.select(id: "old", expectedActive: nil)
            let fromProfile = try ConfigStudioSession(home: profileHome, dialect: dialect)
            _ = try fromProfile.prepareLaunch(settings: GameSettings())
            try fromProfile.cancelLaunch()
            require(try profileStore.read(id: "Main").metadata.origin.source == "players/old/config_mp.cfg")
            require(try profileStore.read(id: "old").data == original)
        }
        let stockMod = try ConfigStudioSession(home: scratch.appendingPathComponent("stock-mod"), dialect: .stock)
        require(try stockMod.prepareLaunch(settings: GameSettings(), forwarded: ["+set", "fs_game", "mods/test"]) == nil)
        require(stockMod.migrationError != nil)
        try stockMod.cancelLaunch()
        print("PASS: explicit fresh/profile migration in both dialects; stock mod launch retains legacy ownership")

        // The original in-game profile menu can create/delete profiles too.
        let changedHome = scratch.appendingPathComponent("game-profiles")
        let changedStore = try ConfigProfileStore(homeURL: changedHome, dialect: .cod2x)
        _ = try changedStore.create(id: "old", displayName: "Old", document: ConfigDocument(data: original, dialect: .cod2x))
        try changedStore.select(id: "old", expectedActive: nil)
        let changedSession = try ConfigStudioSession(home: changedHome, dialect: .cod2x)
        _ = try changedSession.prepareLaunch(settings: GameSettings())
        changedSession.gameLaunched(pid: 105)
        try FileManager.default.removeItem(at: changedHome.appendingPathComponent("main/players/old"))
        // Deleting the historical migration target must not revoke completed migration.
        try FileManager.default.removeItem(at: changedHome.appendingPathComponent("main/players/Main"))
        let createdInGame = Data("seta name \"In game\"\nseta sensitivity \"3.5\"\n".utf8)
        try PrivateFile.write(createdInGame, to: changedHome.appendingPathComponent("main/players/new/config_mp.cfg"))
        try PrivateFile.write(Data("new".utf8), to: changedHome.appendingPathComponent("main/players/active.txt"))
        let newChain = try ConfigStudioLaunch.chainBasename(profileID: "new")
        let newChainBytes = Data("echo selected-loadout\n".utf8)
        try PrivateFile.write(newChainBytes, to: changedHome.appendingPathComponent("main/" + newChain))
        do { try changedSession.reconcileGames([]) }
        catch { fatalError("FAIL: in-game profile deletion blocked session exit: \(error)") }
        let createdHistory = try changedStore.history(id: "new")
        require(createdHistory.count == 1 && createdHistory[0].source == .gameSession)
        require(createdHistory[0].beforeData.isEmpty && createdHistory[0].data == createdInGame)
        let afterDeletion = try changedSession.prepareLaunch(settings: GameSettings())
        require(afterDeletion?.profileID == "new", "deleting the migration target reverted a valid active loadout to legacy launch")
        require(afterDeletion?.chain == newChain && changedSession.migrationError == nil)
        let afterDeletionPlan = try GameLaunchPlan(settings: settings, dataPath: "/Game", homePath: changedHome.path, configStudio: afterDeletion)
        require(!afterDeletionPlan.arguments.contains("sensitivity") && !afterDeletionPlan.arguments.contains("SENSITIVITY"))
        require(afterDeletionPlan.arguments.suffix(2) == ["+exec", newChain])
        require(try changedStore.read(id: "new").data == createdInGame)
        require(try Data(contentsOf: changedHome.appendingPathComponent("main/" + newChain)) == newChainBytes)
        try changedSession.cancelLaunch()
        let restartedSession = try ConfigStudioSession(home: changedHome, dialect: .cod2x)
        require(try restartedSession.prepareLaunch(settings: settings)?.profileID == "new", "migration completion did not survive launcher restart")
        try restartedSession.cancelLaunch()
        print("PASS: in-game profile creation gets history; deleting the migration target preserves selected settings and companion through launch and restart")

        // Viewing another loadout never changes the game's active selection.
        let viewHome = scratch.appendingPathComponent("view")
        let viewStore = try ConfigProfileStore(homeURL: viewHome, dialect: .cod2x)
        _ = try viewStore.create(id: "daily", displayName: "Daily", document: ConfigDocument(data: original, dialect: .cod2x))
        let scrim = try viewStore.create(id: "scrim", displayName: "Scrim", document: ConfigDocument(data: Data("seta sensitivity \"3\"\n".utf8), dialect: .cod2x))
        try viewStore.select(id: "daily", expectedActive: nil)
        let viewer = try ConfigStudioSession(home: viewHome, dialect: .cod2x)
        _ = try viewer.prepareLaunch(settings: GameSettings())
        try viewer.cancelLaunch()
        // Migration made a new Main from daily and selected it.
        let activeID = try viewStore.activeSelection().profileID!
        let activeBytes = try Data(contentsOf: viewHome.appendingPathComponent("main/players/active.txt"))
        require(activeID == "Main" && viewer.current?.profile.id == activeID)
        try viewer.focus("scrim")
        require(viewer.focusedProfileID == "scrim" && viewer.current?.profile.id == "scrim" && viewer.current?.profile.isActive == false)
        require(try viewer.readProfile(activeID).profile.isActive && !(try viewer.readProfile("daily").profile.isActive))
        require(try viewer.readActive()?.profile.id == activeID)
        require(viewer.current?.profile.id == "scrim")
        var scrimEdit = viewer.current!.document
        try scrimEdit.setSetting(named: "sensitivity", value: "2.5")
        try viewer.update(document: scrimEdit, summary: "Changed Mouse speed")
        require(try viewStore.read(id: "scrim").document.effectiveSetting(named: "sensitivity") == "2.5")
        require(try viewStore.history(id: "scrim").first?.beforeData == scrim.data)
        require(viewer.history.first?.summary == "Changed Mouse speed")
        require(try Data(contentsOf: viewHome.appendingPathComponent("main/players/active.txt")) == activeBytes)
        require(try viewer.prepareLaunch(settings: GameSettings())?.profileID == activeID && viewer.current?.profile.id == "scrim")
        try viewer.cancelLaunch()
        // A temporary per-connection copy is made from the active loadout, not the one on screen.
        let activeRead = try viewStore.read(id: activeID)
        let isolated = try viewer.prepareLaunch(settings: GameSettings(), connection: ConfigConnectionLaunch(address: "203.0.113.24:28960", values: ["snaps": "40"]),
                                                connectionExpectedVersion: activeRead.version, connectionChainBytes: nil)
        require(isolated?.profileID == activeID && isolated?.connectionIsolated == true && viewer.current?.profile.id == "scrim")
        require(!viewer.profiles.contains { $0.id.hasPrefix("csconn") })
        try viewer.cancelLaunch()
        require(try Data(contentsOf: viewHome.appendingPathComponent("main/players/active.txt")) == activeBytes)
        require(try viewStore.list().allSatisfy { !$0.id.hasPrefix("csconn") })
        try FileManager.default.removeItem(at: viewHome.appendingPathComponent("main/players/scrim"))
        try viewer.refresh()
        require(viewer.focusedProfileID == nil && viewer.current?.profile.id == activeID)
        do { try viewer.focus("missing"); fatalError("focused a missing loadout") }
        catch ConfigProfileError.missingProfile {}
        require(viewer.current?.profile.id == activeID)
        print("PASS: a viewed loadout is edited and read without changing the active selection or launch profile")

        // Polling notices external same-size edits, including an editor that keeps mtime.
        let pollHome = scratch.appendingPathComponent("poll")
        let pollStore = try ConfigProfileStore(homeURL: pollHome, dialect: .cod2x)
        let pollData = Data("seta sensitivity 2\n".utf8)
        _ = try pollStore.create(id: "daily", displayName: "Daily", document: ConfigDocument(data: pollData, dialect: .cod2x))
        try pollStore.select(id: "daily", expectedActive: nil)
        let polling = try ConfigStudioSession(home: pollHome, dialect: .cod2x)
        try polling.reconcileGames([])
        let pollPath = pollHome.appendingPathComponent("main/players/daily/config_mp.cfg")
        let mtime = try FileManager.default.attributesOfItem(atPath: pollPath.path)[.modificationDate]!
        try Data("seta sensitivity 3\n".utf8).write(to: pollPath)
        try FileManager.default.setAttributes([.modificationDate: mtime], ofItemAtPath: pollPath.path)
        try polling.reconcileGames([])
        require(polling.current?.document.effectiveSetting(named: "sensitivity") == "3")
        var pollMetadata = polling.current!.metadata; pollMetadata.displayName = "Renamed"
        try PrivateFile.write(JSONEncoder().encode(pollMetadata), to: pollHome.appendingPathComponent("main/players/daily/studio.json"))
        try polling.reconcileGames([])
        require(polling.current?.metadata.displayName == "Renamed" && polling.profiles.first?.displayName == "Renamed")
        let row = try pollStore.history(id: "daily")[0]
        let replacement = ConfigHistoryEntry(source: .you, summary: "External history edit", before: ConfigProfileVersion(config: pollData, metadata: nil), after: ConfigProfileVersion(config: pollData, metadata: nil), id: row.id)
        try PrivateFile.write(JSONEncoder().encode(replacement), to: pollHome.appendingPathComponent("main/players/daily/history/" + row.id + ".json"))
        try polling.reconcileGames([])
        require(polling.history.first?.summary == "External history edit")
        let companion = pollHome.appendingPathComponent("main/" + (try ConfigStudioLaunch.chainBasename(profileID: "daily")))
        try PrivateFile.write(Data("// external companion\n".utf8), to: companion)
        try polling.reconcileGames([])
        require(polling.current?.version.chain == Data("// external companion\n".utf8))
        _ = try pollStore.create(id: "other", displayName: "Other", document: ConfigDocument(data: pollData, dialect: .cod2x))
        try pollStore.select(id: "other", expectedActive: pollStore.activeSelection().originalBytes)
        try polling.reconcileGames([])
        require(polling.current?.profile.id == "other" && polling.profiles.count == 2)
        try FileManager.default.removeItem(at: pollHome.appendingPathComponent("main/players/daily"))
        try polling.reconcileGames([])
        require(polling.profiles.map(\.id) == ["other"])
        print("PASS: polling detects config, metadata, history, companion, selection and profile changes")
        try engineHandOff(scratch: scratch)
        try loadoutsWithoutSelection(scratch)
    }

    /// Both engines share each loadout's config_mp.cfg. One Original 1.3 game must not change what the
    /// next CoD2x game uses, and the other way round.
    @MainActor static func engineHandOff(scratch: URL) throws {
        let catalog = try ConfigCatalog(data: Data(contentsOf: URL(fileURLWithPath: CommandLine.arguments[1])))
        let limits = ConfigEngineLimits(catalog: catalog)
        require(limits.names(from: .cod2x) == ["cl_maxpackets", "r_lodscale", "snaps", "vid_xpos", "vid_ypos"], "CoD2x values the original can't hold: \(limits.names(from: .cod2x))")
        require(limits.names(from: .stock) == ["com_hunkmegs"], "original values CoD2x can't hold: \(limits.names(from: .stock))")
        require(limits.refuses("125", setting: "cl_maxpackets", from: .cod2x) && !limits.refuses("100", setting: "CL_MAXPACKETS", from: .cod2x))
        require(limits.refuses("40", setting: "snaps", from: .cod2x) && !limits.refuses("30", setting: "snaps", from: .cod2x))
        require(limits.refuses("0.5", setting: "r_lodScale", from: .cod2x), "the original protects r_lodScale")
        require(limits.refuses("5120", setting: "vid_xpos", from: .cod2x) && !limits.refuses("-1920", setting: "vid_ypos", from: .cod2x), "the original's window position stops at ±4096")
        require(limits.refuses("256", setting: "com_hunkMegs", from: .stock) && !limits.refuses("512", setting: "com_hunkMegs", from: .stock))
        require(!limits.refuses("333", setting: "com_maxfps", from: .cod2x) && !limits.refuses("125", setting: "cl_maxpackets", from: .stock))

        let home = scratch.appendingPathComponent("handoff")
        let store = try ConfigProfileStore(homeURL: home, dialect: .cod2x)
        let config = Data("seta cl_maxpackets \"125\"\nseta snaps \"40\"\nseta r_lodScale \"0.5\"\nseta com_maxfps \"333\"\nseta sensitivity \"2\"\n".utf8)
        _ = try store.create(id: "Main", displayName: "Main", document: ConfigDocument(data: config, dialect: .cod2x))
        try store.select(id: "Main", expectedActive: nil)
        _ = try store.create(id: "Spare", displayName: "Spare", document: ConfigDocument(data: config, dialect: .cod2x))
        let file = home.appendingPathComponent("main/players/Main/config_mp.cfg")
        let handOff = home.appendingPathComponent("main/players/.studio-engine-handoff.json")
        let session = try ConfigStudioSession(home: home, dialect: .stock)
        try session.refresh()

        // Original 1.3 starts: its out-of-range values are remembered; nothing is written to the loadout.
        try session.handOff(to: .stock, limits: limits)
        require(try Data(contentsOf: file) == config && FileManager.default.fileExists(atPath: handOff.path))
        // The original engine refuses them, keeps its defaults and writes those back, with the player's own change.
        let written = Data("seta cl_maxpackets \"30\"\nseta snaps \"20\"\nseta r_lodScale \"1\"\nseta com_maxfps \"333\"\nseta sensitivity \"2.5\"\nseta com_hunkMegs \"256\"\n".utf8)
        try PrivateFile.write(written, to: file)
        // A second Original 1.3 game keeps the CoD2x values it remembered first.
        try session.handOff(to: .stock, limits: limits)
        require(try Data(contentsOf: file) == written)
        let entries = try store.history(id: "Main").count

        // CoD2x starts: its values come back, everything else stays as the original left it.
        try session.setDialect(.cod2x)
        try session.handOff(to: .cod2x, limits: limits)
        let back = try store.read(id: "Main").document
        for (name, value) in ["cl_maxpackets": "125", "snaps": "40", "r_lodScale": "0.5", "com_maxfps": "333", "sensitivity": "2.5", "com_hunkMegs": "256"] {
            require(back.effectiveSetting(named: name) == value, "\(name) after CoD2x hand-off: \(back.effectiveSetting(named: name) ?? "nil")")
        }
        let history = try store.history(id: "Main")
        require(history.count == entries + 1 && history.first?.source == .you && history.first?.summary == "Put back CoD2x values that Original 1.3 can’t keep")
        require(try store.read(id: "Spare").data == config, "a loadout the original never played is untouched")

        // The reverse: CoD2x pins com_hunkMegs to 512, so the original's 256 comes back before its next game.
        var pinned = back; try pinned.setSetting(named: "com_hunkMegs", value: "512")
        try PrivateFile.write(pinned.serialized(), to: file)
        try session.refresh()
        try session.setDialect(.stock)
        try session.handOff(to: .stock, limits: limits)
        let reverse = try store.read(id: "Main").document
        require(reverse.effectiveSetting(named: "com_hunkMegs") == "256" && reverse.effectiveSetting(named: "cl_maxpackets") == "125")
        require(try store.history(id: "Main").first?.summary == "Put back Original 1.3 values that CoD2x can’t keep")

        // Nothing to put back writes nothing; a removed loadout is dropped; a running game refuses.
        let count = try store.history(id: "Main").count
        try session.setDialect(.cod2x)
        try session.handOff(to: .cod2x, limits: limits)
        require(try store.history(id: "Main").count == count, "values CoD2x already has are not rewritten")
        try store.select(id: "Spare", expectedActive: store.activeSelection().originalBytes)
        try FileManager.default.removeItem(at: home.appendingPathComponent("main/players/Main"))
        try session.handOff(to: .stock, limits: limits)
        try session.handOff(to: .cod2x, limits: limits)
        let spare = try store.read(id: "Spare").data
        require(!FileManager.default.fileExists(atPath: handOff.path) && spare == config)
        try PrivateFile.write(Data("{\"cod2x\": {\"../x\": {\"snaps\": \"40\"}}}".utf8), to: handOff)
        try session.handOff(to: .cod2x, limits: limits)
        try PrivateFile.write(Data("not a record".utf8), to: handOff)
        try session.handOff(to: .cod2x, limits: limits)
        require(!FileManager.default.fileExists(atPath: handOff.path), "a damaged record never stops a game")
        session.gameLaunched(pid: 4242)
        require((try? session.handOff(to: .cod2x, limits: limits)) == nil, "never while a game owns the config")
        print("PASS: game version hand-off: CoD2x's cl_maxpackets, snaps and r_lodScale survive an Original 1.3 game and the original's com_hunkMegs survives CoD2x; derived from the catalogue")
    }

    /// Loadout folders copied in by hand, without the file that names the one in use.
    @MainActor private static func loadoutsWithoutSelection(_ scratch: URL) throws {
        let files = FileManager.default
        let first = Data("seta sensitivity \"3\"\n".utf8), second = Data("seta sensitivity \"6\"\n".utf8)
        func home(_ name: String, _ loadouts: [String: Data]) throws -> (URL, ConfigStudioSession) {
            let home = scratch.appendingPathComponent(name)
            for (id, config) in loadouts { try PrivateFile.write(config, to: home.appendingPathComponent("main/players/\(id)/config_mp.cfg")) }
            return (home, try ConfigStudioSession(home: home, dialect: .cod2x))
        }
        func bytes(_ home: URL, _ path: String) -> Data? { try? Data(contentsOf: home.appendingPathComponent("main/players/" + path)) }
        func folders(_ home: URL) throws -> [String] {
            try files.contentsOfDirectory(atPath: home.appendingPathComponent("main/players").path).filter { !$0.hasPrefix(".") }.sorted()
        }

        let (single, only) = try home("adopt-one", ["Clan": first])
        do { try only.initialize(settings: GameSettings()) } catch { fatalError("FAIL: the only loadout is not used: \(error.localizedDescription)") }
        require(only.migrationCompleted && only.migrationError == nil && only.current?.profile.id == "Clan")
        require(bytes(single, "active.txt") == Data("Clan".utf8) && bytes(single, "Clan/config_mp.cfg") == first)
        require(try folders(single) == ["Clan", "active.txt"] && files.contentsOfDirectory(atPath: single.appendingPathComponent("main/players/Clan").path) == ["config_mp.cfg"],
                "the only loadout is used as it is, without a copy")
        let again = try ConfigStudioSession(home: single, dialect: .cod2x)
        try again.initialize(settings: GameSettings())
        require(try again.readActive()?.profile.id == "Clan" && folders(single) == ["Clan", "active.txt"], "the next start keeps it")
        try files.removeItem(at: single.appendingPathComponent("main/players/active.txt"))
        let later = try ConfigStudioSession(home: single, dialect: .cod2x)
        try later.initialize(settings: GameSettings())
        require(try later.readActive()?.profile.id == "Clan", "a selection lost later is found again")
        print("PASS: the only loadout there is used as it is when none is chosen")

        let (several, choice) = try home("adopt-several", ["Clan": first, "Pub": second])
        do { try choice.initialize(settings: GameSettings()); fatalError("FAIL: one of several loadouts was taken without asking") }
        catch { require(error.localizedDescription == "None of your loadouts is chosen for your next game. Choose one on Home.", error.localizedDescription) }
        require(choice.loadoutPresentation.choices.map(\.id) == ["Clan", "Pub"] && choice.loadoutPresentation.active == nil, "the list is there to choose from")
        require(try folders(several) == ["Clan", "Pub"] && bytes(several, "Clan/config_mp.cfg") == first && bytes(several, "Pub/config_mp.cfg") == second)
        require(!files.fileExists(atPath: several.appendingPathComponent("main/players/.studio-migration").path), "nothing is written before the choice")
        try choice.selectProfile("Pub")
        require(choice.migrationCompleted && choice.migrationError == nil && choice.current?.profile.id == "Pub")
        let chosen = try ConfigStudioSession(home: several, dialect: .cod2x)
        try chosen.initialize(settings: GameSettings())
        require(try chosen.readActive()?.profile.id == "Pub" && folders(several) == ["Clan", "Pub", "active.txt"])
        require(bytes(several, "Clan/config_mp.cfg") == first && bytes(several, "Pub/config_mp.cfg") == second)
        print("PASS: several loadouts wait for the player's choice and stay as they are")
    }
}
