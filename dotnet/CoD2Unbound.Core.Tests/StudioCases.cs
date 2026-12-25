using System.Collections.Immutable;
using System.Text.Json;

namespace CoD2Unbound.Core.Tests;

internal static partial class Program
{
    private static void StudioCases()
    {
        using var fixture = Fixtures("studio");
        var catalog = ConfigCatalog.LoadBundled();
        foreach (var row in fixture.RootElement.GetProperty("bindings").EnumerateArray())
            Check("Swift binding groups and effective bindings " + row.GetProperty("mode").GetString(), () =>
            {
                bool cod2x = row.GetProperty("mode").GetString() == "cod2x";
                var document = new ConfigDocument(row.GetProperty("input").GetBytesFromBase64(),
                    cod2x ? ConfigDialect.Cod2x : ConfigDialect.Stock);
                var binds = new ConfigBindings(document, catalog, cod2x ? ConfigCatalogMode.Cod2x : ConfigCatalogMode.Stock);
                Sequence(row.GetProperty("entries").EnumerateArray().Select(entry => (
                        entry.GetProperty("key").GetString()!, entry.GetProperty("binding").GetString()!,
                        entry.GetProperty("action").GetString(), entry.GetProperty("hasReleaseTail").GetBoolean())),
                    binds.Entries.Select(entry => (entry.Key.Spelling, entry.Text, entry.Action, entry.HasReleaseTail)));
                Sequence(row.GetProperty("actions").EnumerateArray().Select(action => (
                        action.GetProperty("name").GetString()!, action.GetProperty("title").GetString()!,
                        action.GetProperty("group").GetString()!)),
                    binds.Actions.Select(action => (action.Name, action.Title,
                        action.Group == ConfigBindingGroup.GameUI ? "gameUI" : action.Group.ToString().ToLowerInvariant())));
            });
        using var shared = Fixtures("shared/game-keys");
        foreach (var row in shared.RootElement.GetProperty("keys").EnumerateArray().Concat(shared.RootElement.GetProperty("edits").EnumerateArray()))
            Check("the game's own keys in Binds: " + row.GetProperty("name").GetString(), () =>
            {
                var keys = GameKeys.Keys(row.GetProperty("files").EnumerateObject().ToImmutableDictionary(item => item.Name,
                    item => ConfigDocument.Encode(item.Value.GetString()!)), ConfigDialect.Cod2x);
                ConfigBindings Binds(ConfigDocument document) => new(document, catalog, ConfigCatalogMode.Cod2x, null, keys);
                var studio = new ConfigStudioSession(new FixtureProfileFiles(), ConfigDialect.Cod2x, () => false, new FixedClock());
                var profile = studio.Create("Main", "Main", new(ConfigDocument.Encode(row.GetProperty("config").GetString()!), ConfigDialect.Cod2x));
                studio.Select("Main");
                if (row.TryGetProperty("edit", out var change))
                {
                    var edit = Binds(profile.Document).Prepare(profile, change.GetProperty("action").GetString()!,
                        change.GetProperty("slot").GetString() == "primary" ? ConfigBindingSlot.Primary : ConfigBindingSlot.Secondary,
                        change.GetProperty("key").GetString() is { } key ? EngineKey.Parse(key) : null);
                    Equal(row.GetProperty("conflict").GetString(), edit.Conflict?.Text);
                    _ = studio.Mutate("Main", store => ConfigBindings.Apply(edit, store, true));
                }
                var document = studio.State.Current!.Document;
                Sequence(row.GetProperty("expected").EnumerateArray().Select(item => (item[0].GetString()!, item[1].GetString()!, item[2].GetBoolean())),
                    Binds(document).Entries.Select(entry => (entry.Key.Spelling.ToLowerInvariant(), entry.Text, entry.FromGame)));
                if (row.TryGetProperty("text", out var text))
                    Equal(text.GetString(), System.Text.Encoding.Latin1.GetString(document.Serialized.AsSpan()));
            });
        Check("Binds says in words which keys are the game's own", () =>
        {
            var keys = ImmutableDictionary<int, string>.Empty.Add('w', "+forward").Add('u', "+forward");
            string? Words(string config)
            {
                var binds = ConfigBindingDetails.ForWindows(new(ConfigDocument.Encode(config), ConfigDialect.Cod2x), catalog, ConfigCatalogMode.Cod2x, keys);
                return ConfigBindingDetails.GameKeyWords(binds, binds.Row("+forward")!, key => key.Spelling.ToUpperInvariant());
            }
            Equal("The game’s own keys", Words(""));
            Equal("The game’s own key", Words("unbind u\n"));
            Equal("W is the game’s own key", Words("bind u \"+forward\"\n"));
            Equal<string?>(null, Words("unbindall\nbind u \"+forward\"\n"));
        });
        Check("a locked action keeps the game's own key for it", () =>
        {
            var studio = new ConfigStudioSession(new FixtureProfileFiles(), ConfigDialect.Cod2x, () => false, new FixedClock());
            var profile = studio.Create("Main", "Main", new([], ConfigDialect.Cod2x));
            studio.Select("Main");
            var locked = profile with { Metadata = profile.Metadata with { Locks = ["action:+activate"] } };
            var binds = new ConfigBindings(profile.Document, catalog, ConfigCatalogMode.Cod2x, null,
                ImmutableDictionary<int, string>.Empty.Add('f', "+activate"));
            try
            {
                _ = binds.Prepare(locked, "+forward", ConfigBindingSlot.Primary, EngineKey.Parse("f"));
                throw new InvalidDataException("Took a key from a locked action.");
            }
            catch (ConfigBindingException error) { Equal(ConfigBindingFailure.Locked, error.Failure); }
        });
        foreach (var row in fixture.RootElement.GetProperty("keyboard").EnumerateArray())
            Check("Swift SDL engine key " + row.GetProperty("sdl").GetInt32(), () =>
            {
                var expected = row.GetProperty("number");
                Equal(expected.ValueKind == JsonValueKind.Null ? (int?)null : expected.GetInt32(),
                    EngineInputMapping.FromSdlKey(row.GetProperty("sdl").GetInt32()));
            });
        var rules = ConfigRules.LoadBundled();
        foreach (var row in fixture.RootElement.GetProperty("rules").EnumerateArray())
            Check("Swift ruleset " + row.GetProperty("ruleset").GetString() + " " + row.GetProperty("setting").GetString(), () =>
            {
                var mode = row.GetProperty("mode").GetString() == "cod2x" ? ConfigCatalogMode.Cod2x : ConfigCatalogMode.Stock;
                var result = rules.Evaluate(row.GetProperty("setting").GetString()!, row.GetProperty("value").GetString(),
                    [row.GetProperty("ruleset").GetString()!], mode);
                Equal(row.GetProperty("status").GetString(), result.Status.ToString().ToLowerInvariant());
                Equal(row.GetProperty("reason").GetString(), result.Reason);
                Equal(row.GetProperty("owned").GetBoolean(), result.ServerOwned);
                Sequence(row.GetProperty("sources").EnumerateArray().Select(item => item.GetString()!), result.Sources.Select(item => item.SourceURL));
            });
    }
}
