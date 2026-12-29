using System.Buffers.Binary;
using System.Net.Sockets;
using System.Runtime.InteropServices;
using System.Text;
using Microsoft.Win32.SafeHandles;

namespace CoD2Unbound.Linux;

/// <summary>One desktop launcher per runtime directory. The receiver queues work for the UI thread.</summary>
internal sealed class LinuxInstance : IAsyncDisposable
{
    internal const string SocketName = "launcher.sock";
    private const int MaximumBytes = 16 * 1024;
    private static readonly UTF8Encoding Utf8 = new(false, true);
    private readonly SafeFileHandle directory;
    private readonly Socket listener;
    private readonly CancellationTokenSource stop = new();
    private readonly Task serving;

    internal LinuxActivation? Initial { get; }

    private LinuxInstance(SafeFileHandle directory, Socket listener, LinuxActivation? initial, Action<LinuxActivation?> receive)
    {
        this.directory = directory;
        this.listener = listener;
        Initial = initial;
        serving = ServeAsync(receive, stop.Token);
    }

    // Null means the existing launcher acknowledged the handoff. No argument means raise the window.
    internal static async Task<LinuxInstance?> StartAsync(string[] arguments, Action<LinuxActivation?> receive,
        string? runtimeDirectory = null, CancellationToken cancellationToken = default)
    {
        cancellationToken.ThrowIfCancellationRequested();
        var initial = LinuxActivation.Parse(arguments);
        string folder = RuntimeFolder(runtimeDirectory);
        var directory = LinuxGameFiles.CreatePrivateDirectory(folder);
        bool ownsListener = false;
        try
        {
            RequirePrivate(directory);
            // Serialize connect-or-bind through listen(), including cleanup after a crash.
            // The descriptor path also fits sockaddr_un with a long home directory.
            var endpoint = new UnixDomainSocketEndPoint(Path.Join(LinuxGameFiles.Descriptor(directory), SocketName));
            using var client = NewSocket();
            using var timeout = CancellationTokenSource.CreateLinkedTokenSource(cancellationToken);
            timeout.CancelAfter(TimeSpan.FromSeconds(8));
            var token = timeout.Token;
            using (await LinuxGameSession.OpenLeaseAsync(folder, ".instance.lock", token).ConfigureAwait(false))
            {
                if (SocketInode(directory) is { } inode)
                {
                    try { await client.ConnectAsync(endpoint, token).ConfigureAwait(false); }
                    catch (SocketException error) when (error.SocketErrorCode == SocketError.ConnectionRefused)
                    {
                        if (SocketInode(directory) == inode)
                            File.Delete(endpoint.ToString());
                    }
                }
                if (!client.Connected)
                {
                    var listener = NewSocket();
                    try
                    {
                        listener.Bind(endpoint);
                        listener.Listen(16);
                        var instance = new LinuxInstance(directory, listener, initial, receive);
                        ownsListener = true;
                        return instance;
                    }
                    catch
                    {
                        listener.Dispose();
                        throw;
                    }
                }
            }

            // Forward a single validated desktop argument. Reparse in the owner so the
            // channel cannot introduce command-line switches or bypass the import gates.
            string argument = initial switch
            {
                null => "",
                LinuxActivation.Invalid => "--invalid",
                _ => arguments[^1]
            };
            int length = Utf8.GetByteCount(argument);
            if (length > MaximumBytes)
                throw new IOException("This desktop activation is too long.");
            byte[] request = new byte[4 + length];
            BinaryPrimitives.WriteInt32LittleEndian(request, length);
            Utf8.GetBytes(argument, request.AsSpan(4));
            using var stream = new NetworkStream(client);
            await stream.WriteAsync(request, token).ConfigureAwait(false);
            client.Shutdown(SocketShutdown.Send);
            var ack = new byte[1];
            await stream.ReadExactlyAsync(ack, token).ConfigureAwait(false);
            if (ack[0] != 1)
                throw new IOException("The launcher did not accept the desktop activation.");
            return null;
        }
        catch (OperationCanceledException) when (!cancellationToken.IsCancellationRequested)
        {
            throw new IOException("The running launcher did not respond in time.");
        }
        catch (SocketException error)
        {
            throw new IOException("Could not contact the desktop launcher.", error);
        }
        finally
        {
            if (!ownsListener)
                directory.Dispose();
        }
    }

    private static Socket NewSocket() => new(AddressFamily.Unix, SocketType.Stream, ProtocolType.Unspecified);

