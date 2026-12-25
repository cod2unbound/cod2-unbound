using System.Collections.Immutable;

namespace CoD2Unbound.Core;

public static class ConfigBindingDetails
{
    private static readonly IReadOnlyDictionary<string, string> WindowsLabels = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase)
    {
        ["+forward"] = "Forward",
        ["+talk"] = "Voice chat"
    };

    public static ConfigBindings ForWindows(ConfigDocument document, ConfigCatalog catalog, ConfigCatalogMode mode,
        ImmutableDictionary<int, string>? gameKeys = null) => new(document, catalog, mode, WindowsLabels, gameKeys);

    /// <summary>Which of an action's keys the game set, in words; null when the loadout names them all.</summary>
    public static string? GameKeyWords(ConfigBindings bindings, ConfigBindingRow row, Func<EngineKey, string> name)
    {
        string[] own = [.. bindings.Entries.Where(entry => entry.FromGame && row.Keys.Contains(entry.Key)).Select(entry => name(entry.Key))];
        return own.Length == 0 ? null
            : own.Length == row.Keys.Length ? own.Length == 1 ? "The game’s own key" : "The game’s own keys"
            : string.Join(" and ", own) + (own.Length == 1 ? " is the game’s own key" : " are the game’s own keys");
    }

    public static ImmutableArray<ConfigBindingAction> Actions(ConfigBindings bindings, ConfigBindingEntry entry, ConfigDialect dialect)
    {
        var lookup = bindings.Actions.ToDictionary(action => action.Name, StringComparer.OrdinalIgnoreCase);
        return [.. new ConfigDocument(entry.Bytes.AsSpan(), dialect).Commands.Where(command => command.Tokens.Length == 1)
            .Select(command => lookup.GetValueOrDefault(command.Tokens[0].Text)).OfType<ConfigBindingAction>().Distinct()];
    }

    public static string Title(ConfigBindings bindings, ConfigBindingEntry entry, ConfigDialect dialect)
    {
        var actions = Actions(bindings, entry, dialect);
        return actions.IsEmpty ? entry.Text : string.Join(" and ", actions.Select(action => action.Title));
    }

    public static ImmutableArray<ConfigBindingEntry> Shared(ConfigBindings bindings, ConfigDialect dialect) =>
        [.. bindings.Entries.Where(entry => Actions(bindings, entry, dialect).Length >= 2)];

    public static ImmutableArray<byte> Value(ConfigBindingAction action) => [.. ConfigDocument.Encode(action.Name)];
}
