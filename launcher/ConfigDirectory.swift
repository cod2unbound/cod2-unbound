import Foundation
import CryptoKit
import Darwin

enum ConfigDirectoryError: Error, Equatable, LocalizedError, Sendable {
    case invalidConfiguration, invalidSignature, invalidIndex, invalidCache, unsafeCache, identityMismatch, profileMismatch, missingEntry, rollback
    var errorDescription: String? {
        switch self {
        case .invalidConfiguration: return "The directory has no valid publication or trust configuration."
        case .invalidSignature: return "The directory signature could not be verified."
        case .invalidIndex: return "The directory index has invalid metadata or an unsupported version."
        case .invalidCache: return "The cached directory could not be verified."
        case .unsafeCache: return "The directory cache path is not a regular private cache file."
        case .identityMismatch: return "The downloaded file is not the selected directory resource."
        case .profileMismatch: return "The config bytes differ from the signed directory entry."
        case .missingEntry: return "This entry is not in the verified directory."
        case .rollback: return "The directory response is older than the verified cache, or changes an existing revision."
        }
    }
}
/// Where a setup was found. The catalogue collects configs that were published on the open web and
/// credits the page; it does not claim the player approved the listing, and removes one on request.
struct ConfigDirectoryProvenance: Codable, Equatable, Sendable {
    enum Attribution: String, Codable, Sendable {
        /// The player posted it themselves; a page lists it under that name; someone uploaded it under that name.
        case selfPublished = "self-published", listed, uploaded
    }
    /// The page that published it, as people name it ("configs.eu").
    let publishedBy: String
    /// The day the catalogue took its copy, `YYYY-MM-DD`.
    let retrievedAt: String
    let attribution: Attribution
    /// What the catalogue left out of the published text, in a sentence.
    let changes: String
}
/// The three numbers a card shows, as the config writes them. Sensitivity means little across players
/// without the mouse's DPI, which no published config states.
struct ConfigDirectoryFacts: Codable, Equatable, Sendable {
    let sensitivity: String?
    let frameCap: String?
    let resolution: String?
}
enum ConfigDirectoryPlatform: String, Codable, Sendable { case windows, native }
struct ConfigDirectoryEntry: Codable, Equatable, Sendable, Identifiable {
    let id: String
    let player: String
    let team: String?
    let era: String
    let role: String?
    let feel: String
    let story: String
    let styleTags: [String]
    let favoriteMap: String?
    let credit: String
    let sourceURL: URL
    let provenance: ConfigDirectoryProvenance
    let facts: ConfigDirectoryFacts?
    /// Chosen by the catalogue for the first shelf, independently of popularity.
    let featured: Bool?
    let configURL: URL
    let sha256: String
    let byteCount: Int
    let platform: ConfigDirectoryPlatform
}
struct ConfigDirectoryIndex: Codable, Equatable, Sendable {
    let schemaVersion: Int
    /// Monotonic publication revision. A cache never silently accepts rollback.
    let revision: Int
    let entries: [ConfigDirectoryEntry]
}
struct ConfigDirectoryConfiguration: Sendable {
    let indexURL: URL
    let signatureURL: URL
    let publicKey: Data
    let mirrorRoot: URL?
    init(indexURL: URL, signatureURL: URL, publicKey: Data, mirrorRoot: URL? = nil) throws {
        guard ConfigDirectory.publicURL(indexURL), ConfigDirectory.publicURL(signatureURL),
              indexURL != signatureURL, indexURL.deletingLastPathComponent() == signatureURL.deletingLastPathComponent(),
              mirrorRoot.map(ConfigDirectory.publicURL) ?? true,
              publicKey.count == 32, (try? Curve25519.Signing.PublicKey(rawRepresentation: publicKey)) != nil else {
            throw ConfigDirectoryError.invalidConfiguration
        }
        self.indexURL = indexURL; self.signatureURL = signatureURL; self.publicKey = publicKey
        self.mirrorRoot = mirrorRoot
    }
}
/// A public slug obtained from the signed index, never from a player or a loadout.
struct ConfigDirectoryUsageID: Codable, Sendable {
    let rawValue: String

    fileprivate init(_ rawValue: String) { self.rawValue = rawValue }

