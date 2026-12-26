using System.Collections.Immutable;
using System.Globalization;
using System.Text;
using System.Text.Json.Serialization;
using System.Text.RegularExpressions;

namespace CoD2Unbound.Core;

public enum HostedFileKind
{
    [JsonStringEnumMemberName("map")] Map,
    [JsonStringEnumMemberName("mod")] Mod
}

public sealed record HostedFile(HostedFileKind Kind, string Name, ImmutableArray<string> Copied,
    ImmutableArray<string> Maps, ImmutableArray<string> Archives, long Bytes, long ArchiveBytes)
{
    public ImmutableArray<string> GameTypes { get; init; } = [];
    public string Title { get; init; } = "";
    public ImmutableDictionary<string, string> Names { get; init; } = ImmutableDictionary<string, string>.Empty;

    [JsonIgnore]
    public string Id => $"{(Kind == HostedFileKind.Mod ? "mod" : "map")}:{Name.ToLowerInvariant()}";
    [JsonIgnore]
    public string DisplayName => Kind == HostedFileKind.Mod ? (Title.Length == 0 ? HostingCustom.Tidy(Name) : Title) : Name;
    [JsonIgnore]
    public string Badge => Kind == HostedFileKind.Mod ? "Mod" : Maps.Length > 1 ? "Map pack" : Maps.Length == 1 ? "Map" : "Archive";
    [JsonIgnore]
    public string Detail
    {
        get
        {
            if (Kind == HostedFileKind.Map)
                return Maps.IsEmpty ? "No maps inside" : string.Join(", ", Maps.Select(MapTitle));
            List<string> parts = [$"Folder {Name}"];
            if (!GameTypes.IsEmpty)
                parts.Add("game types " + string.Join(", ", GameTypes.Select(GameTypeTitle)));
            if (!Maps.IsEmpty)
                parts.Add("maps " + string.Join(", ", Maps.Select(MapTitle)));
            return string.Join(" · ", parts);
        }
    }

    public string MapTitle(string map) => Names.GetValueOrDefault(map.ToLowerInvariant()) ?? MapCatalog.DisplayName(map);
    public string GameTypeTitle(string type) => Names.GetValueOrDefault(type.ToLowerInvariant()) ?? HostingCatalog.GameTypeTitle(type);
}

public sealed record HostedContent(ImmutableArray<HostedFile> Files)
{
    public static HostedContent None { get; } = new([]);
    public bool IsEmpty => Files.IsEmpty;
    public ImmutableArray<HostedFile> MapArchives => [.. Files.Where(file => file.Kind == HostedFileKind.Map)];
    public ImmutableArray<HostedFile> Mods => [.. Files.Where(file => file.Kind == HostedFileKind.Mod)];
    public HostedFile? Mod(string folder) => Mods.FirstOrDefault(file => file.Name.Equals(folder, StringComparison.OrdinalIgnoreCase));
    public int ArchiveCount => Files.Sum(file => file.Archives.Length);
    public long Bytes => Files.Sum(file => file.Bytes);
    public string MapTitle(string map) => Files.Select(file => file.Names.GetValueOrDefault(map.ToLowerInvariant()))
        .FirstOrDefault(title => title is not null) ?? MapCatalog.DisplayName(HostingCatalog.StockMap(map));

    internal IEnumerable<HostedFile> PlayableFiles(HostedFile? mod) => mod is null ? MapArchives : MapArchives.Add(mod);
    public (int Files, long Bytes) Downloads(HostedFile? mod)
    {
        var playable = PlayableFiles(mod);
        return (playable.Sum(file => file.Archives.Length), playable.Sum(file => file.ArchiveBytes));
    }
}

public enum HostingFileProblemKind
{
    NotArchive, BadName, Stock, NoArchives, BadFolder, Room, TooMuch, UnsafePath, NameClash, LongPath, SpaceUnknown, InUse,
    ChangedDuringCopy
}

