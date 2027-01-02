using System.Globalization;
using System.Runtime.InteropServices;
using CoD2Unbound.Core;
using Microsoft.Win32;

namespace CoD2Unbound.Windows.Platform;

internal sealed partial class WindowsLauncherSession
{
    internal const string IncludedVersions = "CoD2x " + Cod2xFiles.Version + " · Original 1.3";

    internal string Build => typeof(WindowsLauncherSession).Assembly.GetName().Version is { Revision: > 0 } number
        ? number.Revision.ToString(CultureInfo.InvariantCulture) : "";

    private async Task<ProblemReportPrivacy> ReadReportPrivacyAsync() =>
        new(Environment.GetFolderPath(Environment.SpecialFolder.UserProfile),
            Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),
            [.. WindowsReportFacts.PrivateNames(), await ReadRawPlayerNameAsync() ?? ""]);

    /// What Save Problem Report… can't read from a file, as it is now. The CD key itself is never read for it.
    internal async Task<ProblemReportInput> ReadProblemReportInputAsync()
    {
        // The report says what the settings file holds; one that can't be written now doesn't stop it.
        try { await Settings.FlushAsync(); }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException) { }
        string details = (await ReadProblemReportAsync()).Details;
        if (LastProblem is { } problem)
            details += "\n" + problem;
        return new(HomePath, new(Environment.GetFolderPath(Environment.SpecialFolder.UserProfile), Environment.UserName, Environment.MachineName),
            Setup.DataPath, details, Setup.HasStoredKey);
    }

    internal async Task<ProblemReport> ReadProblemReportAsync()
    {
        var privacy = await ReadReportPrivacyAsync();
        var profile = await ReadLoadoutAsync();
        var settings = Settings.Working;
        return await Task.Run(() =>
        {
            var displays = WindowsDisplayInventory.ReadForGame();
            var display = WindowsDisplays.ForLoadout(displays, settings.WindowsMonitor, profile?.RequestedMonitor);
            string requested = profile?.RequestedResolution ?? settings.Resolution;
            string resolution = WindowsDisplays.Adjustment(requested, display)?.ToString() ?? requested;
            string[] adapters = [.. WindowsGraphicsFacts.AdapterNames().Concat(displays.Select(item => item.Adapter))
                .Where(name => !string.IsNullOrWhiteSpace(name)).Distinct(StringComparer.OrdinalIgnoreCase)];
            return ProblemReport.Create(Version, Build, IncludedVersions, ReportWindowsVersion(), WindowsDisplays.GraphicsName(Renderer),
                $"{LauncherText.Resolution(resolution)} {WindowsDisplays.ModeName(settings.Fullscreen)}",
                adapters.Length == 0 ? "Unavailable" : string.Join(" · ", adapters),
                string.IsNullOrWhiteSpace(display?.Adapter) ? "Unavailable" : display.Adapter, privacy);
        });
    }

    private static string ReportWindowsVersion()
    {
        string architecture = RuntimeInformation.OSArchitecture == Architecture.X64 ? "x64" :
            $"{RuntimeInformation.OSArchitecture.ToString().ToLowerInvariant()} · {RuntimeInformation.ProcessArchitecture.ToString().ToLowerInvariant()} launcher";
        if (WindowsVersion.ForceWindows10)
            return $"Windows 10 22H2 (19045) · {architecture}";
        return FormattableString.Invariant($"{ShortWindowsVersion()} ({Environment.OSVersion.Version.Build}) · {architecture}");
    }

    /// <summary>"Windows 11 24H2": the Windows line of the graphics start details.</summary>
    internal static string ShortWindowsVersion()
    {
        if (WindowsVersion.ForceWindows10)
            return "Windows 10 22H2";
        string edition = WindowsVersion.IsWindows11OrLater ? "Windows 11" : "Windows 10";
        string? release = null;
        try
        {
            release = Registry.GetValue(@"HKEY_LOCAL_MACHINE\SOFTWARE\Microsoft\Windows NT\CurrentVersion",
                "DisplayVersion", null) as string;
        }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException or System.Security.SecurityException) { }
        if (release is { Length: 4 } && char.IsAsciiDigit(release[0]) && char.IsAsciiDigit(release[1]) &&
            release[2] is 'H' or 'h' && char.IsAsciiDigit(release[3]))
            edition += " " + release;
        return edition;
    }
}
