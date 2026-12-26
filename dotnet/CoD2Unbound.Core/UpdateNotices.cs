using System.Collections.Immutable;
using System.Globalization;
using System.Text.Json;

namespace CoD2Unbound.Core;

/// <summary>
/// The update words Home and Settings › Updates share, after the launcher's own update and after one that
/// couldn't be installed because a hosted server didn't stop. The Mac launcher's <c>UpdateWords</c> says the same;
/// tests/launcher/core_parity.sh holds the two to the same strings.
/// </summary>
public static class UpdateWords
{
    public static string Updated(string version) => $"Updated to CoD2 Unbound {version}";
    /// <summary>With no update to show. An earlier opening's check says nothing about today.</summary>
    public static string Standing(string version, bool wasChecked) => $"CoD2 Unbound {version}" + (wasChecked ? " is up to date" : "");

    public static string? StillStopped(IReadOnlyList<string> names) => names.Count switch
    {
        0 => null,
        1 => names[0].Length == 0 ? "Your server is still stopped." : $"“{names[0]}” is still stopped.",
        _ => $"Your {Count(names.Count)} servers are still stopped."
    };

    public static string UpdatedLine(string version, IReadOnlyList<string> stopped) =>
        StillStopped(stopped) is { } sentence ? Updated(version) + ". " + sentence : Updated(version);

    public static string StartServers(int count) => count == 1 ? "Start Server" : "Start Servers";
    public static string Before(string version) => $"You had {version} before.";
    public static string UpdatedDetail(string before, string checkedLine) => Before(before) + " " + checkedLine;
    public const string InstallFailed = "Couldn’t install the update";
    public static string Unchanged(string version) => $"You still have {version}, unchanged.";

    public static string DidNotStop(IReadOnlyList<string> names)
    {
        const string after = "so nothing was installed. Try again, or stop";
        if (names.Count == 1)
            return names[0].Length == 0 ? $"Your server didn’t stop in time, {after} it in Servers › Hosting first."
                : $"“{names[0]}” didn’t stop in time, {after} it in Servers › Hosting first.";
        return $"Your {Count(names.Count)} servers didn’t stop in time, {after} them in Servers › Hosting first.";
    }

    /// <summary>Install asked for the list again, and the version is gone from it.</summary>
    public static string Withdrawn(string version) =>
        $"Version {version} is no longer offered, so nothing was installed. Your current version keeps working.";

    public const string WhatsNew = "What’s New";
    public const string Dismiss = "Dismiss";
    public const string Details = "Details";
    public const string CheckNow = "Check Now";
    public const string TryAgain = "Try Again";

    private static string Count(int count) => count.ToString(CultureInfo.InvariantCulture);
}

/// <summary>
/// What the version before keeps for the first opening after the launcher's own update, in the Mac's
/// launcher-update.json shape: <c>{"from": "0.5.1", "to": "0.5.2", "stoppedServers": ["id", …]}</c>.
/// Write it once the new version is in place; read it and remove it at the next opening.
/// </summary>
public sealed record UpdateInstalledRecord(string From, string To, ImmutableArray<string> StoppedServers)
{
    public const string FileName = "launcher-update.json";
    private const int Limit = 64 * 1024;

    /// <summary>Whether the record belongs to this opening: it names this version (the release number or the build's own).</summary>
    public bool AppliesTo(string version, string release) =>
        From.Length > 0 && To.Length > 0 && (To == version || To == release) && From != To;

    public byte[] Serialize()
    {
        using var output = new MemoryStream();
        using (var writer = new Utf8JsonWriter(output))
        {
            writer.WriteStartObject();
            writer.WriteString("from", From);
            writer.WriteString("to", To);
            writer.WriteStartArray("stoppedServers");
            foreach (string id in StoppedServers.IsDefault ? [] : StoppedServers)
                writer.WriteStringValue(id);
            writer.WriteEndArray();
            writer.WriteEndObject();
        }
        return output.ToArray();
    }