    init(from decoder: Decoder) throws {
        let value = try decoder.singleValueContainer().decode(String.self)
        guard ConfigDirectory.validID(value) else { throw ConfigDirectoryError.invalidCache }
        rawValue = value
    }

    func encode(to encoder: Encoder) throws {
        var value = encoder.singleValueContainer()
        try value.encode(rawValue)
    }
}

struct ConfigDirectorySnapshot: Sendable {
    enum Origin: Sendable { case network, cache }
    let index: ConfigDirectoryIndex
    let origin: Origin
    func usageID(_ candidate: String) -> ConfigDirectoryUsageID? {
        index.entries.first { $0.id == candidate }.map { ConfigDirectoryUsageID($0.id) }
    }

    fileprivate let bytes: Data
    fileprivate let signature: Data
    fileprivate let configuration: ConfigDirectoryConfiguration
    fileprivate init(index: ConfigDirectoryIndex, origin: Origin, bytes: Data, signature: Data, configuration: ConfigDirectoryConfiguration) {
        self.index = index; self.origin = origin; self.bytes = bytes; self.signature = signature; self.configuration = configuration
    }
}
enum ConfigSetupOrder: CaseIterable, Identifiable {
    case featuredFirst, mostImported, mostViewed
    var id: Self { self }
    /// The Order pop-up's words (DiscoverSorted board).
    var title: String {
        switch self {
        case .featuredFirst: "Featured First"
        case .mostImported: "Most Imported"
        case .mostViewed: "Most Viewed"
        }
    }
}

struct ConfigDirectoryPopularity: Equatable, Sendable {
    struct Counts: Codable, Equatable, Sendable {
        let imports: Int?
        let views: Int?

        func figure(for order: ConfigSetupOrder) -> Int? {
            switch order {
            case .featuredFirst: nil
            case .mostImported: imports
            case .mostViewed: views
            }
        }
    }

    let periodDays: Int
    /// Publication day in UTC (YYYY-MM-DD).
    let generatedDate: String
    let setups: [String: Counts]

    static func ordered(_ entries: [ConfigDirectoryEntry], by order: ConfigSetupOrder,
                        popularity: Self?) -> [ConfigDirectoryEntry] {
        if order == .featuredFirst {
            return entries.sorted {
                if ($0.featured == true) != ($1.featured == true) { return $0.featured == true }
                return $0.player.localizedCaseInsensitiveCompare($1.player) == .orderedAscending
            }
        }
        let counted = entries.enumerated().map { (offset: $0.offset, entry: $0.element, count: popularity?.setups[$0.element.id]?.figure(for: order) ?? 0) }
        return counted.sorted { $0.count != $1.count ? $0.count > $1.count : $0.offset < $1.offset }.map(\.entry)
    }
}

struct ConfigDirectoryLoad: Sendable {
    let snapshot: ConfigDirectorySnapshot?
    let unavailableReason: String?
    let refreshError: String?
}
struct ConfigDirectorySavedEntry: Sendable, Identifiable {
    let id: String
    /// Nil means the current signed index no longer offers this bookmark.
    let entry: ConfigDirectoryEntry?
}

