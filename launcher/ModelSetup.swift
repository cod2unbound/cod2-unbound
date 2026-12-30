import AppKit
import SwiftUI

/// The seven steps of setup, in order (Setup boards): the bottom bar shows one dot per step. The
/// crash reports question is only asked by a build that has somewhere to send them (`setupSteps`).
enum SetupStep: Int, CaseIterable, Identifiable {
    case welcome, data, key, shaders, yours, crash, usage, ready
    var id: Int { rawValue }
    var title: String {
        switch self {
        case .welcome: "Welcome"; case .data: "Game data"; case .key: "CD key"
        case .shaders: "Shaders"; case .yours: "Make it yours"; case .crash: "Crash reports"; case .usage: "Usage data"; case .ready: "Ready"
        }
    }
}

/// What the crash reports question says, in Setup and in the one-time sheet (SetupCrash and SheetCrashAsk boards).
enum CrashReportsQuestion {
    static let rows: [(symbol: String, title: String, detail: String)] = [
        ("doc.text", "What a report holds", "What failed and when, which game version crashed, the app’s version, your macOS version, your Mac’s model and the report the game wrote when it stopped."),
        ("lock", "What is removed", "Your Mac’s home folder is shortened to ~ and command-line entries are removed. Reports that may contain a CD key stay on this Mac. The service is asked to leave out your network address."),
        ("globe", "Where it goes", "To this project’s report service, Sentry, hosted in the EU. Nothing is sent unless the game crashes or freezes. The launcher remembers reports the service accepted."),
    ]
    static let changeLater = "Either answer can be changed any time in Settings › Privacy."

    /// What a launcher that is already set up owes the player when it opens.
    enum Owed: Equatable { case nothing, answered, ask }
    /// Nothing without a report service or once answered; someone who already turned the switch on
    /// in Settings has answered; everyone else is asked, once.
    static func owed(hasService: Bool, asked: Bool, sending: Bool) -> Owed {
        guard hasService, !asked else { return .nothing }
        return sending ? .answered : .ask
    }
}

/// How the game fills the screen (`settings.fullscreen` values), in the order Settings › Display lists them.
/// Every surface takes a choice's name and description from here, and shows the name as it is written.
enum ScreenChoice: String, CaseIterable, Identifiable {
    case spaces, exclusive, borderless, windowed
    /// Make it yours offers these; Full Screen is in Settings only.
    static let setup: [ScreenChoice] = [.spaces, .borderless, .windowed]
    var id: String { rawValue }
    var title: String {
        switch self {
        case .spaces: "macOS Full Screen"
        case .exclusive: "Full Screen"
        case .borderless: "Borderless"
        case .windowed: "Window"
        }
    }
    var detail: String {
        switch self {
        case .spaces: "The game gets its own Space, and switching apps slides between Spaces. Minimize isn’t available there."
        case .exclusive: "Shows the chosen size pixel for pixel. Switching apps takes a moment."
        case .borderless: "Stretches the picture to fill the screen. Switching apps is instant."
        case .windowed: "A window at the chosen size, beside your other apps."
        }
    }
    /// The choice a saved value stands for; one this version doesn't know reads as Full Screen.
    static func saved(_ value: String) -> ScreenChoice { ScreenChoice(rawValue: value) ?? .exclusive }
}

