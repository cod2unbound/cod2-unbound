using System.Security.Cryptography;
using System.Text;
using System.Text.Json;

namespace CoD2Unbound.Core.Tests;

internal static partial class Program
{
    private static void SettingsCases()
    {
        using var file = Fixtures("settings");
        var root = file.RootElement;
        Check("a tip page is taken only from Ko-fi, and none is shown without an address", () =>
        {
            Equal(null, TipPage.Page(""));
            Equal("https://ko-fi.com/example", TipPage.Page("https://ko-fi.com/example")!.AbsoluteUri);
            foreach (string wrong in new[] { "example", "http://ko-fi.com/example", "https://ko-fi.com/", "https://ko-fi.com.example.org/a",
                "https://ko-fi.com/a?b", "https://ko-fi.com/a\n" })
                Equal(null, TipPage.Page(wrong));
            Equal(TipPage.Address.Length == 0, TipPage.Link is null);
        });
#if COD2_CODX_147
        Check("translation consent is independent and limited to a CoD2x client", () =>
        {
            var old = GameSettingsJson.Decode("""{"sendCoD2xReports":true}"""u8.ToArray());
            Equal(false, old.ShareCoD2xTranslations);
            var choice = old.ShareTranslations(true) with { SendCoD2xReports = false };
            var saved = GameSettingsJson.Decode(GameSettingsJson.Encode(choice));
            Equal(choice.TranslationInstallId, saved.TranslationInstallId);
            Equal(true, saved.ShareCoD2xTranslations);
            Equal(false, saved.SendCoD2xReports);
            var request = new ClientLaunchRequest(GameEdition.Cod2x, saved, WindowsData, WindowsHome);
            var start = System.Collections.Immutable.ImmutableDictionary<string, string?>.Empty.WithTranslationConsent(request, "saved.json");
            Equal("saved.json", start["COD2_UNBOUND_LANGUAGE_SETTINGS"]);
            var launch = WindowsLaunchPlan.Client(request, new(GameEdition.Cod2x, EngineRole.Client, BinaryPath), WorkingDirectory);
            Equal("@user/launcher/" + GameSettingsStorage.FileName, launch.Start.EnvironmentChanges["COD2_UNBOUND_LANGUAGE_SETTINGS"]);
            Equal("1", start["COD2_UNBOUND_COD2X_LANGUAGES"]);
            Equal(saved.TranslationInstallId?.ToString("D"), start["COD2_UNBOUND_LANGUAGE_INSTALL_ID"]);
            foreach (var stopped in new[] { start.WithTranslationConsent(), start.WithTranslationConsent(request with { Settings = old }),
                         start.WithTranslationConsent(request with { Edition = GameEdition.Original }) })
                Equal(true, stopped.Values.All(value => value is null));
            Equal(null, saved.ShareTranslations(false).TranslationInstallId);
            Equal(false, GameSettingsJson.Decode("""{"shareCoD2xTranslations":true}"""u8.ToArray()).ShareCoD2xTranslations);
        });
#endif
        Check("fresh settings", () => SettingsEqual(root.GetProperty("fresh"), new()));
        foreach (var row in root.GetProperty("settings").EnumerateArray())
        {
            Check($"settings {row.String("id")}", () =>
            {
                bool accepted = row.TryGetProperty("decoded", out var decoded);
                GameSettings? actual = null;
                try { actual = GameSettingsJson.Decode(Encoding.UTF8.GetBytes(row.String("json")!)); }
                catch (JsonException) { }
                Equal(accepted, actual is not null);
                if (actual is null)
                    return;
                SettingsEqual(decoded, actual);
                SettingsEqual(row.GetProperty("reset"), actual.Reset(new()));
                Equal(row.GetProperty("centimetres").GetDouble(), actual.CentimetresPer360!.Value);
            });
        }
        foreach (var row in root.GetProperty("tags").EnumerateArray())
            Check($"release tag {row.String("input")}", () => Equal(row.String("version"), ReleaseNotes.Version(row.String("input")!)));
        foreach (var row in root.GetProperty("versions").EnumerateArray())
            Check($"release version {row.String("candidate")} over {row.String("current")}", () =>
                Equal(row.GetProperty("newer").GetBoolean(), ReleaseNotes.IsNewer(row.String("candidate")!, row.String("current")!)));
        foreach (var row in root.GetProperty("release").EnumerateArray())
            Check($"release feed {row.Int("id")}", () => ReleaseEqual(row, ReleaseNotes.Parse(Encoding.UTF8.GetBytes(row.String("json")!), fileName: MacArchive)));
        foreach (var (row, id) in root.GetProperty("releaseTexts").EnumerateArray().Select((row, id) => (row, id)))
            Check($"release text {id}", () =>
            {
                string text = row.String("text")!;
                Sequence(Notes(row, "notes"), ReleaseNotes.Items(text, leavingOut: null));
                Sequence(Notes(row, "onMac"), ReleaseNotes.Items(text, leavingOut: "On Windows"));
                Sequence(Notes(row, "onWindows"), ReleaseNotes.Items(text));
                Sequence(Notes(row, "three"), ReleaseNotes.Items(text, limit: 3, length: 30, leavingOut: null));
            });
        Check("What's New has the points for players of our real releases", () =>
        {
            // The published texts of four releases and their entries in CHANGELOG.md. CoreTests.swift has the same table.
            string[] groups = ["A player for your recordings", "Custom maps and mods", "Game files and setups", "Joining and playing",
                "On Mac", "On Windows", "Getting help"];
            (int Count, string[] Groups, string First)[] expected =
            [
                (5, [""], "Setup can find a complete game copy in the standard CrossOver and Wine folders"),
                (6, [""], "CoD2 Unbound now runs on Windows 10 (22H2) and Windows 11, on x64 PCs"),
                (10, [""], "On Windows, the game's resolution list now comes from your display, as in the original game"),
                (12, groups, "Library › Demos opens a recording")
            ];
            foreach (var (row, id) in root.GetProperty("releaseTexts").EnumerateArray().Take(8).Select((row, id) => (row, id)))
            {
                // What Windows shows, what a Mac shows, and everything: the places go to the groups that are left.
                var items = ReleaseNotes.Items(row.String("text")!);
                Sequence(items, ReleaseNotes.Items(row.String("text")!, leavingOut: "On Mac"));
                foreach (string? other in new[] { "On Mac", "On Windows", null })
                {
                    var shown = ReleaseNotes.Items(row.String("text")!, leavingOut: other);
                    Equal(expected[id / 2].Count, shown.Length);
                    Sequence(expected[id / 2].Groups.Where(group => group != other), shown.Select(item => item.Tag).Distinct());
                    Equal(expected[id / 2].First, shown[0].Title);
                }
                Equal(false, items.Any(item => item.Title.Contains('<') || item.Detail.Contains('<') || item.Title.Contains("**", StringComparison.Ordinal)));
            }
        });
        foreach (var row in root.GetProperty("offers").EnumerateArray())
            Check($"release offer {row.String("id")}", () =>
                Equal(row.GetProperty("offered").GetBoolean(), ReleasePackage.Offer(row.String("version")!, row.String("archive")!,
                    row.GetProperty("assets").EnumerateArray().Select(Asset)) is not null));
        foreach (var row in root.GetProperty("checksums").EnumerateArray())
            Check("release checksum", () => Equal(row.String("hash"), ReleasePackage.Checksum(
                Encoding.UTF8.GetBytes(row.String("input")!), row.String("archive")!)));
        foreach (var row in root.GetProperty("joins").EnumerateArray())
        {
            Check($"join eligibility {row.String("engine")}", () =>
            {
                var fields = row.GetProperty("fields");
                var server = fields.ValueKind == JsonValueKind.Null ? null : new GameServer("127.0.0.1", Dictionary(fields), 50, []);
                Equal(row.String("result"), Key(GameCapabilities.CheckJoin(Edition(row), server, row.GetProperty("lookedUp").GetBoolean())));
            });
        }
        foreach (var row in root.GetProperty("displays").EnumerateArray())
        {
            Check($"display capability {row.String("native")}", () =>
            {
                static DisplayResolution Display(string value)
                {
                    var parts = value.Split('x');
                    return new(int.Parse(parts[0], System.Globalization.CultureInfo.InvariantCulture), int.Parse(parts[1], System.Globalization.CultureInfo.InvariantCulture));
                }
                var native = Display(row.String("native")!);
                var sizes = DisplayResolutions.Offered(native, row.Strings("modes").Select(value => Display(value!)));
                Sequence(row.Strings("offered"), sizes.Select(size => size.ToString()));
                Equal(row.String("initial"), DisplayResolutions.Initial(native).ToString());
                Equal(row.String("fitting"), DisplayResolutions.Fitting("3024x1964", sizes).ToString());
                Equal(row.String("invalid"), DisplayResolutions.Fitting("wide", sizes).ToString());
            });
        }
        Check("settings storage private seam", () => SettingsStorage().GetAwaiter().GetResult());
        Check("optional launcher settings round trip and reset", () =>
        {
            var legacy = GameSettingsJson.Decode("{}"u8.ToArray());
            Equal(UsageConsent.NotAsked, legacy.UsageConsent);
            Equal<WindowsRenderMode?>(null, legacy.WindowsRenderer);
            var edited = legacy.WithUsageConsent(UsageConsent.Yes) with { WindowsRenderer = WindowsRenderMode.DirectX7 };
            var restored = GameSettingsJson.Decode(GameSettingsJson.Encode(edited));
            Equal(UsageConsent.Yes, restored.UsageConsent);
            Equal<WindowsRenderMode?>(WindowsRenderMode.DirectX7, restored.WindowsRenderer);
            Equal(UsageConsent.Yes, restored.Reset(new()).UsageConsent);
            Equal<WindowsRenderMode?>(null, restored.Reset(new()).WindowsRenderer);
        });
        Check("Windows usage consent migrates without changing the answer", () =>
        {
            Equal(UsageConsent.Yes, GameSettingsJson.Decode("""{"sendUsageData":true}"""u8.ToArray()).UsageConsent);
            Equal(UsageConsent.No, GameSettingsJson.Decode("""{"usageDataAsked":true}"""u8.ToArray()).UsageConsent);
            Equal(UsageConsent.No, GameSettingsJson.Decode("""{"usageConsent":"no","sendUsageData":true}"""u8.ToArray()).UsageConsent);
            Equal(UsageConsent.NotAsked, GameSettingsJson.Decode("""{"usageConsent":"future","sendUsageData":true}"""u8.ToArray()).UsageConsent);
            using var encoded = JsonDocument.Parse(GameSettingsJson.Encode(new GameSettings().WithUsageConsent(UsageConsent.No)));
            Equal("no", encoded.RootElement.String("usageConsent"));
            Equal(false, encoded.RootElement.TryGetProperty("sendUsageData", out _));
            Equal(false, encoded.RootElement.TryGetProperty("usageDataAsked", out _));
        });
        Check("stream archive SHA-256 verification", () =>
        {
            byte[] input = "archive fixture"u8.ToArray();
            string digest = Convert.ToHexString(SHA256.HashData(input));
            using var stream = new MemoryStream(input);
            Equal(true, ReleasePackage.VerifyArchive(stream, input.Length, digest));
            stream.Position = 0;
            Equal(false, ReleasePackage.VerifyArchive(stream, input.Length - 1, digest));
            stream.Position = 0;
            Equal(false, ReleasePackage.VerifyArchive(stream, input.Length + 1, digest));
            stream.Position = 0;
            Equal(false, ReleasePackage.VerifyArchive(stream, input.Length, new string('f', 64)));
        });
        Check("update activity interlock", () =>
        {
            Equal(null, ReleasePackage.Block(gameRunning: false, serversRunning: false));
            Equal(UpdateBlock.GameRunning, ReleasePackage.Block(gameRunning: true, serversRunning: true));
            Equal(UpdateBlock.ServersRunning, ReleasePackage.Block(gameRunning: false, serversRunning: true));
        });
    }

