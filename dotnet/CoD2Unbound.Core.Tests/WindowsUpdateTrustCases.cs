using System.Buffers.Binary;
using System.Formats.Asn1;
using System.Net;
using System.Net.Sockets;
using System.Security.Cryptography;
using System.Security.Cryptography.X509Certificates;
using CoD2Unbound.Windows.Platform;

namespace CoD2Unbound.Core.Tests;

internal static partial class Program
{
    private static void UpdateTrustCases()
    {
        Check("Public Windows release source ignores environment and file fixtures", () =>
        {
            const string origin = "COD2_UNBOUND_TEST_UPDATE_ORIGIN";
            const string mirror = "COD2_UNBOUND_TEST_UPDATE_MIRROR_ORIGIN";
            const string fixture = "COD2_UNBOUND_TEST_RELEASES";
            string? savedOrigin = Environment.GetEnvironmentVariable(origin);
            string? savedMirror = Environment.GetEnvironmentVariable(mirror);
            string? savedFixture = Environment.GetEnvironmentVariable(fixture);
            try
            {
                Environment.SetEnvironmentVariable(origin, "http://127.0.0.1:8123/");
                Environment.SetEnvironmentVariable(mirror, "http://127.0.0.1:8124/");
                Environment.SetEnvironmentVariable(fixture, Path.Combine(AppContext.BaseDirectory, "Fixtures", "settings.json"));
                Equal<Uri?>(null, WindowsReleaseSource.LocalOrigin);
                Equal<Uri?>(null, WindowsReleaseSource.LocalAssetOrigin);
                Equal<string?>(null, WindowsReleaseSource.Fixture);
                var source = new WindowsReleaseSource(testMode: true);
                try { source.ReleasesAsync(TimeZoneInfo.Utc, default).GetAwaiter().GetResult(); }
                catch (IOException error)
                {
                    Equal("No local release fixture was supplied.", error.Message);
                    return;
                }
                throw new InvalidOperationException("A public source read the local release fixture.");
            }
            finally
            {
                Environment.SetEnvironmentVariable(origin, savedOrigin);
                Environment.SetEnvironmentVariable(mirror, savedMirror);
                Environment.SetEnvironmentVariable(fixture, savedFixture);
            }
        });

        Check("Loopback fixture feeds stay on their origin without website fallback or public news", () =>
        {
            var origin = new Uri("http://127.0.0.1:8123/");
            string feed = origin + "releases";
            string root = origin + "releases/download/v0.5.1/";
            using var http = new UpdateHttp(Reply(HttpStatusCode.OK, UpdateRelease(root, GitHubNotes)),
                Reply(HttpStatusCode.NotFound), Reply(HttpStatusCode.OK, SetupSums), Reply(HttpStatusCode.NotFound));
            var result = RunCheck(http.Loopback(origin), PriorNews(), origin);
            Equal("Cached", result.Library.NewsNext?.Title);
            Equal(false, result.State.Offer?.ListedByGitHub);
            Equal(root + SetupName, result.State.Offer?.Archive.Url.AbsoluteUri);
            RefusedUpdate(() => DownloadAndCheck(http.Loopback(origin), result.State.Offer!));
            http.AssertRequests(feed, origin + "news.json", root + SumsName, root + SetupName);

            using var down = new UpdateHttp(Reply(HttpStatusCode.InternalServerError));
            Equal(UpdateFailureStage.Check, RunCheck(down.Loopback(origin), loopbackOrigin: origin).State.FailedStage);
            down.AssertRequests(feed);

            using var redirect = new UpdateHttp(Redirect(MirrorReleases));
            Equal(UpdateFailureStage.Check, RunCheck(redirect.Loopback(origin), loopbackOrigin: origin).State.FailedStage);
            redirect.AssertRequests(feed);
        });

        Check("The production HTTP client returns a loopback feed redirect without following it", () =>
        {
            using var deadline = new CancellationTokenSource(TimeSpan.FromSeconds(5));
            using var listener = TcpListener.Create(0);
            listener.Start();
            var origin = new Uri($"http://127.0.0.1:{((IPEndPoint)listener.LocalEndpoint).Port}/");
            var server = ReplyToLoopbackFeedAsync(listener, deadline.Token);
            using var client = ReleaseDownload.CreateClient(loopbackOnly: true);
            var download = new ReleaseDownload(client, origin);
            RefusedUpdate(() => ReleaseNotes.FetchAsync(download, TimeZoneInfo.Utc, deadline.Token).GetAwaiter().GetResult());
            Equal("GET /releases HTTP/1.1", server.GetAwaiter().GetResult());
            Equal(false, listener.Pending());
        });

        Check("Invalid fixture origins cannot reach the website or a different loopback host", () =>
        {
            foreach (string address in new[] { "http://invalid.invalid/", "https://cod2unbound.com/", "http://localhost:8123/",
                "http://127.0.0.2/", "http://user@127.0.0.1/", "http://127.0.0.1/test", "http://127.0.0.1/?test" })
            {
                var origin = new Uri(address);
                using var http = new UpdateHttp();
                Equal(false, WindowsReleaseAssets.IsLoopbackOrigin(origin));
                Equal(UpdateFailureStage.Check, RunCheck(http.Loopback(origin), loopbackOrigin: origin).State.FailedStage);
                http.AssertRequests();
            }
        });

        Check("Website Setup must match the accepted root and publisher EKU before handoff", () =>
        {
            const string codeSigning = "1.3.6.1.5.5.7.3.3";
            const string publisher = "1.3.6.1.4.1.32473.55.1";
            const string otherPublisher = "1.3.6.1.4.1.32473.55.2";
            using var key = ECDsa.Create(ECCurve.NamedCurves.nistP256);
            using var root = Certificate("Expected root", key);
            using var wrongRoot = Certificate("Different root", key);
            using var accepted = Certificate("Expected Setup publisher", key, codeSigning, publisher);
            using var different = Certificate("Different Setup publisher", key, codeSigning, otherPublisher);
            using var noCodeSigning = Certificate("Missing Code Signing", key, publisher);
            using var noProfile = Certificate("Missing profile", key, codeSigning);
            SetupPublisher.PublisherRule[] rules = [new(root.GetCertHashString(HashAlgorithmName.SHA256), publisher)];

            foreach (var (signer, anchor, valid) in new[] { (accepted, root, true), (different, root, false),
                (accepted, wrongRoot, false), (noCodeSigning, root, false), (noProfile, root, false) })
            {
                using var http = new UpdateHttp(Reply(HttpStatusCode.InternalServerError),
                    Reply(HttpStatusCode.OK, UpdateRelease(MirrorRoot, MirrorNotes)), Reply(HttpStatusCode.NotFound),
                    Reply(HttpStatusCode.InternalServerError), Reply(HttpStatusCode.OK, UpdateRelease(MirrorRoot, MirrorNotes)),
                    Reply(HttpStatusCode.OK, SetupSums), Reply(HttpStatusCode.OK, SetupBytes));
                var updates = CreateUpdater(http.Download);
                Equal(UpdatePhase.Offered, updates.CheckAsync(new()).GetAwaiter().GetResult().State.Phase);
                var installer = new PublisherFixtureInstaller(http.Download, () => SetupPublisher.VerifyIdentity(signer, anchor, rules));
                var state = updates.InstallAsync(installer).GetAwaiter().GetResult();
                Equal(valid, installer.HandedOff);
                Equal(valid ? UpdatePhase.Installing : UpdatePhase.Idle, state.Phase);
                Equal(valid ? UpdateIssue.None : UpdateIssue.Refused, state.Issue);
                Equal<UpdateFailureStage?>(valid ? null : UpdateFailureStage.Install, state.FailedStage);
                // Install asks for the list again before it fetches anything.
                http.AssertRequests(GitHubReleases, MirrorReleases, GitHubNews, GitHubReleases, MirrorReleases,
                    MirrorRoot + SumsName, MirrorRoot + SetupName);
            }
        });
    }