public sealed record HostingFileProblem(HostingFileProblemKind Kind, string Name, long Needed = 0, long Free = 0)
{
    public string Title => Kind switch
    {
        HostingFileProblemKind.NotArchive => $"“{Name}” isn’t a game archive.",
        HostingFileProblemKind.BadName => $"“{Name}” has a name players’ games can’t download.",
        HostingFileProblemKind.Stock => $"“{Name}” is one of the game’s own archives.",
        HostingFileProblemKind.NoArchives => $"The folder “{Name}” has no .iwd files in it.",
        HostingFileProblemKind.BadFolder => $"“{Name}” can’t be a mod folder’s name.",
        HostingFileProblemKind.Room => $"There isn’t room on this PC for “{Name}”.",
        HostingFileProblemKind.TooMuch => $"The folder “{Name}” holds more than a mod does.",
        HostingFileProblemKind.UnsafePath => $"Windows can’t use the name “{Name}”.",
        HostingFileProblemKind.NameClash => $"Two of the files are named “{Name}” to Windows.",
        HostingFileProblemKind.LongPath => $"A path inside “{Name}” is too long for the game.",
        HostingFileProblemKind.SpaceUnknown => "CoD2 Unbound couldn’t check the free space on this PC.",
        HostingFileProblemKind.InUse => $"“{Name}” is in use.",
        HostingFileProblemKind.ChangedDuringCopy => $"“{Name}” changed while it was being copied.",
        _ => throw new ArgumentOutOfRangeException(nameof(Kind))
    };

    public string Message => Kind switch
    {
        HostingFileProblemKind.NotArchive => HostingCustom.HasIwdExtension(Name)
            ? "It can’t be read as an .iwd file. Nothing was copied."
            : "Open it in File Explorer and add the .iwd files inside it. Nothing was copied.",
        HostingFileProblemKind.BadName => "Rename it with letters, digits and underscores only, then add it again. Nothing was copied.",
        HostingFileProblemKind.Stock => "Every server already has it. Nothing was copied.",
        HostingFileProblemKind.NoArchives => "The game only loads a mod folder that holds at least one .iwd file. Nothing was copied.",
        HostingFileProblemKind.BadFolder => HostingCustom.ServerFolders.Contains(Name)
            ? "Add the .iwd files inside it instead. Nothing was copied."
            : "Rename the folder with letters, digits and underscores only, then add it again. Nothing was copied.",
        HostingFileProblemKind.Room => $"It needs {HostingCustom.Size(Needed)} and {HostingCustom.Size(Free)} is free. Nothing was copied.",
        HostingFileProblemKind.TooMuch => "Choose the mod’s own folder, the one with its .iwd files at the top. Nothing was copied.",
        HostingFileProblemKind.UnsafePath => "Rename it, or choose the file itself rather than a shortcut to it, then add it again. Nothing was copied.",
        HostingFileProblemKind.NameClash => "Windows reads names that differ only in capital letters as the same name. Rename one of them, then add it again. Nothing was copied.",
        HostingFileProblemKind.LongPath => "Shorten the names of the folders and files inside it, then add it again. Nothing was copied.",
        HostingFileProblemKind.SpaceUnknown => "Nothing was copied. Try again in a moment. If it happens again, check the drive CoD2 Unbound keeps its files on.",
        HostingFileProblemKind.InUse => "Stop the server, or close the program that has the file open, then try again. Nothing was changed.",
        HostingFileProblemKind.ChangedDuringCopy => "Another program may still be saving it. Wait until it has finished, then add it again. Nothing was copied.",
        _ => throw new ArgumentOutOfRangeException(nameof(Kind))
    };
}

public sealed class HostingFileException(HostingFileProblem problem, Exception? inner = null)
    : IOException($"{problem.Title} {problem.Message}", inner)
{
    public HostingFileProblem Problem { get; } = problem;
}

