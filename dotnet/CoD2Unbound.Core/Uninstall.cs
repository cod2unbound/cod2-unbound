using System.Globalization;
using System.Text;

namespace CoD2Unbound.Core;

/// <summary>Why something stayed when the player asked for it to go.</summary>
public enum UninstallReason { Link, Stayed, NoRecycleBin, ServerRunning, GameFolder, Passwords, CdKey }

public sealed record UninstallFailure(string Path, UninstallReason Reason);

/// <summary>What the uninstaller's step says. Reading it changes nothing.</summary>
/// <param name="GameFolder">The Call of Duty 2 folder in use, or empty when none was chosen.</param>
/// <param name="GameUnclear">It can't be told apart from the player's files, so they can't be moved.</param>
/// <param name="OtherGames">Copies of the game among the files that aren't the one in use. They stay.</param>
public sealed record UninstallFacts(string Folder, bool FolderThere, long Bytes, bool CdKeyThere, string GameFolder,
    IReadOnlyList<string> ServerFiles, bool ServerRunning, bool GameUnclear = false, IReadOnlyList<string>? OtherGames = null);

/// <summary>The recycler couldn't keep the item: a drive without a Recycle Bin, or not enough room in it.</summary>
/// <param name="settingsChanged">It has the room now, but Windows still goes by the settings from when the launcher opened.</param>
public sealed class NoRecycleBinException(bool settingsChanged = false) : IOException(settingsChanged
    ? "You changed the Recycle Bin’s settings. Quit CoD2 Unbound, open it again, then try once more."
    : Uninstall.Reason(UninstallReason.NoRecycleBin))
{
    public bool SettingsChanged => settingsChanged;
}

public interface IUninstallPlatform
{
    /// <summary>Moves one file or folder to the Recycle Bin, or throws and leaves it where it is.</summary>
    void Recycle(string path);
    bool CdKeyStored();
    void DeleteCdKey();
    void DeleteServerPasswords();
    /// <summary>A dedicated server runs that isn't the installed one: it may use the same folder.</summary>
    bool SeparateServerRuns();
    /// <summary>Where a path really leads, in Windows' own spelling: links, short names and other drive letters
    /// followed. Null when nothing is there; throws when Windows can't say.</summary>
    string? RealPath(string path);
}

/// <summary>Removes the player's files for the Windows uninstaller, which asks first. The folder is the one the
/// launcher uses, and nothing outside it is touched.</summary>
public static class Uninstall
{
    public const string FolderName = "CoD2 Unbound";

    /// <summary>What a server set up by hand from the server download leaves in the shared folder. The launcher keeps
    /// its own servers in <c>hosting</c> and makes none of these.</summary>
    private static readonly string[] ServerMarks = ["servers", "main/server.cfg", "main/console_mp_server.log"];

    /// <param name="folder">The launcher's folder: directly below the user's local app data.</param>
    public static UninstallFacts Read(string folder, IUninstallPlatform platform)
    {
        bool there = IsRealFolder(folder);
        var game = there ? FindGame(folder, platform) : new("", []);
        return new(folder, there, there ? Size(new DirectoryInfo(folder), game.Kept ?? []) : 0, platform.CdKeyStored(), game.Path,
            there ? [.. ServerMarks.Where(mark => Path.Exists(Path.Join(folder, mark))).Select(mark => mark.Replace('/', Path.DirectorySeparatorChar))] : [],
            platform.SeparateServerRuns(), game.Kept is null, game.Others);
    }

    /// <summary>Removes what was chosen and names what stayed. A second run finds only what is left.</summary>
    public static IReadOnlyList<UninstallFailure> Remove(string folder, bool files, bool cdKey, IUninstallPlatform platform)
    {
        var failures = new List<UninstallFailure>();
        if (files)
            RemoveFiles(folder, platform, failures);
        if (cdKey)
            Try("", UninstallReason.CdKey, platform.DeleteCdKey, failures);
        return failures;
    }

