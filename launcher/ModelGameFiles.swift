import Combine
import Foundation

// Settings › Game Data › Game files, and what Home says about it: runs the full check (GameFilesCheck.swift)
// off the main thread and remembers its result. An object of its own, so a check that runs for minutes in the
// background redraws one row and not the whole launcher.

@MainActor final class GameFilesChecker: ObservableObject {
    /// The folder the row speaks about: the one the game uses.
    private(set) var folder = ""
    @Published private(set) var result: GameFilesResult?
    /// Set while a check runs.
    @Published private(set) var progress: GameFilesProgress?
    /// Why the last check gave no answer, until the next one, another folder or a restart: never saved.
    @Published private(set) var stopped: GameFilesStopped?
    /// The size of the archives that are there, for “about 4 GB”.
    @Published private(set) var bytes: Int64?
    @Published private(set) var gameRuns = false
    /// Called when the number of damaged files changes (Home's chip).
    var onDamaged: ((Int) -> Void)?

    private let record: URL
    private var control: GameFilesControl?
    /// Counts looks and checks, so an answer that comes back after a newer one started is dropped.
    private var turn = 0
    /// One check at a time, below everything a player waits for.
    private static let queue = DispatchQueue(label: "com.cod2unbound.game-files", qos: .utility)

    init(home: URL) { record = home.appendingPathComponent(GameFilesRecord.name) }

    var isChecking: Bool { control != nil }

    /// Reads what an earlier check said about `folder`, and forgets it when a file has changed since.
    /// A folder that can't be read (its drive isn't connected) leaves the row as it is.
    func refresh(_ folder: String) {
        if folder != self.folder { leave(folder) }
        guard !folder.isEmpty, !isChecking else { return }
        turn += 1
        let turn = turn, record = record
        Task.detached(priority: .utility) { [weak self] in
            guard let files = try? GameFilesCheck.files(folder), !files.isEmpty else { return }
            let result = GameFilesRecord.result(record, folder: folder, files: files)
            await self?.adopt(result, bytes: files.reduce(0) { $0 + $1.bytes }, turn: turn)
        }
    }
    /// A folder was accepted: checked now, unless a check of these same files is remembered.
    func accept(_ folder: String) {
        if folder != self.folder { leave(folder) }
        guard !folder.isEmpty, !isChecking else { return }
        start(folder, unlessRemembered: true)
    }
    /// Verify Game Files.
    func verify() {
        guard !folder.isEmpty, !isChecking else { return }
        start(folder, unlessRemembered: false)
    }
    /// The row goes back to what it said before.
    func cancel() {
        control?.cancel(); control = nil
        turn += 1
        progress = nil
    }
    func gameRuns(_ running: Bool) {
        if gameRuns != running { gameRuns = running }
        control?.wait(running)
    }
    /// These files were just compared with their checksums elsewhere (a whole download from Steam).
    func remember(_ result: GameFilesResult) {
        if result.folder != folder { leave(result.folder) }
        guard !isChecking else { return }
        turn += 1
        stopped = nil
        bytes = result.files.reduce(0) { $0 + $1.bytes }
        keep(result)
    }

