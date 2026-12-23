using System.Globalization;
using System.Text;

namespace CoD2Unbound.Core;

/// <summary>Why something stayed when the player asked for it to go.</summary>
public enum UninstallReason { Link, Stayed, NoRecycleBin, ServerRunning, Passwords, CdKey }

public sealed record UninstallFailure(string Path, UninstallReason Reason);

/// <summary>What the uninstaller's step says. Reading it changes nothing.</summary>
public sealed record UninstallFacts(string Folder, bool FolderThere, long Bytes, bool CdKeyThere, string GameFolder,
    IReadOnlyList<string> ServerFiles, bool ServerRunning);

/// <summary>The recycler couldn't keep the item: a drive without a Recycle Bin, or not enough room in it.</summary>
public sealed class NoRecycleBinException(string message) : IOException(message);

public interface IUninstallPlatform
{
    /// <summary>Moves one file or folder to the Recycle Bin, or throws and leaves it where it is.</summary>
    void Recycle(string path);
    bool CdKeyStored();
    void DeleteCdKey();
    void DeleteServerPasswords();
    /// <summary>A dedicated server runs that isn't the installed one: it may use the same folder.</summary>
    bool SeparateServerRuns();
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
        string game = there ? GameFolder(folder) : "";
        return new(folder, there, there ? Size(new DirectoryInfo(folder), game) : 0, platform.CdKeyStored(), game,
            there ? [.. ServerMarks.Where(mark => Path.Exists(Path.Join(folder, mark))).Select(mark => mark.Replace('/', Path.DirectorySeparatorChar))] : [],
            platform.SeparateServerRuns());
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
            IReadOnlyList<string> pieces;
            try { pieces = Pieces(folder, GameFolder(folder)); }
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

    /// <summary>The folder whole, or everything around the game folder when the player keeps that inside it.</summary>
    private static IReadOnlyList<string> Pieces(string folder, string game)
    {
        if (game.Length == 0 || !Holds(folder, game))
            return [folder];
        if (Same(folder, game))
            return [];
        return [.. Directory.EnumerateFileSystemEntries(folder).Order(StringComparer.Ordinal)
            .SelectMany(entry => IsLink(entry) ? [entry] : Pieces(entry, game))];
    }

    private static bool Same(string a, string b) =>
        string.Equals(Path.TrimEndingDirectorySeparator(a), Path.TrimEndingDirectorySeparator(b), StringComparison.OrdinalIgnoreCase);

    private static bool Holds(string folder, string path) => Same(folder, path) ||
        path.StartsWith(Path.TrimEndingDirectorySeparator(folder) + Path.DirectorySeparatorChar, StringComparison.OrdinalIgnoreCase);

    /// <summary>The Call of Duty 2 folder in use, as the launcher remembers it.</summary>
    private static string GameFolder(string folder)
    {
        try
        {
            var file = new FileInfo(Path.Join(folder, SetupSession.DataPathFile));
            if (!file.Exists || file.LinkTarget is not null || file.Length > 32_768)
                return "";
            string path = File.ReadAllText(file.FullName, Encoding.UTF8).Trim();
            return path.Length > 0 && !path.Any(char.IsControl) && Path.IsPathFullyQualified(path) ? Path.GetFullPath(path) : "";
        }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException or ArgumentException) { return ""; }
    }

    private static bool IsLink(string path)
    {
        try { return File.GetAttributes(path).HasFlag(FileAttributes.ReparsePoint); }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException) { return false; }
    }

    private static bool IsRealFolder(string path) => Directory.Exists(path) && !IsLink(path);

    /// <summary>Links count for nothing, and neither does the game.</summary>
    private static long Size(DirectoryInfo folder, string game)
    {
        long total = 0;
        try
        {
            foreach (var entry in folder.EnumerateFileSystemInfos())
            {
                if (entry.Attributes.HasFlag(FileAttributes.ReparsePoint))
                    continue;
                if (entry is DirectoryInfo inner)
                    total += game.Length > 0 && Same(inner.FullName, game) ? 0 : Size(inner, game);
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
        Line(text, "Wait", facts.ServerRunning ? "1" : "0");
        Line(text, "Keep", $"Loadouts, settings, demos, screenshots, logs and hosted servers stay in {facts.Folder} ({size}), ready if you install CoD2 Unbound again.");
        Line(text, "Move", facts.ServerRunning
            ? "A dedicated server you set up yourself is running and may be using this folder. Stop it first, then uninstall again."
            : $"All {size}. Saved server passwords are deleted from this PC." + (facts.ServerFiles.Count == 0 ? ""
                : $" This includes a dedicated server you set up yourself: {string.Join(", ", facts.ServerFiles)}."));
        Line(text, "Game", facts.GameFolder.Length == 0 ? "" : $"Your Call of Duty 2 game folder, {facts.GameFolder}, isn’t touched.");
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
        UninstallReason.Passwords => "Saved server passwords couldn’t be deleted. You can remove them in Windows’ Credential Manager.",
        UninstallReason.CdKey => "Your CD key couldn’t be deleted. You can remove it in Windows’ Credential Manager.",
        _ => "Another program may be using it. Close it, then delete the folder yourself.",
    };

    private static void Line(StringBuilder text, string name, string value) =>
        text.Append(name).Append('=').Append(string.Concat(value.Where(character => !char.IsControl(character)))).Append("\r\n");
}