public static partial class HostingCustom
{
    public const string RecordName = "custom-files.json";
    public const int ModFileLimit = 2_000;
    public const long ModByteLimit = 8_000_000_000;
    /// <summary>The most maps, the most game types of a mod, the most map lists (mp/*.arena) and the most named maps taken from
    /// one archive, in the archive's own order. A pack of some hundred maps stays far below. What lies beyond is copied and
    /// sent to players like the rest; the launcher only doesn't list it.</summary>
    public const int ContentLimit = 1_024;
    /// <summary>The most text read from one archive for the names of its game types and maps.</summary>
    public const int TextLimit = 2 * 1024 * 1024;
    public const string CompetitiveModDetail = "Set by the competitive rules.";
    public const string MissingModHint = "The mod is missing.";
    internal static readonly ImmutableHashSet<string> ServerFolders =
        ImmutableHashSet.Create(StringComparer.OrdinalIgnoreCase, "main", "logs", "user");
    internal static readonly ImmutableHashSet<string> LauncherFolders = ImmutableHashSet.Create(StringComparer.OrdinalIgnoreCase,
        "hosting", "cod2x", "shaders", "shaders-previous", "steam", "tmp", "logs", "directory", "map-artwork-v1", "map-plans-v1", "user", "launcher");
    private const string DownloadsOff = "Players need these files already to join.";

    [GeneratedRegex(@"^(iw_[0-9]{2}|localized_[a-z]+_iw[0-9]{2})\.iwd\z", RegexOptions.IgnoreCase | RegexOptions.CultureInvariant)]
    private static partial Regex StockArchive();
    [GeneratedRegex(@"^(CON|PRN|AUX|NUL|COM[1-9¹²³]|LPT[1-9¹²³]|CONIN\$|CONOUT\$)\z", RegexOptions.IgnoreCase | RegexOptions.CultureInvariant)]
    private static partial Regex DosDevice();
    [GeneratedRegex(@"^[A-Z0-9_]+\z")]
    private static partial Regex TranslationKey();

    public static string Tidy(string name)
    {
        string plain = name.EndsWith(".iwd", StringComparison.Ordinal) ? name[..^4] : name;
        if (plain.Length <= 4 && !plain.Contains('_'))
            return plain.ToUpperInvariant();
        return string.Join(' ', plain.Split(['_', '-'], StringSplitOptions.RemoveEmptyEntries)
            .Select(word => char.ToUpperInvariant(word[0]) + word[1..]));
    }

    public static bool IsStockArchive(string name) => StockArchive().IsMatch(name) ||
        name.Equals(Cod2xFiles.ArchiveName, StringComparison.OrdinalIgnoreCase);
    internal static bool HasIwdExtension(string name) => name.EndsWith(".iwd", StringComparison.OrdinalIgnoreCase);
    // The game's 64-byte path buffer includes the terminator. Leave room for .xxxxxxxx before .iwd.
    public static bool ValidArchiveName(string name, string folder = "main") => name.Length > 4 &&
        folder.Length + 1 + name.Length + 9 <= 63 && HasIwdExtension(name) &&
        !name.StartsWith('.') && !DosDevice().IsMatch(name.Split('.')[0]) &&
        name.All(ch => char.IsAsciiLetterOrDigit(ch) || ch is '_' or '-' or '.');
    public static bool ValidModFolder(string name) => name.Length is > 0 and <= 32 &&
        !ServerFolders.Contains(name) && !LauncherFolders.Contains(name) && !DosDevice().IsMatch(name) &&
        name.All(ch => char.IsAsciiLetterOrDigit(ch) || ch is '_' or '-');

    internal static bool SafeComponent(string name) => name.Length is > 0 and <= 255 && !name.EndsWith('.') && !name.EndsWith(' ') &&
        !name.Any(ch => ch < 32 || "<>:\"/\\|?*".Contains(ch)) && !DosDevice().IsMatch(name.Split('.')[0].TrimEnd(' '));
    internal static bool SafeRelative(string relative) => relative.Split('/').All(SafeComponent);

    internal static bool EnginePathFits(string game, string entry) => Encoding.UTF8.GetByteCount($"@user/{game}/{entry}") <= 255;

