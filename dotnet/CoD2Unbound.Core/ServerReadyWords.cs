using System.Collections.Immutable;
using System.Globalization;

namespace CoD2Unbound.Core;

public enum ServerReadyKind { Unavailable, Unknown, NeedsChange, ServerSets, Matches }

/// <summary>The ready check beside a server in plain words. A match is scoped to the cited rules; unknown is never a
/// pass. The Mac launcher's ReadyCheckPresentation says the same: its fixture "ready" holds the words of both.</summary>
public sealed record ServerReadyWords(ServerReadyKind Kind, string Title, string? Message)
{
    public const string ServerSetsNote = "This server sets some of your settings when you join. Some of them can stay that way after you leave.";

    /// <summary>What the player would have to change. Setting is the console name, in small letters.</summary>
    public ImmutableArray<(string Setting, string Text)> Changes { get; private init; } = [];
    /// <summary>“The server sets your rate and snaps when you join.”</summary>
    public string? ServerSets { get; private init; }
    /// <summary>What “Fix for this server only” would use, in words: “Frame rate cap 250 fps instead of 333 fps”.</summary>
    public ImmutableArray<string> Fixes { get; private init; } = [];
    /// <summary>Details: the cited rules, console names, sources and what isn't checked.</summary>
    public ImmutableArray<string> Exact { get; private init; } = [];