    private func leave(_ folder: String) {
        cancel()
        self.folder = folder
        bytes = nil; stopped = nil
        show(nil)
    }
    private func adopt(_ found: GameFilesResult?, bytes: Int64, turn: Int) {
        guard turn == self.turn else { return }
        if self.bytes != bytes { self.bytes = bytes }
        if result != found { show(found) }
    }
    private func show(_ result: GameFilesResult?) {
        let before = self.result?.damaged.count ?? 0, now = result?.damaged.count ?? 0
        if self.result != result { self.result = result }
        if before != now { onDamaged?(now) }
    }
    private func keep(_ result: GameFilesResult) {
        show(result)
        // A result that can't be saved still stands until the launcher quits.
        try? GameFilesRecord.remember(result, in: record)
    }
    private func start(_ folder: String, unlessRemembered: Bool) {
        turn += 1
        let turn = turn, record = record, control = GameFilesControl()
        control.wait(gameRuns)
        self.control = control; stopped = nil
        Self.queue.async { [weak self] in
            var shown = DispatchTime(uptimeNanoseconds: 0), name = ""
            do {
                if unlessRemembered, let files = try? GameFilesCheck.files(folder),
                   let known = GameFilesRecord.result(record, folder: folder, files: files) {
                    Task { @MainActor [weak self] in self?.finished(known, turn: turn, new: false) }
                    return
                }
                let result = try GameFilesCheck.full(folder, control: control) { progress in
                    let now = DispatchTime.now()
                    guard progress.file != name || now.uptimeNanoseconds - shown.uptimeNanoseconds > 250_000_000 else { return }
                    shown = now; name = progress.file
                    Task { @MainActor [weak self] in self?.advance(progress, turn: turn) }
                }
                Task { @MainActor [weak self] in self?.finished(result, turn: turn, new: true) }
            } catch {
                // Neither says anything about the files. Cancel needs no answer, a check that stopped by itself does.
                let stopped = error is CancellationError ? nil : error as? GameFilesStopped ?? .folder
                Task { @MainActor [weak self] in self?.finished(nil, stopped: stopped, turn: turn, new: false) }
            }
        }
    }
    private func advance(_ progress: GameFilesProgress, turn: Int) {
        guard turn == self.turn, isChecking else { return }
        bytes = progress.total
        self.progress = progress
    }
    private func finished(_ result: GameFilesResult?, stopped: GameFilesStopped? = nil, turn: Int, new: Bool) {
        guard turn == self.turn else { return }
        control = nil; progress = nil; self.stopped = stopped
        guard let result else { return }
        bytes = result.files.reduce(0) { $0 + $1.bytes }
        if new { keep(result) } else { show(result) }
    }

    // MARK: What the row says
    var detail: String {
        if let progress { return gameRuns ? GameFilesWords.waiting(progress) : GameFilesWords.checking(progress) }
        if let stopped { return GameFilesWords.stopped(stopped) }
        guard let result else { return GameFilesWords.neverChecked(bytes) }
        return GameFilesWords.checked(damaged: result.damaged.count, when: Self.when(result.checkedAt))
    }
    /// “22 Dec at 14:02”, as the Shaders row writes its day.
    static func when(_ date: Date) -> String {
        LauncherModel.shortDay(date) + " at " + date.formatted(date: .omitted, time: .shortened)
    }

    #if COD2_LAUNCHER_SNAPSHOTS
    func preview(_ result: GameFilesResult?, progress: GameFilesProgress? = nil, stopped: GameFilesStopped? = nil, bytes: Int64 = 4_100_000_000, gameRuns: Bool = false) {
        self.bytes = bytes; self.progress = progress; self.stopped = stopped; self.gameRuns = gameRuns
        control = progress == nil ? nil : GameFilesControl()
        show(result)
    }
    #endif
}

@MainActor extension LauncherModel {
    /// Boot calls this once: the remembered result, Home's chip, and the wait while a game runs. A player who
    /// was set up before the check existed isn't checked without asking; the row says “Not checked yet”.
    func startGameFiles() {
        gameFiles.onDamaged = { [weak self] in self?.damagedGameFiles = $0 }
        guard !snapshot else { return }
        gameFilesFollow = $gameRunning.removeDuplicates().sink { [weak self] running in self?.gameFiles.gameRuns(running) }
        gameFiles.refresh(confirmedDataPath)
    }
    /// The folder the game uses was chosen or confirmed: its files are checked in the background.
    func gameFolderAccepted() {
        guard !snapshot else { return }
        gameFiles.accept(confirmedDataPath)
    }
    /// A download from Steam that ran whole in one go into a folder without archives: the tool compared every
    /// piece with Steam's checksums as it wrote it. Anything else (a resumed download, which takes finished
    /// files as they are, or archives of another language beside these) is left to the full check.
    func rememberSteamCheck(folder: String, language: SteamLanguage) {
        guard steamWork.startedEmpty, let files = try? GameFilesCheck.files(folder),
              files.allSatisfy({ let name = $0.name.lowercased(); return name.hasPrefix("main/iw_") || name.hasPrefix("main/localized_\(language.rawValue)_") }) else { return }
        gameFiles.remember(GameFilesResult(folder: folder, files: files, damaged: [], checkedAt: Date()))
    }
}
