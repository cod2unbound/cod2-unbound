using System.Collections.Concurrent;
using System.Net.Sockets;

namespace CoD2Unbound.Linux.Tests;

internal static class InstanceCases
{
    internal static async Task RunAsync()
    {
        if (!OperatingSystem.IsLinux())
            throw new PlatformNotSupportedException();
        var sandbox = Directory.CreateTempSubdirectory("launcher-instance-");
        try
        {
            string root = sandbox.FullName;
            string folder = Path.Join(root, "cod2-unbound");
            string socket = Path.Join(folder, LinuxInstance.SocketName);
            var events = new ConcurrentQueue<LinuxActivation?>();
            using var timeout = new CancellationTokenSource(TimeSpan.FromSeconds(30));
            var token = timeout.Token;
            Task<LinuxInstance?> Start(params string[] args) =>
                LinuxInstance.StartAsync(args, events.Enqueue, root, token);

            const UnixFileMode owner = UnixFileMode.UserRead | UnixFileMode.UserWrite | UnixFileMode.UserExecute;
            File.SetUnixFileMode(root, owner | UnixFileMode.GroupExecute);
            await Refused(() => Start());
            File.SetUnixFileMode(root, owner);
            Check(!Directory.Exists(folder), "shared runtime refused before creation");
            Directory.CreateDirectory(folder, owner);
            File.WriteAllText(socket, "keep");
            await Refused(() => Start());
            Check(File.ReadAllText(socket) == "keep", "preserve non-socket file");
            File.Delete(socket);
            File.CreateSymbolicLink(socket, "missing");
            await Refused(() => Start());
            Check(new FileInfo(socket).LinkTarget == "missing", "preserve symlink");
            File.Delete(socket);

            // Move a socket before closing it to reproduce an unclean previous exit,
            // even where Socket.Dispose unlinks the name originally bound.
            using (var stale = new Socket(AddressFamily.Unix, SocketType.Stream, ProtocolType.Unspecified))
            {
                string temporary = Path.Join(folder, "old.sock");
                stale.Bind(new UnixDomainSocketEndPoint(temporary));
                File.Move(temporary, socket);
            }

            var inputs = new[] { "cod2://localhost", "cod2unbound://setup/team-north-2", "/fixture/one.cfg", "/fixture/two.dm_1" };
            var starts = await Task.WhenAll(inputs.Select(arg => Task.Run(() => Start(arg), token)));
            var first = starts.Single(result => result is not null)!;
            await using (first)
            {
                var received = events.Append(first.Initial).ToList();
                Check(received.Count == inputs.Length && inputs.All(arg => received.Contains(LinuxActivation.Parse([arg]))),
                    "simultaneous launches elect one owner and deliver each input once");
                events.Clear();
                Check(File.GetUnixFileMode(folder) == owner, "private application directory");
                Check(await Start() is null && events.TryDequeue(out var raise) && raise is null, "raise existing window");
                const string config = "file:///fixture/100%252B%20+%20%CE%A9.CFG";
                Check(await Start("--", config) is null && events.TryDequeue(out var item) &&
                    item is LinuxActivation.Config("/fixture/100%2B + Ω.CFG"), "one decoding of portal input");
                Check(await Start("cod2://localhost", "extra") is null &&
                    events.TryDequeue(out var invalid) && invalid is LinuxActivation.Invalid, "no partial activation");

                await Malformed(socket, [255, 255, 255, 127], token); // Oversized.
                await Malformed(socket, [1, 0, 0, 0, 255], token); // Invalid UTF-8.
                await Malformed(socket, [0, 0, 0, 0, 1], token); // Extra bytes.
                await Malformed(socket, [4, 0, 0, 0, 1], token); // Truncated.
                Check(await Start("cod2x://localhost") is null && events.Count == 1 &&
                    events.TryDequeue(out var after) && after == LinuxActivation.Parse(["cod2x://localhost"]),
                    "malformed frames ignored without losing the next activation");
                try
                {
                    await LinuxInstance.StartAsync([], events.Enqueue, root, new CancellationToken(canceled: true));
                    throw new InvalidOperationException("Canceled activation reached the owner");
                }
                catch (OperationCanceledException) { }
                Check(events.IsEmpty, "no dispatch on cancellation");
            }

            await using var reopened = await Start();
            Check(reopened is { Initial: null }, "fresh launch after clean shutdown");
        }
        finally { sandbox.Delete(recursive: true); }
        Console.WriteLine("PASS Linux instance election, local activation, malformed frames, crash recovery and runtime privacy");
    }

    private static async Task Malformed(string path, byte[] request, CancellationToken token)
    {
        using var client = new Socket(AddressFamily.Unix, SocketType.Stream, ProtocolType.Unspecified);
        await client.ConnectAsync(new UnixDomainSocketEndPoint(path), token);
        using var stream = new NetworkStream(client);
        await stream.WriteAsync(request, token);
        client.Shutdown(SocketShutdown.Send);
        Check(await stream.ReadAsync(new byte[1], token) == 0, "no acknowledgment for malformed input");
    }

    private static async Task Refused(Func<Task> action)
    {
        try { await action(); }
        catch (IOException) { return; }
        throw new InvalidOperationException("Expected a runtime directory refusal");
    }

    private static void Check(bool success, string scenario)
    {
        if (!success) throw new InvalidOperationException($"Linux instance failed for {scenario}");
    }
}
