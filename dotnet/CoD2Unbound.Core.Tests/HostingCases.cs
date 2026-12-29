using System.Collections.Immutable;
using System.Text;
using System.Text.Json;

namespace CoD2Unbound.Core.Tests;

internal static partial class Program
{
    /// <summary>The first line that leaves a quote open or has a semicolon outside quotes. The game ends a command at one,
    /// in a comment as well, and runs what follows.</summary>
    private static string? SecondCommand(string config) => config.Split('\n').FirstOrDefault(line =>
    {
        string[] parts = line.Split('"');
        return parts.Length % 2 == 0 || parts.Where((part, at) => at % 2 == 0 && part.Contains(';')).Any();
    });

    private static void HostingCases()
    {
        using var fixture = Fixtures("hosting");
        var root = fixture.RootElement;
        Check("voice is opt-in, persists and stays off on CoD2x even with a template", () =>
        {
            var server = HostedServer.New(edition: GameEdition.Original);
            Equal(true, HostingConfig.Render(server).Contains("set sv_voice \"0\""));
            var saved = HostedServerJson.Read(HostedServerJson.Write([server with { VoiceChat = true }]).AsSpan()).Single();
            Equal(true, saved.VoiceChat && HostingConfig.Render(saved).Contains("set sv_voice \"1\""));
            const string template = "set sv_voice 0\nseta SV_VOICE 0\nmap mp_toujane\n";
            var match = saved with { Rules = HostedRules.Zpam };
            Equal(true, HostingConfig.Render(match, template).StartsWith("set sv_voice \"1\"", StringComparison.Ordinal));
            Equal(true, HostingConfig.Render(match with { Engine = GameEdition.Cod2x }, template).StartsWith("set sv_voice \"0\"", StringComparison.Ordinal));
        });
        var listing = root.Bytes("listing");
        var release = ZpamRelease.Newest(ZpamLine.Three, listing)!;
        Check("the firewall sentence says what the question is for and that joining needs no Allow", () =>
            Equal("Windows may ask whether to let the game through the firewall. You can say no and still join servers; " +
                "choose Allow if you want others to join a server you host.", HostingCatalog.FirewallNote));
        foreach (var row in root.GetProperty("configs").EnumerateArray())
        {
            Check("hosted config, saved server, export and portable port selection", () =>
            {
                byte[] saved = Encoding.UTF8.GetBytes("[" + row.GetProperty("server").GetRawText() + "]");
                var server = HostedServerJson.Read(saved).Single();
                var savedAgain = HostedServerJson.Read(HostedServerJson.Write([server]).AsSpan()).Single();
                Equal(server.Id, savedAgain.Id);
                Sequence(server.Maps, savedAgain.Maps);
                Equal(server.AdminPassword, savedAgain.AdminPassword);
                var template = row.String("template");
                Equal(row.String("fileName"), HostingConfig.FileName(server));
                Equal(row.Int("otherPort"), HostingConfig.OtherPort(server, port => port != 28961));
                Equal(row.String("config"), HostingConfig.Render(server, template));
                Equal(null, SecondCommand(HostingConfig.Render(server, template)));
                Equal(null, SecondCommand(HostingConfig.Render(server, template, passwords: false)));
                HostingExportEqual(row.GetProperty("export"), HostingConfig.Export(server, template, release, passwords: false, matchSettings: true));
                HostingExportEqual(row.GetProperty("publicExport"), HostingConfig.Export(server, template, release, passwords: true, matchSettings: false));
            });
        }

        Check("a semicolon in a config's comment counts as a second command, a quoted one does not", () =>
        {
            Equal("// Password; quit", SecondCommand("map_rotate\n// Password; quit\n"));
            Equal(null, SecondCommand("set a \"b;c\"  // d\n"));
        });
        Check("both launchers write and run the same config file name", () => Equal(root.String("configName"), HostingConfig.ConfigName));
        CustomHostingParity(root.GetProperty("custom"), release);
        CustomHostingCases();
        PublicListCases(root.GetProperty("publicList"));

        foreach (var row in root.GetProperty("status").EnumerateArray())
        {
            Check("hosted status and zPAM match line", () =>
            {
                var result = HostedStatus.Parse(row.String("input")!);
                var expected = row.GetProperty("status");
                if (expected.ValueKind == JsonValueKind.Null) { Equal(null, result); return; }
                Equal(expected.String("map"), result!.Map);
                Equal(expected.String("gameType"), result.GameType);
                Equal(expected.Int("maxPlayers"), result.MaxPlayers);
                Equal(expected.String("matchInfo"), result.MatchInfo);
                Sequence(expected.GetProperty("players").EnumerateArray().Select(player =>
                    new HostedStatusPlayer(player.Int("id"), player.String("name")!, player.Int("score"), player.Int("ping"))), result.Players);
            });
        }

        foreach (var row in root.GetProperty("releases").EnumerateArray())
        {
            Check("zPAM release source, size and digest", () =>
            {
                var line = row.String("line") == "three" ? ZpamLine.Three : ZpamLine.Four;
                var result = ZpamRelease.Newest(line, listing)!;
                Equal(row.String("asset"), result.Asset);
                Equal(row.String("version"), result.Version);
                Equal(row.String("url"), result.Url.AbsoluteUri);
                Equal((long)row.Int("bytes"), result.Bytes);
                Equal(row.String("sha256"), result.Sha256);
                Equal(null, ZpamRelease.Newest(line, "not json"u8));
            });
        }

        Check("server export protects quoted options and duplicate managed template values", () =>
        {
            var server = HostedServer.New("sample") with
            {
                Name = "Ends with slash\\", AdminPassword = "safe\\", Rules = HostedRules.Zpam
            };
            string template = "set rcon_password \"sample-first\"\nseta RCON_PASSWORD \"sample-second\"\nmap mp_toujane\n";
            var config = HostingConfig.Render(server, template, passwords: false);
            Equal(false, config.Contains("sample-first", StringComparison.Ordinal));
            Equal(false, config.Contains("sample-second", StringComparison.Ordinal));
            var parsed = new ConfigDocument(Encoding.UTF8.GetBytes(config), ConfigDialect.Cod2x);
            Equal("CHANGE_ME", parsed.EffectiveSetting("rcon_password"));
            Equal("Ends with slash", parsed.EffectiveSetting("sv_hostname"));
        });

        Check("hosting admin queue uses only the owned loopback ports and preserves order", () =>
        {
            var fake = new HostingUdp();
            var clock = new AdvancingClock();
            var queue = new HostedAdminQueue(fake, clock);
            var server = HostedServer.New("sample-host") with { AdminPassword = "safe pass" };
            var first = queue.NextMapAsync(server, () => true);
            var second = queue.NextMapAsync(server, () => true);
            var declined = queue.NextMapAsync(server, () => false);
            Task.WhenAll(first, second, declined).GetAwaiter().GetResult();
            Equal(true, first.Result);
            Equal(true, second.Result);
            Equal(false, declined.Result);
            Equal(TimeSpan.FromMilliseconds(1100), clock.GetElapsedTime(0));
            Sequence(new[] { "rcon safepass map_rotate", "rcon safepass map_rotate" }, fake.Commands);
        });

        Check("private invitation requires the right reply from the owned host", () =>
        {
            var fake = new HostingUdp();
            var queue = new HostedAdminQueue(fake, new AdvancingClock());
            var server = HostedServer.New("group") with { AdminPassword = "sample" };
            var group = Guid.NewGuid();
            bool Change(bool create, bool owned = true) => queue.InvitationAsync(server, group, create, () => owned).GetAwaiter().GetResult();
            Equal(false, Change(true, false));
            Equal(0, fake.Commands.Count);
            Equal(false, Change(true));
            fake.Reply = "print\nInvitation open\n";
            Equal(true, Change(true));
            Equal(false, Change(false));
            fake.Reply = "print\nInvitation closed\nGuest left";
            Equal(true, Change(false));
            Equal($"rcon sample inviteOpen {group:N}", fake.Commands[0]);
            Equal($"rcon sample inviteClose {group:N}", fake.Commands[^1]);
        });

        Check("hosting dashboard distinguishes a full server from a starting server", () =>
        {
            var server = HostedServer.New() with { Players = 2 };
            var status = new HostedStatus("mp_toujane_fix", "sd", 2, [new(0, "^2Rifle", 0, 12), new(1, "Scout", 0, 15)], "Round 1");
            var running = HostedDashboard.From(server, new(HostedPhase.Running, status));
            Equal("Toujane", running.Map);
            Equal("Search & Destroy · Round 1", running.GameType);
            Equal(true, running.IsFull);
            Equal(false, running.CanJoin);
            Equal("2 / 2", running.PlayerCount);
            var starting = HostedDashboard.From(server, new(HostedPhase.Starting));
            Equal(false, starting.IsFull);
            Equal(false, starting.CanJoin);
        });

        Check("hosting addresses expose only reachable interfaces and omit invite passwords", () =>
        {
            var server = HostedServer.New(edition: GameEdition.Original) with { Port = 28965, JoinPassword = "private" };
            var local = HostedJoinAddresses.From(server, ["127.0.0.1", "192.168.1.20", "192.168.1.20", "::1"], loopbackOnly: false);
            Sequence(new[] { "192.168.1.20:28965" }, local.Network);
            Equal(false, local.InLocalList);
            Equal("cod2://connect%20192.168.1.20%3A28965", local.Invite);
            var isolated = HostedJoinAddresses.From(server, ["192.168.1.20"], loopbackOnly: true);
            Equal("127.0.0.1:28965", isolated.ThisPc);
            Equal(0, isolated.Network.Length);
            Equal(null, isolated.Invite);
        });

        foreach (var row in root.GetProperty("kicks").EnumerateArray())
        {
            Check($"kick goes by number: {row.String("title")}", () =>
            {
                string[] Texts(string name) => [.. row.GetProperty(name).EnumerateArray().Select(text => text.GetString()!)];
                var fake = new KickUdp(Texts("consoles"), Texts("nows"));
                var queue = new HostedAdminQueue(fake, new AdvancingClock());
                var server = HostedServer.New("sample-host") with { AdminPassword = "safe" };
                var shown = HostedStatus.Parse(row.String("shown")!)!.Players;
                var outcome = queue.KickAsync(server, shown[row.Int("row")], shown, () => true).GetAwaiter().GetResult();
                Sequence(Texts("commands").Select(text => text == "getstatus" ? text : "rcon safe " + text), fake.Commands);
                Equal(row.String("outcome"), JsonNamingPolicy.CamelCase.ConvertName(outcome.ToString()));
                Equal(row.String("notice"), HostedKick.Notice(outcome));
                Equal(false, fake.Commands.Any(text => text.Contains("rcon safe kick", StringComparison.Ordinal)));
            });
        }

        Check("a kicked player waits where the server knows them", () =>
        {
            foreach (var row in root.GetProperty("joinAgain").EnumerateArray())
            {
                var server = HostedServer.New(edition: Enum.Parse<GameEdition>(row.String("engine")!, ignoreCase: true))
                    with { Reach = Enum.Parse<HostedReach>(row.String("reach")!, ignoreCase: true) };
                Equal(row.String("text"), HostedKick.JoinAgain(server));
            }
        });

        Check("kick without the whole list, or without the server, kicks nobody", () =>
        {
            var row = root.GetProperty("kicks").EnumerateArray().Last();
            string console = row.GetProperty("consoles")[0].GetString()!, now = row.GetProperty("nows")[0].GetString()!;
            var shown = HostedStatus.Parse(now)!.Players;
            var server = HostedServer.New("sample-host") with { AdminPassword = "safe" };
            var cut = new KickUdp([console[..^1], console[..^1]], [now, now]);
            Equal(HostedKickOutcome.NoAnswer, new HostedAdminQueue(cut, new AdvancingClock()).KickAsync(server, shown[0], shown, () => true).GetAwaiter().GetResult());
            Sequence(new[] { "rcon safe status", "rcon safe status" }, cut.Commands);
            var stopped = new KickUdp([], []);
            Equal(HostedKickOutcome.NoAnswer, new HostedAdminQueue(stopped, new AdvancingClock()).KickAsync(server, shown[0], shown, () => false).GetAwaiter().GetResult());
            Equal(0, stopped.Commands.Count);
        });
    }