    internal static ImmutableArray<string> MapNames(IEnumerable<string> names) =>
        FindNames(names, "maps/mp/", ".d3dbsp", HostingConfig.ValidMap);
    internal static ImmutableArray<string> GameTypeNames(IEnumerable<string> names) =>
        FindNames(names, "maps/mp/gametypes/", ".gsc", type =>
            !type.StartsWith('_') && HostingConfig.ValidMap(type) && HostingCatalog.GameTypes.All(game => game.Id != type));

    private static ImmutableArray<string> FindNames(IEnumerable<string> names, string folder, string suffix, Func<string, bool> taken) =>
        [.. names.Select(name => name.ToLowerInvariant()).Where(name =>
                name.StartsWith(folder, StringComparison.Ordinal) && name.EndsWith(suffix, StringComparison.Ordinal) &&
                name.Length > folder.Length + suffix.Length)
            .Select(name => name[folder.Length..^suffix.Length]).Where(taken)
            .Distinct(StringComparer.Ordinal).Take(ContentLimit).Order(StringComparer.Ordinal)];

    internal static void ReadNames(Stream stream, IwdDirectory archive, IEnumerable<string> types,
        ImmutableDictionary<string, string>.Builder names)
    {
        int read = 0, named = 0;
        foreach (string type in types)
        {
            if (read >= TextLimit)
                break;
            if (archive.Read(stream, $"maps/mp/gametypes/{type}.txt", 1023) is not { } bytes)
                continue;
            read += bytes.Length;
            if (Tokens(Encoding.UTF8.GetString(bytes)).FirstOrDefault() is { } token && Readable(token) is { } title)
                names[type] = title;
        }

        foreach (string entry in archive.Names.Where(name => name.StartsWith("mp/", StringComparison.OrdinalIgnoreCase) &&
                     name.EndsWith(".arena", StringComparison.OrdinalIgnoreCase)).Take(ContentLimit))
        {
            if (read >= TextLimit || named >= ContentLimit)
                break;
            if (archive.Read(stream, entry) is not { } bytes)
                continue;
            read += bytes.Length;
            var words = Tokens(Encoding.UTF8.GetString(bytes)).ToArray();
            string? map = null;
            for (int index = 0; index + 1 < words.Length && named < ContentLimit; index++)
            {
                if (words[index].Equals("map", StringComparison.OrdinalIgnoreCase))
                    map = words[index + 1].ToLowerInvariant();
                if (map is not null && words[index].Equals("longname", StringComparison.OrdinalIgnoreCase) &&
                    Readable(words[index + 1]) is { } title)
                {
                    names[map] = title.Split(',', StringSplitOptions.RemoveEmptyEntries).FirstOrDefault()?.Trim() ?? title;
                    named++;
                }
            }
        }
    }

    private static string? Readable(string text)
    {
        string name = CleanText(text);
        return name.Length == 0 || LauncherText.Prefix(name, 40) != name || TranslationKey().IsMatch(name) ? null : name;
    }

    internal static string CleanText(string text) => new string(text.Where(ch => ch >= 32 && ch is not ('\u007f' or '\ufffd')).ToArray()).Trim();

    private static IEnumerable<string> Tokens(string text)
    {
        var token = new StringBuilder();
        bool quoted = false;
        foreach (char ch in text)
        {
            if (ch == '"')
            {
                if (quoted)
                {
                    yield return token.ToString();
                    token.Clear();
                }
                quoted = !quoted;
            }
            else if (!quoted && (char.IsWhiteSpace(ch) || ch is '{' or '}'))
            {
                if (token.Length > 0)
                {
                    yield return token.ToString();
                    token.Clear();
                }
            }
            else
                token.Append(ch);
        }
        if (token.Length > 0)
            yield return token.ToString();
    }