    private static void SettingsEqual(JsonElement expected, GameSettings settings)
    {
        using var actualDoc = JsonDocument.Parse(GameSettingsJson.Encode(settings));
        var actual = actualDoc.RootElement;
        Sequence(expected.EnumerateObject().Select(field => field.Name).Order(StringComparer.Ordinal),
            actual.EnumerateObject().Select(field => field.Name).Order(StringComparer.Ordinal));
        foreach (var field in expected.EnumerateObject())
        {
            if (field.Name == "dismissedWarnings")
                Sequence(expected.Strings(field.Name), actual.Strings(field.Name).Order(StringComparer.Ordinal));
            else if (field.Name is "sensitivity" or "dpi" or "volume")
                Equal(field.Value.GetDouble(), actual.GetProperty(field.Name).GetDouble());
            else if (!JsonElement.DeepEquals(field.Value, actual.GetProperty(field.Name)))
                throw new InvalidDataException($"Setting {field.Name}: expected {field.Value}, got {actual.GetProperty(field.Name)}.");
        }
    }

    private static ReleaseAsset Asset(JsonElement asset) =>
        new(asset.String("name")!, asset.GetProperty("size").GetInt64(), new(asset.String("url")!, UriKind.RelativeOrAbsolute));

    private static IEnumerable<ReleaseNoteItem> Notes(JsonElement row, string name) => row.GetProperty(name).EnumerateArray()
        .Select(note => new ReleaseNoteItem(note.String("tag")!, note.String("title")!, note.String("detail")!));