// Owner: ship-shell. Setup: the first-run and Set Up Again flow, shader preparation, and returning to a running game.
// Stored state lives in Model.swift (in this unit's MARK region); methods and derived values live here.
@MainActor extension LauncherModel {
    var setupStep: SetupStep {
        get { SetupStep(rawValue: step) ?? .welcome }
        set {
            guard setupStep != newValue else { return }
            step = newValue.rawValue
            recordUsageSetupStep(newValue)
        }
    }
    /// Set Up Again (from Settings): Cancel shows at every step and leaves with nothing changed.
    var canCancelSetup: Bool { setupReturnPage != nil }
    var hasPendingLaunch: Bool { pendingLink != nil || fastPlay }
    var setupCompletionTitle: String { pendingLink != nil ? "Join Server" : fastPlay ? "Launch" : "Open CoD2 Unbound" }
    var setupServerAddress: String? { pendingLink?.address }
    /// The steps this build's setup has: without a report service there is nothing to ask about.
    var setupSteps: [SetupStep] {
        SetupStep.allCases.filter { step in
            switch step {
            case .crash: crashReportService != nil
            // Only while the question is due (a build with a key, not yet answered), and kept for the
            // rest of this setup once shown, so answering it doesn't renumber the steps.
            case .usage: usageStepInSetup || shouldAskUsageInSetup
            default: true
            }
        }
    }
    var setupStepNumber: Int { (setupSteps.firstIndex(of: setupStep) ?? 0) + 1 }
    var setupStepCount: Int { setupSteps.count }
    private func setupStep(after step: SetupStep) -> SetupStep {
        let steps = setupSteps
        guard let index = steps.firstIndex(of: step), index + 1 < steps.count else { return .ready }
        return steps[index + 1]
    }
    var setupCanContinue: Bool {
        switch setupStep {
        case .welcome, .ready, .crash, .usage: return true
        case .data where discs != nil: return false
        case .data where steam.phase == .offer: return !steamRoomShort
        case .data where steam.phase == .done: return !dataPath.isEmpty
        case .data where steamActive: return false
        case .data: return !dataPath.isEmpty && dataError.isEmpty
        case .key: return keyReady
        case .shaders: return !shaderBusy
        case .yours: return setupNameError == nil && (!setupConfig.custom || setupConfig.accepted != nil)
        }
    }
    /// The bottom bar's default action.
    var setupPrimaryTitle: String {
        switch setupStep {
        case .welcome: "Get Started"
        case .shaders: shaderFailed ? "Continue with Approximate Shaders" : "Continue"
        case .crash: "Send Crash Reports"
        case .usage: UsageDataQuestion.send
        case .ready: setupCompletionTitle
        default: "Continue"
        }
    }
    /// The bottom bar's second action, or nil.
    var setupAlternateTitle: String? {
        switch setupStep {
        case .data where steam.phase == .downloading: "Stop"
        case .key where !(keyVerified && !replacingKey) && keyCheck != .verified: "Skip for Now"
        case .yours: "Skip for Now"
        case .crash, .usage: "Don’t Send"
        case .ready where !hasPendingLaunch: "Find a Server"
        default: nil
        }
    }

