using System.ComponentModel;
using System.Diagnostics;

namespace CoD2Unbound.Core;

/// A local controller in the installed app. Never search the game folder, user
/// PATH or current directory for a helper program.
internal sealed class CampaignProcess(string root, string data, string home, CampaignTiming? timing = null)
{
    internal static bool Enabled => CampaignAccess.Enabled(Environment.GetEnvironmentVariable(CampaignAccess.Switch));

    private static string ProgramName(string name) => OperatingSystem.IsWindows() ? name + ".exe" : name;
    private string Controller => Path.Join(root, "campaign", ProgramName("campaign"));

    private ProcessStartInfo StartInfo(string[] arguments)
    {
        var start = new ProcessStartInfo(Controller)
        {
            UseShellExecute = false, CreateNoWindow = true, WorkingDirectory = root,
            RedirectStandardInput = true, RedirectStandardOutput = true, RedirectStandardError = true
        };
        if (timing is { } display)
        {
            start.Environment["COD2_CAMPAIGN_MAXFPS"] = display.FrameLimit.ToString(System.Globalization.CultureInfo.InvariantCulture);
            start.Environment["COD2_CAMPAIGN_SWAP_INTERVAL"] = display.Sync ? "1" : "0";
        }
        if (OperatingSystem.IsLinux())
        {
            // The archive launcher already supplies SDL and the graphics libraries.
            string vm = Path.Join(root, "campaign");
            start.Environment.TryGetValue("LD_LIBRARY_PATH", out var libraries);
            start.Environment["LD_LIBRARY_PATH"] = string.IsNullOrEmpty(libraries) ? vm : vm + ":" + libraries;
        }
        foreach (string item in new[] { "--client", Path.Join(root, ProgramName("campaign_client")),
            "--data", data, "--output", Path.Join(home, "campaign") })
            start.ArgumentList.Add(item);
        foreach (string item in arguments) start.ArgumentList.Add(item);
        return start;
    }

    private async Task<(int ExitCode, byte[]? Reply)> RunAsync(string[] arguments, bool status)
    {
        if (!Enabled || !File.Exists(Controller))
            return (-1, null);
        try
        {
            using var child = Process.Start(StartInfo(arguments));
            if (child is null) return (-1, null);
            child.StandardInput.Close();
            var errors = child.StandardError.BaseStream.CopyToAsync(Stream.Null);
            var output = child.StandardOutput.BaseStream;
            byte[] reply = status ? new byte[65537] : [];
            int count = status ? await output.ReadAtLeastAsync(reply, reply.Length, throwOnEndOfStream: false) : 0;
            await Task.WhenAll(output.CopyToAsync(Stream.Null), errors, child.WaitForExitAsync());
            return (child.ExitCode, child.ExitCode == 0 ? reply[..count] : null);
        }
        catch (Exception error) when (error is IOException or Win32Exception or UnauthorizedAccessException)
        { return (-1, null); }
    }

    internal async Task<CampaignAccess> ReadAsync()
    {
        // Directory.Exists also returns false on access errors. Let the
        // controller distinguish those from a missing game or archive.
        if (string.IsNullOrEmpty(data)) return new("missing");
        return (await RunAsync(["--campaign", "status"], true)).Reply is { } bytes
            ? CampaignAccess.Read(bytes) : CampaignAccess.Unavailable;
    }

    internal async Task<string?> PlayAsync(string[] arguments) =>
        CampaignAccess.PlayProblem((await RunAsync(arguments, false)).ExitCode);
}