    /// <summary>Answers like the engine: "print" packets of at most 1,294 bytes of text each.</summary>
    private sealed class KickUdp(string[] consoles, string[] nows) : IUdpTransport
    {
        private int asked;
        public List<string> Commands { get; } = [];
        public Task<UdpReplies> ExchangeAsync(UdpExchange exchange, CancellationToken cancellationToken)
        {
            Equal("127.0.0.1", exchange.Endpoint.Host);
            string command = Encoding.Latin1.GetString(exchange.Request.AsSpan()[4..]);
            Commands.Add(command);
            string[] texts = command == "getstatus" ? [nows[asked - 1]]
                : command.EndsWith(" status", StringComparison.Ordinal) ? [.. consoles[asked++].Chunk(1294).Select(part => "print\n" + new string(part))]
                : ["print\n"];
            var packets = ImmutableArray.CreateBuilder<ImmutableArray<byte>>();
            foreach (string text in texts)
            {
                if (packets.Count == exchange.ResponseLimit)
                    break;
                packets.Add([.. WireParser.Marker, .. Encoding.Latin1.GetBytes(text)]);
                if (exchange.Quiet is { } quiet)
                    Equal(texts[^1] == text && text.EndsWith("\n\n", StringComparison.Ordinal) ? TimeSpan.FromMilliseconds(100) : TimeSpan.FromSeconds(1), quiet(packets[^1]));
            }
            return Task.FromResult(new UdpReplies(packets.ToImmutable()));
        }
    }

    private static void HostingExportEqual(JsonElement expected, IReadOnlyDictionary<string, string> actual)
    {
        Equal(expected.EnumerateObject().Count(), actual.Count);
        foreach (var file in expected.EnumerateObject())
            Equal(file.Value.GetString(), actual[file.Name]);
    }

    private sealed class HostingUdp : IUdpTransport
    {
        public string? Reply { get; set; }
        public List<string> Commands { get; } = [];
        public Task<UdpReplies> ExchangeAsync(UdpExchange exchange, CancellationToken cancellationToken)
        {
            Equal("127.0.0.1", exchange.Endpoint.Host);
            Equal(28960, exchange.Endpoint.Port);
            Sequence(new byte[] { 255, 255, 255, 255 }, exchange.Request.AsSpan()[..4].ToArray());
            Commands.Add(Encoding.Latin1.GetString(exchange.Request.AsSpan()[4..]));
            return Task.FromResult(Reply is { } text
                ? new UdpReplies([[.. WireParser.Marker, .. Encoding.Latin1.GetBytes(text)]])
                : new UdpReplies([], null));
        }
    }
}