/// Tests supply their own configuration with ephemeral fixture keys; the app uses `production`.
struct ConfigDirectory: Sendable {
    /// Where a player, or anyone, asks for a setup to be removed or corrected.
    static let removalURL = URL(string: "https://github.com/cod2unbound/cod2-configs/issues/new")!
    static let repositoryURL = URL(string: "https://github.com/cod2unbound/cod2-configs")!
    /// The catalogue's address and the Ed25519 public key its index is signed with (`index.pub` in
    /// that repository). With an empty key the app says the catalogue isn't available.
    static let productionRoot = "https://raw.githubusercontent.com/cod2unbound/cod2-configs/main/"
    static let productionMirrorRoot = URL(string: "https://cod2unbound.com/setups/catalogue/")!
    static let productionPublicKey = "iTOphG+NSxzT4k9BumMTP7h3Ui408zuH63b8S+3klSs="
    static var production: ConfigDirectoryConfiguration? {
        guard let key = Data(base64Encoded: productionPublicKey), !key.isEmpty, let root = URL(string: productionRoot) else { return nil }
        return try? ConfigDirectoryConfiguration(indexURL: root.appendingPathComponent("index.json"),
            signatureURL: root.appendingPathComponent("index.sig"), publicKey: key, mirrorRoot: productionMirrorRoot)
    }
    var configuration: ConfigDirectoryConfiguration? = nil
    let cacheURL: URL
    /// When the verified copy on this Mac was written.
    var cacheDate: Date? { (try? FileManager.default.attributesOfItem(atPath: cacheURL.path))?[.modificationDate] as? Date }
    var fetcher: any ConfigImportTextFetcher = ConfigImportURLSessionFetcher()
    static let maximumIndexBytes = 1_048_576
    private static let maximumPopularityBytes = 262_144
    private var popularityCacheURL: URL { cacheURL.appendingPathExtension("popularity.json") }
    private struct PublishedPopularity: Decodable {
        let schemaVersion: Int
        let periodDays: Int
        let generatedDate: String
        let setups: [String: ConfigDirectoryPopularity.Counts]
    }
    private struct Cache: Codable {
        let schemaVersion: Int
        let indexURL: URL
        let signatureURL: URL
        let publicKey: Data
        let index: Data
        let signature: Data
    }
    private struct Saved: Codable {
        let schemaVersion: Int
        let ids: Set<String>
    }
    private var savedURL: URL { cacheURL.appendingPathExtension("saved.json") }

    func savedEntries(snapshot: ConfigDirectorySnapshot) throws -> [ConfigDirectorySavedEntry] {
        try checkSnapshot(snapshot)
        let entries = Dictionary(uniqueKeysWithValues: snapshot.index.entries.map { ($0.id, $0) })
        return try readSaved().sorted().map { .init(id: $0, entry: entries[$0]) }
    }
    func setSaved(entryID: String, saved: Bool, snapshot: ConfigDirectorySnapshot) throws {
        try checkSnapshot(snapshot)
        guard Self.validID(entryID), !saved || snapshot.index.entries.contains(where: { $0.id == entryID }) else { throw ConfigDirectoryError.missingEntry }
        try withCacheLock {
            var ids = try readSaved()
            if saved { ids.insert(entryID) } else { ids.remove(entryID) }
            guard ids.count <= 2048 else { throw ConfigDirectoryError.invalidCache }
            try checkCachePath(savedURL)
            let encoder = JSONEncoder(); encoder.outputFormatting = [.sortedKeys]
            try encoder.encode(Saved(schemaVersion: 1, ids: ids)).write(to: savedURL, options: .atomic)
            try FileManager.default.setAttributes([.posixPermissions: 0o600], ofItemAtPath: savedURL.path)
        }
    }
    private func readSaved() throws -> Set<String> {
        try checkCachePath(savedURL)
        guard FileManager.default.fileExists(atPath: savedURL.path) else { return [] }
        let handle = try FileHandle(forReadingFrom: savedURL); defer { try? handle.close() }
        guard let data = try handle.read(upToCount: 262145), data.count <= 262144,
              let saved = try? JSONDecoder().decode(Saved.self, from: data), saved.schemaVersion == 1,
              saved.ids.count <= 2048, saved.ids.allSatisfy(Self.validID) else { throw ConfigDirectoryError.invalidCache }
        return saved.ids
    }
    private func checkSnapshot(_ snapshot: ConfigDirectorySnapshot) throws {
        guard let configuration, configuration.publicKey == snapshot.configuration.publicKey,
              configuration.indexURL == snapshot.configuration.indexURL,
              configuration.signatureURL == snapshot.configuration.signatureURL else { throw ConfigDirectoryError.invalidConfiguration }
        _ = try verify(bytes: snapshot.bytes, signature: snapshot.signature, configuration: configuration)
    }