    // MARK: Game data
    /// What the data step says about a folder that is in use: every archive is there, so it's 1.3.
    var dataFoundSummary: String { "All 16 game archives present · Version 1.3" }
    /// The row under a folder that isn't in use.
    var dataProblemSummary: String {
        if dataError == OwnFolder.message { return OwnFolder.summary }
        if dataError == GameDataFolder.pathTooLongMessage { return "Path too long" }
        return dataIsUnfinishedSteam ? "An unfinished Steam download" : dataLook.map(GameFilesWords.row) ?? "\(dataArchivesFound) of 16 game archives found"
    }
    /// Setup › Game data › Check Again: the same folder, after the player put a file back.
    func checkDataAgain() {
        guard dataLook != nil, !attemptedDataPath.isEmpty else { return }
        chooseData(URL(fileURLWithPath: attemptedDataPath))
    }
    /// The quick look at a folder with every archive in it: true when one of them isn't whole. A file that
    /// can't be read says nothing about it, so the folder is taken as before.
    private func refuseIncompleteData(_ folder: String) -> Bool {
        guard !snapshot, let look = try? GameFilesCheck.look(folder), let problem = GameFilesWords.problem(look) else { return false }
        dataArchivesFound = GameArchives.names.count - look.missing.count
        dataLook = look; dataError = problem
        recordUsage(.errorShown(.badGameData))
        return true
    }
    /// The folder setup found by itself, looked at when its step opens.
    private func lookAtFoundData() {
        guard !dataPath.isEmpty, dataError.isEmpty, !steamActive, GameDataFolder.pathProblem(dataPath) == nil, currentGameData() != nil else { return }
        attemptedDataPath = dataPath
        if !refuseIncompleteData(dataPath) { checkThisMac() }
    }
    /// Why a folder can't be chosen for the game. The one in use stays accepted wherever it lies.
    /// `inUse`: the page goes on showing the folder in use, so the refused one is named.
    func gameFolderProblem(_ path: String, inUse: Bool = false) -> String? {
        if let problem = GameDataFolder.pathProblem(path) { return problem }
        if path == confirmedDataPath, SetupProgress.completed(setupCompletionFile) { return nil }
        return inOwnFolder(path) ? inUse ? OwnFolder.message(chosen: path) : OwnFolder.message : nil
    }
    /// The launcher's folder, those of its older versions and the app: what an uninstall moves.
    func inOwnFolder(_ path: String) -> Bool {
        let user = URL(fileURLWithPath: NSHomeDirectory())
        let support = ([UninstallPlaces.supportFolder] + UninstallPlaces.olderFolders).map { user.appendingPathComponent($0) }
        let app = Bundle.main.bundleURL
        return OwnFolder.holds(path, [home] + support + (app.pathExtension == "app" ? [app] : []))
    }
    func showLongGameDataPath(_ path: String) { showRefusedGameFolder(path, GameDataFolder.pathTooLongMessage) }
    private func showRefusedGameFolder(_ path: String, _ problem: String) {
        dataLook = nil
        attemptedDataPath = path
        dataArchivesFound = GameArchives.names.count
        dataError = problem
    }
    func pickData() {
        guard !shaderBusy, let window = launcherWindow ?? NSApp.keyWindow, window.attachedSheet == nil else { return }
        let panel = makeSetupPanel()
        panel.canChooseDirectories = true; panel.canChooseFiles = false; panel.treatsFilePackagesAsDirectories = true
        panel.prompt = "Choose Folder"
        panel.message = "Choose your Call of Duty 2 folder: the one that contains “main” with iw_00.iwd through iw_15.iwd."
        panel.beginSheetModal(for: window) { [weak self] response in
            guard response == .OK, let url = panel.url else { return }
            self?.chooseData(url)
        }
    }
    @discardableResult func chooseData(_ url: URL) -> Bool {
        guard url.isFileURL, !shaderBusy else { return false }
        setupCheck = nil
        attemptedDataPath = url.path; dataLook = nil
        if Self.steamDownloadUnfinished(url.path) {
            dataArchivesFound = 0
            dataError = Self.steamUnfinishedMessage
            recordUsage(.errorShown(.badGameData))
            return false
        }
        // A player can choose a Whisky bottle without granting a scan of its parent.
        if let valid = LauncherFindData(url.path) ?? LauncherDataInPrefix(url.path) {
            if let problem = gameFolderProblem(valid) {
                showRefusedGameFolder(valid, problem)
                recordUsage(.errorShown(.badGameData))
                return false
            }
            if refuseIncompleteData(valid) { return false }
            if setupChosenGameFolder != url || dataPath != valid { setupSuggestedProfile = nil }
            setupChosenGameFolder = url
            dataPath = valid; dataError = ""; setupError = ""
            checkThisMac()
            return true
        }
        let survey = GameArchives.survey(url.path)
        dataArchivesFound = survey.found
        // A gap in the right folder: each missing file by name, and Check Again.
        let look = GameFilesLook(missing: survey.missing)
        if !survey.missing.isEmpty, survey.missing.count <= GameFilesWords.named, let problem = GameFilesWords.problem(look) {
            dataLook = look; dataError = problem
            recordUsage(.errorShown(.badGameData))
            return false
        }
        let first = survey.missing.first ?? "main/iw_00.iwd"
        let more = survey.missing.count - 1
        dataError = more > 0
            ? "This folder is missing \(first) and \(more) more game archive\(more == 1 ? "" : "s"). Choose the Call of Duty 2 folder itself, the one that contains “main” with iw_00.iwd through iw_15.iwd."
            : "This folder is missing \(first). Choose the Call of Duty 2 folder itself, the one that contains “main” with iw_00.iwd through iw_15.iwd."
        recordUsage(.errorShown(.badGameData))
        return false
    }
    var setupProgress: SetupProgress { SetupProgress(gameFolder: dataPath, shadersReady: !approximate, keySaved: keyVerified) }
    @discardableResult func checkThisMac() -> Bool {
        let result = snapshot ? SetupCheck(problem: nil) : SetupCheck.inspect(home: home, game: dataPath, metal: settings.renderer == .metal)
        setupCheck = result
        return result.problem == nil
    }
    var setupCompletionFile: URL { home.appendingPathComponent(".launcher-setup-complete") }
    // Older launchers take the existence of the completion file as consent to leave Setup.
    // Keep an unfinished first run under another name until the settings are saved.
    var setupPendingFile: URL { home.appendingPathComponent(".launcher-setup-in-progress") }

    private func saveSetupStep(_ stage: SetupProgress.Stage) throws {
        guard !snapshot, onboard, !canCancelSetup, !dataPath.isEmpty,
              !SetupProgress.completed(setupCompletionFile) else { return }
        var saved = setupProgress
        saved.through = stage
        try PrivateFile.write(JSONEncoder().encode(saved), to: setupPendingFile)
    }

    func resumeSetup(_ saved: SetupProgress) {
        onboard = true
        guard saved.gameFolder == dataPath, currentGameData() != nil, gameFolderProblem(dataPath) == nil,
              checkThisMac() else { setupStep = .data; lookAtFoundData(); return }
        // Never start a shader build on launch. Confirm the key step again if the cache went away.
        if saved.through == .shaders, !saved.keySaved || keyVerified, !saved.shadersReady || !approximate {
            enterYours()
        } else {
            setupStep = .key
        }
    }

    /// Validate the active folder again. A new selection still goes through LauncherFindData.
    func currentGameData() -> String? {
        guard !dataPath.isEmpty else { return nil }
        if dataPath == confirmedDataPath, SetupProgress.completed(setupCompletionFile) {
            return GameDataFolder.rememberedCopy(dataPath, setupComplete: true)
        }
        return LauncherFindData(dataPath)
    }

