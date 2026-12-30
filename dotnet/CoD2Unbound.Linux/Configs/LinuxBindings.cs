using System.Collections.Immutable;
using System.Globalization;
using CoD2Unbound.Core;

namespace CoD2Unbound.Linux;

internal enum LinuxBindCapture { Unsupported, Cancelled, Reserved, Accepted }

// Only show known action names. An arbitrary bind can contain private text or a command chain.
internal sealed record LinuxBindingEntry(EngineKey Key, ImmutableArray<ConfigBindingAction> Actions,
    bool FromGame, bool Advanced, bool HasReleaseTail)
{
    internal string Title => Advanced ? "Advanced bind" : Actions.IsEmpty ? "Custom binding" :
        string.Join(" and ", Actions.Select(action => action.Title));
}

/// <summary>One snapshot of the focused loadout. Rebuild after a save, profile change or reload.</summary>
internal sealed class LinuxBindings
{
    private readonly ConfigProfileRead profile;
    private readonly ConfigBindings bindings;
    private readonly ImmutableHashSet<EngineKey> advanced;
    private readonly ImmutableArray<ConfigBindingRow> rows;

    internal ImmutableArray<LinuxBindingEntry> Entries { get; }
    internal ImmutableArray<LinuxBindingEntry> Shared => [.. Entries.Where(entry => entry.Actions.Length > 1)];

    internal LinuxBindings(ConfigProfileRead profile, ConfigCatalog catalog, ImmutableDictionary<int, string> gameKeys)
    {
        this.profile = profile;
        var dialect = profile.Document.Dialect;
        var mode = dialect == ConfigDialect.Stock ? ConfigCatalogMode.Stock : ConfigCatalogMode.Cod2x;
        // The Core desktop labels are also used by the shared advanced bind preview.
        bindings = ConfigBindingDetails.ForWindows(profile.Document, catalog, mode, gameKeys);
        advanced = ConfigChains.OwnedChains(profile).Select(chain => EngineKey.Parse(chain.Key))
            .OfType<EngineKey>().ToImmutableHashSet();
        rows = [.. bindings.Actions.Select(action => bindings.Row(action.Name)!)
            .OrderBy(row => row.Action.Group).ThenBy(row => row.Action.Title, StringComparer.CurrentCultureIgnoreCase)];
        Entries = [.. bindings.Entries.Select(entry => new LinuxBindingEntry(entry.Key,
            ConfigBindingDetails.Actions(bindings, entry, dialect), entry.FromGame, advanced.Contains(entry.Key), entry.HasReleaseTail))];
    }

    // Load once off the UI thread for the selected game folder and edition.
    internal static ImmutableDictionary<int, string> ReadGameKeys(string? dataFolder, ConfigDialect dialect) =>
        string.IsNullOrEmpty(dataFolder) ? GameKeys.None : GameKeys.Keys(GameKeys.Files(new LinuxGameFiles(), dataFolder), dialect);

    internal ImmutableArray<ConfigBindingRow> Rows(string search = "")
    {
        string query = search.Trim();
        if (query.Length == 0) return rows;
        bool Match(string value) => value.Contains(query, StringComparison.OrdinalIgnoreCase);
        return [.. rows.Where(row => Match(row.Action.Title) || Match(row.Action.Name) || Match(row.Action.Summary) ||
            row.Keys.Any(key => Match(Label(key)) || Match(key.Spelling)))];
    }

    internal string? GameKeyWords(ConfigBindingRow row) => ConfigBindingDetails.GameKeyWords(bindings, row, Label);
    internal string Describe(EngineKey key) => Entries.FirstOrDefault(entry => entry.Key == key)?.Title ?? "Unbound";

    // Match sdl_event_keynum in src/unix/linux_input.c. The physical grave key takes
    // precedence over its layout symbol. Core's decimal aliases name the Latin-1 table.
    internal static EngineKey? Key(int sdlKeycode, int scancode = 0)
    {
        if (scancode == 53) return new('~');
        if (sdlKeycode is >= 128 and <= 255)
            return new(ConfigDocument.KeyNumber(sdlKeycode.ToString(CultureInfo.InvariantCulture)) ?? sdlKeycode);
        return EngineInputMapping.FromSdlKey(sdlKeycode) is { } number ? new(number) : null;
    }

