using System.Collections.Immutable;
using System.ComponentModel;
using System.Diagnostics;
using System.Globalization;
using System.Net;
using System.Net.Sockets;
using System.Text;
using CoD2Unbound.Core;
using Microsoft.Win32.SafeHandles;

namespace CoD2Unbound.Linux;

internal sealed class LinuxProcessSupervisor(IEnumerable<GameBinary> binaries, string logs,
    Func<ProcessStartInfo, ILinuxChild>? spawn = null, string? configRoot = null) : IProcessSupervisor
{
    internal LinuxGameRecovery? Recovery { get; private set; }
    internal ImmutableArray<GameBinary> Binaries { get; } = [.. binaries];

    internal static EngineProcessStart Dedicated(GameBinary binary, string home, string data, int port, bool listed,
        string bind, string? mod)
    {
        if (binary.Role != EngineRole.Dedicated)
            throw new LaunchPlanException("Choose a dedicated server executable.");
        if (port is < 1 or > 65535 || !IPAddress.TryParse(bind, out var ip) || ip.AddressFamily != AddressFamily.InterNetwork)
            throw new LaunchPlanException("Choose a valid IPv4 address and port.", "hosting.invalidEndpoint");

        var plan = GameLaunchPlan.Dedicated(binary.Edition, data, home, port, listed && !IPAddress.IsLoopback(ip), ip.ToString(), mod);
        // The native dedicated entry point prepends this before copying into its 2048-byte buffer.
        string[] full = ["+set", "dedicated", "1", .. plan.Arguments];
        if (EngineCommandLine.Problem(full, binary.Edition) is { } problem)
            throw new LaunchPlanException(problem);
        if (Encoding.UTF8.GetByteCount(string.Join(' ', full)) > 2047)
            throw new LaunchPlanException("Shorten the server or game folder path before starting the server.");
        return new(binary.Path, home, home, plan.Arguments, [])
        {
            EnvironmentChanges = ImmutableDictionary<string, string?>.Empty.Add("COD2_CAPTURE_SERVER_CONSOLE", "1")
                .Add(CrashReporting.ConsentVariable, null).Add(WindowsLaunchPlan.ServerJoinVariable, null)
                .Add("COD2_UNBOUND_CONFIGURE_KEEP", null)
        };
    }

    public async ValueTask<IEngineProcess> StartAsync(EngineProcessStart start, CancellationToken cancellationToken)
    {
        cancellationToken.ThrowIfCancellationRequested();
        var binary = Binaries.FirstOrDefault(b => b.Path == start.Executable);
        if (binary is null || !Path.IsPathFullyQualified(binary.Path) ||
            !new LinuxGameFiles().IsRegularFile(Path.GetDirectoryName(binary.Path)!, Path.GetFileName(binary.Path)))
            throw new IOException("The installed game executable is missing or is a link. Reinstall CoD2 Unbound.");
        if (start.WorkingDirectory != start.HomeDirectory || !LinuxGameFiles.IsDirectory(start.HomeDirectory))
            throw new IOException("The game needs a writable home folder without symbolic links.");

        var info = new ProcessStartInfo(binary.Path)
        {
            UseShellExecute = false, WorkingDirectory = start.WorkingDirectory,
            RedirectStandardInput = true, RedirectStandardOutput = true, RedirectStandardError = true,
            StandardInputEncoding = new UTF8Encoding(false)
        };
        // linux_common.c joins argv with spaces. The quotes in the engine arguments are literal.
        foreach (string argument in start.EngineArguments)
            info.ArgumentList.Add(argument);
        foreach (var (name, value) in start.EnvironmentChanges)
            if (value is null)
                info.Environment.Remove(name);
            else
                info.Environment[name] = value;

        if (binary.Role == EngineRole.Client && configRoot is not null)
            info.Environment[LinuxPrivateStore.ConfigVariable] = configRoot;
        else
            info.Environment.Remove(LinuxPrivateStore.ConfigVariable);

        var files = new LinuxLaunchFiles();
        LinuxGameProcess process;
        try
        {
            string folder = binary.Role == EngineRole.Dedicated ? Path.Join(start.HomeDirectory, "logs") : logs;
            files.Prepare(start, folder);
            var filter = new GameSessionLog(start.LogSecrets, start.HomeDirectory);
            cancellationToken.ThrowIfCancellationRequested();
            var child = spawn is null ? LinuxChild.Start(info) : spawn(info);
            var recovery = binary.Role == EngineRole.Client ? new LinuxGameRecovery(child.Identity) : null;
            process = new LinuxGameProcess(child, files, filter, recovery);
            if (recovery is not null) Recovery = recovery;
        }
        catch (Exception error) when (error is Win32Exception or InvalidOperationException)
        {
            files.Dispose();
            throw new IOException("Couldn’t start the game. Check that the installed executable can run on this computer.", error);
        }
        catch
        {
            files.Dispose();
            throw;
        }
        if (cancellationToken.IsCancellationRequested)
        {
            await process.DisposeAsync().ConfigureAwait(false);
            cancellationToken.ThrowIfCancellationRequested();
        }
        return process;
    }

    public ValueTask<ImmutableArray<int>> FindEngineProcessesAsync(CancellationToken cancellationToken) =>
        ValueTask.FromResult<ImmutableArray<int>>([.. FindRunning(null, cancellationToken).Select(game => game.Id)]);

    internal ImmutableArray<GameProcessIdentity> FindRunning(EngineRole? role, CancellationToken token)
    {
        token.ThrowIfCancellationRequested();
        var paths = Binaries.Where(b => role is null || b.Role == role).Select(b => b.Path).ToHashSet(StringComparer.Ordinal);
        var games = ImmutableArray.CreateBuilder<GameProcessIdentity>();
        // Linux process names can be truncated and two editions may share a prefix. Never inspect argv.
        foreach (string entry in Directory.EnumerateDirectories("/proc"))
        {
            token.ThrowIfCancellationRequested();
            if (!int.TryParse(Path.GetFileName(entry), out int pid))
                continue;
            try
            {
                string exe = Path.Join(entry, "exe");
                if (new FileInfo(exe).LinkTarget is not { } target || !paths.Contains(target))
                    continue;
                using var process = Process.GetProcessById(pid);
                var identity = new GameProcessIdentity(pid, process.StartTime.ToUniversalTime());
                if (new FileInfo(exe).LinkTarget == target && !process.HasExited)
                    games.Add(identity);
            }
            catch (Exception error) when (error is IOException or UnauthorizedAccessException or ArgumentException
                or InvalidOperationException or Win32Exception) { } // Hidden or already exited.
        }
        return games.ToImmutable();
    }
}