    func load() async throws -> ConfigDirectoryLoad {
        guard let configuration else {
            return .init(snapshot: nil, unavailableReason: "Player setups aren’t available in this build.", refreshError: nil)
        }
        let cached = try withCacheLock { try readCacheOrDiscard(configuration) }
        let publication: (bytes: Data, signature: Data)
        do {
            publication = try await fetchSignedPair(configuration.indexURL, configuration.signatureURL,
                                                    maximumBytes: Self.maximumIndexBytes, mirror: configuration.mirrorRoot)
        } catch {
            // Cancellation and policy failures are not network outages.
            try Task.checkCancellation()
            // Any HTTP refusal (a rate limit, a moved file) leaves a verified copy usable: nothing it sent was trusted.
            let httpUnavailable: Bool
            if case ConfigImportError.httpStatus(let status) = error { httpUnavailable = status >= 500 || cached != nil }
            else { httpUnavailable = false }
            guard Self.isTransportOutage(error) || httpUnavailable else { throw error }
            return .init(snapshot: cached, unavailableReason: cached == nil ? "The directory is unavailable and no verified offline copy exists." : nil,
                         refreshError: error.localizedDescription)
        }
        let index = try verify(bytes: publication.bytes, signature: publication.signature, configuration: configuration)
        let result = ConfigDirectorySnapshot(index: index, origin: .network, bytes: publication.bytes,
                                             signature: publication.signature, configuration: configuration)
        try withCacheLock {
            // A different loader may have published a newer verified cache
            // while this request was suspended. Check the current disk copy.
            if let latest = try readCacheOrDiscard(configuration) {
                guard index.revision >= latest.index.revision,
                      index.revision != latest.index.revision || result.bytes == latest.bytes else { throw ConfigDirectoryError.rollback }
            }
            try writeCache(result)
        }
        return .init(snapshot: result, unavailableReason: nil, refreshError: nil)
    }

    private static func isTransportOutage(_ error: Error) -> Bool {
        guard let error = error as? URLError else { return false }
        return [.notConnectedToInternet, .networkConnectionLost, .timedOut,
                .cannotFindHost, .cannotConnectToHost, .dnsLookupFailed].contains(error.code)
    }

    private func fetchSignedPair(_ bytesURL: URL, _ signatureURL: URL, maximumBytes: Int,
                                 mirror: URL?) async throws -> (bytes: Data, signature: Data) {
        func read(_ bytesURL: URL, _ signatureURL: URL) async throws -> (Data, Data) {
            let root = bytesURL.deletingLastPathComponent()
            let bytes = try await fetcher.fetch(.init(url: bytesURL, maximumBytes: maximumBytes, root: root))
            guard bytes.finalURL == bytesURL else { throw ConfigDirectoryError.identityMismatch }
            let signature = try await fetcher.fetch(.init(url: signatureURL, maximumBytes: 64, root: root))
            guard signature.finalURL == signatureURL else { throw ConfigDirectoryError.identityMismatch }
            return (bytes.data, signature.data)
        }
        do {
            return try await read(bytesURL, signatureURL)
        } catch {
            try Task.checkCancellation()
            let httpUnavailable: Bool
            if case ConfigImportError.httpStatus(let status) = error { httpUnavailable = status >= 400 }
            else { httpUnavailable = false }
            guard let mirror, Self.isTransportOutage(error) || httpUnavailable else { throw error }
            // Retry the whole pair from the same host. Verification is shared by both sources.
            return try await read(mirror.appendingPathComponent(bytesURL.lastPathComponent),
                                  mirror.appendingPathComponent(signatureURL.lastPathComponent))
        }
    }

    /// The optional public figures follow the catalogue's HTTPS, signature and offline-cache rules.
    /// Discover can publish the index before this separate request finishes.
    func loadPopularity() async -> ConfigDirectoryPopularity? {
        guard let configuration else { return nil }
        let root = configuration.indexURL.deletingLastPathComponent()
        let url = root.appendingPathComponent("popularity.json")
        let signatureURL = root.appendingPathComponent("popularity.sig")
        let cache = popularityCacheURL
        func read() -> ConfigDirectoryPopularity? {
            guard (try? checkCachePath(cache)) != nil, let handle = try? FileHandle(forReadingFrom: cache) else { return nil }
            defer { try? handle.close() }
            let maximum = Self.maximumPopularityBytes * 2
            guard let bytes = try? handle.read(upToCount: maximum + 1), bytes.count <= maximum,
                  let envelope = try? JSONDecoder().decode(Cache.self, from: bytes), envelope.schemaVersion == 1,
                  envelope.indexURL == url, envelope.signatureURL == signatureURL,
                  envelope.publicKey == configuration.publicKey else { return nil }
            return Self.verifyPopularity(envelope.index, signature: envelope.signature, key: configuration.publicKey)
        }
        do {
            let publication = try await fetchSignedPair(url, signatureURL, maximumBytes: Self.maximumPopularityBytes,
                                                        mirror: configuration.mirrorRoot)
            try Task.checkCancellation()
            guard let verified = Self.verifyPopularity(publication.bytes, signature: publication.signature,
                                                       key: configuration.publicKey) else {
                return read()
            }
            // An older job or a delayed request cannot replace the latest day already on disk.
            // A reissue on the same day can correct a published figure.
            return (try? withCacheLock {
                if let cached = read(), cached.generatedDate > verified.generatedDate { return cached }
                try checkCachePath(cache)
                let envelope = Cache(schemaVersion: 1, indexURL: url, signatureURL: signatureURL,
                                     publicKey: configuration.publicKey, index: publication.bytes, signature: publication.signature)
                try JSONEncoder().encode(envelope).write(to: cache, options: .atomic)
                try FileManager.default.setAttributes([.posixPermissions: 0o600], ofItemAtPath: cache.path)
                return verified
            }) ?? verified
        } catch {
            return Task.isCancelled ? nil : read()
        }
    }