    internal static EngineKey? Button(int sdlButton) =>
        EngineInputMapping.FromSdlButton(sdlButton) is { } number ? new(number) : null;

    internal static EngineKey? Wheel(double preciseY, int integerY = 0) =>
        EngineInputMapping.FromWheel(preciseY != 0 ? preciseY : integerY) is { } number ? new(number) : null;

    // Unsupported and reserved keys keep the capture open. Escape never means Clear.
    internal static LinuxBindCapture Capture(EngineKey? key) => key switch
    {
        null or { Number: 0 } => LinuxBindCapture.Unsupported,
        { Number: 27 } => LinuxBindCapture.Cancelled,
        { Reserved: true } => LinuxBindCapture.Reserved,
        _ => LinuxBindCapture.Accepted
    };

    internal static string Label(EngineKey key) => key.Number switch
    {
        ';' => ";",
        >= 128 and <= 147 => ((char)int.Parse(key.Spelling, CultureInfo.InvariantCulture)).ToString(),
        150 => "Super", 151 => "Caps Lock", 161 => "Insert", 162 => "Delete", 163 => "Page Down", 164 => "Page Up",
        182 or 183 or 184 => $"Numpad {key.Number - 175}",
        185 or 186 or 187 => $"Numpad {key.Number - 181}",
        188 or 189 or 190 => $"Numpad {key.Number - 187}",
        191 => "Numpad Enter", 192 => "Numpad 0", 193 => "Numpad .", 194 => "Numpad /",
        195 => "Numpad -", 196 => "Numpad +", 197 => "Num Lock", 198 => "Numpad *", 199 => "Numpad =",
        _ => WindowsBindInput.Label(key)
    };

    internal ConfigBindingEdit Assign(string action, ConfigBindingSlot slot, EngineKey key) =>
        Check(bindings.Prepare(profile, action, slot, key));

    internal ConfigBindingEdit Move(EngineKey oldKey, EngineKey key) =>
        Check(bindings.PrepareMove(profile, oldKey, key));

    internal ConfigBindingEdit Clear(EngineKey key) => Check(bindings.PrepareKey(profile, key, null));

    internal ConfigBindingEdit Set(EngineKey key, string action)
    {
        var row = bindings.Row(action) ?? throw new ConfigBindingException(ConfigBindingFailure.UnavailableAction);
        return Check(bindings.PrepareKey(profile, key, ConfigBindingDetails.Value(row.Action)));
    }

    private ConfigBindingEdit Check(ConfigBindingEdit edit)
    {
        if (edit.ProfileId != profile.Profile.Id || !edit.Before.Matches(profile.Version))
            throw new ConfigProfileException(ConfigProfileFailure.Conflict);
        if (edit.OldKey is { Reserved: true })
            throw new ConfigBindingException(ConfigBindingFailure.ReservedKey);
        if (edit.Key is { Number: 27 })
            throw new InvalidOperationException("Escape cancels key capture.");
        if (edit.OldKey is { } old && advanced.Contains(old) || edit.Key is { } next && advanced.Contains(next))
            throw new InvalidOperationException("Change this key in Advanced binds first.");
        // Core checks the first command in the file. A shared key may have a
        // second locked action, and a default key has no line in the file.
        if (!profile.Metadata.Locks.IsEmpty)
        {
            foreach (var entry in Entries.Where(item => item.Key == edit.OldKey || item.Key == edit.Key))
                foreach (var action in entry.Actions)
                    if (profile.Metadata.Locks.Any(name =>
                        name.Equals(action.Name, StringComparison.OrdinalIgnoreCase) ||
                        name.Equals("action:" + action.Name, StringComparison.OrdinalIgnoreCase)))
                        throw new ConfigBindingException(ConfigBindingFailure.Locked, action.Title);
        }
        return edit;
    }

    // Show Describe(edit.Conflict.Key) and ask before setting replaceConflict.
    internal ConfigHistoryEntry? Apply(ConfigStudioSession studio, ConfigBindingEdit edit, bool replaceConflict = false)
    {
        Check(edit);
        return studio.Mutate(edit.ProfileId, store => ConfigBindings.Apply(edit, store, replaceConflict));
    }
}
