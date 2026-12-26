using System.Collections.Immutable;
using System.Text.Json;

namespace CoD2Unbound.Core.Tests;

internal static partial class Program
{
    private static void ReadyCases()
    {
        using var fixture = Fixtures("ready");
        var clock = new FixedClock();
        var check = new ConfigReadyCheck(ConfigCatalog.LoadBundled(), ConfigRules.LoadBundled(), clock);
        Check("CoD2x status 120 keeps its protocol when getinfo advertises stock discovery protocol", () =>
        {
            var status = WireParser.Status([.. WireParser.Marker, .. "statusResponse\n\\protocol\\120\\shortversion\\1.4.6.8\\mod\\0\\g_competitive\\0\n"u8],
                "127.0.0.1:28960", 1, clock.GetUtcNow());
            var info = WireParser.Status([.. WireParser.Marker, .. "infoResponse\n\\protocol\\118\\mod\\0\\clients\\1"u8],
                status.Address, 1, clock.GetUtcNow());
            var combined = status.MergeInfo(info);
            Equal("120", combined.Fields["protocol"]);
            Equal(true, combined.QueryConflicts.IsDefaultOrEmpty);
            Equal("1", combined.Fields["clients"]);
            var contradictory = status with { Fields = status.Fields.Remove("shortversion") };
            Equal(true, contradictory.MergeInfo(info).QueryConflicts.Contains("protocol"));
        });

        Check("A fresh competitive CoD2x reply with no rate cap can flag a saved rules mismatch", () =>
        {
            var status = WireParser.Status([.. WireParser.Marker,
                .. "statusResponse\n\\protocol\\120\\shortversion\\1.4.6.8\\mod\\0\\g_competitive\\1\\sv_maxRate\\0\n"u8],
                "127.0.0.1:28960", 8, clock.GetUtcNow());
            var info = WireParser.Status([.. WireParser.Marker, .. "infoResponse\n\\protocol\\118\\mod\\0\\clients\\0"u8],
                status.Address, 8, clock.GetUtcNow());
            var server = status.MergeInfo(info);
            const ConfigCatalogMode mode = ConfigCatalogMode.Cod2x;
            const string kitProfile = """
                bind F10 "screenshotJpeg kit-extra"
                bind F11 "screenshotJpeg kit-menu"
                bind F12 "screenshotJpeg kit-toujane"
                seta name "Kit Player"
                seta com_maxfps "333"
                """;
            var uncheckedProfile = Profile(kitProfile);
            var unknown = check.Evaluate(server, uncheckedProfile, mode);
            Equal(ConfigReadyStatus.Unknown, unknown.Status);
            Sequence(new[] { "cl_mouseaccel", "m_filter", "r_picmip", "r_picmip_manual" },
                unknown.Details.Where(detail => detail.Status == ConfigRuleStatus.Unknown && !detail.ServerOwned)
                    .Select(detail => detail.Setting));

            var profile = Profile(kitProfile + "\n" + """
                seta cl_mouseAccel "0"
                seta m_filter "0"
                seta r_picmip "1"
                seta r_picmip_manual "1"
                """);
            var report = check.Evaluate(server, profile, mode);
            Equal(ConfigReadyStatus.NeedsChanges, report.Status);
            Equal("250", report.Fixes["com_maxfps"]);
            Equal(ConfigReadyStatus.Unknown, check.Evaluate(
                server with { Fields = server.Fields.Remove("g_competitive") }, profile, mode).Status);

            static ConfigProfileRead Profile(string config)
            {
                var bytes = ImportBytes(config);
                return new(new("kit", "Kit", true), new(bytes.AsSpan(), ConfigDialect.Cod2x), new("Kit"), new(bytes, null));
            }
        });

        Check("what the server sets itself asks nothing of the player", () =>
        {
            // The answer of a CoD2x server with zPAM 4.08, and a loadout that differs only where the server decides.
            var server = WireParser.Status([.. WireParser.Marker,
                .. "statusResponse\n\\protocol\\120\\shortversion\\1.4.6.8\\fs_game\\zpam408\\mod\\1\\sv_maxRate\\0\n"u8],
                "127.0.0.1:28960", 8, clock.GetUtcNow());
            var files = new FixtureProfileFiles();
            var store = new ConfigProfileStore(files, ConfigDialect.Cod2x);
            const string own = "seta cl_maxpackets \"30\"\nseta rate \"5000\"\nseta snaps \"20\"\nseta r_drawSun \"1\"\n";
            const string rest = "seta cl_mouseAccel \"0\"\nseta m_filter \"0\"\nseta r_picmip \"1\"\nseta r_picmip_manual \"1\"\n";
            store.Create("Main", "Main", new(ImportBytes(own + rest + "seta com_maxfps \"333\"\n").AsSpan(), ConfigDialect.Cod2x));
            store.Create("Scrim", "Scrim", new(ImportBytes(own + rest + "seta com_maxfps \"250\"\n").AsSpan(), ConfigDialect.Cod2x));
            store.Select("Main", null);
            var ready = new ServerReadySession(check, new ServerQueryClient(new BrowserUdp(), clock),
                new ConfigStudioSession(files, ConfigDialect.Cod2x, () => false, clock));
            const ConfigCatalogMode mode = ConfigCatalogMode.Cod2x;
            var report = ready.Evaluate(server.Address, server, mode).Report!;
            Equal(ConfigReadyStatus.NeedsChanges, report.Status);
            Equal(false, report.Fits);
            Sequence(["com_maxfps"], report.Changes.Select(item => item.Setting));
            Equal("Scrim", ready.CompatibleAlternative(mode)?.Id);
            ready.UseLoadout("Scrim", mode);
            report = ready.State.Report!;
            Equal(ConfigReadyStatus.NeedsChanges, report.Status);
            Equal(true, report.Fits);
            Sequence(["cl_maxpackets", "r_drawsun", "rate", "snaps"], report.Details
                .Where(item => item.Status == ConfigRuleStatus.Violation).Select(item => item.Setting).Order(StringComparer.Ordinal));
            Equal(null, ready.CompatibleAlternative(mode));
            Equal(false, check.Evaluate(null, store.Read("Scrim"), mode).Fits);
        });

        Check("clearing recent servers and timestamps survives a source-generated round trip", () =>
        {
            const string address = "localhost:28960";
            var library = new LauncherLibrary { Favorites = [address] }.Joined(address, clock.GetUtcNow());
            var cleared = LauncherLibrary.Read(library.ClearRecent().Write().AsMemory());
            Equal(true, cleared.Recent.IsEmpty);
            Equal(true, cleared.Played.IsEmpty);
            Equal(true, cleared.Favorites.Contains(address));
        });

        Check("direct entry carries the observed result and an explicit link edition", () =>
        {
            var input = ServerConnectEntry.Parse("cod2://connect/LOCALHOST", "");
            Equal("localhost:28960", input.Target?.Address);
            Equal<GameEdition?>(GameEdition.Original, input.Edition);
            string copied = ServerAddress.JoinLink(input.Target!.Address, GameEdition.Original)!;
            Equal(input.Target.Address, ServerLink.Parse(copied)?.Target.Address);
            Equal<GameEdition?>(GameEdition.Original, ServerLink.Parse(copied)?.Edition);
            Equal(true, ServerConnectEntry.Parse("localhost:65536", "").InvalidAddress);
            Equal(false, ServerConnectEntry.Parse(" ", "").InvalidAddress);
            Equal(null, ServerConnectEntry.Parse("localhost", "bad;password").Target);
            Equal("one use", ServerConnectEntry.Parse("cod2x://connect%20localhost%20password%20%22one%20use%22", "").Target?.Password);
        });

        Check("every wrong character and every two swapped ones of a join code are caught", () =>
        {
            const string letters = "0123456789ABCDEFGHJKMNPQRSTVWXYZ";
            foreach (string address in new[] { "203.0.113.24:28960", "192.168.1.20:28960", "223.255.255.255:28960", "203.0.113.24:28961", "10.0.0.5:1", "198.51.100.7:65535" })
            {
                string code = JoinCode.For(address)!.Replace("-", "", StringComparison.Ordinal);
                Equal(address.EndsWith(":28960", StringComparison.Ordinal) ? 8 : 12, code.Length);
                Equal(true, JoinCode.TryRead(code.ToLowerInvariant(), out string? read));
                Equal(address, read);
                for (int place = 0; place < code.Length; place++)
                {
                    foreach (char letter in letters.Where(letter => letter != code[place]))
                        Wrong(code[..place] + letter + code[(place + 1)..]);
                    if (place + 1 < code.Length && code[place] != code[place + 1])
                        Wrong(code[..place] + code[place + 1] + code[place] + code[(place + 2)..]);
                }
            }

            static void Wrong(string text)
            {
                Equal(true, JoinCode.TryRead(text, out string? address));
                Equal(null, address);
            }
        });

        Check("Connect to Address takes a join code, and a link never does", () =>
        {
            var right = ServerConnectEntry.Parse(" sc07-266z ", "let me in");
            Equal("203.0.113.24:28960", right.Target?.Address);
            Equal("let me in", right.Target?.Password);
            Equal(true, right.IsJoinCode);
            Equal("Nothing answered at 203.0.113.24:28960.", right.SilentWords.Line);
            Equal(true, right.SilentWords.Meaning!.StartsWith("The code itself is right.", StringComparison.Ordinal));
            Equal(true, ServerConnectEntry.Parse("R2M0-256A", "").SilentWords.Meaning!.StartsWith("This code is for people on the host’s own network.", StringComparison.Ordinal));
            var wrong = ServerConnectEntry.Parse("SC07-26GZ", "");
            Equal(null, wrong.Target);
            Equal(true, wrong.InvalidAddress);
            Equal("This join code can’t be right.", wrong.InvalidWords.Line);
            var name = ServerConnectEntry.Parse("cod2x://connect/myserver", "");
            Equal(false, name.IsJoinCode);
            Equal("myserver:28960", name.Target?.Address);
            Equal("myserver:28960", ServerConnectEntry.Parse("myserver:28960", "").Target?.Address);
            Equal(null, ServerConnectEntry.Parse("203.0.113.24", "").SilentWords.Meaning);
        });

        Check("remembered passwords are per canonical endpoint and clearing one leaves other secrets", () =>
        {
            var platform = new MemoryPlatform("C:/fixture");
            var store = new ServerPasswordStore(platform);
            var secrets = (ISecretStore)platform;
            secrets.WriteAsync(SetupSession.KeySecret, "fixture key", default).GetAwaiter().GetResult();
            store.RememberAsync("LOCALHOST", "first secret").GetAwaiter().GetResult();
            store.RememberAsync("localhost:28961", "second secret").GetAwaiter().GetResult();
            Equal("first secret", Sync(store.ReadAsync("localhost:28960")));
            store.RememberAsync("LOCALHOST:28960", null).GetAwaiter().GetResult();
            Equal(null, Sync(store.ReadAsync("localhost")));
            Equal("second secret", Sync(store.ReadAsync("localhost:28961")));
            Equal("fixture key", Sync(secrets.ReadAsync(SetupSession.KeySecret, default)));
        });

        Check("ready check switches the inspected loadout and uses a disposable, endpoint-bound fix", () =>
        {
            var rows = fixture.RootElement.GetProperty("cases").EnumerateArray().ToArray();
            var original = rows.Single(row => row.String("name") == "competitive");
            var compatible = rows.Single(row => row.String("name") == "compatible");
            var files = new FixtureProfileFiles();
            var store = new ConfigProfileStore(files, ConfigDialect.Cod2x);
            store.Create("Main", "Main", new(original.Bytes("input"), ConfigDialect.Cod2x));
            store.Create("Scrim", "Scrim", new(compatible.Bytes("input"), ConfigDialect.Cod2x));
            store.Select("Main", null);
            bool playing = false;
            var studio = new ConfigStudioSession(files, ConfigDialect.Cod2x, () => playing, clock);
            var ready = new ServerReadySession(check, new ServerQueryClient(new BrowserUdp(), clock), studio);
            var server = new GameServer("127.0.0.1:28960", Fields(original.GetProperty("fields")), 12, [], clock.GetUtcNow());
            var link = LaunchLink.Direct(server.Address);
            const ConfigCatalogMode mode = ConfigCatalogMode.Cod2x;
            Equal(ConfigReadyStatus.NeedsChanges, ready.Evaluate(server.Address, server, mode).Report?.Status);
            Equal("Scrim", ready.CompatibleAlternative(mode)?.Id);
            ready.UseLoadout("Scrim", mode);
            Equal(ConfigReadyStatus.MatchesKnownRules, ready.State.Report?.Status);
            Equal("Scrim", ready.Prepare(link, server, mode)?.ProfileId);
            Equal("Main", store.ActiveSelection().ProfileId);
            playing = true;
            ProfileRejects(ConfigProfileFailure.GameRunning, () => ready.Undo(mode));
            playing = false;
            ready.Undo(mode);
            ready.Fix();
            Equal(null, ready.Prepare(LaunchLink.Direct("127.0.0.1:28961"), server, mode));
            var choice = ready.Prepare(link, server, mode);
            Equal("250", choice?.Connection?.Values["com_maxfps"]);
            var prepared = studio.PrepareClientLaunch(new(GameEdition.Cod2x, new(), "data", "home") { Link = link, ServerLoadout = choice });
            Equal(true, prepared.Studio?.ConnectionIsolated);
            Equal(true, studio.IsTemporaryServerLoadout);
            Equal("250", prepared.Connection?.Values["com_maxfps"]);
            studio.CancelLaunch();
            Equal(false, studio.IsTemporaryServerLoadout);
            Equal("Main", store.ActiveSelection().ProfileId);
            Equal("333", store.Read("Main").Document.EffectiveSetting("com_maxfps"));
            Equal(0, store.History("Main").Count(entry => entry.Source == ConfigHistorySource.GameSession));

            prepared = studio.PrepareClientLaunch(new(GameEdition.Cod2x, new(), "data", "home") { Link = link, ServerLoadout = choice });
            var game = new GameProcessIdentity(41, clock.GetUtcNow());
            string temporary = prepared.Studio!.ProfileId;
            studio.CommitLaunch(game);
            files.Files[$"main/players/{temporary}/config_mp.cfg"] = ImportBytes("seta com_maxfps 250\n");
            var home = new MemoryPlatform("/game-home");
            foreach (var (path, bytes) in files.Files)
                home.WriteAsync(path, bytes, default).GetAwaiter().GetResult();
            var display = Sync(ConfigProfileStore.ReadChoicesAsync(home, ["Main", "Scrim", temporary], dialect: ConfigDialect.Cod2x));
            Equal(2, display.Length);
            Equal("Main", display.Single(profile => profile.IsActive).Id);
            Equal("Main", Sync(ConfigProfileStore.ReadActiveForDisplayAsync(home))?.Id);

            // Finish with a new Studio instance, as Windows does when it reconciles after exit.
            studio = new(files, ConfigDialect.Cod2x, () => false, clock);
            studio.ReconcileGames([]);
            studio.ReconcileGames([]);
            Equal("Main", store.ActiveSelection().ProfileId);
            Equal(false, files.DirectoryExists($"main/players/{temporary}"));
            var gameEntry = store.History("Main").Single(entry => entry.Source == ConfigHistorySource.GameSession);
            Equal(true, gameEntry.Before.Matches(gameEntry.After));
            Equal("333", store.Read("Main").Document.EffectiveSetting("com_maxfps"));
            Equal(0, store.History("Scrim").Count(entry => entry.Source == ConfigHistorySource.GameSession));
        });

        foreach (var row in fixture.RootElement.GetProperty("cases").EnumerateArray())
            Check("Swift Ready Check " + row.GetProperty("name").GetString(), () =>
            {
                var mode = row.GetProperty("mode").GetString() == "cod2x" ? ConfigCatalogMode.Cod2x : ConfigCatalogMode.Stock;
                ImmutableArray<byte> bytes = [.. row.GetProperty("input").GetBytesFromBase64()];
                var document = new ConfigDocument(bytes.AsSpan(), mode == ConfigCatalogMode.Cod2x ? ConfigDialect.Cod2x : ConfigDialect.Stock);
                var metadata = new ConfigStudioMetadata("Fixture")
                {
                    Locks = row.GetProperty("locks").EnumerateArray().Select(item => item.GetString()!).ToImmutableHashSet()
                };
                var profile = new ConfigProfileRead(new("Fixture", "Fixture", true), document, metadata, new(bytes, null));
                var age = row.GetProperty("age");
                var server = new GameServer("localhost", Fields(row.GetProperty("fields")), 12, [],
                    age.ValueKind == JsonValueKind.Number ? clock.GetUtcNow().AddSeconds(-age.GetInt32()) : null,
                    [.. row.GetProperty("conflicts").EnumerateArray().Select(item => item.GetString()!)]);
                var result = check.Evaluate(server, profile, mode, requireFresh: row.GetProperty("requireFresh").GetBoolean());
                Equal(row.GetProperty("status").GetString(), Camel(result.Status.ToString()));
                Equal(row.GetProperty("summary").GetString(), result.Summary);
                Sequence(row.GetProperty("ids").EnumerateArray().Select(item => item.GetString()), result.RulesetIds.Select(item => (string?)item));
                Sequence(Fields(row.GetProperty("fixes")).OrderBy(item => item.Key), result.Fixes.OrderBy(item => item.Key));
                Sequence(Fields(row.GetProperty("facts")).OrderBy(item => item.Key), result.Facts.OrderBy(item => item.Key));
                var details = row.GetProperty("details").EnumerateArray().ToArray();
                Equal(details.Length, result.Details.Length);
                foreach (var (expected, actual) in details.Zip(result.Details))
                {
                    Equal(expected.GetProperty("setting").GetString(), actual.Setting);
                    Equal(expected.GetProperty("status").GetString(), Camel(actual.Status.ToString()));
                    Equal(expected.GetProperty("reason").GetString(), actual.Reason);
                }
                Sequence(row.GetProperty("limitations").EnumerateArray().Select(item => item.GetString()),
                    result.Limitations.Select(item => (string?)item));
                var words = ServerReadyWords.For(result, "Fixture", ConfigCatalog.LoadBundled(), ConfigRules.LoadBundled(), mode);
                var said = row.GetProperty("words");
                Equal(said.String("kind"), Camel(words.Kind.ToString()));
                Equal(said.String("title"), words.Title);
                Equal(said.String("message"), words.Message);
                Equal(said.String("serverSets"), words.ServerSets);
                Sequence(said.Strings("changes"), words.Changes.Select(change => change.Text));
                Sequence(said.Strings("fixes"), words.Fixes);
                Equal(said.String("values"), ServerReadyWords.Values(result.Fixes, ConfigCatalog.LoadBundled(), mode));
                Sequence(said.Strings("exact"), words.Exact);
                if (result.Fixes.IsEmpty)
                    return;
                var connection = new ConfigServerConnection();
                connection.Select("LOCALHOST");
                connection.Fix(result);
                Equal("localhost:28960", connection.Address);
                Equal<ConfigConnectionLaunch?>(null, connection.Launch(LaunchLink.Direct("localhost:28961"), profile, result));
                var launch = connection.Launch(LaunchLink.Direct("localhost"), profile, result);
                Equal(result.Fixes, launch!.Values);
                var changed = profile with { Version = profile.Version with { Config = [1] } };
                try
                {
                    _ = connection.Launch(LaunchLink.Direct("localhost"), changed, result);
                    throw new InvalidDataException("Changed loadout was accepted.");
                }
                catch (InvalidOperationException error)
                {
                    Equal("The server rules or loadout changed. Review this connection again.", error.Message);
                }
            });
    }

    private static string Camel(string value) => char.ToLowerInvariant(value[0]) + value[1..];
    private static ImmutableDictionary<string, string> Fields(JsonElement value) =>
        value.EnumerateObject().ToImmutableDictionary(item => item.Name, item => item.Value.GetString()!, StringComparer.Ordinal);
}