    func rememberData() throws {
        if let problem = GameDataFolder.pathProblem(dataPath) { throw LauncherError(message: problem) }
        guard !dataPath.isEmpty, GameSettings.safeValue(dataPath), GameSettings.safeValue(home.path) else { throw LauncherError(message: "Choose a path without quotes, plus signs, semicolons or control characters.") }
        try PrivateFile.write(Data((dataPath + "\n").utf8), to: home.appendingPathComponent("data-path.txt"))
    }

    // MARK: CD key
    var keyReady: Bool { (keyVerified && !replacingKey) || KeyStore.valid(keyInput) }
    /// The stored key's last four characters, the only part setup and the player card ever show.
    var storedKeyTail: String? {
        guard keyVerified else { return nil }
        #if COD2_LAUNCHER_SNAPSHOTS
        if snapshot { return "7K2D" }
        #endif
        guard !snapshot else { return nil }
        guard let text = try? String(contentsOf: preferences, encoding: .utf8) else { return nil }
        let key = text.components(separatedBy: "\n").last { $0.hasPrefix("codkey=") && KeyStore.valid(String($0.dropFirst(7))) }
        return key.map { String(KeyStore.normalize(String($0.dropFirst(7))).suffix(4)) }
    }
    /// The key field's state as the person types: nothing yet, still short, or a full key that does or doesn't verify.
    enum KeyCheck: Equatable { case blank, typing(left: Int), verified, mismatch }
    var keyCheck: KeyCheck {
        let raw = KeyFormat.groups(keyInput).joined()
        if raw.isEmpty { return .blank }
        if raw.count < 20 { return .typing(left: 20 - raw.count) }
        return KeyStore.valid(keyInput) ? .verified : .mismatch
    }
    func pasteKey() {
        guard let text = NSPasteboard.general.string(forType: .string) else { return }
        keyInput = KeyFormat.display(text); setupError = ""
    }
    /// Setup › CD key › Replace…: the same sheet as the player card and Settings › Game Data.
    func replaceKey() { presentReplaceKey() }
    func keepStoredKey() { replacingKey = false; keyInput = ""; setupError = "" }

    // MARK: Steps
    func nextSetup() {
        guard setupCanContinue else { return }
        setupError = ""
        do {
            switch setupStep {
            case .welcome: lookAtFoundData(); setupStep = .data
            case .data where steam.phase == .offer: startSteam()
            case .data:
                if !snapshot, let problem = gameFolderProblem(dataPath) { showRefusedGameFolder(dataPath, problem); return }
                guard snapshot || currentGameData() != nil else {
                    _ = chooseData(URL(fileURLWithPath: dataPath)); return
                }
                attemptedDataPath = dataPath
                if !steamActive, refuseIncompleteData(dataPath) { return }
                guard checkThisMac() else {
                    if steamActive { setupError = setupCheck?.detail ?? "Check your game files." }
                    return
                }
                if !snapshot { try rememberData(); try saveSetupStep(.game) }
                dataChanged = dataChanged || dataPath != confirmedDataPath
                confirmedDataPath = dataPath
                gameFolderAccepted()
                if !steamActive { recordUsage(.setupStepReached(.gameData, source: .ownFiles)) }
                if steamActive {
                    setupChosenGameFolder = nil; setupSuggestedProfile = nil
                    leaveSteam()
                }
                setupStep = .key
            case .key:
                if replacingKey || !keyVerified {
                    if !snapshot { try KeyStore.save(keyInput, at: preferences) }
                    keyInput = ""; keyVerified = true; replacingKey = false
                }
                try saveSetupStep(.key)
                enterShaders()
            case .shaders:
                try saveSetupStep(.shaders)
                if shaderFailed { recordUsage(.setupStepSkipped(.shaders)) }
                enterYours()
            case .yours:
                try applyYours()
                setupStep = setupStep(after: .yours)
            case .crash: answerCrashReports(send: true); setupStep = setupStep(after: .crash)
            case .usage: answerUsageInSetup(send: true)
            case .ready: finishSetup()
            }
        } catch { setupError = error.localizedDescription; recordUsage(.errorShown(.saveSetup)) }
    }
    /// The bottom bar's second action: Skip for Now (CD key, Make it yours), Don’t Send (Crash reports), Find a Server (Ready).
    func alternateSetup() {
        setupError = ""
        switch setupStep {
        case .data: stopSteam()
        case .key: recordUsage(.setupStepSkipped(.cdKey)); keyInput = ""; replacingKey = false; enterShaders()
        case .yours:
            recordUsage(.setupStepSkipped(.yours))
            useSetupDefaults(); setupNameError = nil
            setupStep = setupStep(after: .yours)
        case .crash: answerCrashReports(send: false); setupStep = setupStep(after: .crash)
        case .usage: answerUsageInSetup(send: false)
        case .ready: finishSetup(findServer: true)
        default: break
        }
    }
    func backSetup() {
        guard setupStep != .welcome, !shaderBusy else { return }
        setupError = ""
        if setupStep == .data, let discs {
            if !discs.busy { self.discs = nil }
            return
        }
        if setupStep == .data, steamActive { backFromSteam(); return }
        if setupStep == .yours { useSetupDefaults() }
        let steps = setupSteps
        let index = steps.firstIndex(of: setupStep) ?? 1
        setupStep = index > 0 ? steps[index - 1] : .welcome
    }