    private static void RemoveFiles(string folder, IUninstallPlatform platform, List<UninstallFailure> failures)
    {
        // Again now: the server can have started while the question was open.
        if (Path.Exists(folder) && platform.SeparateServerRuns())
        {
            failures.Add(new(folder, UninstallReason.ServerRunning));
            return;
        }
        if (IsLink(folder))
            failures.Add(new(folder, UninstallReason.Link));
        else if (IsRealFolder(folder))
        {
            if (FindGame(folder, platform).Kept is not { } kept)
            {
                failures.Add(new(folder, UninstallReason.GameFolder));
                return;
            }
            IReadOnlyList<string> pieces;
            try { pieces = Pieces(folder, kept); }
            catch (Exception error) when (error is IOException or UnauthorizedAccessException)
            {
                failures.Add(new(folder, UninstallReason.Stayed));
                pieces = [];
            }
            foreach (string piece in pieces)
                try { platform.Recycle(piece); }
                catch (NoRecycleBinException) { failures.Add(new(piece, UninstallReason.NoRecycleBin)); }
                catch (Exception error) when (error is IOException or UnauthorizedAccessException)
                {
                    failures.Add(new(piece, UninstallReason.Stayed));
                }
        }
        else if (Path.Exists(folder))
            failures.Add(new(folder, UninstallReason.Stayed));
        Try("", UninstallReason.Passwords, platform.DeleteServerPasswords, failures);
    }

