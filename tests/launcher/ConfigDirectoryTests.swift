import Foundation
import CryptoKit

private struct FixtureFetcher: ConfigImportTextFetcher {
    let responses: [URL: ConfigImportTextResponse]
    func fetch(_ request: ConfigImportFetchRequest) async throws -> ConfigImportTextResponse {
        guard let result = responses[request.url] else { throw URLError(.notConnectedToInternet) }
        return result
    }
}
private struct StatusFetcher: ConfigImportTextFetcher {
    let status: Int
    func fetch(_ request: ConfigImportFetchRequest) async throws -> ConfigImportTextResponse { throw ConfigImportError.httpStatus(status) }
}
private struct LoopbackCatalogue: ConfigImportTextFetcher {
    let mirror: URL
    func fetch(_ request: ConfigImportFetchRequest) async throws -> ConfigImportTextResponse {
        let server = request.url.host == "mirror.invalid" ? mirror : URL(string: "http://127.0.0.1:9/")!
        let endpoint = server.appendingPathComponent(request.url.lastPathComponent)
        let result = try await ConfigImportURLSessionFetcher().fetch(.init(url: endpoint, maximumBytes: request.maximumBytes, root: server))
        return .init(data: result.data, finalURL: result.finalURL == endpoint ? request.url : result.finalURL, contentType: result.contentType)
    }
}
private actor IndexGate: ConfigImportTextFetcher {
    let index: ConfigImportTextResponse
    let signature: ConfigImportTextResponse
    private var pending: CheckedContinuation<Void, Never>?
    private var started: CheckedContinuation<Void, Never>?
    init(index: ConfigImportTextResponse, signature: ConfigImportTextResponse) { self.index = index; self.signature = signature }
    func fetch(_ request: ConfigImportFetchRequest) async throws -> ConfigImportTextResponse {
        if request.url == index.finalURL {
            await withCheckedContinuation { continuation in
                pending = continuation; started?.resume(); started = nil
            }
            return index
        }
        return signature
    }
    func waitStarted() async {
        if pending != nil { return }
        await withCheckedContinuation { started = $0 }
    }
    func release() { pending?.resume(); pending = nil }
}
@main struct ConfigDirectoryTests {
    static func require(_ value: Bool, _ message: String) { if !value { fatalError("FAIL: " + message) } }
    @MainActor static func rejects(_ error: ConfigDirectoryError, _ body: () async throws -> Void) async {
        do { try await body(); fatalError("FAIL: expected \(error)") }
        catch let actual as ConfigDirectoryError { require(actual == error, "unexpected error \(actual)") }
        catch { fatalError("FAIL: unexpected \(error)") }
    }
    static func main() async throws {
        let scratch = URL(fileURLWithPath: ProcessInfo.processInfo.environment["COD2_DIRECTORY_TEST_SCRATCH"]!)
        let indexURL = URL(string: "https://fixtures.invalid/index.json")!
        let signatureURL = URL(string: "https://fixtures.invalid/index.sig")!
        let profileURL = URL(string: "https://fixtures.invalid/entries/synthetic/config.cfg")!
        let profile = Data("seta sensitivity 4\nseta password synthetic-secret\nexec untrusted.cfg\n".utf8)
        let key = Curve25519.Signing.PrivateKey() // Ephemeral fixture only; never a production key.
        let entry = ConfigDirectoryEntry(id: "synthetic", player: "Authored test fixture", team: nil, era: "test", role: "test",
            feel: "Synthetic test bytes", story: "Not a real player or a real page.", styleTags: ["fixture"], favoriteMap: nil,
            credit: "Test author", sourceURL: profileURL, provenance: .init(publishedBy: "fixtures.invalid", retrievedAt: "2026-10-09",
            attribution: .selfPublished, changes: "Nothing was left out."), facts: nil, featured: nil,
            configURL: profileURL, sha256: ConfigDirectory.digest(profile), byteCount: profile.count, platform: .windows)
        let encoder = JSONEncoder(); encoder.outputFormatting = [.sortedKeys, .withoutEscapingSlashes]
        let bytes = try encoder.encode(ConfigDirectoryIndex(schemaVersion: 1, revision: 1, entries: [entry]))
        let signature = try key.signature(for: bytes)
        let trust = try ConfigDirectoryConfiguration(indexURL: indexURL, signatureURL: signatureURL, publicKey: key.publicKey.rawRepresentation)
        let cache = scratch.appendingPathComponent("cache/index-cache.json")
        let fetcher = FixtureFetcher(responses: [
            indexURL: .init(data: bytes, finalURL: indexURL, contentType: "application/json"),
            signatureURL: .init(data: signature, finalURL: signatureURL, contentType: "application/octet-stream"),
            profileURL: .init(data: profile, finalURL: profileURL, contentType: "text/plain")
        ])
        let directory = ConfigDirectory(configuration: trust, cacheURL: cache, fetcher: fetcher)
        let unavailable = try await ConfigDirectory(cacheURL: cache).load()
        require(unavailable.snapshot == nil && unavailable.unavailableReason != nil, "production default honestly unavailable")
        let online = try await directory.load()
        require(online.snapshot?.index.entries.count == 1 && online.snapshot?.origin == .network, "verified network index")
        try directory.setSaved(entryID: entry.id, saved: true, snapshot: online.snapshot!)
        require(try directory.savedEntries(snapshot: online.snapshot!).first?.entry == entry, "Saved exposes verified metadata")
        let offline = try await ConfigDirectory(configuration: trust, cacheURL: cache, fetcher: FixtureFetcher(responses: [:])).load()
        require(offline.snapshot?.origin == .cache && offline.refreshError != nil, "reverified offline cache")
        require(try directory.savedEntries(snapshot: offline.snapshot!).count == 1, "Saved survives offline load")
        let bundle = try await directory.profile(entryID: entry.id, snapshot: online.snapshot!, dialect: .cod2x,
            catalog: ConfigImportCatalogSnapshot(settings: ["sensitivity": .init(archived: true)], commands: [:]))
        let review = ConfigImportSafety(catalog: ConfigImportCatalogSnapshot(settings: ["sensitivity": .init(archived: true)], commands: [:])).review(bundle)
        require(review.candidates.contains { $0.reasons.contains(.credential) && !$0.importable }, "signed profile still safety reviewed")
        require(review.candidates.contains { $0.command.kind == .exec && !$0.importable }, "signed raw exec remains forbidden")
        var tampered = bytes; tampered.append(32)
        try await mirror(scratch: scratch, trust: trust, key: key, bytes: bytes, signature: signature, tampered: tampered)
        let tamperFetcher = FixtureFetcher(responses: [indexURL: .init(data: tampered, finalURL: indexURL, contentType: nil),
            signatureURL: .init(data: signature, finalURL: signatureURL, contentType: nil)])
        await rejects(.invalidSignature) { _ = try await ConfigDirectory(configuration: trust, cacheURL: cache, fetcher: tamperFetcher).load() }
        let wrongKey = Curve25519.Signing.PrivateKey()
        let wrongTrust = try ConfigDirectoryConfiguration(indexURL: indexURL, signatureURL: signatureURL, publicKey: wrongKey.publicKey.rawRepresentation)
        await rejects(.invalidSignature) { _ = try await ConfigDirectory(configuration: wrongTrust, cacheURL: cache, fetcher: fetcher).load() }
        let wrongCache = try await ConfigDirectory(configuration: wrongTrust, cacheURL: cache, fetcher: FixtureFetcher(responses: [:])).load()
        require(wrongCache.snapshot == nil, "cache embedded key cannot bootstrap trust")
        let alteredProfile = FixtureFetcher(responses: [profileURL: .init(data: Data("seta sensitivity 9\n".utf8), finalURL: profileURL, contentType: nil)])
        await rejects(.profileMismatch) { _ = try await ConfigDirectory(configuration: trust, cacheURL: cache, fetcher: alteredProfile)
            .profile(entryID: entry.id, snapshot: online.snapshot!, dialect: .cod2x, catalog: ConfigImportCatalogSnapshot(settings: [:], commands: [:])) }
        let swapped = FixtureFetcher(responses: [profileURL: .init(data: profile, finalURL: URL(string: "https://fixtures.invalid/entries/other/config.cfg")!, contentType: nil)])
        await rejects(.identityMismatch) { _ = try await ConfigDirectory(configuration: trust, cacheURL: cache, fetcher: swapped)
            .profile(entryID: entry.id, snapshot: online.snapshot!, dialect: .cod2x, catalog: ConfigImportCatalogSnapshot(settings: [:], commands: [:])) }
        let malformed = try encoder.encode(ConfigDirectoryIndex(schemaVersion: 2, revision: 1, entries: []))
        let malformedFetcher = FixtureFetcher(responses: [indexURL: .init(data: malformed, finalURL: indexURL, contentType: nil),
            signatureURL: .init(data: try key.signature(for: malformed), finalURL: signatureURL, contentType: nil)])
        await rejects(.invalidIndex) { _ = try await ConfigDirectory(configuration: trust, cacheURL: cache, fetcher: malformedFetcher).load() }
        let emptyBytes = try encoder.encode(ConfigDirectoryIndex(schemaVersion: 1, revision: 2, entries: []))
        let emptyFetcher = FixtureFetcher(responses: [indexURL: .init(data: emptyBytes, finalURL: indexURL, contentType: nil),
            signatureURL: .init(data: try key.signature(for: emptyBytes), finalURL: signatureURL, contentType: nil)])
        let empty = try await ConfigDirectory(configuration: trust, cacheURL: cache, fetcher: emptyFetcher).load()
        require(empty.snapshot?.index.entries.isEmpty == true, "honest signed empty fixture index")
        require(try directory.savedEntries(snapshot: empty.snapshot!).first?.entry == nil, "removed Saved entry stays explicitly unavailable")
        try directory.setSaved(entryID: entry.id, saved: false, snapshot: empty.snapshot!)
        require(try directory.savedEntries(snapshot: empty.snapshot!).isEmpty, "removed entry can be unsaved")
        let raceCache = scratch.appendingPathComponent("race/index-cache.json")
        let gate = IndexGate(index: .init(data: bytes, finalURL: indexURL, contentType: nil),
                             signature: .init(data: signature, finalURL: signatureURL, contentType: nil))
        let oldTask = Task { try await ConfigDirectory(configuration: trust, cacheURL: raceCache, fetcher: gate).load() }
        await gate.waitStarted()
        _ = try await ConfigDirectory(configuration: trust, cacheURL: raceCache, fetcher: emptyFetcher).load()
        await gate.release()
        await rejects(.rollback) { _ = try await oldTask.value }
        await rejects(.rollback) { _ = try await directory.load() }
        // A refused fetch (a rate limit, a moved file) keeps the verified copy on screen; without one it is still an error.
        let limited = try await ConfigDirectory(configuration: trust, cacheURL: cache, fetcher: StatusFetcher(status: 429)).load()
        require(limited.snapshot?.origin == .cache && limited.refreshError != nil, "a rate-limited fetch hid the verified cached copy")
        let missing = try await ConfigDirectory(configuration: trust, cacheURL: cache, fetcher: StatusFetcher(status: 404)).load()
        require(missing.snapshot?.origin == .cache, "a 404 hid the verified cached copy")
        do { _ = try await ConfigDirectory(configuration: trust, cacheURL: scratch.appendingPathComponent("none/index-cache.json"), fetcher: StatusFetcher(status: 429)).load()
             fatalError("FAIL: a refused fetch without a cached copy reported success") }
        catch ConfigImportError.httpStatus(429) {}
        // A cached copy that can't be read or verified any more is removed, not a permanent failure, and the next answer replaces it.
        try Data("tampered cache".utf8).write(to: cache)
        let healed = try await ConfigDirectory(configuration: trust, cacheURL: cache, fetcher: FixtureFetcher(responses: [:])).load()
        require(healed.snapshot == nil && healed.unavailableReason != nil && !FileManager.default.fileExists(atPath: cache.path),
                "an unreadable cache blocked Discover instead of being removed")
        try Data("tampered cache".utf8).write(to: cache)
        let refetched = try await ConfigDirectory(configuration: trust, cacheURL: cache, fetcher: emptyFetcher).load()
        require(refetched.snapshot?.origin == .network && FileManager.default.fileExists(atPath: cache.path), "an unreadable cache blocked the network copy")
        try await popularity(scratch: scratch, trust: trust, key: key)
        print("PASS: Ed25519 exact-byte trust, tamper/wrong-key rejection, offline cache, identity/digest, safety and unavailable default")
    }

