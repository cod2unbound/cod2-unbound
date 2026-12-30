using System.Collections.Immutable;
using System.Globalization;
using System.Text;
using System.Text.RegularExpressions;

namespace CoD2Unbound.Core;

public static partial class SetupDiscovery
{
    // Reserve two slashes, the longest built-in directory and the longest original archive member.
    private const int MaximumDataPathBytes = 1023 - 2 - 23 - 70;
    private const string DataPathTooLong =
        "This folder’s path is too long for the game. Move or copy the Call of Duty 2 folder to a shorter path, such as your home folder.";

    // WinMain reads the selected folder from the UTF-8 command tail before binding the @data root.
    internal static string? DataPathProblem(string path) =>
        Encoding.UTF8.GetByteCount(path) > MaximumDataPathBytes ? DataPathTooLong : null;

    public static ImmutableArray<GameInstallation> Complete(IGameFiles files, string? preferred,
        IEnumerable<GameInstallation> installations, Func<string, bool>? unfinishedSteam = null,
        StringComparer? pathComparer = null)
    {
        // Linux can have distinct installations differing only in case.
        pathComparer ??= StringComparer.OrdinalIgnoreCase;
        return [.. installations.Where(copy => GameSettings.SafeEngineText(copy.DataPath) &&
                Inspect(files, copy.DataPath, unfinishedSteam).State == SetupDataState.Found)
            .DistinctBy(copy => copy.DataPath, pathComparer)
            .OrderByDescending(copy => pathComparer.Equals(copy.DataPath, preferred))];
    }

    public static GameInstallation? FirstCompleteOverlongCopy(IGameFiles files, IEnumerable<GameInstallation> installations,
        Func<string, bool>? unfinishedSteam = null) =>
        installations.FirstOrDefault(copy => DataPathProblem(copy.DataPath) is not null &&
            GameSettings.SafeEngineText(copy.DataPath) && unfinishedSteam?.Invoke(copy.DataPath) != true &&
            GameArchives.Survey(files, copy.DataPath).IsComplete);

    public static async Task<GameInstallation> WaitForSteamAsync(IGameFiles files,
        Func<CancellationToken, ValueTask<ImmutableArray<GameInstallation>>> discover,
        TimeSpan interval, CancellationToken cancellationToken, Func<string, bool>? unfinishedSteam = null)
    {
        while (true)
        {
            cancellationToken.ThrowIfCancellationRequested();
            var copies = (await discover(cancellationToken).ConfigureAwait(false))
                .Where(copy => copy.Source == GameInstallSource.Steam);
            if (Complete(files, null, copies, unfinishedSteam).FirstOrDefault() is { } ready)
                return ready;
            // End the watch with the path error once Steam has finished and Setup can show the folder.
            if (FirstCompleteOverlongCopy(files, copies, unfinishedSteam) is { } tooLong)
                return tooLong;
            await Task.Delay(interval, cancellationToken).ConfigureAwait(false);
        }
    }

    public static SetupDataChoice Inspect(IGameFiles files, string path, Func<string, bool>? unfinishedSteam = null) =>
        Inspect(files, path, unfinishedSteam, remembered: false);

    /// <summary>A completed setup can keep its folder when all of the archives are still present.</summary>
    public static SetupDataChoice InspectRemembered(IGameFiles files, string path, Func<string, bool>? unfinishedSteam = null) =>
        Inspect(files, path, unfinishedSteam, remembered: true);

    private static SetupDataChoice Inspect(IGameFiles files, string path, Func<string, bool>? unfinishedSteam, bool remembered)
    {
        var empty = new GameArchiveSurvey(0, GameArchives.Required);
        if (string.IsNullOrWhiteSpace(path))
            return new(path, SetupDataState.Missing, empty, null);
        if (DataPathProblem(path) is { } problem)
            return new(path, SetupDataState.PathTooLong, empty, problem);
        bool unfinished = unfinishedSteam?.Invoke(path) == true;
        if (unfinished && !remembered)
            return new(path, SetupDataState.UnfinishedSteam, empty, SetupSession.SteamUnfinishedMessage);
        var survey = GameArchives.Survey(files, path);
        if (survey.IsComplete)
            return new(path, SetupDataState.Found, survey, null);
        if (unfinished)
            return new(path, SetupDataState.UnfinishedSteam, survey, SetupSession.SteamUnfinishedMessage);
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