    public static ServerReadyWords For(ConfigReadyReport? report, string loadout, ConfigCatalog catalog, ConfigRules rules, ConfigCatalogMode mode)
    {
        if (report is null)
            return new(ServerReadyKind.Unavailable, "We can’t check this server",
                "Configs aren’t available, so your loadout can’t be compared with this server’s rules.");

        var matched = report.RulesetIds.SelectMany(id => rules.ResolvedRules(id)).ToArray();
        var changes = ImmutableArray.CreateBuilder<(string, string)>();
        var sets = new SortedSet<string>(StringComparer.Ordinal);
        foreach (var detail in report.Details)
        {
            string setting = detail.Setting.ToLowerInvariant(), name = Name(setting);
            if (setting == "wait")
                changes.Add((setting, "Binds that pause between commands won’t work here, because this server turns pauses off. Review those binds before you join."));
            else if (detail.ServerOwned)
            {
                if (detail.Status != ConfigRuleStatus.Ok || detail.Value is null)
                    sets.Add(name.ToLowerInvariant());
            }
            else if (detail.Status switch
            {
                ConfigRuleStatus.Violation => $"{name} is {Shown(setting, detail.Value)} in this loadout.{Allowed(setting)}",
                ConfigRuleStatus.Conflict => $"The listed rules disagree about {name.ToLowerInvariant()}, so check it before you join.",
                ConfigRuleStatus.Warning => $"{name} is {Shown(setting, detail.Value)}. This server’s rules advise against it.",
                _ => null
            } is { } text)
                changes.Add((setting, text));
        }

        // Name a few; Details lists every one.
        string[] few = sets.Count > 3 ? [.. sets.Take(2), $"{sets.Count - 2} other settings"] : [.. sets];
        string? serverSets = few.Length == 0 ? null
            : $"The server sets your {(few.Length == 1 ? "" : string.Join(", ", few[..^1]) + " and ")}{few[^1]} when you join.";

        var titles = report.RulesetIds.Select(id => rules.RuleSet(id)?.Title ?? id).ToArray();
        var exact = ImmutableArray.CreateBuilder<string>();
        if (titles.Length > 0)
            exact.Add("Rules: " + string.Join(", ", titles.Zip(report.RulesetIds, (title, id) => $"{title} ({id})")));
        foreach (var detail in report.Details)
        {
            string source = detail.Sources.IsDefaultOrEmpty ? "" : $" Source: {detail.Sources[0].SourceURL}, {SourceDate(detail.Sources[0].SourceDate)}.";
            exact.Add($"{detail.Setting} \"{detail.Value ?? "not set"}\" · {detail.Status.ToString().ToLowerInvariant()}{(detail.ServerOwned ? " · set by the server" : "")}: {detail.Reason}{source}");
        }
        exact.AddRange(report.Limitations);
        if (!report.Facts.IsEmpty)
            exact.Add("Advertised: " + string.Join(", ", report.Facts.OrderBy(pair => pair.Key, StringComparer.Ordinal).Select(pair => $"{pair.Key} \"{pair.Value}\"")));

        string ready = $"Your “{loadout}” loadout is ready for this server";
        var words = report.Status switch
        {
            ConfigReadyStatus.Unknown => new ServerReadyWords(ServerReadyKind.Unknown, "We don’t know this server’s rules",
                "League and competitive servers often limit your frame rate cap and connection settings. If you keep a loadout for those servers, choose it for this game."),
            ConfigReadyStatus.NeedsChanges when changes.Count > 0 => new(ServerReadyKind.NeedsChange,
                $"Your “{loadout}” loadout needs {(changes.Count == 1 ? "one change" : $"{changes.Count} changes")} here", null) { Changes = changes.ToImmutable() },
            ConfigReadyStatus.NeedsChanges => new(ServerReadyKind.ServerSets, ready, "Your loadout doesn’t need to change. Some of these settings can stay that way after you leave."),
            _ => new(ServerReadyKind.Matches, ready, $"Your saved settings match the rules listed for {string.Join(" and ", titles)}. Only those settings are checked.")
        };
        return words with
        {
            ServerSets = words.Kind == ServerReadyKind.Unknown ? null : serverSets, Exact = exact.ToImmutable(),
            Fixes = [.. report.Fixes.OrderBy(pair => pair.Key, StringComparer.Ordinal).Select(pair => $"{Name(pair.Key)} {Shown(pair.Key, pair.Value)} instead of " +
                Shown(pair.Key, report.Details.FirstOrDefault(detail => detail.Setting.Equals(pair.Key, StringComparison.OrdinalIgnoreCase))?.Value))]
        };

        ConfigSettingSpec? Spec(string setting) => SpecOf(catalog, setting, mode);
        string Name(string setting) => catalog.Setting(setting)?.Title ?? "A setting";
        string Shown(string setting, string? value) => value is null ? "not set" : Spec(setting) is { } spec ? ConfigValues.Display(spec, value) : value;
        string Allowed(string setting)
        {
            foreach (var rule in matched.Where(rule => !rule.Advisory && rule.Setting.Equals(setting, StringComparison.OrdinalIgnoreCase)))
            {
                var constraint = rule.Constraint;
                if (constraint is { Kind: ConfigConstraintKind.Range, Minimum: { } low, Maximum: { } high })
                    return $" This server allows {ConfigValues.Format(low)}–{ConfigValues.Format(high)}{(Spec(setting)?.Unit is { } unit ? " " + unit : "")}.";
                if (constraint is { Kind: ConfigConstraintKind.Exact, Value: { } value })
                    return $" This server uses {Shown(setting, value)}.";
                if (constraint is { Kind: ConfigConstraintKind.ForbiddenValues, ForbiddenValues: { IsDefaultOrEmpty: false } values })
                    return $" This server doesn’t allow {string.Join(" or ", values.Select(item => Shown(setting, item)))}.";
            }
            return "";
        }
    }

    /// <summary>“Frame rate cap 250 fps, …”: the values a fix uses.</summary>
    public static string Values(ImmutableDictionary<string, string> overrides, ConfigCatalog catalog, ConfigCatalogMode mode) =>
        string.Join(", ", overrides.OrderBy(pair => pair.Key, StringComparer.Ordinal).Select(pair =>
            SpecOf(catalog, pair.Key, mode) is { } spec ? $"{spec.Title} {ConfigValues.Display(spec, pair.Value)}" : $"A setting {pair.Value}"));

    private static ConfigSettingSpec? SpecOf(ConfigCatalog catalog, string setting, ConfigCatalogMode mode) =>
        catalog.Setting(setting) is { } found ? ConfigSettingSpec.Create(found, mode) : null;

    private static string SourceDate(string text) =>
        DateTime.TryParseExact(text[..Math.Min(10, text.Length)], "yyyy-MM-dd", CultureInfo.InvariantCulture, DateTimeStyles.None, out var date)
            ? $"checked {date.ToString("dd MMM", CultureInfo.InvariantCulture).ToUpperInvariant()} {date.Year}" : text;
}