internal sealed class LinuxLaunchFiles : IDisposable
{
    private const string Changed = "The generated launch file changed.";
    private readonly List<(SafeFileHandle Parent, string Name, LinuxTrash.Stamp Stamp)> temporary = [];

    internal static bool IsLogName(string name) =>
        name.Length == "engine-20000101-000000-0000000-".Length + 32 + ".log".Length &&
        name.StartsWith("engine-", StringComparison.Ordinal) && name.EndsWith(".log", StringComparison.Ordinal) &&
        DateTime.TryParseExact(name.AsSpan(7, 23), "yyyyMMdd-HHmmss-fffffff", CultureInfo.InvariantCulture,
            DateTimeStyles.None, out _) && name[30] == '-' && Guid.TryParseExact(name.AsSpan(31, 32), "N", out _);

    internal string LogPath { get; private set; } = "";
    internal FileStream Log { get; private set; } = null!;

    internal void Prepare(EngineProcessStart start, string logs)
    {
        foreach (var file in start.PrivateFiles)
        {
            string[] parts = LinuxGameFiles.RelativeNames(file.RelativePath);
            var parent = LinuxGameFiles.CreatePrivateDirectory(Path.GetDirectoryName(Path.Join(start.HomeDirectory, file.RelativePath))!);
            string path = Path.Join(LinuxGameFiles.Descriptor(parent), parts[^1]);
            bool tracked = false;
            try
            {
                using var stream = LinuxGameFiles.CreatePrivateFile(path, FileShare.None);
                try { stream.Write(file.Data.AsSpan()); }
                finally
                {
                    // Record the open file, including partial writes. The path may belong
                    // to a different file by the time the server exits.
                    var stamp = LinuxTrash.Inspect(stream.SafeFileHandle, "", Changed);
                    temporary.Add((parent, parts[^1], stamp));
                    tracked = true;
                }
            }
            finally { if (!tracked) parent.Dispose(); }
        }

        using var directory = LinuxGameFiles.CreatePrivateDirectory(logs);
        string root = LinuxGameFiles.Descriptor(directory);
        string current = FormattableString.Invariant($"engine-{DateTime.UtcNow:yyyyMMdd-HHmmss-fffffff}-{Guid.NewGuid():N}.log");
        LogPath = Path.Join(logs, current);
        Log = LinuxGameFiles.CreatePrivateFile(Path.Join(root, current), FileShare.Read);
        var previous = new DirectoryInfo(root).EnumerateFiles("engine-*.log")
            .Where(item => IsLogName(item.Name) && (item.Attributes & FileAttributes.ReparsePoint) == 0)
            .Select(item => new MediaFile(item.Name, item.LastWriteTimeUtc, item.Length));
        foreach (string name in GameSessionLog.Prune("engine", current, previous))
            File.Delete(Path.Join(root, name));
    }

