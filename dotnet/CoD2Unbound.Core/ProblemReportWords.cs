using System.Collections.Immutable;
using System.Globalization;

namespace CoD2Unbound.Core;

/// <summary>Which launcher's words: the two differ only where the platforms do.</summary>
public enum ProblemReportPlatform
{
    Windows,
    Mac
}

public sealed record ProblemReportRow(string Title, string Detail);

/// <summary>How many lines were blanked, by kind. A line can count under more than one.</summary>
public sealed record ProblemReportBlanked(int LeftOut = 0, int Passwords = 0, int Names = 0, int Accounts = 0, int Addresses = 0);

/// <summary>What about-this-report.txt lists: paths inside the ZIP, with '/'.</summary>
public sealed record ProblemReportContents(ProblemReportBlanked Blanked, ImmutableArray<string> Files)
{
    /// <summary>Logs over the limit, of which only the end went in.</summary>
    public ImmutableArray<string> Shortened { get; init; } = [];
    public ImmutableArray<string> Unread { get; init; } = [];
    /// <summary>Left out because something in them still looked like a CD key.</summary>
    public ImmutableArray<string> Withheld { get; init; } = [];
}

/// <summary>
/// Every word of Save Problem Report…: the sheet's states, the failure reasons, the file name and
/// about-this-report.txt. The Mac launcher's <c>ProblemReportWords</c> says the same;
/// tests/launcher/core_parity.sh holds the Mac's slots to the same strings, and the core's tests hold Windows' own.
/// </summary>
public static class ProblemReportWords
{
    public const string Action = "Save Problem Report…";
    public const string Title = "Save a problem report";
    public const string Message = "One file for whoever is helping you. CoD2 Unbound sends it nowhere; you choose who gets it.";
    public const string InTitle = "What goes in";
    public const string OutTitle = "Left out or blanked";
    public const string Save = "Save…";

    /// <summary><paramref name="release"/> is “CoD2 Unbound 0.5.2 (512)”. <paramref name="system"/> is “macOS 27.0”;
    /// Windows' row doesn't name it.</summary>
    public static ImmutableArray<ProblemReportRow> InRows(ProblemReportPlatform platform, string release, string system)
    {
        bool mac = platform == ProblemReportPlatform.Mac;
        return
        [
            new("Logs", mac ? "The game’s last 10 sessions, what led up to its last 5 errors, crashes or freezes, your hosted servers’ last sessions, and any crash or freeze reports."
                : "The game’s last 10 sessions, what led up to its last 5 errors, crashes or freezes, your hosted servers’ last sessions, crash reports and the launcher’s update logs."),
            new("Settings", "Launcher settings, each loadout’s game config, and the settings of servers you host."),
            new("Graphics", mac ? "Metal or OpenGL, render scale, whether the shaders are original or approximate, and your display."
                : "Direct3D 9 or DirectX 7, your graphics adapters and display, and the game’s last graphics start record."),
            new("Game files", "Checked as you save: which of the 16 game archives are there, and their sizes."),
            new("Versions", mac ? $"{release}, both game versions, {system} and your Mac’s model."
                : $"{release}, both game versions and your Windows version.")
        ];
    }

    public static ImmutableArray<ProblemReportRow> OutRows(ProblemReportPlatform platform) =>
    [
        new("CD key", "Never read. A line that looks like a key is left out."),
        new("Passwords", "Server passwords, and the join and admin passwords of servers you host, are blanked."),
        new("Your name", platform == ProblemReportPlatform.Mac
            ? "Your Mac account name in folder paths becomes ~, and your name in the game is blanked."
            : "Your Windows user name in folder paths, and your name in the game, are blanked.")
    ];

    public const string StaysIn = "Stays in: the names of servers you joined, and other players’ names and chat in the logs. Addresses in the logs are blanked.";