    public static string Size(long bytes)
    {
        string[] units = ["bytes", "KB", "MB", "GB", "TB", "PB", "EB"];
        if (bytes <= 0)
            return "Zero KB";
        if (bytes < 1000)
            return bytes == 1 ? "1 byte" : FormattableString.Invariant($"{bytes} bytes");
        int unit = 0;
        decimal value = bytes;
        while (value >= 1000)
        {
            value /= 1000;
            unit++;
        }
        int digits = unit == 1 ? 0 : unit == 2 ? 1 : 2;
        decimal rounded = Math.Round(value, digits, MidpointRounding.AwayFromZero);
        if (rounded >= 1000 && unit + 1 < units.Length)
        {
            rounded /= 1000;
            unit++;
        }
        return rounded.ToString("0.##", CultureInfo.InvariantCulture) + " " + units[unit];
    }

    public static string FileCount(int count) => count == 1 ? "1 file" : FormattableString.Invariant($"{count} files");
    public static string Summary(HostedContent content) => content.IsEmpty ? "None" : $"{FileCount(content.ArchiveCount)} · {Size(content.Bytes)}";
    public static string Footer(HostedContent content)
    {
        const string copied = "Added files are copied into this server’s own folder. Your game folder is never changed.";
        return content.IsEmpty ? copied : $"{FileCount(content.ArchiveCount)}, {Size(content.Bytes)}. {copied}";
    }

    /// <summary>The most a game server sends one player: a limit of the game's own network protocol, in bytes a second.</summary>
    public const long ServerRate = 25_000;

    /// <summary>How long one player waits, at best, for these bytes from the game server, rounded to a step that suits
    /// its length: whole minutes under ten, five under an hour, ten from there.</summary>
    public static (string Words, bool UnderAMinute) Wait(long bytes)
    {
        const long minute = ServerRate * 60;
        if (bytes < minute)
            return ("less than a minute", true);
        long step = minute * (bytes < 10 * minute ? 1 : bytes < 60 * minute ? 5 : 10);
        long minutes = (bytes + step / 2) / step * (step / minute);
        if (minutes < 60)
            return (Count(minutes, "minute"), false);
        return (Count(minutes / 60, "hour") + (minutes % 60 == 0 ? "" : " " + Count(minutes % 60, "minute")), false);

        static string Count(long value, string unit) => FormattableString.Invariant($"{value} {unit}{(value == 1 ? "" : "s")}");
    }

    private static string WaitEach(long bytes)
    {
        if (bytes <= 0)
            return "";
        var (words, underAMinute) = Wait(bytes);
        return underAMinute ? $", {words} each" : $", at least {words} each";
    }

    /// <summary>The text under “Web address for faster downloads” while the address has no problem.</summary>
    public static string AddressDetail(HostedServer server, HostedContent content)
    {
        long bytes = content.Downloads(HostingConfig.ActiveMod(server, content)).Bytes;
        if (!server.AllowDownload || bytes <= 0)
            return "Optional, and much faster than the server. Put the same files there, in the same folders.";
        if (HostingDownloads.Check(server.DownloadAddress).Address is not null)
            return "Players download from here, as fast as this address sends. Keep the same files there, in the same folders.";
        var (words, underAMinute) = Wait(bytes);
        return $"Without one, each player waits {(underAMinute ? "" : "at least ")}{words}: a game server sends no more than 25 KB a second. " +
            "Put the same files on a web server, in the same folders.";
    }

    public static string DownloadsLine(HostedServer server, HostedContent content)
    {
        if (!server.AllowDownload)
            return DownloadsOff;
        var (files, bytes) = content.Downloads(HostingConfig.ActiveMod(server, content));
        string sentence = $"Players who don’t have them download {FileCount(files)}, {Size(bytes)}";
        return server.Rules == HostedRules.Zpam
            ? $"{sentence}, from this server{WaitEach(bytes)}. zPAM’s own files still come from cod2x.me." : sentence + ".";
    }

    public const string RoomTitle = "Too many custom files for Original 1.3";
    public const string RoomMessage = "Players may not be able to join. An Original 1.3 server has little room for the names of its files. Remove some in Custom files or give them shorter names, or host with CoD2x, which has room for more.";

