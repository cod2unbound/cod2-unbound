using System.Collections.Immutable;

namespace CoD2Unbound.Core;

public sealed record GameArchiveSurvey(int Found, ImmutableArray<string> Missing)
{
    public bool IsComplete => Missing.IsEmpty;
}

public static class GameArchives
{
    public static ImmutableArray<string> Required { get; } =
        [.. Enumerable.Range(0, 16).Select(i => FormattableString.Invariant($"main/iw_{i:D2}.iwd"))];

    public static GameArchiveSurvey Survey(IGameFiles files, string root)
    {
        var missing = string.IsNullOrEmpty(root) ? Required :
            Required.Where(path => !files.IsRegularFile(root, path)).ToImmutableArray();
        return new(Required.Length - missing.Length, missing);
    }

    private const string EnglishBefore = "main/localized_english_iw08.iwd", EnglishSentences = "main/localized_english_iw09.iwd",
        EnglishAfter = "main/localized_english_iw10.iwd";

    /// <summary>What is gone from a folder the game was set up with. Nothing when none of the sixteen is there: then
    /// the folder has moved or its drive isn't connected.</summary>
    public static ImmutableArray<string> Gone(IGameFiles files, string root)
    {
        var missing = Survey(files, root).Missing;
        if (missing.Length == Required.Length)
            return [];
        // The English game's own sentences. Without them an error in the game shows only its internal name. Between
        // its two neighbours it is a gap; other languages can be numbered differently, so nothing is said of them.
        return files.IsRegularFile(root, EnglishBefore) && files.IsRegularFile(root, EnglishAfter) && !files.IsRegularFile(root, EnglishSentences)
            ? missing.Add(EnglishSentences) : missing;
    }

    /// <summary>Keep a valid remembered selection or return the first valid discovered installation.</summary>
    public static string? RecoverSelection(IGameFiles files, string? remembered, IEnumerable<string> discovered)
    {
        if (!string.IsNullOrEmpty(remembered) && Survey(files, remembered).IsComplete)
            return remembered;
        return discovered.FirstOrDefault(root => Survey(files, root).IsComplete);
    }
}