    public const string SavingTitle = "Saving the problem report…";
    public const string SavingMessage = "Gathering the logs and settings, then checking the saved file. This takes a few seconds.";
    /// <summary>The steps under the progress bar, in order.</summary>
    public static ImmutableArray<string> Steps { get; } =
        ["Gathering the logs", "Gathering the settings", "Blanking passwords and names in the logs", "Saving the file", "Checking the saved file"];
    public static string Step(int index) => FormattableString.Invariant($"{Steps[index]} · {index + 1} of {Steps.Length}");

    public const string SavedTitle = "Problem report saved";
    /// <summary><paramref name="folder"/> is null on the Desktop. <paramref name="size"/> is <c>MediaFacts.SizeLabel</c>'s, such as “1.8 MB”.</summary>
    public static string Saved(string? folder, string size) =>
        (folder is null ? "It’s on your Desktop" : $"It’s in “{folder}”") +
        $", {size}. Give it to whoever is helping you, for example as an attachment to a message.";
    public static string Show(ProblemReportPlatform platform) => platform == ProblemReportPlatform.Mac ? "Show in Finder" : "Show in Folder";
    public const string Done = "Done";

    public const string FailedTitle = "The problem report couldn’t be saved";
    public const string TryAgain = "Try Again…";
    /// <summary><paramref name="volume"/> is the disk's name on the Mac and “drive C:” on Windows.</summary>
    public static string NoSpace(ProblemReportPlatform platform, string volume, long bytes)
    {
        string place = platform == ProblemReportPlatform.Mac ? $"“{volume}”" : volume;
        long megabytes = Math.Max(1, (bytes + 999_999) / 1_000_000);
        return FormattableString.Invariant($"There isn’t enough space on {place}. Free up {megabytes} MB, or choose another place.");
    }
    public static string CannotWrite(string folder) => $"CoD2 Unbound can’t save in “{folder}”. Choose another place, such as your Desktop.";
    public const string CheckFailed = "The saved file didn’t read back correctly, so it was removed. Try again, or choose another place.";

    /// <summary>Report a Problem's row that offers this file.</summary>
    public const string RowTitle = "Logs and settings";
    public const string RowDetail = "Save a problem report, then attach the file to the issue.";

    /// <summary>“2026-12-19 14.02”, from a time in the player's own time zone: a colon can't be in a file name.</summary>
    public static string Stamp(DateTimeOffset time) => time.ToString("yyyy-MM-dd HH.mm", CultureInfo.InvariantCulture);
    public static string FileName(string stamp) => $"CoD2 Unbound problem report {stamp}.zip";

    public const string AboutName = "about-this-report.txt";
    /// <summary>The text of <see cref="AboutName"/>, with '\n' line ends.</summary>
    public static string About(ProblemReportPlatform platform, string stamp, string release, string system, ProblemReportContents contents)
    {
        var lines = new List<string> { $"CoD2 Unbound problem report, {stamp}", Message, "", InTitle };
        lines.AddRange(InRows(platform, release, system).Select(Row));
        lines.AddRange(["", OutTitle]);
        lines.AddRange(OutRows(platform).Select(Row));
        var counts = contents.Blanked;
        lines.AddRange(["", StaysIn, "", "Lines blanked in this report",
            Count("Left out, for a possible key, password or command line", counts.LeftOut), Count("Password blanked", counts.Passwords),
            Count("Your name in the game blanked", counts.Names), Count("Your account name in a folder path blanked", counts.Accounts),
            Count("Address blanked", counts.Addresses), "", "Files in this report"]);
        lines.AddRange(contents.Files);
        AddList("Only the end of these logs is in this report", contents.Shortened);
        AddList("Couldn’t be read", contents.Unread);
        AddList("Left out, because something in it still looked like a CD key", contents.Withheld);
        return string.Join('\n', lines) + "\n";

        static string Row(ProblemReportRow row) => $"{row.Title}: {row.Detail}";
        static string Count(string kind, int count) => FormattableString.Invariant($"{kind}: {count}");
        void AddList(string title, ImmutableArray<string> files)
        {
            if (files.IsEmpty)
                return;
            lines.AddRange(["", title]);
            lines.AddRange(files);
        }
    }
}
