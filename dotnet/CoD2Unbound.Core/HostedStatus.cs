using System.Collections.Immutable;
using System.Globalization;
using System.Text;
using System.Text.RegularExpressions;

namespace CoD2Unbound.Core;

public sealed record HostedStatusPlayer(int Id, string Name, int Score, int Ping);
public sealed partial record HostedStatus(string Map, string GameType, int MaxPlayers, ImmutableArray<HostedStatusPlayer> Players,
    string? MatchInfo)
{
    internal static string Plain(string text) => ColorCodes().Replace(text, "");

    public static HostedStatus? Parse(string response)
    {
        string[] lines = response.Split('\n');
        if (lines.Length < 2 || !lines[0].EndsWith("statusResponse", StringComparison.Ordinal))
            return null;
        var fields = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
        string[] pairs = lines[1].Split('\\');
        for (int i = 1; i + 1 < pairs.Length; i += 2)
            fields[pairs[i]] = pairs[i + 1];
        var players = ImmutableArray.CreateBuilder<HostedStatusPlayer>();
        for (int i = 2; i < lines.Length; i++)
        {
            string[] words = lines[i].Split(' ', 3, StringSplitOptions.RemoveEmptyEntries);
            if (words.Length == 3 && TryInt(words[0], out int score) && TryInt(words[1], out int ping))
                players.Add(new(i - 2, Unquoted(words[2]), score, ping));
        }

        string? raw = fields.GetValueOrDefault("_match_info") ?? fields.GetValueOrDefault("_match_round");
        string? match = raw is null ? null : new string(Plain(raw).Where(ch => ch >= ' ' && ch != '\u007f').ToArray()).Trim();
        if (match is { Length: > 0 })
        {
            int[] clusters = StringInfo.ParseCombiningCharacters(match);
            if (clusters.Length > 60)
                match = match[..clusters[60]];
        }
        TryInt(fields.GetValueOrDefault("sv_maxclients"), out int max);
        return new(fields.GetValueOrDefault("mapname", ""), fields.GetValueOrDefault("g_gametype", ""), max, players.ToImmutable(),
            string.IsNullOrEmpty(match) ? null : match);
    }

    // Only the quotes the server puts around it: the name may have some of its own.
    private static string Unquoted(string name)
    {
        if (name.StartsWith('"'))
            name = name[1..];
        return name.EndsWith('"') ? name[..^1] : name;
    }

    [GeneratedRegex(@"\^[0-9]", RegexOptions.CultureInvariant)]
    private static partial Regex ColorCodes();

    private static bool TryInt(string? text, out int value) =>
        int.TryParse(text, NumberStyles.AllowLeadingSign, CultureInfo.InvariantCulture, out value);
}

public sealed class HostedAdminQueue(IUdpTransport transport, TimeProvider? timeProvider = null)
{
    private readonly Lock gate = new();
    private Task tail = Task.CompletedTask;

    public Task<bool> InvitationAsync(HostedServer server, Guid group, bool create,
        Func<bool> ownsServer, CancellationToken cancellationToken = default) =>
        EnqueueAsync(server, ownsServer, false, async command =>
        {
            string? reply = await command((create ? "inviteOpen " : "inviteClose ") + group.ToString("N")).ConfigureAwait(false);
            return reply?.StartsWith(create ? "print\nInvitation open\n" : "print\nInvitation closed\n", StringComparison.Ordinal) == true;
        }, cancellationToken);

    public Task<bool> NextMapAsync(HostedServer server, Func<bool> ownsServer, CancellationToken cancellationToken = default) =>
        EnqueueAsync(server, ownsServer, false, async command =>
        {
            _ = await command("map_rotate").ConfigureAwait(false);
            return true;
        }, cancellationToken);

