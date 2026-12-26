using System.ComponentModel;
using System.IO.Pipes;
using System.Runtime.InteropServices;
using CoD2Unbound.Core;
using Microsoft.Win32.SafeHandles;

namespace CoD2Unbound.Windows.Platform;

/// <summary>Starts demofacts.exe, which lies beside the launcher, on one recording, or mapplan.exe on one map. The program has no window, gets only its two
/// pipes, and ends with everything it started when its time is up, its answer grows too large or nobody waits for it.</summary>
internal sealed class WindowsRecordingReader(string tool, TimeSpan? timeLimit = null) : IRecordingReader, IMapDrawer
{
    internal static string InstalledTool => Path.Join(AppContext.BaseDirectory, "demofacts.exe");
    internal static string InstalledDrawer => Path.Join(AppContext.BaseDirectory, "mapplan.exe");

    public bool Available => File.Exists(tool);

    public Task<RecordingAnswer?> ReadAsync(string recording, bool header, CancellationToken cancellationToken) =>
        AskAsync(header ? ["--header"] : [], [recording], cancellationToken);

    public Task<RecordingAnswer?> ReadPlacesAsync(string recording, CancellationToken cancellationToken) => AskAsync(["--places"], [recording], cancellationToken);

    public Task<RecordingAnswer?> DrawAsync(string map, IReadOnlyList<string> archives, CancellationToken cancellationToken) => AskAsync([map], archives, cancellationToken);

    private Task<RecordingAnswer?> AskAsync(string[] words, IReadOnlyList<string> paths, CancellationToken cancellationToken) =>
        Task.Factory.StartNew(() => Read(words, paths, cancellationToken), CancellationToken.None, TaskCreationOptions.LongRunning, TaskScheduler.Default);

    private RecordingAnswer? Read(string[] words, IReadOnlyList<string> paths, CancellationToken cancellationToken)
    {
        using var ending = CancellationTokenSource.CreateLinkedTokenSource(cancellationToken);
        ending.CancelAfter(timeLimit ?? RecordingAnswer.TimeLimit);
        if (cancellationToken.IsCancellationRequested || paths.Any(path => path.Contains('"')))
            return null;
        try
        {
            using var job = CreateJob();
            using var pipe = new AnonymousPipeServerStream(PipeDirection.In, HandleInheritability.Inheritable);
            var start = new EngineProcessStart(tool, Path.GetDirectoryName(tool)!, "", [.. words, .. paths.Select(path => "\"" + path + "\"")], []);
            using var process = NativeEngineStart.Start(start, pipe, hostedServer: false, out _, job);
            pipe.DisposeLocalCopyOfClientHandle();
            // Ending the job closes the pipe's other end, which ends the reading below.
            using var stop = ending.Token.Register(() => TerminateJobObject(job, 2));
            // The answer can be larger than a pipe holds, so it is read while the program runs.
            var output = new MemoryStream();
            var chunk = new byte[1 << 16];
            for (int count; (count = pipe.Read(chunk, 0, chunk.Length)) > 0;)
            {
                output.Write(chunk, 0, count);
                if (output.Length > RecordingAnswer.SizeLimit)
                    return null;
            }
            // It can close its output and still not end.
            while (WaitForSingleObject(process, 50) == WaitTimeout)
                if (ending.IsCancellationRequested)
                    return null;
            return !ending.IsCancellationRequested && GetExitCodeProcess(process, out int status) ? new(output.ToArray(), status) : null;
        }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException or Win32Exception or LaunchPlanException or ArgumentException) { return null; }
    }

    private const uint WaitTimeout = 0x102;
    private const uint KillOnJobClose = 0x2000;

    private static SafeFileHandle CreateJob()
    {
        var job = CreateJobObject(0, null);
        var limits = new ExtendedLimits { Flags = KillOnJobClose };
        if (job.IsInvalid || !SetInformationJobObject(job, 9, ref limits, Marshal.SizeOf<ExtendedLimits>()))
        {
            var error = NativeEngineStart.LastError("Windows could not prepare the recording reader.");
            job.Dispose();
            throw error;
        }
        return job;
    }

    // JOBOBJECT_EXTENDED_LIMIT_INFORMATION
    [StructLayout(LayoutKind.Sequential)]
    private struct ExtendedLimits
    {
        internal long ProcessTime, JobTime;
        internal uint Flags;
        internal nuint MinimumWorkingSet, MaximumWorkingSet;
        internal uint ActiveProcesses;
        internal nuint Affinity;
        internal uint PriorityClass, SchedulingClass;
        internal ulong ReadOperations, WriteOperations, OtherOperations, ReadBytes, WriteBytes, OtherBytes;
        internal nuint ProcessMemory, JobMemory, PeakProcessMemory, PeakJobMemory;
    }

    [DllImport("kernel32.dll", EntryPoint = "CreateJobObjectW", ExactSpelling = true, CharSet = CharSet.Unicode, SetLastError = true)]
    private static extern SafeFileHandle CreateJobObject(nint security, string? name);

    [DllImport("kernel32.dll", SetLastError = true)]
    [return: MarshalAs(UnmanagedType.Bool)]
    private static extern bool SetInformationJobObject(SafeFileHandle job, int kind, ref ExtendedLimits limits, int size);

    [DllImport("kernel32.dll", SetLastError = true)]
    [return: MarshalAs(UnmanagedType.Bool)]
    private static extern bool TerminateJobObject(SafeFileHandle job, uint status);

    [DllImport("kernel32.dll")]
    private static extern uint WaitForSingleObject(SafeProcessHandle process, uint milliseconds);

    [DllImport("kernel32.dll", SetLastError = true)]
    [return: MarshalAs(UnmanagedType.Bool)]
    private static extern bool GetExitCodeProcess(SafeProcessHandle process, out int status);
}
