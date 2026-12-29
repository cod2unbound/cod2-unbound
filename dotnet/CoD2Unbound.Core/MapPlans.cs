using System.Collections.Immutable;
using System.Globalization;
using System.Security.Cryptography;
using System.Text;

namespace CoD2Unbound.Core;

/// <summary>Draws a map from above: runs the program mapplan on the map's place in the archives and the archives themselves.
/// Null when it did not end by itself within the limits, or couldn't be started.</summary>
public interface IMapDrawer
{
    Task<RecordingAnswer?> DrawAsync(string map, IReadOnlyList<string> archives, CancellationToken cancellationToken);
}

/// <summary>The maps of recordings from above. Each is drawn from the player's own game files once and kept in the launcher's
/// own folder, never in the game's: a drawing belongs to the archives it came from, and is made again when they change.</summary>
/// <param name="cache">The launcher's folder for drawings. Null keeps nothing.</param>
/// <param name="downloads">What servers sent, the newest first.</param>
public sealed class MapPlans(IMapDrawer drawer, string? cache, Func<IEnumerable<string>> downloads)
{
    private readonly Func<string, string>? mainFolder;

    /// <summary>Use the installation folder already resolved by setup on case-sensitive file systems.</summary>
    public MapPlans(IMapDrawer drawer, string? cache, Func<IEnumerable<string>> downloads, Func<string, string> mainFolder)
        : this(drawer, cache, downloads) => this.mainFolder = mainFolder;

    public const string Folder = "map-plans-v1";
    /// <summary>A drawing takes up to half a megabyte.</summary>
    public const int MostKept = 40;
    /// <summary>As many archives as the program takes (MOST_ARCHIVES in tools/mapplan/mapplan.c), and as many letters as fit
    /// in one start of a program.</summary>
    public const int MostArchives = 200, MostLetters = 30_000;

    /// <summary>By the name its server gave. Null when the map isn't on this computer or can't be drawn.</summary>
    public async Task<MapPlan?> PlanAsync(string map, string dataPath, CancellationToken cancellationToken)
    {
        if (dataPath.Length == 0 || map.Length is 0 or > 56 || !map.All(letter => char.IsAsciiLetterOrDigit(letter) || letter is '_' or '-'))
            return null;
        string name = map.ToLowerInvariant();
        var (archives, kept) = await Task.Run(() =>
        {
            var all = Archives(dataPath);
            return (all, cache is null ? null : Path.Join(cache, Key(name, all) + ".json"));
        }, cancellationToken).ConfigureAwait(false);
        if (archives.IsEmpty)
            return null;
        if (kept is not null && await Task.Run(() => Read(kept), cancellationToken).ConfigureAwait(false) is { } known)
            return known;
        if (await drawer.DrawAsync($"maps/mp/{name}.d3dbsp", archives, cancellationToken).ConfigureAwait(false) is not { } answer || MapPlan.From(answer) is not { } plan)
            return null;
        if (kept is not null)
            Keep(answer.Output, kept);
        return plan;
    }

    /// <summary>In the order the game searches its main folder, the last by name first and the ones of a language after all
    /// others. The game's own come before those of servers, so no download can stand in for a map of the game.</summary>
    public ImmutableArray<string> Archives(string dataPath)
    {
        string main = mainFolder?.Invoke(dataPath) ?? Path.Join(dataPath, "main");
        static bool IsLanguage(string name) => name.StartsWith("localized_", StringComparison.OrdinalIgnoreCase);
        string[] names;
        try { names = [.. Directory.EnumerateFiles(main).Select(path => Path.GetFileName(path)!)]; }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException) { return []; }
        var own = names.Where(name => name.EndsWith(".iwd", StringComparison.OrdinalIgnoreCase) && !name.StartsWith('.') &&
                (!IsLanguage(name) || name.StartsWith("localized_english_iw", StringComparison.OrdinalIgnoreCase)))
            .OrderBy(IsLanguage).ThenByDescending(name => name.ToUpperInvariant(), StringComparer.Ordinal).Select(name => Path.Join(main, name));
        var all = ImmutableArray.CreateBuilder<string>();
        int letters = 0;
        foreach (string path in own.Concat(downloads()).Where(path => !path.Contains('"')))
            if (all.Count < MostArchives && (letters += path.Length + 3) < MostLetters)
                all.Add(path);
        return all.ToImmutable();
    }

    /// <summary>The name a drawing is kept under: the map, and which files it was looked for in.</summary>
    private static string Key(string map, ImmutableArray<string> archives)
    {
        var identity = new StringBuilder(map);
        foreach (string path in archives)
        {
            var file = new FileInfo(path);
            identity.Append(CultureInfo.InvariantCulture, $"|{path}:{(file.Exists ? file.Length : 0)}:{(file.Exists ? file.LastWriteTimeUtc.Ticks : 0)}");
        }
        return Convert.ToHexStringLower(SHA256.HashData(Encoding.UTF8.GetBytes(identity.ToString())));
    }

    private static MapPlan? Read(string path)
    {
        try
        {
            var file = new FileInfo(path);
            return file.Exists && !file.Attributes.HasFlag(FileAttributes.ReparsePoint) && file.Length <= RecordingAnswer.SizeLimit ? MapPlan.From(new(File.ReadAllBytes(path), 0)) : null;
        }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException) { return null; }
    }

    /// <summary>Without room for it the map is only drawn again the next time.</summary>
    private void Keep(byte[] drawing, string path)
    {
        string part = path + ".part";
        try
        {
            if (Directory.CreateDirectory(cache!).Attributes.HasFlag(FileAttributes.ReparsePoint))
                return;
            File.WriteAllBytes(part, drawing);
            File.Move(part, path, overwrite: true);
            foreach (var old in new DirectoryInfo(cache!).GetFiles("*.json").OrderByDescending(file => file.LastWriteTimeUtc).Skip(MostKept))
                old.Delete();
        }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException) { }
    }
}