    public void Dispose()
    {
        foreach (var (parent, name, stamp) in temporary)
        {
            try { LinuxTrash.DeleteReviewed(parent, name, stamp, Changed); }
            catch (Exception error) when (error is IOException or UnauthorizedAccessException) { }
            finally { parent.Dispose(); }
        }
        temporary.Clear();
        Log?.Dispose();
    }
}

internal interface ILinuxChild : IDisposable
{
    GameProcessIdentity Identity { get; }
    Task<int> Exited { get; }
    Stream Input { get; }
    Stream Output { get; }
    Stream Error { get; }
    void Kill();
}

internal sealed class LinuxChild : ILinuxChild
{
    private readonly Process process;
    public GameProcessIdentity Identity { get; }
    public Task<int> Exited { get; }
    public Stream Input => process.StandardInput.BaseStream;
    public Stream Output => process.StandardOutput.BaseStream;
    public Stream Error => process.StandardError.BaseStream;

    private LinuxChild(Process process)
    {
        this.process = process;
        Identity = new(process.Id, process.StartTime.ToUniversalTime());
        Exited = WaitAsync();
    }

    internal static LinuxChild Start(ProcessStartInfo info)
    {
        var process = Process.Start(info) ?? throw new IOException("The game could not start.");
        try { return new(process); }
        catch
        {
            try { if (!process.HasExited) process.Kill(); }
            finally { process.Dispose(); }
            throw;
        }
    }

    private async Task<int> WaitAsync()
    {
        await process.WaitForExitAsync().ConfigureAwait(false);
        return process.ExitCode;
    }

    public void Kill() => process.Kill();
    public void Dispose()
    {
        try { process.StandardInput.Dispose(); }
        catch (IOException) { } // The child can close its input before we finish a quit request.
        process.StandardOutput.Dispose();
        process.StandardError.Dispose();
        process.Dispose();
    }
}

internal sealed class LinuxGameProcess : IEngineProcess
{
    private readonly ILinuxChild child;
    private readonly LinuxLaunchFiles files;
    private readonly GameSessionLog filter;
    private readonly LinuxGameRecovery? recovery;
    private readonly SemaphoreSlim commands = new(1, 1);
    private readonly object sink = new();
    public int Id => Identity.Id;
    internal GameProcessIdentity Identity => child.Identity;
    internal string LogPath => files.LogPath;
    public Task<int> Exited { get; }

    internal LinuxGameProcess(ILinuxChild child, LinuxLaunchFiles files, GameSessionLog filter,
        LinuxGameRecovery? recovery = null)
    {
        this.child = child;
        this.files = files;
        this.filter = filter;
        this.recovery = recovery;
        Exited = ObserveAsync();
    }