    @MainActor static func mirror(scratch: URL, trust: ConfigDirectoryConfiguration, key: Curve25519.Signing.PrivateKey,
                       bytes: Data, signature: Data, tampered: Data) async throws {
        let root = URL(string: "https://mirror.invalid/setups/catalogue/")!
        let mirrorIndex = root.appendingPathComponent("index.json")
        let mirrorSignature = root.appendingPathComponent("index.sig")
        let mirrorTrust = try ConfigDirectoryConfiguration(indexURL: trust.indexURL, signatureURL: trust.signatureURL,
                                                            publicKey: trust.publicKey, mirrorRoot: root)
        let cache = scratch.appendingPathComponent("mirror/index.json")
        var responses: [URL: ConfigImportTextResponse] = [
            mirrorIndex: .init(data: bytes, finalURL: mirrorIndex, contentType: nil),
            mirrorSignature: .init(data: signature, finalURL: mirrorSignature, contentType: nil),
            trust.indexURL: .init(data: tampered, finalURL: trust.indexURL, contentType: nil),
        ]
        func directory() -> ConfigDirectory { .init(configuration: mirrorTrust, cacheURL: cache, fetcher: FixtureFetcher(responses: responses)) }
        let loaded = try await directory().load()
        require(loaded.snapshot?.origin == .network, "an incomplete primary pair must retry both files at the mirror")
        responses[trust.signatureURL] = .init(data: signature, finalURL: trust.signatureURL, contentType: nil)
        await rejects(.invalidSignature) { _ = try await directory().load() }
        responses[trust.indexURL] = nil
        responses[mirrorIndex] = .init(data: tampered, finalURL: mirrorIndex, contentType: nil)
        await rejects(.invalidSignature) { _ = try await directory().load() }
        responses.removeAll()
        require(try await directory().load().snapshot?.origin == .cache, "either host's verified cache is available offline")
        let popularity = Data(#"{"schemaVersion":1,"periodDays":30,"generatedDate":"2026-11-21","setups":{"synthetic":{"views":51}}}"#.utf8)
        let figures = root.appendingPathComponent("popularity.json"), figuresSig = root.appendingPathComponent("popularity.sig")
        responses[figures] = .init(data: popularity, finalURL: figures, contentType: nil)
        responses[figuresSig] = .init(data: try key.signature(for: popularity), finalURL: figuresSig, contentType: nil)
        require(await directory().loadPopularity()?.setups["synthetic"]?.views == 51, "signed figures use the same mirror")
        print("PASS: verified mirror pair, refused tampering at either host, preserved offline cache, and verified mirrored figures")
        let environment = ProcessInfo.processInfo.environment
        if let standIn = environment["COD2_TEST_CATALOGUE_MIRROR"], let folder = environment["COD2_TEST_CATALOGUE_FILES"],
           let endpoint = URL(string: standIn), endpoint.scheme == "http", endpoint.host == "127.0.0.1" {
            let files = URL(fileURLWithPath: folder)
            try bytes.write(to: files.appendingPathComponent("index.json"), options: .atomic)
            try signature.write(to: files.appendingPathComponent("index.sig"), options: .atomic)
            let result = try await ConfigDirectory(configuration: mirrorTrust, cacheURL: cache,
                                                    fetcher: LoopbackCatalogue(mirror: endpoint)).load()
            require(result.snapshot?.origin == .network && result.snapshot?.index.entries.first?.id == "synthetic", "loopback mirror must supply the catalogue after connection refused")
            print("PASS: 127.0.0.1:9 primary unreachable; loopback mirror supplied and verified signed setup “synthetic”")
        }
    }

    static func popularity(scratch: URL, trust: ConfigDirectoryConfiguration, key: Curve25519.Signing.PrivateKey) async throws {
        let root = trust.indexURL.deletingLastPathComponent()
        let figuresURL = root.appendingPathComponent("popularity.json"), signatureURL = root.appendingPathComponent("popularity.sig")
        let cache = scratch.appendingPathComponent("popularity/index.json")
        let valid = Data("""
            {"schemaVersion":1,"periodDays":30,"generatedDate":"2026-11-21","setups":{
              "synthetic":{"imports":12,"views":51},"views-only":{"imports":4,"views":10},"small":{"imports":2}
            }}
            """.utf8)
        let signature = try key.signature(for: valid)
        func directory(_ bytes: Data, signature: Data, at url: URL? = nil, cachePath: URL? = nil) -> ConfigDirectory {
            ConfigDirectory(configuration: trust, cacheURL: cachePath ?? cache, fetcher: FixtureFetcher(responses: [
                figuresURL: .init(data: bytes, finalURL: url ?? figuresURL, contentType: "application/json"),
                signatureURL: .init(data: signature, finalURL: signatureURL, contentType: nil)
            ]))
        }
        let online = await directory(valid, signature: signature).loadPopularity()
        require(online?.periodDays == 30 && online?.generatedDate == "2026-11-21", "signed figures and period")
        require(online?.setups["synthetic"] == .init(imports: 12, views: 51), "public counts round-trip")
        require(online?.setups["views-only"] == .init(imports: 4, views: 10) && online?.setups["small"] == .init(imports: 2, views: nil), "small positive counts are shown")
        let fallback = await ConfigDirectory(configuration: trust, cacheURL: cache, fetcher: StatusFetcher(status: 404)).loadPopularity()
        require(fallback == online, "missing figures keep the signed offline copy")
        let absent = await ConfigDirectory(configuration: trust, cacheURL: scratch.appendingPathComponent("no-figures/index.json"), fetcher: StatusFetcher(status: 404)).loadPopularity()
        require(absent == nil, "missing figures are normal on a clean install")
        let stale = Data(String(decoding: valid, as: UTF8.self).replacingOccurrences(of: "2026-11-21", with: "2026-11-20").utf8)
        let refused = await directory(stale, signature: try key.signature(for: stale)).loadPopularity()
        require(refused == online, "older publication does not roll back cached figures")
        let unsafe = scratch.appendingPathComponent("unverified-figures/index.json")
        let wrong = await directory(valid, signature: Data(repeating: 1, count: 64), cachePath: unsafe).loadPopularity()
        require(wrong == nil, "unverified figures are ignored")
        let redirected = await directory(valid, signature: signature, at: trust.indexURL, cachePath: unsafe).loadPopularity()
        require(redirected == nil, "figures require their own exact URL")
        print("PASS: signed popularity, small positive counts, missing file, offline cache, rollback and response identity")
    }

}