    // MARK: Usage data
    /// Setup's “Send usage data?”: either answer is saved at once; the step stays in this setup.
    private func answerUsageInSetup(send: Bool) {
        usageStepInSetup = true
        setUsageConsent(send: send, source: .setup)
        setupStep = .ready
    }

    // MARK: Crash reports
    /// Either answer to “Send crash reports?”, from Setup or the one-time sheet. It is saved with the other settings.
    func answerCrashReports(send: Bool) {
        settings.sendCrashReports = send
        settings.crashReportsAsked = true
    }
    /// People set up before the question existed are asked once, in a sheet. Someone who already turned
    /// the switch on in Settings has answered.
    func askAboutCrashReportsOnce() {
        guard !snapshot, !onboard else { return }
        switch CrashReportsQuestion.owed(hasService: crashReportService != nil, asked: settings.crashReportsAsked, sending: settings.sendCrashReports) {
        case .nothing: return
        case .answered: settings.crashReportsAsked = true; return
        case .ask: break
        }
        Task { [weak self] in
            // After the window is up, and never over another sheet or a starting game.
            try? await Task.sleep(for: .seconds(1.2))
            guard let self, !self.onboard, self.sheet == nil, self.settingsSheet == nil, !self.gameRunning, !self.hasPendingLaunch,
                  !self.settings.crashReportsAsked else { return }
            self.sheet = .crashReportsQuestion
        }
    }
    private func enterShaders() {
        setupStep = .shaders
        if approximate || dataChanged { prepareShaders() } else { shaderFailed = false }
    }
    private func enterYours() {
        useSetupDefaults()
        setupName = playerName == PlayerProfile.unnamed ? "" : playerName
        setupDisplayMode = ScreenChoice.setup.contains { $0.rawValue == settings.fullscreen } ? settings.fullscreen : ""
        setupNameError = nil
        setupStep = .yours
    }
    /// Make it yours › Continue: the name goes into the loadout the next game uses; the display mode into Settings.
    func applyYours() throws {
        let name = setupName.trimmingCharacters(in: .whitespaces)
        if setupConfig.accepted != nil {
            if let problem = PlayerNameRules.problem(name) { setupNameError = problem; throw LauncherError(message: problem) }
            setupConfig.shouldCommit = true
        } else if !name.isEmpty, name != playerName {
            if let problem = PlayerNameRules.problem(name) { setupNameError = problem; throw LauncherError(message: problem) }
            if !snapshot, let error = savePlayerNameNow(name) { throw LauncherError(message: error) }
            if snapshot { playerName = name }
        }
        if !setupDisplayMode.isEmpty, setupDisplayMode != settings.fullscreen { settings.fullscreen = setupDisplayMode }
    }
    /// Ready › Player and display: the name and how the game fills the screen, as they are now.
    var setupPlayerSummary: String {
        let staged = setupConfig.shouldCommit && setupConfig.review?.targetID == studio.activeProfile?.id
        let value = staged ? setupName.trimmingCharacters(in: .whitespaces) : playerName
        let name = value.isEmpty || value == PlayerProfile.unnamed ? "No name yet" : QuakeColors.plain(value)
        let size = settings.resolution.replacingOccurrences(of: "x", with: " × ")
        return "\(name) · \(ScreenChoice.saved(settings.fullscreen).title) at \(size)"
    }