    private async Task ServeAsync(Action<LinuxActivation?> receive, CancellationToken token)
    {
        while (!token.IsCancellationRequested)
        {
            try
            {
                using var client = await listener.AcceptAsync(token).ConfigureAwait(false);
                using var timeout = CancellationTokenSource.CreateLinkedTokenSource(token);
                timeout.CancelAfter(TimeSpan.FromSeconds(2));
                var deadline = timeout.Token;
                using var stream = new NetworkStream(client);
                byte[] prefix = new byte[4];
                await stream.ReadExactlyAsync(prefix, deadline).ConfigureAwait(false);
                int length = BinaryPrimitives.ReadInt32LittleEndian(prefix);
                if (length is < 0 or > MaximumBytes)
                    continue;
                byte[] bytes = new byte[length];
                await stream.ReadExactlyAsync(bytes, deadline).ConfigureAwait(false);
                if (await stream.ReadAsync(prefix.AsMemory(0, 1), deadline).ConfigureAwait(false) != 0)
                    continue;
                var activation = length == 0 ? null : LinuxActivation.Parse([Utf8.GetString(bytes)]);
                deadline.ThrowIfCancellationRequested();
                receive(activation);
                await stream.WriteAsync(new byte[] { 1 }, deadline).ConfigureAwait(false);
            }
            catch (Exception error) when (error is IOException or SocketException or DecoderFallbackException or
                OperationCanceledException or ObjectDisposedException)
            {
                // Incomplete or unacknowledged activations are never logged or retried.
            }
        }
    }

    public async ValueTask DisposeAsync()
    {
        stop.Cancel();
        try { await serving.ConfigureAwait(false); }
        finally
        {
            // The Unix socket may unlink its bound path on disposal. Keep the directory pinned until then.
            listener.Dispose();
            directory.Dispose();
            stop.Dispose();
        }
    }

    private static string RuntimeFolder(string? runtime)
    {
        // Each Flatpak launch can have its own runtime mount. Share the
        // existing private fallback across launches of the same installed app.
        if (runtime == null && new LinuxGameFiles().IsRegularFile(AppContext.BaseDirectory, "flatpak"))
            return Path.Join(LinuxFolders.FromEnvironment().State.Root, "run");
        runtime ??= Environment.GetEnvironmentVariable("XDG_RUNTIME_DIR");
        if (string.IsNullOrEmpty(runtime))
            return Path.Join(LinuxFolders.FromEnvironment().State.Root, "run");
        using var parent = LinuxGameFiles.OpenDirectory(runtime);
        RequirePrivate(parent);
        return Path.Join(runtime, "cod2-unbound");
    }

    private static void RequirePrivate(SafeFileHandle directory)
    {
        const int emptyPath = 0x1000;
        if (Inspect(directory, "", emptyPath) is not { } entry || (entry.Mode & 0x1ff) != 0x1c0)
            throw new IOException("The desktop runtime folder needs owner-only permissions (0700).");
    }

    private static ulong? SocketInode(SafeFileHandle directory)
    {
        const int noFollow = 0x100;
        if (Inspect(directory, SocketName, noFollow) is not { } entry)
            return null;
        if ((entry.Mode & 0xf000) != 0xc000)
            throw new IOException("The launcher socket name is occupied by a different file.");
        return entry.Inode;
    }

    private static Statx? Inspect(SafeFileHandle directory, string name, int flags)
    {
        const uint typeModeUidInode = 1 | 2 | 8 | 0x100;
        if (StatxAt(directory, name, flags, typeModeUidInode, out var entry) != 0)
        {
            if (Marshal.GetLastPInvokeError() == 2)
                return null;
            throw new IOException("Could not check the desktop runtime folder.");
        }
        if ((entry.Mask & typeModeUidInode) != typeModeUidInode || entry.Uid != EffectiveUser())
            throw new IOException("The desktop runtime folder and socket must belong to this user.");
        return entry;
    }

    [StructLayout(LayoutKind.Explicit, Size = 256)]
    private struct Statx
    {
        [FieldOffset(0)] internal uint Mask;
        [FieldOffset(20)] internal uint Uid;
        [FieldOffset(28)] internal ushort Mode;
        [FieldOffset(32)] internal ulong Inode;
    }

    [DllImport("libc", EntryPoint = "statx", SetLastError = true)]
    private static extern int StatxAt(SafeFileHandle directory, [MarshalAs(UnmanagedType.LPUTF8Str)] string name,
        int flags, uint mask, out Statx entry);

    [DllImport("libc", EntryPoint = "geteuid")]
    private static extern uint EffectiveUser();
}
