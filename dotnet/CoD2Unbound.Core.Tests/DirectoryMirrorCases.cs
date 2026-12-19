using System.Net;
using System.Net.Sockets;
using System.Text;
using System.Text.Json;

namespace CoD2Unbound.Core.Tests;

internal static partial class Program
{
    private static void DirectoryMirrorCases(JsonElement fixture, Dictionary<string, JsonElement> rows,
        ConfigDirectoryConfiguration trust)
    {
        var primary = new Uri(trust.IndexUrl, ".");
        var mirror = new Uri(fixture.String("mirrorRoot")!);
        var mirrorTrust = new ConfigDirectoryConfiguration(trust.IndexUrl, trust.SignatureUrl, trust.PublicKey, mirror);
        Check("production directory mirror matches Swift", () =>
            Equal(fixture.String("productionMirrorRoot"), ConfigDirectory.Production.MirrorRoot?.AbsoluteUri));
        foreach (var scenario in fixture.GetProperty("mirrorCases").EnumerateArray())
        {
            string name = scenario.String("id")!;
            Check($"directory mirror {name}", () => CheckMirrorAsync(scenario).GetAwaiter().GetResult());
        }
        foreach (string side in new[] { "primary", "mirror" })
        {
            Check($"oversized {side} index is refused", () => CheckSizeAsync(side, "index.json",
                ConfigDirectory.MaximumIndexBytes + 1).GetAwaiter().GetResult());
            Check($"oversized {side} signature is refused", () => CheckSizeAsync(side, "index.sig", 65).GetAwaiter().GetResult());
        }

        async Task CheckMirrorAsync(JsonElement scenario)
        {
            var storage = new DirectoryStorage();
            if (rows.TryGetValue(scenario.String("cached")!, out var seed))
            {
                var input = new DirectoryFetcher();
                input.Responses[trust.IndexUrl] = new([.. seed.Bytes("index")], trust.IndexUrl, null);
                input.Responses[trust.SignatureUrl] = new([.. seed.Bytes("signature")], trust.SignatureUrl, null);
                Load(new(trust, storage, input));
            }

            var replies = new Dictionary<string, DirectoryReply>();
            AddPublication("primary");
            AddPublication("mirror");
            if (scenario.TryGetProperty("primarySignatureStatus", out var signatureStatus))
                replies["/primary/index.sig"] = new(signatureStatus.GetInt32(), []);
            if (scenario.TryGetProperty("mirrorIndexStatus", out var indexStatus))
                replies["/mirror/index.json"] = new(indexStatus.GetInt32(), []);

            await using var network = new DirectoryLoopback(primary, mirror, replies);
            var directory = new ConfigDirectory(mirrorTrust, storage, network);
            var previous = storage.Files.GetValueOrDefault(ConfigDirectoryFile.Cache);
            string outcome;
            try
            {
                var load = await directory.LoadAsync(network.Token);
                outcome = load.Snapshot?.Origin switch
                {
                    ConfigDirectoryOrigin.Network => "network",
                    ConfigDirectoryOrigin.Cache => "cache",
                    _ => load.UnavailableReason ?? "unavailable"
                };
                Equal(outcome != "network", load.RefreshError is not null);
                if (outcome == "network")
                {
                    using var published = JsonDocument.Parse(storage.Files[ConfigDirectoryFile.Cache].AsMemory());
                    Equal(rows[scenario.String("mirror")!].String("index"), published.RootElement.String("index"));
                    var primaryOnly = new ConfigDirectory(trust, storage, network);
                    Equal(load.Snapshot!.Index.Revision, (await primaryOnly.ReadCachedSnapshotAsync(network.Token))!.Index.Revision);
                }
            }
            catch (Exception error) when (error is ConfigDirectoryException or ConfigFetchHttpException)
            {
                outcome = error.Message;
            }
            Equal(scenario.String("outcome"), outcome);
            if (outcome != "network")
                Equal(previous, storage.Files.GetValueOrDefault(ConfigDirectoryFile.Cache));

            var expected = new List<string> { "/primary/index.json" };
            if (replies.ContainsKey("/primary/index.json"))
                expected.Add("/primary/index.sig");
            if (scenario.String("id") != "primary-bad-signature")
            {
                expected.Add("/mirror/index.json");
                if (replies.TryGetValue("/mirror/index.json", out var response) && response.Status == 200)
                    expected.Add("/mirror/index.sig");
            }
            Sequence(expected, network.Requests);

            void AddPublication(string source)
            {
                if (!rows.TryGetValue(scenario.String(source)!, out var row))
                    return;
                replies[$"/{source}/index.json"] = new(200, row.Bytes("index"));
                replies[$"/{source}/index.sig"] = new(200, row.Bytes("signature"));
            }
        }

        async Task CheckSizeAsync(string side, string file, int length)
        {
            var replies = new Dictionary<string, DirectoryReply>
            {
                [$"/{side}/index.json"] = new(200, rows["signed"].Bytes("index")),
                [$"/{side}/{file}"] = new(200, [], length)
            };
            await using var network = new DirectoryLoopback(primary, mirror, replies);
            var storage = new DirectoryStorage();
            var directory = new ConfigDirectory(mirrorTrust, storage, network);
            ImportRejects(ConfigImportFailure.TooLarge, () => Sync(directory.LoadAsync(network.Token)));
            var expected = new List<string> { "/primary/index.json" };
            if (side == "mirror")
                expected.Add("/mirror/index.json");
            if (file == "index.sig")
                expected.Add($"/{side}/{file}");
            Sequence(expected, network.Requests);
            Equal(0, storage.Files.Count);
        }
    }