    private static func verifyPopularity(_ bytes: Data, signature: Data, key: Data) -> ConfigDirectoryPopularity? {
        guard bytes.count <= maximumPopularityBytes, signature.count == 64,
              let publicKey = try? Curve25519.Signing.PublicKey(rawRepresentation: key),
              publicKey.isValidSignature(signature, for: bytes),
              let payload = try? JSONDecoder().decode(PublishedPopularity.self, from: bytes), payload.schemaVersion == 1,
              (1...366).contains(payload.periodDays), validDate(payload.generatedDate), payload.setups.count <= 2048,
              payload.setups.keys.allSatisfy(validID) else { return nil }
        let figures = payload.setups.compactMapValues { counts -> ConfigDirectoryPopularity.Counts? in
            let imports = counts.imports.flatMap { $0 >= 5 ? $0 : nil }
            let views = counts.views.flatMap { $0 >= 5 ? $0 : nil }
            return imports != nil || views != nil ? .init(imports: imports, views: views) : nil
        }
        return .init(periodDays: payload.periodDays, generatedDate: payload.generatedDate, setups: figures)
    }

    /// A signed identity proves publication integrity, not script safety. Return
    /// an ordinary I1 bundle for the same review/apply flow as every other source.
    func profile(entryID: String, snapshot: ConfigDirectorySnapshot, dialect: ConfigDialect,
                 catalog: any ConfigImportCatalog) async throws -> ConfigImportBundle {
        try checkSnapshot(snapshot)
        guard let entry = snapshot.index.entries.first(where: { $0.id == entryID }) else { throw ConfigDirectoryError.missingEntry }
        let response = try await fetcher.fetch(.init(url: entry.configURL, maximumBytes: entry.byteCount,
                                                    root: entry.configURL.deletingLastPathComponent()))
        guard response.finalURL == entry.configURL else { throw ConfigDirectoryError.identityMismatch }
        guard response.data.count == entry.byteCount, Self.digest(response.data) == entry.sha256 else { throw ConfigDirectoryError.profileMismatch }
        // No dependency is trusted by association or fetched without its own
        // signed digest. Raw exec stays non-importable under normal I1 review.
        let loaded = try await ConfigImportLoader(catalog: catalog).load(.paste(response.data), dialect: dialect)
        return .init(source: .init(kind: .https, originalURL: entry.sourceURL, rootURL: entry.configURL.deletingLastPathComponent(), fetchedURL: entry.configURL),
                     entryPath: loaded.entryPath, files: loaded.files, unresolved: loaded.unresolved)
    }
    static func digest(_ bytes: Data) -> String { SHA256.hash(data: bytes).map { String(format: "%02x", $0) }.joined() }
    static func publicURL(_ url: URL) -> Bool {
        ConfigImportLoader.permittedURL(url) && url.scheme?.lowercased() == "https" && url.query == nil && url.fragment == nil
    }
    private func verify(bytes: Data, signature: Data, configuration: ConfigDirectoryConfiguration) throws -> ConfigDirectoryIndex {
        guard bytes.count <= Self.maximumIndexBytes, signature.count == 64,
              let key = try? Curve25519.Signing.PublicKey(rawRepresentation: configuration.publicKey),
              key.isValidSignature(signature, for: bytes) else { throw ConfigDirectoryError.invalidSignature }
        guard let index = try? JSONDecoder().decode(ConfigDirectoryIndex.self, from: bytes),
              index.schemaVersion == 1, index.revision >= 1, index.entries.count <= 2048,
              Set(index.entries.map(\.id)).count == index.entries.count,
              Self.validShape(bytes), index.entries.allSatisfy(Self.validEntry) else { throw ConfigDirectoryError.invalidIndex }
        return index
    }
    private static func validEntry(_ entry: ConfigDirectoryEntry) -> Bool {
        func text(_ value: String, maximum: Int = 256) -> Bool {
            !value.trimmingCharacters(in: .whitespacesAndNewlines).isEmpty && value.utf8.count <= maximum
                && !value.unicodeScalars.contains { $0.value < 32 && $0.value != 10 || $0.value == 127 }
        }
        guard validID(entry.id),
              text(entry.player), text(entry.era), text(entry.feel), text(entry.story, maximum: 8192), text(entry.credit),
              entry.role.map({ text($0) }) ?? true, entry.team.map({ text($0) }) ?? true, entry.favoriteMap.map({ text($0) }) ?? true,
              [entry.facts?.sensitivity, entry.facts?.frameCap, entry.facts?.resolution].allSatisfy({ $0.map { text($0, maximum: 32) } ?? true }),
              entry.styleTags.count <= 16, entry.styleTags.allSatisfy({ text($0, maximum: 64) }),
              Set(entry.styleTags).count == entry.styleTags.count,
              publicURL(entry.sourceURL), publicURL(entry.configURL),
              text(entry.provenance.publishedBy), text(entry.provenance.changes, maximum: 512),
              validDate(entry.provenance.retrievedAt), (1...65535).contains(entry.byteCount),
              entry.sha256.utf8.count == 64, entry.sha256.utf8.allSatisfy({ (48...57).contains($0) || (97...102).contains($0) }) else { return false }
        return true
    }
    fileprivate static func validID(_ value: String) -> Bool {
        let bytes = Array(value.utf8)
        let alphanumeric: (UInt8) -> Bool = { (97...122).contains($0) || (48...57).contains($0) }
        return !bytes.isEmpty && bytes.count <= 64 && alphanumeric(bytes[0]) && bytes.allSatisfy { alphanumeric($0) || $0 == 45 }
    }
    private static func validDate(_ value: String) -> Bool {
        let formatter = DateFormatter(); formatter.locale = Locale(identifier: "en_US_POSIX")
        formatter.calendar = Calendar(identifier: .gregorian); formatter.timeZone = TimeZone(secondsFromGMT: 0)
        formatter.dateFormat = "yyyy-MM-dd"; formatter.isLenient = false
        guard let date = formatter.date(from: value) else { return false }
        return formatter.string(from: date) == value
    }
    /// Match the published schema's closed objects. Unsupported metadata cannot
    /// silently masquerade as understood provenance or download identity.
    private static func validShape(_ bytes: Data) -> Bool {
        guard let root = try? JSONSerialization.jsonObject(with: bytes) as? [String: Any],
              Set(root.keys) == ["schemaVersion", "revision", "entries"], let entries = root["entries"] as? [[String: Any]] else { return false }
        let required: Set<String> = ["id", "player", "era", "feel", "story", "styleTags", "credit", "sourceURL", "provenance", "configURL", "sha256", "byteCount", "platform"]
        for entry in entries {
            let keys = Set(entry.keys)
            guard required.isSubset(of: keys), keys.isSubset(of: required.union(["team", "role", "favoriteMap", "facts", "featured"])),
                  let provenance = entry["provenance"] as? [String: Any],
                  Set(provenance.keys) == ["publishedBy", "retrievedAt", "attribution", "changes"],
                  (entry["facts"] as? [String: Any]).map({ Set($0.keys).isSubset(of: ["sensitivity", "frameCap", "resolution"]) }) ?? (entry["facts"] == nil) else { return false }
        }
        return true
    }
    private func checkCachePath(_ url: URL? = nil) throws {
        let cacheURL = url ?? self.cacheURL
        guard cacheURL.isFileURL, cacheURL.path.hasPrefix("/"), cacheURL.path != "/" else { throw ConfigDirectoryError.unsafeCache }
        var path = URL(fileURLWithPath: "/")
        for component in cacheURL.standardizedFileURL.path.split(separator: "/") {
            path.appendPathComponent(String(component))
            var info = stat()
            if lstat(path.path, &info) == 0 {
                // The OS owns these canonical aliases; resolve them only.
                if ["/tmp", "/var"].contains(path.path), info.st_mode & S_IFMT == S_IFLNK { continue }
                guard info.st_mode & S_IFMT != S_IFLNK,
                      path != cacheURL || info.st_mode & S_IFMT == S_IFREG else { throw ConfigDirectoryError.unsafeCache }
            } else if errno != ENOENT { throw ConfigDirectoryError.unsafeCache }
        }
    }
    private func withCacheLock<T>(_ body: () throws -> T) throws -> T {
        let lockURL = cacheURL.appendingPathExtension("lock")
        try checkCachePath(); try checkCachePath(lockURL)
        try FileManager.default.createDirectory(at: cacheURL.deletingLastPathComponent(), withIntermediateDirectories: true, attributes: [.posixPermissions: 0o700])
        try checkCachePath(lockURL)
        let fd = open(lockURL.path, O_CREAT | O_RDWR | O_NOFOLLOW | O_CLOEXEC, 0o600)
        guard fd >= 0 else { throw ConfigDirectoryError.unsafeCache }
        defer { close(fd) }
        while flock(fd, LOCK_EX) != 0 { if errno != EINTR { throw ConfigDirectoryError.unsafeCache } }
        defer { flock(fd, LOCK_UN) }
        return try body()
    }
    /// A cached copy this launcher can't read or verify (damaged, or written under rules it no longer accepts) is
    /// removed instead of blocking Discover: the next verified answer from the network replaces it. An unsafe
    /// cache path still fails.
    private func readCacheOrDiscard(_ configuration: ConfigDirectoryConfiguration) throws -> ConfigDirectorySnapshot? {
        do { return try readCache(configuration) }
        catch ConfigDirectoryError.invalidCache {
            try checkCachePath()
            try FileManager.default.removeItem(at: cacheURL)
            return nil
        }
    }
    private func readCache(_ configuration: ConfigDirectoryConfiguration) throws -> ConfigDirectorySnapshot? {
        try checkCachePath()
        guard FileManager.default.fileExists(atPath: cacheURL.path) else { return nil }
        let handle = try FileHandle(forReadingFrom: cacheURL); defer { try? handle.close() }
        let maximum = Self.maximumIndexBytes * 2
        guard let data = try handle.read(upToCount: maximum + 1), data.count <= maximum,
              let cache = try? JSONDecoder().decode(Cache.self, from: data), cache.schemaVersion == 1 else { throw ConfigDirectoryError.invalidCache }
        // A trust-root change starts with no applicable cache; it never grants
        // the old cache's embedded key authority over the new configuration.
        guard cache.publicKey == configuration.publicKey, cache.indexURL == configuration.indexURL,
              cache.signatureURL == configuration.signatureURL else { return nil }
        let index: ConfigDirectoryIndex
        do { index = try verify(bytes: cache.index, signature: cache.signature, configuration: configuration) }
        catch { throw ConfigDirectoryError.invalidCache }
        return .init(index: index, origin: .cache, bytes: cache.index, signature: cache.signature, configuration: configuration)
    }
    private func writeCache(_ snapshot: ConfigDirectorySnapshot) throws {
        try checkCachePath()
        try FileManager.default.createDirectory(at: cacheURL.deletingLastPathComponent(), withIntermediateDirectories: true, attributes: [.posixPermissions: 0o700])
        try checkCachePath()
        let cache = Cache(schemaVersion: 1, indexURL: snapshot.configuration.indexURL, signatureURL: snapshot.configuration.signatureURL,
                          publicKey: snapshot.configuration.publicKey, index: snapshot.bytes, signature: snapshot.signature)
        let encoder = JSONEncoder(); encoder.outputFormatting = [.sortedKeys]
        try encoder.encode(cache).write(to: cacheURL, options: .atomic)
        try FileManager.default.setAttributes([.posixPermissions: 0o600], ofItemAtPath: cacheURL.path)
    }
}
