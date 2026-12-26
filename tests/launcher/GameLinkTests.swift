import Foundation

/// The launcher's side of a link to a running game, against the game's own handler (game_link/receiver.m).
@main struct GameLinkTests {
    static func require(_ condition: Bool, _ message: String) { if !condition { print("FAIL: \(message)"); exit(1) } }

    final class Game: @unchecked Sendable {
        private let process = Process(), input = Pipe(), output = Pipe(), lock = NSLock()
        private var text = ""
        var pid: pid_t { process.processIdentifier }
        var said: String { lock.lock(); defer { lock.unlock() }; return text }
        init(_ path: String) async throws {
            process.executableURL = URL(fileURLWithPath: path)
            process.standardInput = input; process.standardOutput = output
            output.fileHandleForReading.readabilityHandler = { [weak self] handle in
                guard let self else { return }
                let more = String(decoding: handle.availableData, as: UTF8.self)
                lock.lock(); text += more; lock.unlock()
            }
            try process.run()
            for _ in 0..<200 where !said.contains("ready") { try await Task.sleep(for: .milliseconds(25)) }
            GameLinkTests.require(said.contains("ready"), "the stand-in game started")
        }
        func tell(_ line: String) { input.fileHandleForWriting.write(Data((line + "\n").utf8)) }
        func end() { if process.isRunning { process.terminate() } }
    }

    /// What a delivery came to, without waiting for it.
    actor Outcome {
        private(set) var value: Result<Void, Error>?
        func set(_ result: Result<Void, Error>) { value = result }
        func settled() async -> Result<Void, Error>? {
            for _ in 0..<200 { if let value { return value }; try? await Task.sleep(for: .milliseconds(25)) }
            return nil
        }
    }
    static func send(_ url: String, to game: Game) -> Outcome {
        let outcome = Outcome()
        Task { do { try await GameLink.deliver(url, to: game.pid); await outcome.set(.success(())) } catch { await outcome.set(.failure(error)) } }
        return outcome
    }
    static func failed(_ result: Result<Void, Error>?) -> Bool { if case .failure? = result { true } else { false } }
    /// What came back, for a step that expected nothing yet.
    static func words(_ result: Result<Void, Error>?) -> String {
        switch result {
        case nil: "no answer"
        case .success?: "the game took the link"
        case .failure(let error)?: "\(error) (\((error as NSError).domain) \((error as NSError).code))"
        }
    }
    static func delivered(_ result: Result<Void, Error>?) -> Bool { if case .success? = result { true } else { false } }

    static func main() async throws {
        let receiver = CommandLine.arguments[1], link = "cod2x://connect%20127.0.0.1%3A29851"

        let game = try await Game(receiver); defer { game.end() }
        let waiting = send(link, to: game)
        try await Task.sleep(for: .milliseconds(700))
        let early = await waiting.value
        require(early == nil && !game.said.contains("command"), "a link sent while an early box is open has no answer yet: \(words(early)), and the game said \(game.said.debugDescription)")
        game.tell("run")
        require(delivered(await waiting.settled()), "the game answers once it has used the link")
        require(game.said.components(separatedBy: "command ").count == 2 && game.said.contains("connect 127.0.0.1:29851"), "the link is used once")
        require(delivered(await send("cod2x://connect%20127.0.0.1%3A29852", to: game).settled()), "a running game answers straight away")
        require(failed(await send("cod2x://quit", to: game).settled()), "a link the game refuses is not delivered")
        require(!game.said.contains("quit"), "a refused link never reaches the command buffer")
        print("PASS: a link is delivered when the game has used it, not when it was sent")

        for (word, what) in [("quit", "a game that closes"), ("die", "a game that stops unexpectedly")] {
            let closing = try await Game(receiver); defer { closing.end() }
            let lost = send(link, to: closing)
            try await Task.sleep(for: .milliseconds(400))
            let early = await lost.value
            require(early == nil, "\(what) hasn't answered yet: \(words(early))")
            closing.tell(word)
            require(failed(await lost.settled()), "\(what) before using the link did not take it")
        }
        print("PASS: a link the game never used counts as not delivered")
    }
}