    private static void SignatureEndCases()
    {
        // Signatures of every length up to the next eight bytes, and both ways to state the entry's length.
        Check("a Setup with only its signature and zeros at its end is taken", () =>
        {
            foreach (int extra in Enumerable.Range(0, 8))
                foreach (bool counted in new[] { false, true })
                    foreach (bool wide in new[] { false, true })
                        Equal(true, SignatureEnds(SignedFile(Signature(extra), counted, wide)));
        });

        Check("a Setup changed in the zeros behind its signature is refused", () =>
        {
            foreach (int extra in Enumerable.Range(0, 8))
                foreach (bool counted in new[] { false, true })
                {
                    var signature = Signature(extra);
                    var file = SignedFile(signature, counted);
                    int zeros = (8 - signature.Length % 8) % 8;
                    for (int index = 1; index <= zeros; index++)
                    {
                        var changed = file.ToArray();
                        changed[^index] = 1;
                        Equal(false, SignatureEnds(changed));
                    }
                }
        });

        Check("a Setup whose signature entry is longer than its signature needs is refused", () =>
        {
            var signature = Signature(3);
            int start = SignedFile(signature).Length - (8 + signature.Length + 7) / 8 * 8;
            foreach (byte filler in new byte[] { 0, 1 })
            {
                byte[] longer = [.. SignedFile(signature), .. Enumerable.Repeat(filler, 8)];
                Equal(false, SignatureEnds(longer)); // behind the table
                WriteLength(longer, SignedTableSize, longer.Length - start);
                Equal(false, SignatureEnds(longer)); // in the table, behind its entry
                WriteLength(longer, start, longer.Length - start);
                Equal(false, SignatureEnds(longer)); // in the entry
            }
            var shorter = SignedFile(signature);
            WriteLength(shorter, start, 8 + signature.Length - 1);
            Equal(false, SignatureEnds(shorter));
        });

        Check("a Setup with something more inside the signature's own wrapping is refused", () =>
        {
            Equal(false, SignatureEnds(SignedFile(Signature(3, outside: true))));
            Equal(false, SignatureEnds(SignedFile(Signature(3, inside: true))));
            Equal(false, SignatureEnds(SignedFile(Signature(3, type: "1.2.840.113549.1.7.1"))));
        });

        Check("a file without a readable signature table is refused", () =>
        {
            var whole = SignedFile(Signature(3));
            Equal(false, SignatureEnds([]));
            Equal(false, SignatureEnds(new byte[600]));
            for (int length = 1; length < whole.Length; length++)
                Equal(false, SignatureEnds(whole[..length]));
            foreach (int field in new[] { 0x3c, SignedTableSize - 4, SignedTableSize })
                foreach (int value in new[] { 0, 8, int.MaxValue, -1 })
                {
                    var changed = whole.ToArray();
                    WriteLength(changed, field, value);
                    Equal(false, SignatureEnds(changed));
                }
        });
    }

