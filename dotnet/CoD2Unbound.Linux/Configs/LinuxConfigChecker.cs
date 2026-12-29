using System.Collections.Immutable;
using System.Text.Json;
using CoD2Unbound.Core;

namespace CoD2Unbound.Linux;

/// <summary>Review one explicitly selected input. No command execution, dependency
/// traversal or file writes. Only Core’s redacted lines are exposed for display.</summary>
internal sealed class LinuxConfigChecker
{
    private static readonly Lazy<ConfigCatalog> Catalog = new(ConfigCatalog.LoadBundled);
    private static readonly Lazy<ConfigRules?> Rules = new(() =>
    {
        try { return ConfigRules.LoadBundled(); }
        catch (Exception error) when (error is JsonException or InvalidDataException or InvalidOperationException)
        {
            return null; // Game limits are still available without server rules.
        }
    });

    private readonly ConfigCheckCopy copy;
    private readonly ImmutableArray<byte> source;
    internal static ImmutableArray<ConfigRuleset> Policies => Rules.Value?.Rulesets ?? [];
    internal ConfigDialect Dialect { get; }
    internal string? Rule { get; }
    internal string Name { get; }
    internal int AppliedCount => copy.AppliedCount;
    internal int CommandCount => copy.CommandCount;
    internal ImmutableArray<ConfigCheckFinding> Findings => copy.Findings;
    internal ImmutableArray<ConfigCheckFinding> Fixable => copy.Fixable;
    internal ImmutableArray<ConfigCheckShownLine> Lines(bool markedOnly) => copy.Lines(markedOnly);

    private LinuxConfigChecker(string name, ConfigDialect dialect, string? rule,
        ImmutableArray<byte> bytes, ConfigCheckReport report)
    {
        Name = name;
        Dialect = dialect;
        Rule = rule;
        source = bytes;
        copy = new(report);
    }

    internal static Task<LinuxConfigChecker> PasteAsync(string text, ConfigDialect dialect, string? rule = null,
        CancellationToken token = default)
    {
        token.ThrowIfCancellationRequested();
        if (text.Length > new ConfigImportLimits().MaximumFileBytes)
            throw new ConfigImportException(ConfigImportFailure.TooLarge);
        if (string.IsNullOrWhiteSpace(text)) throw new IOException("Paste config text to check.");
        return CheckAsync("Pasted config", [.. ConfigDocument.Encode(text)], dialect, rule, token);
    }

    internal static async Task<LinuxConfigChecker> FileAsync(string path, ConfigDialect dialect, string? rule = null,
        CancellationToken token = default)
    {
        token.ThrowIfCancellationRequested();
        if (!Path.IsPathFullyQualified(path) || path.StartsWith("//", StringComparison.Ordinal) ||
            path.Any(char.IsControl) || path.Contains('\\') || ConfigImportLoader.IsCredentialFile(path) ||
            Path.GetFullPath(path) != path || Path.GetFileName(path).Length == 0)
            throw new ConfigImportException(ConfigImportFailure.OutsideRoot);
        var files = new LinuxConfigImportFiles();
        var file = new Uri(path, UriKind.Absolute);
        if (!file.IsFile || file.LocalPath != path)
            throw new ConfigImportException(ConfigImportFailure.OutsideRoot);
        var selected = await files.ResolveFileAsync(file, token).ConfigureAwait(false);
        var bytes = await files.ReadAsync(selected.Root, selected.EntryPath,
            new ConfigImportLimits().MaximumFileBytes, token).ConfigureAwait(false);
        return await CheckAsync(ConfigImportLoader.SuggestedName(selected.EntryPath), bytes, dialect, rule, token)
            .ConfigureAwait(false);
    }

    internal static Task<LinuxConfigChecker> LoadoutAsync(ConfigProfileRead profile, ConfigDialect dialect,
        string? rule = null, CancellationToken token = default) =>
        CheckAsync(profile.Profile.DisplayName + " copy", profile.Version.Config, dialect, rule, token);

    // Changing the target discards only this copy's edits and never rereads a replaced source file.
    internal Task<LinuxConfigChecker> RecheckAsync(ConfigDialect dialect, string? rule, CancellationToken token = default) =>
        CheckAsync(Name, source, dialect, rule, token);

    private static Task<LinuxConfigChecker> CheckAsync(string name, ImmutableArray<byte> bytes, ConfigDialect dialect,
        string? rule, CancellationToken token) => Task.Run(async () =>
    {
        if (!Enum.IsDefined(dialect)) throw new ArgumentOutOfRangeException(nameof(dialect));
        var mode = dialect == ConfigDialect.Cod2x ? ConfigCatalogMode.Cod2x : ConfigCatalogMode.Stock;
        if (rule is not null && Rules.Value?.RuleSet(rule)?.Mode != mode)
            throw new InvalidOperationException("Choose server rules for this game version.");
        var report = await ConfigChecker.CheckAsync(bytes, dialect, rule, Catalog.Value, Rules.Value, token);
        token.ThrowIfCancellationRequested();
        return new LinuxConfigChecker(name, dialect, rule, bytes, report);
    }, token);

    internal void Fix(int id)
    {
        if (!Findings.Any(item => item.Id == id && item.Fix is not null))
            throw new InvalidOperationException("Choose an available fix from this review.");
        copy.Fix(id);
    }

    internal void FixAll() => copy.FixAll();
    internal void Undo() => copy.Undo();

    // Reclassify the edited copy for Studio’s actual edition. Checker fixes do
    // not grant import consent or turn blocked commands into trusted settings.
    internal ValueTask<ConfigImportSession> ReviewImportAsync(ConfigDialect destination, CancellationToken token = default) =>
        LinuxConfigImportFiles.ReviewAsync(new ConfigImportInput.Paste(copy.Bytes), destination, Name, token);
}
