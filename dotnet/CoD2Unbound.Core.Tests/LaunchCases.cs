using System.Collections.Immutable;
using System.Globalization;
using System.Text.Json;

namespace CoD2Unbound.Core.Tests;

internal static partial class Program
{
    private const string WindowsData = @"D:\Game data";
    private const string WindowsHome = @"C:\User Home\";
    private const string BinaryPath = @"C:\Program Files\CoD2\cod2_win32.exe";
    private const string DedicatedBinary = @"C:\Program Files\CoD2\cod2_win32_ded.exe";
    private const string WorkingDirectory = @"C:\Program Files\CoD2";

    private static void LaunchCases()
    {
        using var file = Fixtures("launch");
        var root = file.RootElement;
        CampaignCases(root.GetProperty("campaign"));
        Check("private invitation keeps its edition and group through Connect and launch", () =>
        {
            const string group = "0123456789abcdef0123456789abcdef";
            const string address = "192.168.1.20:28961";
            foreach (var edition in Enum.GetValues<GameEdition>())
            {
                var invite = PrivateInvitation.Create(address, edition, group)!;
                var entry = ServerConnectEntry.Parse(invite.Url, "example");
                Equal(invite, entry.Target?.Invitation);
                Equal(edition, entry.Edition);
                Equal("example", entry.Target?.Password);
                var request = new ClientLaunchRequest(edition, new(), WindowsData, WindowsHome)
                    { Link = LaunchLink.Direct(address) with { Invitation = invite } };
                var plan = WindowsLaunchPlan.Client(request, new(edition, EngineRole.Client, BinaryPath), WorkingDirectory);
                Equal(address + "/" + group, plan.Start.EnvironmentChanges["COD2_PRIVATE_INVITE"]);
                Equal(false, plan.Start.EngineArguments.Any(arg => arg.Contains(group, StringComparison.Ordinal)));
                Equal(false, invite.ToString().Contains(group, StringComparison.Ordinal));
                foreach (string bad in new[] { invite.Url + "/", invite.Url + "?password=x", invite.Url[..^1],
                    invite.Url.Replace(group, group.ToUpperInvariant(), StringComparison.Ordinal),
                    invite.Url.Replace(address, "localhost:28960", StringComparison.Ordinal) })
                    Equal(null, ServerConnectEntry.Parse(bad, "").Target);
            }
        });
        Check("microphone choice stays out of launch arguments and only reaches Original", () =>
        {
            foreach (var edition in Enum.GetValues<GameEdition>())
            foreach (var choice in new string?[] { null, "off", "name:Desk Δ", "name:", "name:bad\0input" })
            {
                var settings = GameSettingsJson.Decode(GameSettingsJson.Encode(new GameSettings { Microphone = choice }));
                Equal(choice, settings.Microphone);
                var request = new ClientLaunchRequest(edition, settings, WindowsData, WindowsHome);
                var binary = new GameBinary(edition, EngineRole.Client, BinaryPath);
                var plan = WindowsLaunchPlan.Client(request, binary, WorkingDirectory);
                Equal(edition == GameEdition.Cod2x || choice is null ? null : choice == "name:Desk Δ" ? choice : "off",
                    plan.Start.EnvironmentChanges["COD2_VOICE_INPUT"]);
                Equal(false, plan.Start.EngineArguments.Any(arg => arg.Contains("Desk Δ", StringComparison.Ordinal)));
            }
        });
        var culture = CultureInfo.GetCultureInfo("en-US");
        CultureInfo.CurrentCulture = culture;
        Check("advanced chain basename", () => Equal(root.String("chain"), ConfigStudioLaunch.ChainBasename("Daily.Stage")));

        foreach (var row in root.GetProperty("admission").EnumerateArray())
        {
            var normal = row.String("normal") == "original" ? GameEdition.Original : GameEdition.Cod2x;
            string? version = row.OptionalString("server");
            Check($"Join admission for {normal} on {version ?? "an unknown server"}", () =>
            {
                var link = LaunchLink.Direct("127.0.0.1:28961");
                var server = version is null ? null : new GameServer(link.Address,
                    ImmutableDictionary<string, string>.Empty.Add("shortversion", version), 20, []);
                var installed = ImmutableHashSet.Create(GameEdition.Original, GameEdition.Cod2x);
                var decision = new ServerAdmission().Evaluate(link, server, normal, installed, false);
                Equal(row.String("action"), decision.Action.ToString());
                Equal(decision.Action == ServerAdmissionAction.ConfirmVersion ? GameEdition.Cod2x : normal, decision.Edition);
            });
        }

        foreach (var row in root.GetProperty("client").EnumerateArray())
        {
            Check(row.String("id")!, () =>
            {
                var request = ReadLaunch(row);
                var platform = new MemoryPlatform(request.HomePath);
                if (row.GetProperty("chainExists").GetBoolean())
                    platform.PutFile("main/" + request.Studio!.Chain!);
                GameLaunchPlan? plan = null;
                string? failure = null;
                try { plan = GameLaunchPlan.Client(request, platform); }
                catch (LaunchPlanException error) { failure = error.Message; }
                Equal(row.OptionalString("error"), failure);
                if (plan is null)
                    return;
                Sequence(row.Strings("arguments"), plan.Arguments);
                Equal(row.GetProperty("playsIntroFilms").GetBoolean(), plan.PlaysIntroFilms);
                Equal(row.OptionalString("handoff"), plan.Link?.Url);
            });
        }

        foreach (var row in root.GetProperty("limits").EnumerateArray())
        {
            Check(row.String("id")!, () =>
            {
                var edition = Edition(row);
                var arguments = row.Strings("arguments").Select(value => value!).ToArray();
                Equal(new EngineLimits(row.Int("maxCommands"), row.Int("maxBytes")), EngineCommandLine.Limits(edition));
                Equal(row.String("problem"), EngineCommandLine.Problem(arguments, edition, culture: culture));
                Equal(row.String("editor"), EngineCommandLine.Problem(arguments, edition, inEditor: true, culture: culture));
            });
        }

        foreach (var row in root.GetProperty("dedicated").EnumerateArray())
        {
            foreach (var edition in Enum.GetValues<GameEdition>())
            {
                Check($"dedicated {edition} {row.String("id")}", () =>
                {
                    bool listed = row.String("id") == "listed";
                    var swift = GameLaunchPlan.Dedicated(edition, "/Game data", "/Player home", row.Int("port"), listed, "127.0.0.1");
                    Sequence(row.Strings("arguments"), swift.Arguments);
                    var binary = new GameBinary(edition, EngineRole.Dedicated, DedicatedBinary);
                    var windows = WindowsLaunchPlan.Dedicated(binary, WorkingDirectory, WindowsData, WindowsHome, row.Int("port"), listed);
                    var expected = row.Strings("arguments").Select(value => value switch
                    {
                        "\"/Game data\"" => "\"D:/Game data\"",
                        "\"/Player home\"" => "\"C:/User Home/\"",
                        "127.0.0.1" => "0.0.0.0",
                        _ => value
                    });
                    Sequence(expected, windows.Start.EngineArguments);
                    Equal(DedicatedBinary, windows.Start.Executable);
                    Equal(false, windows.PlaysIntroFilms);
                });
            }
        }
        foreach (var edition in Enum.GetValues<GameEdition>())
            Check($"Windows {edition} loopback hosting stays unlisted even when saved as public", () =>
            {
                var binary = new GameBinary(edition, EngineRole.Dedicated, DedicatedBinary);
                var plan = WindowsLaunchPlan.Dedicated(binary, WorkingDirectory, WindowsData, WindowsHome, 28960,
                    listed: true, bind: "127.0.0.1");
                Sequence(new[] { "+set", "net_ip", "127.0.0.1", "+set", "net_port", "28960",
                    "+set", "dedicated", "1", "+exec", "unbound_server.cfg" }, plan.Start.EngineArguments.Skip(6));
            });

        foreach (var edition in Enum.GetValues<GameEdition>())
        {
            Check($"Windows {edition} menu launch has no join target", () =>
            {
                var binary = new GameBinary(edition, EngineRole.Client, BinaryPath);
                var request = new ClientLaunchRequest(edition, new(), WindowsData, WindowsHome);
                var plan = WindowsLaunchPlan.Client(request, binary, WorkingDirectory);
                Equal(null, plan.Start.EnvironmentChanges[WindowsLaunchPlan.ServerJoinVariable]);
                Equal("0", plan.Start.EnvironmentChanges[WindowsLaunchPlan.SafeModeQuestionVariable]);
                Equal(false, plan.Start.EngineArguments.Contains("+connect"));
                var join = WindowsLaunchPlan.Client(request with { Link = LaunchLink.Direct("localhost", "") }, binary, WorkingDirectory);
                Sequence(new[] { "+connect", "localhost" }, join.Start.EngineArguments.TakeLast(2));
            });
        }

        foreach (var edition in Enum.GetValues<GameEdition>())
            foreach (var renderer in Enum.GetValues<WindowsRenderMode>())
            {
                Check($"Windows {edition} {renderer} join", () =>
                {
                    var row = root.GetProperty("client").EnumerateArray().Single(row => row.String("id") == $"join-{Key(edition)}");
                    var request = ReadLaunch(row) with { DataPath = WindowsData, HomePath = WindowsHome };
                    var platform = new MemoryPlatform(WindowsHome);
                    string chain = root.String("chain")!;
                    platform.PutFile("main/" + chain);
                    var binary = new GameBinary(edition, EngineRole.Client, BinaryPath);
                    var plan = WindowsLaunchPlan.Client(request, binary, WorkingDirectory, renderer, platform);
                    string rendererValue = renderer == WindowsRenderMode.Direct3D9 ? "dx9" : "dx7";
                    var expected = row.Strings("arguments").Select(value => value switch
                    {
                        "\"/Game data\"" => "\"D:/Game data\"",
                        "\"/Player home\"" => "\"C:/User Home/\"",
                        _ => value
                    }).ToList();
                    expected.InsertRange(expected.IndexOf(chain) + 1, ["+set", "r_rendererPreference", $"\"{rendererValue}\""]);
                    Sequence(expected, plan.Start.EngineArguments);
                    Equal(true, plan.Start.PrivateFiles.IsEmpty);
                    var handoff = LaunchLink.Parse("cod2x://" + plan.Start.EnvironmentChanges[WindowsLaunchPlan.ServerJoinVariable]);
                    Equal("LOCALhost", handoff.Address);
                    Equal("fake+password", handoff.Password);
                    Equal($"\"{BinaryPath}\" " + string.Join(' ', expected), WindowsCommandLine.Format(plan.Start));
                    Equal(false, WindowsCommandLine.Format(plan.Start).Contains("fake+password", StringComparison.Ordinal));
                    Equal(false, plan.PlaysIntroFilms);
                });
            }

        Check("Windows raw WinMain quoting", () =>
        {
            var sample = new EngineProcessStart(BinaryPath, WorkingDirectory, WindowsHome,
                ["+set", "fs_basepath", "\"D:/Game data\"", "+set", "fs_homepath", "\"C:/User Home/\"", "+demo", "round.one"], []);
            Equal("\"C:\\Program Files\\CoD2\\cod2_win32.exe\" +set fs_basepath \"D:/Game data\" +set fs_homepath \"C:/User Home/\" +demo round.one",
                WindowsCommandLine.Format(sample));
        });

        Check("Windows actual startup separator bounds", () =>
        {
            var request = new ClientLaunchRequest(GameEdition.Cod2x, new(), WindowsData, WindowsHome)
            {
                Forwarded = [string.Join(',', Enumerable.Repeat("+vstr x", 13))]
            };
            var binary = new GameBinary(GameEdition.Cod2x, EngineRole.Client, BinaryPath);
            Equal(32, WindowsLaunchPlan.Client(request, binary, WorkingDirectory).Start.EngineArguments
                .Sum(arg => arg.Count(character => character == '+')));
            // The Mac guard only counts '+'. A raw CoD2x tail also splits on commas and newlines.
            request = request with { Forwarded = ["+vstr x," + string.Join(',', Enumerable.Repeat("vstr x", 13))] };
            string? failure = null;
            try { WindowsLaunchPlan.Client(request, binary, WorkingDirectory); }
            catch (LaunchPlanException error) { failure = error.Message; }
            Equal("This start needs 33 startup commands and CoD2x takes 32. Remove at least one line from Extra launch options in Settings › Advanced.", failure);
        });

        Check("Windows opened link without password", () =>
        {
            var request = new ClientLaunchRequest(GameEdition.Original, new(), WindowsData, WindowsHome)
            {
                Link = LaunchLink.Parse("cod2x://connect/localhost")
            };
            var binary = new GameBinary(GameEdition.Original, EngineRole.Client, BinaryPath);
            var plan = WindowsLaunchPlan.Client(request, binary, WorkingDirectory);
            Sequence(new[] { "+connect", "localhost" }, plan.Start.EngineArguments.TakeLast(2));
            Equal(true, plan.Start.PrivateFiles.IsEmpty);
            Equal(null, plan.Start.EnvironmentChanges[WindowsLaunchPlan.ServerJoinVariable]);
        });

        Check("in-memory platform boundaries", () => PlatformBoundary().GetAwaiter().GetResult());
    }