    // MARK: Shaders
    /// After an update, builds the shaders again if this version's generator is newer than the
    /// ones on disk. It takes a few seconds once; `play` waits for it.
    func refreshShaders() {
        guard !snapshot, !onboard, !dataPath.isEmpty, shaderRefresh == nil else { return }
        let data = dataPath
        shaderRefresh = Task {
            let verified = await Task.detached(priority: .userInitiated) { LauncherPrepareShaders(data, nil) }.value
            approximate = !verified
            shaderRefresh = nil
        }
    }
    func prepareShaders(selected: String? = nil) {
        guard !shaderBusy, !snapshot, shaderRefresh == nil else { return }
        if onboard { setupStep = .shaders }
        setupError = ""; shaderFailed = false; shaderSeconds = nil
        shaderBusy = true; shaderCount = 0; shaderMessage = "Reading your game files…"
        let data = dataPath, parent = home, started = Date()
        let progress = Task { [weak self] in
            while !Task.isCancelled {
                let count = await Task.detached(priority: .utility) { Self.stagedShaderCount(in: parent) }.value
                if let self, self.shaderBusy, let count, count > 0 {
                    self.shaderCount = min(Self.shaderTotal, max(self.shaderCount, count))
                    self.shaderMessage = "Building original shaders"
                }
                try? await Task.sleep(for: .milliseconds(120))
            }
        }
        setupTask = Task {
            let verified = await Task.detached(priority: .utility) { LauncherPrepareShaders(data, selected) }.value
            progress.cancel()
            shaderCount = verified ? Self.shaderTotal : 0
            shaderBusy = false; approximate = !verified; shaderFailed = !verified
            shaderSeconds = verified ? max(1, Int(Date().timeIntervalSince(started).rounded())) : nil
            dataChanged = false
            shaderMessage = verified ? "Original shaders ready" : "The original shaders couldn’t be built"
            if !verified { recordUsage(.errorShown(.shaderBuild)) }
            // Setup may have been left in the background; only then say so outside the window.
            if verified, onboard, !NSApp.isActive { notifyShadersReady() }
        }
    }
    /// Payloads written so far into the extractor's private staging folder in the app home.
    nonisolated static func stagedShaderCount(in parent: URL) -> Int? {
        guard let entries = try? FileManager.default.contentsOfDirectory(at: parent, includingPropertiesForKeys: nil) else { return nil }
        let staging = entries.filter { $0.lastPathComponent.hasPrefix(".shaders-") && !$0.lastPathComponent.hasSuffix("-old") }
        guard let folder = staging.first else { return nil }
        let names = (try? FileManager.default.contentsOfDirectory(atPath: folder.path)) ?? []
        return names.filter { !$0.hasPrefix(".") && $0 != "manifest.json" }.count
    }
    func pickShaders() {
        guard !shaderBusy, let window = launcherWindow ?? NSApp.keyWindow, window.attachedSheet == nil else { return }
        let panel = makeSetupPanel()
        panel.canChooseDirectories = true; panel.canChooseFiles = true; panel.treatsFilePackagesAsDirectories = true
        panel.prompt = "Use Mac Copy"
        panel.message = "Choose your Mac Call of Duty 2 folder or its multiplayer app to use its original lighting, sky and water."
        panel.beginSheetModal(for: window) { [weak self] response in
            guard response == .OK, let url = panel.url else { return }
            self?.prepareShaders(selected: url.path)
        }
    }

    // MARK: Finishing, Set Up Again and Cancel
    func saveSetupCompletion() throws {
        try writeLauncherSettings(settings)
        try PrivateFile.write(JSONEncoder().encode(setupProgress), to: setupCompletionFile)
        // An interruption here is harmless. A complete record always wins on startup.
        _ = unlink(setupPendingFile.path)
    }

    func finishSetup(findServer: Bool = false) {
        guard !shaderBusy, !dataPath.isEmpty else { return }
        guard checkThisMac() else { setupStep = .data; return }
        do {
            try commitSetupConfig()
            if !snapshot { try saveSetupCompletion() }
            useSetupDefaults(); setupSuggestedProfile = nil; setupChosenGameFolder = nil
            onboard = false; setupReturnPage = nil
            let destination: LauncherPage = findServer ? .servers : .home
            if page == destination { recordUsageNavigation() }
            navigate(to: destination)
            loadArtwork()
            if !findServer && hasPendingLaunch { play() }
            if let address = pendingJoinAddress { pendingJoinAddress = nil; connectToAddress(address, source: .link) }
            else if let id = pendingSetupLink, !findServer, !hasPendingLaunch { openSetupLink(id) }
        } catch { setupError = "Setup couldn’t be saved. Try again. " + error.localizedDescription; recordUsage(.errorShown(.saveSetup)) }
    }
    func restartSetup() { restartSetup(at: .data) }
    /// Older callers pass the step of the four-step setup: 0 game data, 1 CD key, 2 shaders.
    func restartSetup(at requestedStep: Int) {
        restartSetup(at: [SetupStep.data, .key, .shaders][min(2, max(0, requestedStep))])
    }
    /// Set Up Again: setup in the main window with Cancel at every step. Nothing changes until a step is confirmed.
    func restartSetup(at requested: SetupStep) {
        guard !gameRunning, !appIsLeaving else { return }
        if !onboard, !dataPath.isEmpty, snapshot || currentGameData() != nil {
            setupReturnPage = page; confirmedDataPath = dataPath
        }
        keyInput = ""; replacingKey = false; setupError = ""; dataError = ""; dataLook = nil; attemptedDataPath = ""
        useSetupDefaults(); setupSuggestedProfile = nil; setupChosenGameFolder = nil
        if steamActive { leaveSteam() }
        setupNameError = nil; shaderFailed = approximate && !shaderBusy
        jumpPresented = false; playerCardPresented = false
        usageStepInSetup = false
        let next: SetupStep
        if GameDataFolder.pathProblem(dataPath) != nil {
            showLongGameDataPath(dataPath)
            next = .data
        } else if requested != .welcome && requested != .data && !checkThisMac() {
            // Repair shortcuts can enter Setup after the ordinary folder check.
            next = .data
        } else {
            next = requested
            if next == .data { lookAtFoundData() }
        }
        if setupStep == next { recordUsageSetupStep(next) }
        setupStep = next; onboard = true
        if next == .shaders && approximate { prepareShaders() }
    }
    func cancelSetup() {
        guard discs?.busy != true, let destination = setupReturnPage else { return }
        discs = nil
        if steamActive { leaveSteam() }
        dataPath = confirmedDataPath; keyInput = ""; replacingKey = false
        useSetupDefaults(); setupSuggestedProfile = nil; setupChosenGameFolder = nil
        setupError = ""; dataError = ""; dataLook = nil; attemptedDataPath = ""; setupNameError = nil
        setupReturnPage = nil; onboard = false
        pendingLink = nil; fastPlay = false
        navigate(to: destination)
    }