    private const int SignedHeader = 0x80, SignedTableSize = SignedHeader + 24 + 112 + 4 * 8 + 4;

    private static void WriteLength(byte[] file, int offset, int value) =>
        BinaryPrimitives.WriteInt32LittleEndian(file.AsSpan(offset), value);

    private static byte[] Signature(int extra, bool outside = false, bool inside = false, string type = "1.2.840.113549.1.7.2")
    {
        var writer = new AsnWriter(AsnEncodingRules.DER);
        using (writer.PushSequence())
        {
            writer.WriteObjectIdentifier(type);
            using (writer.PushSequence(new Asn1Tag(TagClass.ContextSpecific, 0)))
            {
                using (writer.PushSequence())
                    writer.WriteOctetString(Enumerable.Repeat((byte)0x5a, 300 + extra).ToArray());
                if (inside)
                    writer.WriteNull();
            }
            if (outside)
                writer.WriteNull();
        }
        return writer.Encode();
    }

    // The parts of a program file that lead to its signature, and the signature.
    private static byte[] SignedFile(byte[] signature, bool counted = true, bool wide = true)
    {
        const int start = 0x200;
        int size = (8 + signature.Length + 7) / 8 * 8, directory = SignedHeader + 24 + (wide ? 112 : 96) + 4 * 8;
        var file = new byte[start + size];
        WriteLength(file, 0x3c, SignedHeader);
        BinaryPrimitives.WriteUInt16LittleEndian(file.AsSpan(SignedHeader + 24), (ushort)(wide ? 0x20b : 0x10b));
        WriteLength(file, directory, start);
        WriteLength(file, directory + 4, size);
        WriteLength(file, start, counted ? size : 8 + signature.Length);
        BinaryPrimitives.WriteUInt16LittleEndian(file.AsSpan(start + 4), 0x200);
        BinaryPrimitives.WriteUInt16LittleEndian(file.AsSpan(start + 6), 2);
        signature.CopyTo(file, start + 8);
        return file;
    }