    private static ClientLaunchRequest ReadLaunch(JsonElement row)
    {
        var settings = new GameSettings
        {
            Advanced = row.String("advanced")!, Fullscreen = row.String("fullscreen")!, Resolution = row.String("resolution")!,
            Sensitivity = row.GetProperty("sensitivity").GetDouble(), MatchSummariesEnabled = row.GetProperty("matchSummariesEnabled").GetBoolean(),
            IntroFilmsPlayed = row.GetProperty("introPlayed").GetBoolean()
        };
        return new(Edition(row), settings, row.String("dataPath")!, row.String("homePath")!)
        {
            Demo = row.OptionalString("demo"),
            Link = row.OptionalString("link") is { } url ? LaunchLink.Parse(url) : null,
            Forwarded = [.. row.Strings("forwarded").Select(value => value!)],
            Studio = row.TryGetProperty("studio", out var studio)
                ? new(studio.String("profileId")!, studio.OptionalString("chain"), studio.GetProperty("connectionIsolated").GetBoolean()) : null,
            Connection = row.TryGetProperty("connection", out var connection)
                ? new(connection.String("address")!, Dictionary(connection.GetProperty("values"))) : null,
            Loadout = row.TryGetProperty("loadout", out var loadout) ? Dictionary(loadout) : null
        };
    }