    #if COD2_LAUNCHER_SNAPSHOTS
    // MARK: Review harness
    /// Review-harness states for this unit's screens; true when `screen` is one of them.
    func previewShell(_ screen: String) -> Bool {
        if previewSetup(screen) || previewProblemReport(screen) || previewReport(screen) { return true }
        switch screen {
        case "home-notice": page = .home; notice = "Couldn’t open the game. Your files are safe. Choose your Call of Duty 2 folder again in Settings, then try Launch. If the folder is on an external drive, connect the drive first. You can select and copy this message, or dismiss it when you’re ready."
        case "home-game-running": page = .home; gameRunning = true; notice = "Call of Duty 2 is running. Settings you change apply next time."
        case "home-loadout-player-card": page = .home; playerCardPresented = true; playerCardStatus = "Saved to your Main loadout."
        case "home-loadout-player-card-no-key": page = .home; keyVerified = false; playerCardPresented = true
        case "home-jump": page = .home; jumpPresented = true; jumpQuery = "north"
        case "home-no-favorites": page = .home; library.favorites = []
        case "home-quit-running": page = .home; gameRunning = true; confirmQuitWithGame()
        case "sheet-crash-reports-question": page = .home; sheet = .crashReportsQuestion
        case "sheet-usage-question": page = .home; previewUsage = (.notAsked, nil); usageQuestionPending = true; sheet = .usageQuestion
        case "sheet-usage-preview": page = .home; previewUsage = (.notAsked, nil); sheet = .usagePreview
        case "sheet-game-could-not-start": page = .home; launchProblem = .dataMissing("/Volumes/Games/CoD2"); sheet = .gameCouldNotStart(reason: launchProblem!.message)
        case "sheet-game-could-not-start-file": page = .home; launchProblem = .filesMissing("/Volumes/Games/CoD2", ["main/iw_04.iwd"]); sheet = .gameCouldNotStart(reason: launchProblem!.message)
        case "sheet-game-could-not-start-other": page = .home; launchProblem = .other("The game couldn’t be opened: the operation couldn’t be completed."); sheet = .gameCouldNotStart(reason: launchProblem!.message)
        default: return false
        }
        return true
    }
    private func previewSetup(_ screen: String) -> Bool {
        guard screen.hasPrefix("setup-") else { return false }
        onboard = true
        discs = nil
        if previewSteam(screen) { return true }
        switch screen {
        case "setup-welcome": setupStep = .welcome
        case "setup-data": setupStep = .data; dataPath = ""
        case "setup-discs": setupStep = .data; dataPath = ""; discs = DiscSelection()
        case "setup-data-found": setupStep = .data
        case "setup-data-bottle":
            setupStep = .data
            dataPath = NSHomeDirectory() + "/Library/Application Support/CrossOver/Bottles/Juniper/drive_c/Program Files/Activision/Call of Duty 2"
        case "setup-data-error":
            setupStep = .data; dataPath = ""; attemptedDataPath = "/Users/Player/Downloads/cod2-backup"; dataArchivesFound = 4
            dataError = "This folder is missing main/iw_04.iwd and 11 more game archives. Choose the Call of Duty 2 folder itself, the one that contains “main” with iw_00.iwd through iw_15.iwd."
        case "setup-data-missing": previewData(GameFilesLook(missing: ["main/iw_04.iwd", "main/iw_11.iwd", "main/iw_13.iwd"]))
        case "setup-data-damaged": previewData(GameFilesLook(damaged: ["main/iw_09.iwd"]))
        case "setup-data-older": previewData(GameFilesLook(missing: ["main/iw_15.iwd"]))
        case "setup-data-own-folder":
            setupStep = .data; dataPath = ""
            showRefusedGameFolder(NSHomeDirectory() + "/" + UninstallPlaces.supportFolder + "/Games/Call of Duty 2", OwnFolder.message)
        case "setup-data-path-too-long":
            setupStep = .data; dataPath = ""
            showLongGameDataPath(NSHomeDirectory() + "/Library/Application Support/CrossOver/Bottles/Juniper/drive_c/Program Files (x86)/Activision/Call of Duty 2")
        case "setup-data-unfinished":
            setupStep = .data; dataPath = ""; attemptedDataPath = NSHomeDirectory() + "/Games/CoD2"; dataArchivesFound = 0
            dataError = Self.steamUnfinishedMessage
            recordUsage(.errorShown(.badGameData))
        case "setup-key": setupStep = .key; keyVerified = false
        case "setup-key-ok": setupStep = .key; keyVerified = false; keyInput = KeyFormat.display(Self.previewKey)
        case "setup-key-bad": setupStep = .key; keyVerified = false; keyInput = KeyFormat.display("000000000000000086D0")
        case "setup-key-stored": setupStep = .key
        case "setup-shaders": setupStep = .shaders; shaderBusy = true; shaderCount = 518; shaderMessage = "Building original shaders"
        case "setup-shaders-starting": setupStep = .shaders; shaderBusy = true; shaderCount = 0; shaderMessage = "Reading your game files…"
        case "setup-shaders-done": setupStep = .shaders; shaderCount = Self.shaderTotal; approximate = false; shaderSeconds = 48
        case "setup-shaders-failed": setupStep = .shaders; approximate = true; shaderFailed = true; shaderCount = 0
        case "setup-yours", "setup-yours-found", "setup-yours-loaded", "setup-yours-refused":
            setupStep = .yours; setupName = playerName; setupDisplayMode = "spaces"; settings.resolution = "2560x1440"
            if screen == "setup-yours-found" {
                let players = URL(fileURLWithPath: dataPath).appendingPathComponent("main/players")
                setupSuggestedProfile = .init(profileName: "vargr", configURL: players.appendingPathComponent("vargr/config_mp.cfg"),
                                              playersURL: players, isActive: true, isBackup: false)
            }
            if screen == "setup-yours-loaded" {
                studio.loadCatalogNow()
                if let catalog = studio.catalog {
                    let file = ConfigImportFile(path: "config_mp.cfg", data: Data("seta name \"^3Sgt. ^7Morrow\"\nseta sensitivity \"2.35\"\n".utf8),
                                                dialect: studio.dialect)
                    let bundle = ConfigImportBundle(source: .init(kind: .file), entryPath: file.path, files: [file])
                    if var reviewSession = try? ConfigImportSession(bundle: bundle, dialect: studio.dialect,
                            catalog: ConfigImportCatalogAdapter(catalog: catalog), displayName: "Main") {
                        reviewSession.setMode(.everything)
                        let review = ConfigImportReviewModel(studio: studio, displayName: "Main",
                                                            provenance: .init(source: "File", detail: file.path, symbol: "doc.text"))
                        review.install(reviewSession)
                        setupConfig.custom = true; setupConfig.filename = file.path; setupConfig.review = review
                        acceptSetupConfig()
                    }
                }
            }
            if screen == "setup-yours-refused" {
                setupConfig.filename = "notes.cfg"; setupConfig.error = "notes.cfg has no settings or key bindings to bring in."
            }
        case "setup-crash": setupStep = .crash
        case "setup-usage": previewUsage = (.notAsked, nil); setupStep = .usage
        case "setup-ready-reports": setupStep = .ready; settings.resolution = "2560x1440"; settings.fullscreen = "spaces"; approximate = false; settings.sendCrashReports = true
        case "setup-ready": setupStep = .ready; settings.resolution = "2560x1440"; settings.fullscreen = "spaces"; approximate = false
        case "setup-ready-approximate": setupStep = .ready; approximate = true; keyVerified = false
        case "setup-ready-link": setupStep = .ready; pendingLink = try? LaunchLink.direct("192.0.2.10:28960")
        case "setup-again": onboard = false; navigate(to: .library); restartSetup(at: .key)
        case "setup-again-data": onboard = false; navigate(to: .library); restartSetup()
        default: onboard = false; return false
        }
        return true
    }
    private func previewData(_ look: GameFilesLook) {
        setupStep = .data; dataPath = ""; attemptedDataPath = NSHomeDirectory() + "/Games/CoD2"
        dataArchivesFound = 16 - look.missing.count
        dataLook = look; dataError = GameFilesWords.problem(look) ?? ""
    }
    /// A key that passes the game's checksum, for the harness's verified state (never stored).
    static let previewKey = "000000000000000086D3"
    #endif
}
