using System.Collections.Immutable;
using System.Text.Json;
using CoD2Unbound.Core;

namespace CoD2Unbound.Linux;

/// <summary>Ordered server definitions. Selection and unsaved drafts belong to this launcher session.</summary>
internal sealed class LinuxHostingProfiles(string root,
    Func<CancellationToken, ValueTask<ImmutableDictionary<string, HostedRunState>>> snapshot)
{
    private const string FileName = "hosted-servers.json";
    private readonly LinuxSettingsFolder folder = new(root);
    private readonly SemaphoreSlim changes = new(1, 1);

    internal LinuxHostingProfiles(LinuxHosting hosting) : this(hosting.Root, hosting.Session.SnapshotAsync) { }

    internal ImmutableArray<HostedServer> Servers { get; private set; } = [];
    internal HostedServer? Selected { get; private set; }

    internal void Select(string id) =>
        Selected = HostedServer.FindSaved(Servers, id) ?? throw new InvalidOperationException("Select a saved server.");

    internal async Task ReloadAsync(CancellationToken token = default)
    {
        await changes.WaitAsync(token).ConfigureAwait(false);
        try { Publish(await ReadAsync(token).ConfigureAwait(false)); }
        finally { changes.Release(); }
    }

    // Reading the update notice must not change the selection or replace a draft in Hosting.
    internal async Task<ImmutableArray<HostedServer>> StillStoppedAsync(ImmutableArray<string> ids, CancellationToken token)
    {
        if (ids.IsDefaultOrEmpty) return [];
        var saved = await ReadAsync(token).ConfigureAwait(false);
        var states = await snapshot(token).ConfigureAwait(false);
        var wanted = ids.ToHashSet(StringComparer.OrdinalIgnoreCase);
        return [.. saved.Where(server => wanted.Contains(server.Id) && (!states.TryGetValue(server.Id, out var state)
            || state.Phase is not (HostedPhase.Starting or HostedPhase.Running or HostedPhase.Stopping)))];
    }

    internal HostedServer NewDraft(GameEdition edition)
    {
        var draft = HostedServer.New(name: "New server", edition: edition);
        var ports = Servers.Select(server => server.Port).ToHashSet();
        return ports.Contains(draft.Port)
            ? draft with { Port = HostingConfig.OtherPort(draft, port => !ports.Contains(port)) }
            : draft;
    }

    internal Task<HostedServer> CreateAsync(HostedServer draft, CancellationToken token = default) =>
        SaveAsync(draft, create: true, token);

    internal Task<HostedServer> UpdateAsync(HostedServer edited, CancellationToken token = default) =>
        SaveAsync(edited, create: false, token);

    private async Task<HostedServer> SaveAsync(HostedServer server, bool create, CancellationToken token)
    {
        var normalized = Normalize(server, create);
        await changes.WaitAsync(token).ConfigureAwait(false);
        try
        {
            await using var lease = await LeaseAsync(token).ConfigureAwait(false);
            var saved = await ReadAsync(token).ConfigureAwait(false);
            ImmutableArray<HostedServer> next;
            if (create)
            {
                if (HostedServer.FindSaved(saved, server.Id) is not null)
                    throw new InvalidOperationException("This server is already saved.");
                next = saved.Add(normalized);
            }
            else
            {
                var previous = Unchanged(saved, server.Id);
                // An alias differing only in case must never move a Linux server home.
                normalized = normalized with { Id = previous.Id };
                next = saved.Replace(previous, normalized);
            }
            await folder.WriteAsync(FileName, HostedServerJson.Write(next), token).ConfigureAwait(false);
            Publish(next, normalized.Id);
            return normalized;
        }
        finally { changes.Release(); }
    }

    /// <summary>Forget a stopped profile. Its maps, mods, configuration and logs stay in its home.</summary>
    internal async Task DeleteAsync(string id, CancellationToken token = default)
    {
        await changes.WaitAsync(token).ConfigureAwait(false);
        try
        {
            await using var lease = await LeaseAsync(token).ConfigureAwait(false);
            var saved = await ReadAsync(token).ConfigureAwait(false);
            var previous = Unchanged(saved, id);
            var states = await snapshot(token).ConfigureAwait(false);
            if (states.TryGetValue(previous.Id, out var state) &&
                state.Phase is HostedPhase.Starting or HostedPhase.Running or HostedPhase.Stopping)
                throw new InvalidOperationException("Stop this server before deleting it.");

            var next = saved.Remove(previous);
            await folder.WriteAsync(FileName, HostedServerJson.Write(next), token).ConfigureAwait(false);
            Publish(next);
        }
        finally { changes.Release(); }
    }

    private ValueTask<FileStream> LeaseAsync(CancellationToken token) =>
        LinuxGameSession.OpenLeaseAsync(folder.Root, ".hosted-servers.lock", token);

    // Merge changes to other profiles made by another launcher while this form was open.
    // ImmutableArray compares by backing array, so compare deserialized map lists by value.
    internal static bool Matches(HostedServer saved, HostedServer current) =>
        saved.Maps.SequenceEqual(current.Maps) && saved == (current with { Maps = saved.Maps });

    private HostedServer Unchanged(ImmutableArray<HostedServer> saved, string id)
    {
        var expected = HostedServer.FindSaved(Servers, id);
        var current = HostedServer.FindSaved(saved, id);
        if (expected is null || current is null || !Matches(expected, current))
            throw new InvalidOperationException("This server changed or was removed. Reload your servers and try again.");
        return current;
    }

    private void Publish(ImmutableArray<HostedServer> saved, string? select = null)
    {
        Servers = saved;
        Selected = HostedServer.FindSaved(saved, select ?? Selected?.Id ?? "") ?? saved.FirstOrDefault();
    }

    private async Task<ImmutableArray<HostedServer>> ReadAsync(CancellationToken token)
    {
        if (await folder.ReadAsync(FileName, token).ConfigureAwait(false) is not { } bytes)
            return [];
        var saved = HostedServerJson.Read(bytes.AsSpan());
        var ids = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
        if (saved.Any(server => !ValidId(server.Id) || !ids.Add(server.Id)))
            throw new JsonException("The saved servers have invalid or duplicate identifiers.");
        return saved;
    }

    private static bool ValidId(string id) =>
        id.Length is > 0 and <= 64 && id.All(ch => char.IsAsciiLetterOrDigit(ch) || ch is '-' or '_');

    private static HostedServer Normalize(HostedServer server, bool create)
    {
        string name = HostingConfig.Safe(server.Name, 64);
        if (!ValidId(server.Id) || !Enum.IsDefined(server.Engine) || !Enum.IsDefined(server.Reach) ||
            !Enum.IsDefined(server.Rules) || server.Maps.IsDefault || server.Maps.Any(map => map is null) ||
            server.GameType is null || server.MatchMode is null)
            throw new InvalidOperationException("The server definition is invalid.");
        if (name.Length == 0)
            throw new InvalidOperationException("Enter a server name.");
        if (server.Port is < 1025 or > 65535)
            throw new InvalidOperationException("Enter a valid UDP port.");
        if (server.Players is < 2 or > 64)
            throw new InvalidOperationException("Choose between 2 and 64 players.");
        if (HostingConfig.Password(server.JoinPassword) != server.JoinPassword ||
            HostingConfig.Password(server.AdminPassword) != server.AdminPassword)
            throw new InvalidOperationException("Use up to 32 password characters with no spaces or quotes.");
        return server with
        {
            Name = name,
            DownloadAddress = server.DownloadAddress.Trim(),
            AdminPassword = create && server.AdminPassword.Length == 0 ? HostedServer.RandomPassword() : server.AdminPassword
        };
    }
}