    /// <summary><paramref name="shown"/> is the list the player's row was clicked in.</summary>
    public Task<HostedKickOutcome> KickAsync(HostedServer server, HostedStatusPlayer player, ImmutableArray<HostedStatusPlayer> shown,
        Func<bool> ownsServer, CancellationToken cancellationToken = default) =>
        EnqueueAsync(server, ownsServer, HostedKickOutcome.NoAnswer, command => HostedKick.RunAsync(player, shown,
            command, async () => Text(await SendAsync(server, "getstatus", list: false, cancellationToken).ConfigureAwait(false))), cancellationToken);

    /// <summary>The first packet's text. The game's text has no fixed encoding, so each byte is one character.</summary>
    private static string? Text(UdpReplies replies) =>
        replies.Packets.IsDefaultOrEmpty || !replies.Packets[0].AsSpan().StartsWith(WireParser.Marker) ? null
            : Encoding.Latin1.GetString(replies.Packets[0].AsSpan()[WireParser.Marker.Length..]);

    /// <summary>The engine cuts a long answer into packets: the whole <c>status</c> list, or null when the empty
    /// line that ends it never came.</summary>
    private static string? List(UdpReplies replies)
    {
        var text = new StringBuilder();
        foreach (var packet in replies.Packets)
            text.Append(Printed(packet));
        return text.ToString() is var list && list.EndsWith(HostedKick.ListEnd, StringComparison.Ordinal) ? list : null;
    }

    private static string Printed(ImmutableArray<byte> packet) =>
        packet.AsSpan().StartsWith(WireParser.Marker) && packet.AsSpan()[WireParser.Marker.Length..] is var body && body.StartsWith("print\n"u8)
            ? Encoding.Latin1.GetString(body[6..]) : "";

    private Task<UdpReplies> SendAsync(HostedServer server, string command, bool list, CancellationToken cancellationToken)
    {
        string end = "";
        return transport.ExchangeAsync(new(new("127.0.0.1", server.Port), [.. WireParser.Marker, .. Encoding.UTF8.GetBytes(command)],
            TimeSpan.FromSeconds(1), TimeSpan.FromSeconds(1), list ? 64 : 1, 16_384)
        {
            // A name could end a packet the way the list ends: a moment more tells.
            Quiet = !list ? null : packet =>
            {
                string all = end + Printed(packet);
                end = all.Length > 2 ? all[^2..] : all;
                return end == HostedKick.ListEnd ? TimeSpan.FromMilliseconds(100) : TimeSpan.FromSeconds(1);
            }
        }, cancellationToken);
    }

    /// <summary>Runs <paramref name="work"/> on the server's admin channel, one after the other. The command it is
    /// given answers null when the server didn't, or is no longer ours.</summary>
    private async Task<T> EnqueueAsync<T>(HostedServer server, Func<bool> ownsServer, T refused,
        Func<Func<string, Task<string?>>, Task<T>> work, CancellationToken cancellationToken)
    {
        string password = HostingConfig.Password(server.AdminPassword);
        if (server.Port is < 1025 or > 65535 || password.Length == 0)
            return refused;

        var completion = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        Task previous;
        lock (gate)
        {
            previous = tail;
            tail = completion.Task;
        }
        try
        {
            await previous.ConfigureAwait(false);
            cancellationToken.ThrowIfCancellationRequested();
            return ownsServer() ? await work(CommandAsync).ConfigureAwait(false) : refused;
        }
        finally
        {
            completion.SetResult();
        }

        async Task<string?> CommandAsync(string command)
        {
            if (!ownsServer())
                return null;
            bool list = command == "status";
            try
            {
                var replies = await SendAsync(server, $"rcon {password} {command}", list, cancellationToken).ConfigureAwait(false);
                return list ? List(replies) : Text(replies);
            }
            finally
            {
                // Keep the engine's rate-limit window even if cancellation arrives after the datagram was sent.
                await Task.Delay(TimeSpan.FromMilliseconds(550), timeProvider ?? TimeProvider.System).ConfigureAwait(false);
            }
        }
    }
}