    private static bool SignatureEnds(byte[] file)
    {
        string path = Path.GetTempFileName();
        try
        {
            File.WriteAllBytes(path, file);
            using var handle = File.OpenHandle(path);
            SetupPublisher.VerifySignatureEnd(handle);
            return true;
        }
        catch (LauncherUpdateException error)
        {
            Equal(UpdateIssue.Refused, error.Issue);
            return false;
        }
        finally { File.Delete(path); }
    }

    private static async Task<string?> ReplyToLoopbackFeedAsync(TcpListener listener, CancellationToken token)
    {
        using var remote = await listener.AcceptTcpClientAsync(token);
        using var stream = remote.GetStream();
        using var reader = new StreamReader(stream, leaveOpen: true);
        string? request = await reader.ReadLineAsync(token);
        while (await reader.ReadLineAsync(token) is { Length: > 0 }) { }
        await stream.WriteAsync("HTTP/1.1 302 Found\r\nLocation: /elsewhere\r\nContent-Length: 0\r\nConnection: close\r\n\r\n"u8.ToArray(), token);
        return request;
    }

    private static X509Certificate2 Certificate(string name, ECDsa key, params string[] usages)
    {
        var request = new CertificateRequest($"CN={name}", key, HashAlgorithmName.SHA256);
        if (usages.Length != 0)
        {
            var oids = new OidCollection();
            foreach (string usage in usages)
                oids.Add(new Oid(usage));
            request.CertificateExtensions.Add(new X509EnhancedKeyUsageExtension(oids, critical: false));
        }
        var now = DateTimeOffset.UtcNow;
        return request.CreateSelfSigned(now.AddDays(-1), now.AddDays(1));
    }

    // WinVerifyTrust supplies the accepted leaf and root on Windows. These fixtures exercise the
    // production identity rule on that pair and the portable workflow's verification gate.
    private sealed class PublisherFixtureInstaller(ReleaseDownload download, Action verifyPublisher) :
        IWindowsLauncherUpdate, IStagedLauncherUpdate, IUpdateInstallLease
    {
        internal bool HandedOff { get; private set; }
        public LauncherActivity Activity => new(false, false);
        public void CheckInstallLocation() { }
        public ValueTask<IUpdateInstallLease> AcquireInstallLeaseAsync(CancellationToken token) =>
            ValueTask.FromResult<IUpdateInstallLease>(this);

        public ValueTask<IStagedLauncherUpdate> DownloadAsync(ReleaseOffer offer, Action<long> progress, CancellationToken token)
        {
            if (!DownloadAndCheck(download, offer, progress))
                throw new LauncherUpdateException("The Setup checksum was wrong.");
            return ValueTask.FromResult<IStagedLauncherUpdate>(this);
        }

        public ValueTask VerifyAsync(CancellationToken token)
        {
            verifyPublisher();
            return ValueTask.CompletedTask;
        }

        public ValueTask InstallAsync(CancellationToken token)
        {
            HandedOff = true;
            return ValueTask.CompletedTask;
        }

        public ValueTask DisposeAsync() => ValueTask.CompletedTask;
    }
}