    private sealed record DirectoryReply(int Status, byte[] Body, int? ContentLength = null);

    // Keep the catalogue's HTTPS resource checks while routing every test request to loopback.
    private sealed class DirectoryLoopback : IConfigTextFetcher, IAsyncDisposable
    {
        private readonly Uri primary;
        private readonly Uri mirror;
        private readonly TcpListener listener = new(IPAddress.Loopback, 0);
        private readonly HttpConfigTextFetcher transport = new();
        private readonly CancellationTokenSource timeout = new(TimeSpan.FromSeconds(15));
        private readonly IReadOnlyDictionary<string, DirectoryReply> replies;
        private readonly Task server;

        public DirectoryLoopback(Uri primary, Uri mirror, IReadOnlyDictionary<string, DirectoryReply> replies)
        {
            this.primary = primary;
            this.mirror = mirror;
            this.replies = replies;
            listener.Start();
            server = ServeAsync();
        }

        public List<string> Requests { get; } = [];
        public CancellationToken Token => timeout.Token;

        public async ValueTask<ConfigTextResponse> FetchAsync(ConfigFetchRequest request, CancellationToken token)
        {
            string side = request.Root == primary ? "primary" : request.Root == mirror ? "mirror" :
                throw new InvalidDataException("Unexpected catalogue origin.");
            string path = $"/{side}/{request.Url.Segments[^1]}";
            Requests.Add(path);
            var endpoint = (IPEndPoint)listener.LocalEndpoint;
            var url = new Uri($"http://127.0.0.1:{endpoint.Port}{path}");
            var response = await transport.FetchAsync(new(url, request.MaximumBytes, new(url, ".")), token);
            Uri final = response.FinalUrl == url ? request.Url : new(request.Root, response.FinalUrl.Segments[^1]);
            return response with { FinalUrl = final };
        }

        private async Task ServeAsync()
        {
            try
            {
                while (true)
                {
                    using var client = await listener.AcceptTcpClientAsync(Token);
                    using var stream = client.GetStream();
                    using var reader = new StreamReader(stream, leaveOpen: true);
                    string request = await reader.ReadLineAsync(Token) ?? throw new EndOfStreamException();
                    while (await reader.ReadLineAsync(Token) is { Length: > 0 }) { }
                    if (!replies.TryGetValue(request.Split(' ')[1], out var reply))
                    {
                        // Drop the connection without an HTTP response for an unavailable host.
                        client.LingerState = new(true, 0);
                        continue;
                    }
                    var (status, body, length) = reply;
                    var headers = Encoding.ASCII.GetBytes(
                        $"HTTP/1.1 {status} Fixture\r\nConnection: close\r\nContent-Length: {length ?? body.Length}\r\n\r\n");
                    await stream.WriteAsync(headers, Token);
                    await stream.WriteAsync(body, Token);
                }
            }
            catch (OperationCanceledException) when (Token.IsCancellationRequested) { }
        }

        public async ValueTask DisposeAsync()
        {
            await timeout.CancelAsync();
            try { await server; }
            finally
            {
                listener.Stop();
                timeout.Dispose();
            }
        }
    }
}