    private async Task<int> ObserveAsync()
    {
        using var stop = new CancellationTokenSource();
        var drains = Task.WhenAll(DrainAsync(child.Output, stop.Token), DrainAsync(child.Error, stop.Token, isError: true));
        try
        {
            int code = await child.Exited.ConfigureAwait(false);
            // An inherited descriptor in a descendant must not keep the session alive.
            stop.CancelAfter(TimeSpan.FromSeconds(2));
            try { await drains.WaitAsync(stop.Token).ConfigureAwait(false); }
            catch (OperationCanceledException) when (stop.IsCancellationRequested) { }
            return code;
        }
        finally
        {
            stop.Cancel();
            try { child.Dispose(); }
            finally { lock (sink) files.Dispose(); }
        }
    }

    private async Task DrainAsync(Stream source, CancellationToken token, bool isError = false)
    {
        // Merge whole lines only. Interleaving chunks could split a value that the filter must redact.
        byte[] buffer = new byte[4096], line = new byte[16385];
        int length = 0;
        try
        {
            while (await source.ReadAsync(buffer, token).ConfigureAwait(false) is > 0 and var count)
            {
                token.ThrowIfCancellationRequested();
                for (int i = 0; i < count; i++)
                {
                    if (buffer[i] == 10)
                    {
                        WriteLine(line.AsSpan(0, length), isError);
                        length = 0;
                    }
                    else if (length < line.Length)
                        line[length++] = buffer[i];
                }
            }
        }
        catch (Exception error) when (error is IOException or OperationCanceledException or ObjectDisposedException) { }
        if (length != 0 && !token.IsCancellationRequested)
            WriteLine(line.AsSpan(0, length), isError);
    }

    private void WriteLine(ReadOnlySpan<byte> line, bool isError)
    {
        lock (sink)
        {
            filter.Append(line);
            var result = filter.Append("\n"u8);
            if (isError) recovery?.ObserveError(result.AsSpan());
            try { files.Log.Write(result.AsSpan()); }
            catch (Exception error) when (error is IOException or ObjectDisposedException) { } // Keep draining on a full disk.
        }
    }

    internal async ValueTask<bool> SendAsync(string text, CancellationToken token, string secret = "")
    {
        token.ThrowIfCancellationRequested();
        using var timeout = CancellationTokenSource.CreateLinkedTokenSource(token);
        timeout.CancelAfter(TimeSpan.FromSeconds(1));
        try
        {
            await commands.WaitAsync(timeout.Token).ConfigureAwait(false);
            try
            {
                if (child.Exited.IsCompleted)
                    return false;
                filter.Protect(secret);
                await child.Input.WriteAsync(Encoding.UTF8.GetBytes(text), timeout.Token).ConfigureAwait(false);
                await child.Input.FlushAsync(timeout.Token).ConfigureAwait(false);
                return true;
            }
            finally { commands.Release(); }
        }
        catch (OperationCanceledException) when (!token.IsCancellationRequested) { return false; }
        catch (Exception error) when (error is IOException or InvalidOperationException) { return false; }
    }

    internal bool ForceQuit()
    {
        try
        {
            if (!child.Exited.IsCompleted)
                child.Kill();
            return true;
        }
        catch (Exception error) when (error is InvalidOperationException or Win32Exception) { return child.Exited.IsCompleted; }
    }

    public async ValueTask StopAsync(CancellationToken cancellationToken)
    {
        cancellationToken.ThrowIfCancellationRequested();
        if (!child.Exited.IsCompleted && await SendAsync("quit\n", cancellationToken).ConfigureAwait(false))
        {
            try { await child.Exited.WaitAsync(TimeSpan.FromSeconds(3), cancellationToken).ConfigureAwait(false); }
            catch (TimeoutException) { }
        }
        if (!ForceQuit())
            throw new IOException("Couldn’t stop the game. Close it and try again.");
        await Exited.WaitAsync(cancellationToken).ConfigureAwait(false);
    }

    public async ValueTask DisposeAsync() => await StopAsync(CancellationToken.None).ConfigureAwait(false);
}
