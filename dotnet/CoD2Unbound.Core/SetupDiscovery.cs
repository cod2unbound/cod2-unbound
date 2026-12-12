using System.Collections.Immutable;
using System.Globalization;
using System.Text.RegularExpressions;

namespace CoD2Unbound.Core;

public static partial class SetupDiscovery
{
    public static ImmutableArray<GameInstallation> Complete(IGameFiles files, string? preferred,
        IEnumerable<GameInstallation> installations, Func<string, bool>? unfinishedSteam = null) =>
        [.. installations.Where(copy => GameSettings.SafeEngineText(copy.DataPath) &&
                Inspect(files, copy.DataPath, unfinishedSteam).State == SetupDataState.Found)
            .DistinctBy(copy => copy.DataPath, StringComparer.OrdinalIgnoreCase)
            .OrderByDescending(copy => string.Equals(copy.DataPath, preferred, StringComparison.OrdinalIgnoreCase))];

    public static async Task<GameInstallation> WaitForSteamAsync(IGameFiles files,
        Func<CancellationToken, ValueTask<ImmutableArray<GameInstallation>>> discover,
        TimeSpan interval, CancellationToken cancellationToken, Func<string, bool>? unfinishedSteam = null)
    {
        while (true)
        {
            cancellationToken.ThrowIfCancellationRequested();
            var copies = await discover(cancellationToken).ConfigureAwait(false);
            if (Complete(files, null, copies.Where(copy => copy.Source == GameInstallSource.Steam), unfinishedSteam)
                    .FirstOrDefault() is { } ready)
                return ready;
            await Task.Delay(interval, cancellationToken).ConfigureAwait(false);
        }
    }

    public static SetupDataChoice Inspect(IGameFiles files, string path, Func<string, bool>? unfinishedSteam = null)
    {
        var empty = new GameArchiveSurvey(0, GameArchives.Required);
        if (string.IsNullOrWhiteSpace(path))
            return new(path, SetupDataState.Missing, empty, null);
        if (unfinishedSteam?.Invoke(path) == true)
            return new(path, SetupDataState.UnfinishedSteam, empty, SetupSession.SteamUnfinishedMessage);
        var survey = GameArchives.Survey(files, path);
        if (survey.IsComplete)
            return new(path, SetupDataState.Found, survey, null);
        int more = survey.Missing.Length - 1;
        string missing = more > 0 ? $"{survey.Missing[0]} and {more} more game archive{(more == 1 ? "" : "s")}" : survey.Missing[0];
        return new(path, SetupDataState.Damaged, survey, $"This folder is missing {missing}. " +
            "Choose the Call of Duty 2 folder itself, the one that contains “main” with iw_00.iwd through iw_15.iwd.");
    }

    public static IEnumerable<string> SteamLibraryPaths(string vdf) =>
        LibraryPath().Matches(vdf).Select(match => match.Groups[1].Value.Replace(@"\\", @"\", StringComparison.Ordinal));

    public static string? SteamInstallDirectory(string manifest)
    {
        string directory = InstallDirectory().Match(manifest).Groups[1].Value;
        return MediaName.SafeComponent(directory) ? directory : null;
    }

    public static bool SteamDownloadPending(string manifest)
    {
        const ulong fullyInstalled = 4;
        const ulong transferInProgress = 256 | 512 | 1024 | 524288 | 1048576 | 2097152 | 4194304;
        var fields = SteamProgressFields().Matches(manifest)
            .ToLookup(match => match.Groups[1].Value, match => match.Groups[2].Value, StringComparer.OrdinalIgnoreCase);
        ulong? Number(string name) =>
            ulong.TryParse(fields[name].FirstOrDefault(), NumberStyles.None, CultureInfo.InvariantCulture, out ulong value) ? value : null;

        ulong flags = Number("StateFlags") ?? 0;
        return (flags & fullyInstalled) == 0 && ((flags & transferInProgress) != 0 ||
            Number("BytesDownloaded") < Number("BytesToDownload"));
    }

    public static string? VirtualStoreCopy(string localAppData, string install)
    {
        // VirtualStore mirrors the path below a local drive root, without the drive letter.
        if (localAppData.Length == 0 || install.Length < 4 || !char.IsAsciiLetter(install[0]) ||
            install[1] != ':' || install[2] != '\\')
            return null;
        return localAppData.TrimEnd('\\') + @"\VirtualStore\" + install[3..];
    }

    [GeneratedRegex("""(?m)^\s*"(?:path|[0-9]+)"\s+"([^"\r\n]+)"[ \t]*\r?$""",
        RegexOptions.IgnoreCase | RegexOptions.CultureInvariant, 250)]
    private static partial Regex LibraryPath();

    [GeneratedRegex("""(?m)^\s*"installdir"\s+"([^"\r\n]+)"[ \t]*\r?$""",
        RegexOptions.IgnoreCase | RegexOptions.CultureInvariant, 250)]
    private static partial Regex InstallDirectory();

    [GeneratedRegex("""(?m)^\s*"(StateFlags|BytesToDownload|BytesDownloaded)"[ \t]+"([0-9]+)"[ \t]*\r?$""",
        RegexOptions.IgnoreCase | RegexOptions.CultureInvariant, 250)]
    private static partial Regex SteamProgressFields();
}
