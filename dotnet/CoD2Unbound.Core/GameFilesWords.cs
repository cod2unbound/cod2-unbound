using System.Collections.Immutable;
using System.Globalization;

namespace CoD2Unbound.Core;

/// <summary>Every sentence about the game files, for Setup, Settings › Game Data and Home. File names carry a forward
/// slash, as the core and its fixtures do; the views show them the Windows way (<see cref="Shown"/>).</summary>
public static class GameFilesWords
{
    private const string Newest = "main/iw_15.iwd";
    /// <summary>The most files a sentence names; with more missing, the folder is probably the wrong one.</summary>
    public const int Named = 5;

    public const string FoundNote = "Used where it is. Nothing is copied or changed. Configs, demos and screenshots get their own folder. " +
        "The files are checked in the background; you can go on.";

    public static string Shown(string text) => text.Replace("main/", @"main\", StringComparison.OrdinalIgnoreCase);

    internal static string List(ImmutableArray<string> names) =>
        names.Length > Named ? string.Join(", ", names.Take(Named)) + $" and {Text(names.Length - Named)} more"
        : names.Length > 1 ? string.Join(", ", names.SkipLast(1)) + " and " + names[^1]
        : names.FirstOrDefault() ?? "";

    private static readonly string[] Numbers =
        ["no", "one", "two", "three", "four", "five", "six", "seven", "eight", "nine", "ten", "eleven", "twelve"];
    private static string Number(int count) => count < Numbers.Length ? Numbers[count] : Text(count);
    private static string Text(int count) => count.ToString(CultureInfo.InvariantCulture);

    // Setup

    /// <summary>The row under the folder for a folder that can't be used yet.</summary>
    public static string Row(GameFilesLook look)
    {
        if (!look.Missing.IsEmpty)
            return $"{Text(16 - look.Missing.Length)} of 16 game archives found";
        // Localised archives aren't among the sixteen.
        bool outside = look.Damaged.Any(name => !name.StartsWith("main/iw_", StringComparison.OrdinalIgnoreCase));
        return "All 16 game archives present, " + (outside
            ? $"{Text(look.Damaged.Length)} {(look.Damaged.Length == 1 ? "file" : "files")} incomplete"
            : $"{Number(look.Damaged.Length)} of them incomplete");
    }

    /// <summary>Why the folder can't be used yet, and what to do; null when the quick look found nothing wrong.</summary>
    public static string? Problem(GameFilesLook look)
    {
        if (look.Missing.Length > Named)
            return $"This folder is missing {look.Missing[0]} and {Text(look.Missing.Length - 1)} more game archives. " +
                "Choose the Call of Duty 2 folder itself, the one that contains “main” with iw_00.iwd through iw_15.iwd.";
        if (look.Missing is [Newest])
            return $"This is an older version of the game: {Newest} comes with the 1.3 update. " +
                "Install the official 1.3 update, or let Steam verify the game, then check again.";
        if (!look.Missing.IsEmpty)
        {
            bool one = look.Missing.Length == 1;
            return $"{(one ? "This file is" : "These files are")} missing: {List(look.Missing)}. " +
                $"Copy {(one ? "it" : "them")} from your disc or let Steam verify the game, then check again.{NewestNote(look.Missing)}";
        }
        if (look.Damaged.IsEmpty)
            return null;
        if (look.Damaged.Length == 1 && HasNewest(look.Damaged))
            return $"{DamagedNames(look.Damaged)}, and the game can’t start without it. " +
                "Install the official 1.3 update again, or let Steam verify the game, then check again.";
        string them = look.Damaged.Length == 1 ? "it" : "them";
        return $"{DamagedNames(look.Damaged)}, and the game can’t start without {them}. " +
            $"Copy {them} again from your disc or let Steam verify the game, then check again.{NewestNote(look.Damaged)}";
    }

    // The last archive came with the updates of 2006: a disc of 2005 doesn't have it.
    private static bool HasNewest(ImmutableArray<string> names) => names.Contains(Newest, StringComparer.OrdinalIgnoreCase);
    private static string NewestNote(ImmutableArray<string> names) =>
        HasNewest(names) ? $" {Newest} comes with the official 1.3 update, not the disc." : "";
    private static string DamagedNames(ImmutableArray<string> names) =>
        List(names) + (names.Length == 1 ? " is damaged or wasn’t copied completely" : " are damaged or weren’t copied completely");

    // Settings › Game Data

    internal static string About(long bytes) => bytes >= 950_000_000
        ? FormattableString.Invariant($"about {(bytes + 500_000_000) / 1_000_000_000} GB")
        : FormattableString.Invariant($"about {Math.Max(1, (bytes + 500_000) / 1_000_000)} MB");

    // The part done is rounded down, so the last file never reads as finished before it is.
    private static string Amount(GameFilesProgress progress) => $"{Tenths(progress.Done)} of {Tenths(progress.Total + 50_000_000)} GB";
    private static string Tenths(long bytes) => FormattableString.Invariant($"{bytes / 1_000_000_000}.{bytes % 1_000_000_000 / 100_000_000}");

    public static string NeverChecked(long? bytes) => bytes is > 0
        ? $"Not checked yet. The check reads every file, {About(bytes.Value)}, and usually takes about a minute." : "Not checked yet.";
    public static string Checking(GameFilesProgress progress) =>
        $"Checking {progress.File} · {Amount(progress)}. You can go on using CoD2 Unbound.";
    public static string Waiting(GameFilesProgress progress) => $"Waits while the game runs · {Amount(progress)}.";
    /// <summary>Why the last check gave no answer.</summary>
    public static string Stopped(GameFilesStopped stopped) => "The check stopped: " + stopped.Why switch
    {
        GameFilesStop.File => $"{stopped.File} couldn’t be read. Verify again; if it stops there again, copy that file again.",
        GameFilesStop.Folder => "the game folder couldn’t be read. Connect its drive, then verify again.",
        _ => "the game files changed while it ran. Verify again."
    };
    public static string Checked(int damaged, string when) => (damaged == 0 ? "Every file is complete. " : "") + $"Checked on {when}.";
    public static string Status(int damaged) => damaged == 0 ? "Complete" : $"{Text(damaged)} damaged";
    public static string BannerTitle(ImmutableArray<string> names) => DamagedNames(names) + ".";
    public static string BannerText(ImmutableArray<string> names) =>
        "From Steam: open the game’s Properties › Installed Files there and choose Verify integrity of game files. " +
        $"From a disc: {FromDisc(names)}. Then verify here once more. CoD2 Unbound never changes these files.";

    private static string FromDisc(ImmutableArray<string> names)
    {
        const string update = "install the official 1.3 update again";
        if (HasNewest(names))
            return names.Length == 1 ? update : $"copy the files again, and {update} for {Newest}";
        // Some localised archives numbered 11 date from the updates too.
        string? localized = names.FirstOrDefault(name => name.StartsWith("main/localized_", StringComparison.OrdinalIgnoreCase) &&
            name.EndsWith("_iw11.iwd", StringComparison.OrdinalIgnoreCase));
        if (names.Length == 1)
            return localized is null ? "copy the file again" : $"copy it again, or {update} if it isn’t on the disc";
        return $"copy the {Number(names.Length)} files again" + (localized is null ? "" : $", or {update} for {localized} if it isn’t on the disc");
    }

    // Home

    public static string Attention(int damaged) => damaged == 1 ? "1 game file is damaged" : $"{Text(damaged)} game files are damaged";
    public const string AttentionFix = "Open Game Data settings";
}