    // The shared fixtures come from the Mac launcher, so their releases carry its file.
    private static string MacArchive(string version) => $"CoD2-Unbound-{version}-macos-arm64.zip";

    private static void ReleaseEqual(JsonElement expected, ReleaseFeed actual)
    {
        Equal(expected.String("latestVersion"), actual.LatestVersion);
        Sequence(expected.GetProperty("assets").EnumerateArray().Select(Asset), actual.LatestAssets);
        Sequence(Notes(expected, "notes"), actual.LatestNotes);

        var dispatches = expected.GetProperty("dispatches").EnumerateArray().Select(dispatch =>
        {
            var date = dispatch.GetProperty("date");
            return new ReleaseDispatch(dispatch.String("stamp")!, dispatch.String("title")!, dispatch.String("summary")!,
                dispatch.String("link"), date.ValueKind == JsonValueKind.Null ? null : DateTimeOffset.FromUnixTimeSeconds(date.GetInt64()),
                dispatch.String("version"));
        });
        Sequence(dispatches, actual.Dispatches);
    }

    private static async Task SettingsStorage()
    {
        var folder = new MemoryPlatform("/private/fixture");
        var store = new GameSettingsStorage(folder);
        Equal(false, (await store.ReadAsync()).IntroFilmsPlayed);
        await folder.WriteAsync("launcher-settings.json", [.. "{}"u8], CancellationToken.None);
        Equal(true, (await store.ReadAsync()).IntroFilmsPlayed);
        var saved = new GameSettings { Dpi = 1600, Engine = GameEdition.Original, DismissedWarnings = ["switch-version"] };
        await store.WriteAsync(saved);
        var restored = await store.ReadAsync();
        Equal(saved.Dpi, restored.Dpi);
        Equal(saved.Engine, restored.Engine);
        Equal(saved.IntroFilmsPlayed, restored.IntroFilmsPlayed);
        Equal(true, saved.DismissedWarnings.SetEquals(restored.DismissedWarnings));
    }
}