    private static void Try(string path, UninstallReason reason, Action action, List<UninstallFailure> failures)
    {
        try { action(); }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException) { failures.Add(new(path, reason)); }
    }

    /// <summary>The folder whole, or everything around what is kept inside it.</summary>
    private static IReadOnlyList<string> Pieces(string folder, IReadOnlyList<string> kept)
    {
        if (kept.Any(path => Same(folder, path)))
            return [];
        if (!kept.Any(path => Holds(folder, path)))
            return [folder];
        return [.. Directory.EnumerateFileSystemEntries(folder).Order(StringComparer.Ordinal)
            .SelectMany(entry => IsLink(entry) ? [entry] : Pieces(entry, kept))];
    }

    private static bool Same(string a, string b) =>
        string.Equals(Path.TrimEndingDirectorySeparator(a), Path.TrimEndingDirectorySeparator(b), StringComparison.OrdinalIgnoreCase);

    private static bool Holds(string folder, string path) => Same(folder, path) ||
        path.StartsWith(Path.TrimEndingDirectorySeparator(folder) + Path.DirectorySeparatorChar, StringComparison.OrdinalIgnoreCase);

    /// <summary>True when <paramref name="path"/> leads to one of <paramref name="folders"/> or into it, by a link or in
    /// another spelling too. A path Windows can't follow is taken as it is written.</summary>
    public static bool Leads(string path, IEnumerable<string> folders, Func<string, string?> realPath)
    {
        string[] places = [path, Real(path) ?? NearestRealPath(path, Real)];
        return folders.Any(folder => new[] { folder, Real(folder) ?? folder }.Any(own => places.Any(place => Holds(own, place))));

        string? Real(string at)
        {
            try { return realPath(at); }
            catch (Exception error) when (error is IOException or UnauthorizedAccessException or ArgumentException or NotSupportedException) { return null; }
        }
    }

    /// <param name="Kept">What stays when the files are moved; null when the game folder can't be told apart from them.</param>
    /// <param name="Others">Of what stays, the copies of the game that no setting names.</param>
    private sealed record Game(string Path, IReadOnlyList<string>? Kept, IReadOnlyList<string>? Others = null);

    /// <summary>Every folder in this one whose main folder holds one of the game's own archives. Links are not
    /// followed. Null when a part of it can't be read, and a game may lie there.</summary>
    private static IReadOnlyList<string>? Copies(string folder)
    {
        var found = new List<string>();
        try { Look(new(folder)); }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException) { return null; }
        return found;

        void Look(DirectoryInfo at)
        {
            foreach (var entry in at.EnumerateFileSystemInfos().OrderBy(entry => entry.Name, StringComparer.Ordinal))
                if (entry.Attributes.HasFlag(FileAttributes.ReparsePoint))
                    continue;
                else if (entry is DirectoryInfo inner)
                {
                    try { Look(inner); }
                    catch (DirectoryNotFoundException) { }
                }
                else if (at.Name.Equals("main", StringComparison.OrdinalIgnoreCase) && at.Parent is { } game && !found.Contains(game.FullName) &&
                    GameArchives.Required.Contains("main/" + entry.Name, StringComparer.OrdinalIgnoreCase))
                    found.Add(game.FullName);
        }
    }

    /// <summary>The Call of Duty 2 folder the launcher remembers, with its own files or, from older versions, at the
    /// top. Whatever either file names stays, though the launcher uses only the first.</summary>
    private static Game FindGame(string folder, IUninstallPlatform platform)
    {
        string launcher = Path.Join(folder, "launcher");
        string[] markers = [Path.Join(launcher, SetupSession.DataPathFile), Path.Join(folder, SetupSession.DataPathFile)];
        Game[] games = [IsLink(launcher) ? new("", null) : ReadGame(folder, markers[0], platform), ReadGame(folder, markers[1], platform)];
        string path = games[0].Path.Length != 0 ? games[0].Path : games[1].Path;
        if (games.Any(game => game.Kept is null))
            return new(path, null);
        string[] kept = [.. games.SelectMany(game => game.Kept!)];
        // Another copy may lie in here that no setting names any more.
        if (Copies(folder) is not { } copies || copies.Any(copy => Same(folder, copy)))
            return new(path, null);
        string[] others = [.. copies.Where(copy => !kept.Any(own => Same(own, copy)))];
        // The files stay with the game, so that the next removal knows about it too.
        return new(path, [.. kept, .. kept.Length == 0 ? [] : markers, .. others], others);
    }

    /// <summary>What one of the files says. Only a missing file means that none was chosen: with one that can't be read
    /// or followed, the game may be anywhere, this folder included.</summary>
    private static Game ReadGame(string folder, string marker, IUninstallPlatform platform)
    {
        string path = "";
        try
        {
            FileAttributes attributes;
            try { attributes = File.GetAttributes(marker); }
            catch (Exception error) when (error is FileNotFoundException or DirectoryNotFoundException) { return new("", []); }
            if ((attributes & (FileAttributes.ReparsePoint | FileAttributes.Directory)) != 0 || new FileInfo(marker).Length > 32_768)
                return new("", null);
            string text = File.ReadAllText(marker, new UTF8Encoding(false, throwOnInvalidBytes: true)).Trim();
            if (text.Length == 0 || text.Any(char.IsControl) || !Path.IsPathFullyQualified(text))
                return new("", null);
            path = Path.GetFullPath(text);

            if (platform.RealPath(folder) is not { } home)
                return new(path, null);
            string? game = platform.RealPath(path);
            string place = game ?? NearestRealPath(path, platform.RealPath);
            if (!Holds(home, place) && !Holds(folder, path))
                return new(path, []);
            // Inside but not there, or the very same folder: nothing says what is the game's and what is the player's.
            if (game is null || Same(home, game) || !Holds(home, game))
                return new(path, null);
            return new(path, [Path.Join(folder, Path.GetRelativePath(home, game))]);
        }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException or ArgumentException or NotSupportedException)
        {
            return new(path, null);
        }
    }

    /// <summary>Where a path that isn't there would be: its last part that exists, followed, and the rest as written.</summary>
    private static string NearestRealPath(string path, Func<string, string?> realPath)
    {
        for (string? parent = Path.GetDirectoryName(path); parent is not null; parent = Path.GetDirectoryName(parent))
            if (realPath(parent) is { } real)
                return Path.Join(real, Path.GetRelativePath(parent, path));
        return path;
    }

    private static bool IsLink(string path)
    {
        try { return File.GetAttributes(path).HasFlag(FileAttributes.ReparsePoint); }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException) { return false; }
    }

    private static bool IsRealFolder(string path) => Directory.Exists(path) && !IsLink(path);

    /// <summary>Links count for nothing, and neither does what is kept.</summary>
    private static long Size(DirectoryInfo folder, IReadOnlyList<string> kept)
    {
        long total = 0;
        try
        {
            foreach (var entry in folder.EnumerateFileSystemInfos())
            {
                if (entry.Attributes.HasFlag(FileAttributes.ReparsePoint))
                    continue;
                if (entry is DirectoryInfo inner)
                    total += kept.Any(path => Same(inner.FullName, path)) ? 0 : Size(inner, kept);
                else if (entry is FileInfo file)
                    total += file.Length;
            }
        }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException) { }
        return total;
    }

    // What the uninstaller reads back: an ini file, which its script can read without a parser of its own.

    public static string Facts(UninstallFacts facts)
    {
        string size = HostingCustom.Size(facts.Bytes);
        var text = new StringBuilder("[facts]\r\n");
        Line(text, "Folder", facts.FolderThere ? facts.Folder : "");
        Line(text, "CdKey", facts.CdKeyThere ? "1" : "0");
        Line(text, "Wait", facts.ServerRunning || facts.GameUnclear ? "1" : "0");
        Line(text, "Keep", $"Loadouts, settings, demos, screenshots, logs and hosted servers stay in {facts.Folder} ({size}), ready if you install CoD2 Unbound again.");
        Line(text, "Move", facts.ServerRunning
            ? "A dedicated server you set up yourself is running and may be using this folder. Stop it first, then uninstall again."
            : facts.GameUnclear ? "These files can’t be moved: CoD2 Unbound couldn’t tell your Call of Duty 2 game folder apart from them."
            : $"All {size}. Saved server passwords are deleted from this PC." + (facts.ServerFiles.Count == 0 ? ""
                : $" This includes a dedicated server you set up yourself: {string.Join(", ", facts.ServerFiles)}."));
        Line(text, "Game", facts.GameFolder.Length == 0 ? "" : $"Your Call of Duty 2 game folder, {facts.GameFolder}, isn’t touched.");
        Line(text, "Copy", facts.OtherGames is not { Count: > 0 } others ? "" : others.Count == 1
            ? $"A Call of Duty 2 folder lies among these files and stays: {others[0]}."
            : $"Call of Duty 2 folders lie among these files and stay: {string.Join(", ", others)}.");
        return text.ToString();
    }

    public static string Result(IReadOnlyList<UninstallFailure> failures)
    {
        var text = new StringBuilder("[result]\r\n");
        Line(text, "Count", failures.Count.ToString(CultureInfo.InvariantCulture));
        for (int index = 0; index < failures.Count; index++)
        {
            Line(text, FormattableString.Invariant($"Path{index + 1}"), failures[index].Path);
            Line(text, FormattableString.Invariant($"Reason{index + 1}"), Reason(failures[index].Reason));
        }
        return text.ToString();
    }

    public static string Reason(UninstallReason reason) => reason switch
    {
        UninstallReason.Link => "It’s a link to a folder somewhere else, so it was left alone.",
        UninstallReason.NoRecycleBin => "The Recycle Bin can’t hold it, so it was left where it is. You can delete it yourself.",
        UninstallReason.ServerRunning => "A dedicated server is running and may be using this folder. Stop it, then delete the folder yourself.",
        UninstallReason.GameFolder => "CoD2 Unbound couldn’t tell your Call of Duty 2 game folder apart from this one, so nothing in it was moved.",
        UninstallReason.Passwords => "Saved server passwords couldn’t be deleted. You can remove them in Windows’ Credential Manager.",
        UninstallReason.CdKey => "Your CD key couldn’t be deleted. You can remove it in Windows’ Credential Manager.",
        _ => "Another program may be using it. Close it, then delete the folder yourself.",
    };

    private static void Line(StringBuilder text, string name, string value) =>
        text.Append(name).Append('=').Append(string.Concat(value.Where(character => !char.IsControl(character)))).Append("\r\n");
}
