using System.ComponentModel;
using System.Diagnostics;
using CoD2Unbound.Core;

namespace CoD2Unbound.Linux;

/// <summary>The packaged demofacts and mapplan helpers interpret the data. Never log their output.</summary>
internal sealed class LinuxRecordingReader(string tool, TimeSpan? timeLimit = null,
    Func<ProcessStartInfo, ILinuxChild>? spawn = null) : IRecordingReader, IMapDrawer
{
    internal static string InstalledTool => Path.Join(AppContext.BaseDirectory, "demofacts");

    internal static string InstalledDrawer => Path.Join(AppContext.BaseDirectory, "mapplan");

    private FileStream OpenTool()
    {
        if (!OperatingSystem.IsLinux() || !Path.IsPathFullyQualified(tool))
            throw new IOException("The recording reader is unavailable.");
        var file = LinuxGameFiles.Open(Path.GetDirectoryName(tool)!, Path.GetFileName(tool));
        try
        {
            const UnixFileMode executable = UnixFileMode.UserExecute | UnixFileMode.GroupExecute | UnixFileMode.OtherExecute;
            if ((File.GetUnixFileMode(file.SafeFileHandle) & executable) == 0)
                throw new IOException("The recording reader cannot run.");
            return file;
        }
        catch
        {
            file.Dispose();
            throw;
        }
    }

    public bool Available
    {
        get
        {
            try { using var file = OpenTool(); return true; }
            catch (Exception error) when (error is IOException or UnauthorizedAccessException) { return false; }
        }
    }

    public Task<RecordingAnswer?> ReadAsync(string recording, bool header, CancellationToken cancellationToken) =>
        ReadDemoAsync(recording, header ? "--header" : null, cancellationToken);

    public Task<RecordingAnswer?> ReadPlacesAsync(string recording, CancellationToken cancellationToken) =>
        ReadDemoAsync(recording, "--places", cancellationToken);

    private Task<RecordingAnswer?> ReadDemoAsync(string recording, string? option, CancellationToken token) =>
        MediaLibrary.Accepts(Path.GetFileName(recording), MediaKind.Demo)
            ? AskAsync(option, [recording], token) : Task.FromResult<RecordingAnswer?>(null);

    public Task<RecordingAnswer?> DrawAsync(string map, IReadOnlyList<string> archives, CancellationToken cancellationToken)
    {
        const string prefix = "maps/mp/", suffix = ".d3dbsp";
        if (!map.StartsWith(prefix, StringComparison.Ordinal) || !map.EndsWith(suffix, StringComparison.Ordinal) ||
            map.Length - prefix.Length - suffix.Length is < 1 or > 56 ||
            !map[prefix.Length..^suffix.Length].All(c => char.IsAsciiLetterOrDigit(c) || c is '_' or '-') ||
            archives.Count is 0 or > MapPlans.MostArchives ||
            archives.Any(path => !path.EndsWith(".iwd", StringComparison.OrdinalIgnoreCase)))
            return Task.FromResult<RecordingAnswer?>(null);
        return AskAsync(map, archives, cancellationToken);
    }

    // Pin the executable and all inputs until the helper exits. A rename cannot
    // redirect an open file, and the player's paths stay out of the arguments.
    private static string Pinned(FileStream file) => $"/proc/{Environment.ProcessId}/fd/{file.SafeFileHandle.DangerousGetHandle()}";

    private async Task<RecordingAnswer?> AskAsync(string? option, IReadOnlyList<string> paths, CancellationToken cancellationToken)
    {
        if (cancellationToken.IsCancellationRequested || paths.Any(path => !Path.IsPathFullyQualified(path)))
            return null;
        var inputs = new List<FileStream>();
        try
        {
            using var executable = OpenTool();
            var start = new ProcessStartInfo(Pinned(executable))
            {
                UseShellExecute = false, WorkingDirectory = Path.GetDirectoryName(tool)!,
                RedirectStandardInput = true, RedirectStandardOutput = true, RedirectStandardError = true
            };
            start.Environment.Clear();
            if (option is not null) start.ArgumentList.Add(option);
            foreach (string path in paths)
            {
                cancellationToken.ThrowIfCancellationRequested();
                var input = LinuxGameFiles.Open(Path.GetDirectoryName(path)!, Path.GetFileName(path));
                inputs.Add(input);
                start.ArgumentList.Add(Pinned(input));
            }

            using var ending = CancellationTokenSource.CreateLinkedTokenSource(cancellationToken);
            ending.CancelAfter(timeLimit ?? RecordingAnswer.TimeLimit);
            var token = ending.Token;
            token.ThrowIfCancellationRequested();
            using var child = spawn is null ? LinuxChild.Start(start) : spawn(start);
            // A stalled pipe read must not prevent cancellation from stopping the helper.
            int stopped = 0;
            void Stop()
            {
                if (child.Exited.IsCompleted || Interlocked.Exchange(ref stopped, 1) != 0)
                    return;
                try { child.Kill(); }
                catch (Exception error) when (error is InvalidOperationException or Win32Exception) { }
            }
            using var stop = token.Register(Stop);
            try
            {
                using var output = new MemoryStream();
                byte[] buffer = new byte[65536];
                var discard = child.Error.CopyToAsync(Stream.Null, token);
                int count;
                while ((count = await child.Output.ReadAsync(buffer, token).ConfigureAwait(false)) > 0)
                {
                    if (output.Length + count > RecordingAnswer.SizeLimit)
                        return null;
                    output.Write(buffer, 0, count);
                }
                int status = await child.Exited.WaitAsync(token).ConfigureAwait(false);
                await discard.WaitAsync(token).ConfigureAwait(false);
                return token.IsCancellationRequested ? null : new RecordingAnswer(output.ToArray(), status);
            }
            finally
            {
                Stop();
                ending.Cancel();
            }
        }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException or Win32Exception or
            InvalidOperationException or OperationCanceledException or ArgumentException) { return null; }
        finally
        {
            foreach (var input in inputs) input.Dispose();
        }
    }
}