    private static GameEdition Edition(JsonElement row) => Enum.Parse<GameEdition>(row.String("engine")!, ignoreCase: true);
    private static ImmutableDictionary<string, string> Dictionary(JsonElement element) =>
        element.EnumerateObject().ToImmutableDictionary(pair => pair.Name, pair => pair.Value.GetString()!, StringComparer.Ordinal);

    private static async Task PlatformBoundary()
    {
        var platform = new MemoryPlatform(WindowsHome);
        ISettingsFolder settings = platform;
        ISecretStore secrets = platform;
        IGameDiscovery discovery = platform;
        IProcessSupervisor processes = platform;
        IExternalLinks links = platform;
        IFileAssociations associations = platform;
        var token = CancellationToken.None;
        await settings.WriteAsync("settings.json", [1, 2, 3], token);
        await secrets.WriteAsync("cd-key", "fixture secret", token);
        Sequence(new byte[] { 1, 2, 3 }, (await settings.ReadAsync("settings.json", token))!.Value);
        Equal("fixture secret", await secrets.ReadAsync("cd-key", token));
        await settings.DeleteAsync("settings.json", token);
        await secrets.WriteAsync("cd-key", null, token);
        Equal(null, await settings.ReadAsync("settings.json", token));
        Equal(null, await secrets.ReadAsync("cd-key", token));
        var binary = new GameBinary(GameEdition.Original, EngineRole.Client, BinaryPath);
        platform.Installations = [new(WindowsData, [binary])];
        Equal(binary, (await discovery.DiscoverAsync(token)).Single().Binaries.Single());
        var start = new EngineProcessStart(binary.Path, WorkingDirectory, WindowsHome, [], [new("main/private.cfg", [1])]);
        await using var process = await processes.StartAsync(start, token);
        Equal(true, platform.IsRegularFile(WindowsHome, "main/private.cfg"));
        Sequence(new[] { process.Id }, await processes.FindEngineProcessesAsync(token));
        await process.StopAsync(token);
        Equal(0, await process.Exited);
        Equal(true, (await processes.FindEngineProcessesAsync(token)).IsEmpty);
        Equal(false, platform.IsRegularFile(WindowsHome, "main/private.cfg"));
        var external = new Uri("https://example.invalid/docs");
        await links.OpenAsync(external, token);
        Equal(external, platform.OpenedLink);
        platform.Activations.Enqueue(new(LauncherActivationKind.ConfigFile, "example.cfg"));
        await foreach (var activation in associations.ReadActivationsAsync(token))
            Equal(new LauncherActivation(LauncherActivationKind.ConfigFile, "example.cfg"), activation);
    }
}
