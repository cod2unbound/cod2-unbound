using System.Collections.Immutable;
using System.Globalization;

namespace CoD2Unbound.Core;

public sealed record UpdateHostedServer(string Id, string Name, int? Players)
{
    internal string PlainName => QuakeColors.Plain(Name);

    public string Summary => Players is { } count
        ? $"“{PlainName}” · {count.ToString(CultureInfo.InvariantCulture)} {(count == 1 ? "player" : "players")}"
        : $"“{PlainName}” · Player count unavailable";

    public static ImmutableArray<UpdateHostedServer> FromHosting(IEnumerable<KeyValuePair<string, HostedRunState>> running) =>
        [.. running.Where(entry => entry.Value.ServerName is not null &&
                entry.Value.Phase is HostedPhase.Starting or HostedPhase.Running or HostedPhase.Stopping)
            .Select(entry => new UpdateHostedServer(entry.Key, entry.Value.ServerName!, entry.Value.Status?.Players.Length))];
}

public sealed record UpdateInstallConfirmation(string Title, string Message, string ActionTitle)
{
    public string CancelTitle => "Cancel";
}

public sealed class UpdateInstallAction
{
    internal UpdateInstallAction(ReleaseOffer? offer, bool canInstall, ImmutableArray<UpdateHostedServer> servers)
    {
        Offer = offer;
        CanInstall = canInstall;
        Servers = servers;
        if (!canInstall || servers.IsEmpty)
            return;

        bool single = servers.Length == 1;
        string title = single ? $"Stop “{servers[0].PlainName}” and install the update?"
            : $"Stop {servers.Length.ToString(CultureInfo.InvariantCulture)} servers and install the update?";
        string summaries = single ? "" : string.Join('\n', servers.Select(server => server.Summary)) + "\n\n";
        long count = servers.Sum(server => (long)server.Players.GetValueOrDefault());
        string disconnect = servers.Any(server => server.Players is null) ? "Anyone still playing will be disconnected."
            : count == 0 ? "Nobody is playing right now."
            : $"{count.ToString(CultureInfo.InvariantCulture)} {(count == 1 ? "player" : "players")} will be disconnected.";
        string after = single ? "The launcher will reopen and your server will stay stopped."
            : "The launcher will reopen and your servers will stay stopped.";
        Confirmation = new(title, summaries + disconnect + " " + after, StopAndInstallTitle);
    }

    internal ReleaseOffer? Offer { get; }
    public bool CanInstall { get; }
    public ImmutableArray<UpdateHostedServer> Servers { get; }
    public UpdateInstallConfirmation? Confirmation { get; }
    public bool NeedsConfirmation => Confirmation is not null;
    private string StopAndInstallTitle => Servers.Length == 1 ? "Stop Server and Install" : "Stop Servers and Install";
    public string SettingsButtonTitle => Servers.IsEmpty ? "Install and Relaunch" : StopAndInstallTitle + "…";
    public string HomeButtonTitle => "Install Update";
    public string? HostingNotice => Servers.Length switch
    {
        0 => null,
        1 => "Installing reopens the launcher and stops your server.",
        _ => "Installing reopens the launcher and stops your servers."
    };
}