    /// <summary>The record in <paramref name="bytes"/>, or null when it can't be read. A missing or unreadable
    /// server list reads as none.</summary>
    public static UpdateInstalledRecord? Parse(ReadOnlySpan<byte> bytes)
    {
        if (bytes.Length > Limit)
            return null;
        try
        {
            using var document = JsonDocument.Parse(bytes.ToArray());
            var root = document.RootElement;
            if (root.ValueKind != JsonValueKind.Object ||
                !root.TryGetProperty("from", out var from) || from.ValueKind != JsonValueKind.String ||
                !root.TryGetProperty("to", out var to) || to.ValueKind != JsonValueKind.String)
                return null;
            var stopped = ImmutableArray<string>.Empty;
            if (root.TryGetProperty("stoppedServers", out var list) && list.ValueKind == JsonValueKind.Array &&
                list.EnumerateArray().All(item => item.ValueKind == JsonValueKind.String))
                stopped = [.. list.EnumerateArray().Select(item => item.GetString()!)];
            return new(from.GetString()!, to.GetString()!, stopped);
        }
        catch (JsonException) { return null; }
    }
}

/// <summary>
/// The first opening after the launcher's own update: Home's line (“Updated to CoD2 Unbound 0.5.2”, with the
/// servers the update stopped and Start Server(s)), and Settings › Updates' title and second line for the rest of
/// the opening. Home shows it until Dismiss, What's New or Start Server(s); never after a first install.
/// </summary>
public sealed record UpdateInstalledNotice(string Version, string PreviousVersion)
{
    /// <summary>Names of the hosted servers the update stopped that are still stopped, in the Hosting list's order.</summary>
    public ImmutableArray<string> StoppedServerNames { get; init; } = [];

    /// <summary>The notice a record left for this version, or null (no record, or one for another version).</summary>
    public static UpdateInstalledNotice? From(UpdateInstalledRecord? record, string version, string release) =>
        record is not null && record.AppliesTo(version, release) ? new(record.To, record.From) : null;

    /// <summary>The same notice with the stopped servers still stopped now (a server started again drops out).</summary>
    public UpdateInstalledNotice WithStopped(IEnumerable<string> names) => this with { StoppedServerNames = [.. names.Select(QuakeColors.Plain)] };

    public string Title => UpdateWords.Updated(Version);
    public string? StillStopped => UpdateWords.StillStopped(StoppedServerNames);
    /// <summary>Home's whole line.</summary>
    public string HomeText => UpdateWords.UpdatedLine(Version, StoppedServerNames);
    /// <summary>Start Server or Start Servers, beside What's New; null when no server is still stopped.</summary>
    public string? StartServersTitle => StoppedServerNames.IsEmpty ? null : UpdateWords.StartServers(StoppedServerNames.Length);
    public string WhatsNewTitle => UpdateWords.WhatsNew;
    public string DismissTitle => UpdateWords.Dismiss;
    /// <summary>Settings › Updates: the card's title, with What's New and Check Now.</summary>
    public string SettingsTitle => Title;
    public string PreviousLine => UpdateWords.Before(PreviousVersion);
    /// <summary>The card's second line: the version before, then the existing last-checked line
    /// (“Last checked today at 09:12.” or “Not checked yet.”).</summary>
    public string SettingsDetail(string checkedLine) => UpdateWords.UpdatedDetail(PreviousVersion, checkedLine);
    public string CheckNowTitle => UpdateWords.CheckNow;

    /// <summary>Whether Settings › Updates shows the notice in <paramref name="state"/>: not while a check or an install
    /// runs, after a failure, or once a check found a newer release (that replaces it).</summary>
    public static bool ShownIn(LauncherUpdateState state) =>
        state.Phase is UpdatePhase.Idle or UpdatePhase.Installed && state.Issue == UpdateIssue.None &&
        state.FailedStage is null && state.Offer is null && state.AvailableVersion is null;
}

/// <summary>
/// An install that stopped because servers the player agreed to stop were still running: the card's pair
/// “Couldn’t install the update” / “You still have 0.5.1, unchanged.” with Try Again, the reason banner, and Home's
/// line (the title alone, with Details opening Settings › Updates).
/// </summary>
public sealed record UpdateStopFailure(string CurrentVersion, ImmutableArray<string> ServerNames)
{
    public string Title => UpdateWords.InstallFailed;
    public string Detail => UpdateWords.Unchanged(CurrentVersion);
    public string Reason => UpdateWords.DidNotStop(ServerNames.IsDefault ? [] : ServerNames);
    public string TryAgainTitle => UpdateWords.TryAgain;
    public string HomeText => Title;
    public string DetailsTitle => UpdateWords.Details;
}
