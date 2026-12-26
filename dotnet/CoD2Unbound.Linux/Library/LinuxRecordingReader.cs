using System.ComponentModel;
using System.Diagnostics;
using CoD2Unbound.Core;

namespace CoD2Unbound.Linux;

/// <summary>Only the packaged demofacts helper interprets recording data. Never log its output.</summary>
internal sealed class LinuxRecordingReader(string tool, TimeSpan? timeLimit = null,
    Func<ProcessStartInfo, ILinuxChild>? spawn = null) : IRecordingReader
{
    internal static string InstalledTool => Path.Join(AppContext.BaseDirectory, "demofacts");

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

    // Both files stay open until the child finishes. A rename cannot redirect it to another
    // file, and neither a player's path nor the demo name needs to appear in the arguments.
    private static string Pinned(FileStream file) => $"/proc/{Environment.ProcessId}/fd/{file.SafeFileHandle.DangerousGetHandle()}";

    public async Task<RecordingAnswer?> ReadAsync(string recording, bool header, CancellationToken cancellationToken)
    {
        if (cancellationToken.IsCancellationRequested || !Path.IsPathFullyQualified(recording) ||
            !MediaLibrary.Accepts(Path.GetFileName(recording), MediaKind.Demo))
            return null;
        try
        {
            using var executable = OpenTool();
            using var input = LinuxGameFiles.Open(Path.GetDirectoryName(recording)!, Path.GetFileName(recording));
            var start = new ProcessStartInfo(Pinned(executable))
            {
                UseShellExecute = false, WorkingDirectory = Path.GetDirectoryName(tool)!,
                RedirectStandardInput = true, RedirectStandardOutput = true, RedirectStandardError = true
            };
            start.Environment.Clear();
            if (header)
                start.ArgumentList.Add("--header");
            start.ArgumentList.Add(Pinned(input));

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
    }
}
