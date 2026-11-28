import Foundation
import CryptoKit
import Darwin

/// Signs and verifies with a raw Ed25519 key that the maintainer holds outside every repository.
///
///     sign   <file> <private key> <signature out>
///     verify <file> <public key>  <signature>
///     create <private key> [catalogue]     a new key readable by its owner only
///     public <private key> [catalogue] <public key out>
///
/// Publication and putting the public key into the launcher stay with the maintainer.
@main struct DirectorySign {
    static func main() {
        do {
            let args = CommandLine.arguments
            if (3...4).contains(args.count), args[1] == "create" {
                let key = try externalKey(args[2], catalogue: args.count == 4 ? args[3] : nil)
                try FileManager.default.createDirectory(at: key.deletingLastPathComponent(), withIntermediateDirectories: true)
                let fd = open(key.path, O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW, 0o600)
                guard fd >= 0 else { throw CocoaError(.fileWriteFileExists) }
                let handle = FileHandle(fileDescriptor: fd, closeOnDealloc: true)
                do {
                    try handle.write(contentsOf: Curve25519.Signing.PrivateKey().rawRepresentation)
                    try handle.close()
                } catch {
                    try? FileManager.default.removeItem(at: key)
                    throw error
                }
                return
            }
            if (4...5).contains(args.count), args[1] == "public" {
                let source = try externalKey(args[2], catalogue: args.count == 5 ? args[3] : nil)
                let key = try Curve25519.Signing.PrivateKey(rawRepresentation: Data(contentsOf: source))
                try key.publicKey.rawRepresentation.write(to: URL(fileURLWithPath: args[args.count - 1]), options: .atomic)
                return
            }
            guard args.count == 5, ["sign", "verify"].contains(args[1]) else { throw CocoaError(.fileReadInvalidFileName) }
            let bytes = try Data(contentsOf: URL(fileURLWithPath: args[2]))
            let keyBytes = try Data(contentsOf: URL(fileURLWithPath: args[3]))
            let signatureURL = URL(fileURLWithPath: args[4])
            if args[1] == "sign" {
                let key = try Curve25519.Signing.PrivateKey(rawRepresentation: keyBytes)
                try key.signature(for: bytes).write(to: signatureURL, options: .atomic)
            } else {
                let key = try Curve25519.Signing.PublicKey(rawRepresentation: keyBytes)
                guard key.isValidSignature(try Data(contentsOf: signatureURL), for: bytes) else { throw CocoaError(.fileReadCorruptFile) }
            }
        } catch {
            // Never include file contents or private key bytes in a failure log.
            FileHandle.standardError.write(Data("Directory signature operation failed.\n".utf8)); exit(1)
        }
    }

    private static func externalKey(_ path: String, catalogue: String?) throws -> URL {
        let key = resolved(URL(fileURLWithPath: path))
        guard let catalogue else { return key }
        guard key.path != catalogue, !key.path.hasPrefix(catalogue + "/") else {
            FileHandle.standardError.write(Data("Keep the key outside the catalogue folder.\n".utf8))
            throw CocoaError(.fileWriteInvalidFileName)
        }
        return key
    }

    private static func resolved(_ url: URL) -> URL {
        if FileManager.default.fileExists(atPath: url.path) { return url.resolvingSymlinksInPath().standardizedFileURL }
        return resolved(url.deletingLastPathComponent()).appendingPathComponent(url.lastPathComponent).standardizedFileURL
    }
}