    /// <summary>An Original 1.3 server tells its players the names and checksums of its files in one text of 1024
    /// characters. What doesn't fit is left out whole, and then the game refuses to join. Measured with the original
    /// server: the game's own part takes 610, and a file its name twice, two checksums and its folder. Which files a map
    /// reads isn't known before, so every one counts.</summary>
    public static bool OutOfRoom(HostedServer server, HostedContent content)
    {
        if (server.Engine != GameEdition.Original || content.IsEmpty)
            return false;
        int Room(HostedFile file, string folder) => file.Archives.Sum(name => 25 + folder.Length + 2 * (name.Length - ".iwd".Length));
        int used = 610 + content.MapArchives.Sum(file => Room(file, "main"));
        if (HostingConfig.ActiveMod(server, content) is { } mod)
            used += 9 + mod.Name.Length + Room(mod, mod.Name);
        // zPAM 3.36 and its map pack.
        return used + (server.Rules == HostedRules.Zpam ? 110 : 0) > 1024;
    }

    public static string? RunningLine(HostedServer server, HostedContent content)
    {
        if (content.IsEmpty)
            return null;
        var mod = HostingConfig.ActiveMod(server, content);
        var (files, bytes) = content.Downloads(mod);
        string runs = mod is null ? $"Runs with {files} custom {(files == 1 ? "file" : "files")}, {Size(bytes)}."
            : $"Runs the mod {mod.DisplayName} with {files} custom {(files == 1 ? "file" : "files")}, {Size(bytes)}.";
        if (!server.AllowDownload)
            return runs + " " + DownloadsOff;
        return runs + (server.Rules == HostedRules.Public && HostingDownloads.Check(server.DownloadAddress).Address is not null
            ? " Players who don’t have them download them from your web address."
            : $" Players who don’t have them download them from this server{WaitEach(bytes)}.");
    }

    public static string? ServerLine(string mod, string map, bool allowsDownload = false)
    {
        mod = LauncherText.Prefix(new string(mod.Where(ch => ch >= 32 && ch != '\u007f').ToArray()).Trim(), 32);
        bool custom = MapCatalog.Key(map) is { } key && !MapCatalog.StockKeys.Contains(key);
        string after = allowsDownload ? " The game downloads what you don’t have when you join." : "";
        return (mod.Length > 0, custom) switch
        {
            (true, true) => $"Runs the mod {mod} and the custom map {MapCatalog.DisplayName(map)}.{after}",
            (true, false) => $"Runs the mod {mod}.{after}",
            (false, true) => $"Runs the custom map {MapCatalog.DisplayName(map)}.{after}",
            _ => null
        };
    }
}

public readonly record struct HostingDownloadCheck(string? Address, string? Problem);

public static class HostingDownloads
{
    public const string Example = "https://maps.example.net/cod2";

    public static HostingDownloadCheck Check(string text)
    {
        string address = text.Trim();
        if (address.Length == 0)
            return default;
        if (!address.StartsWith("http://", StringComparison.OrdinalIgnoreCase) &&
            !address.StartsWith("https://", StringComparison.OrdinalIgnoreCase))
            return new(null, $"Start the address with http:// or https://, for example {Example}");
        address = address.TrimEnd('/');
        if (address.Length > 200 || address.Any(ch => ch is <= ' ' or >= '\u007f' or '"' or '\'' or ';' or '\\'))
            return new(null, $"A web address has no spaces, quotes or semicolons, for example {Example}");
        if (!Uri.TryCreate(address, UriKind.Absolute, out var url) || url.Host.Length == 0 ||
            url.UserInfo.Length != 0 || url.Query.Length != 0 || url.Fragment.Length != 0 ||
            address.IndexOfAny(['?', '#']) >= 0 ||
            address[(address.IndexOf("://", StringComparison.Ordinal) + 3)..].Split('/')[0].Contains('@'))
            return new(null, $"Put the site’s name after the http:// or https://, for example {Example}");
        return new(address, null);
    }
}
