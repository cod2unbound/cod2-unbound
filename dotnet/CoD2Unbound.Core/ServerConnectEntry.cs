namespace CoD2Unbound.Core;

/// <summary>Parses a typed endpoint, join code or join link without losing the explicitly requested edition.
/// A join code is read here and nowhere else.</summary>
public sealed record ServerConnectEntry(string? Address, ServerAddress? Target, GameEdition? Edition,
    bool InvalidAddress, string? PasswordProblem, bool IsJoinCode = false)
{
    public static ServerConnectEntry Parse(string input, string password)
    {
        string text = input.Trim();
        var link = ServerLink.Parse(text);
        bool hasScheme = text.StartsWith("cod2://", StringComparison.OrdinalIgnoreCase) ||
            text.StartsWith("cod2x://", StringComparison.OrdinalIgnoreCase);
        bool isCode = JoinCode.TryRead(text, out string? named);
        var endpoint = isCode ? named is null ? null : new ServerAddress(named, null) : hasScheme ? link?.Target : ServerAddress.Parse(text);
        if (password.Length == 0)
            password = endpoint?.Password ?? "";
        string? problem = ServerAddress.PasswordProblem(password);
        var target = endpoint is null || problem is not null ? null :
            endpoint with { Password = password.Length == 0 ? null : password };
        return new(endpoint?.Address, target, link?.Edition, text.Length != 0 && endpoint is null, problem, isCode);
    }

    /// <summary>What can't be right about the typed text, and what to do about it.</summary>
    public (string Line, string? Meaning) InvalidWords => IsJoinCode
        ? ("This join code can’t be right.", "Compare it with the one your friend sent, or ask for the address.")
        : ("Use a host name or IP address, with an optional port from 1 to 65535. For example, 203.0.113.24:28960.", null);

    /// <summary>What it means when nothing answered at the address.</summary>
    public (string Line, string? Meaning) SilentWords => !IsJoinCode
        ? ($"Nothing answered at {Address}. Check the address and port. You can still press Join. The game will try to connect.", null)
        : ($"Nothing answered at {Address}.", JoinCode.IsPrivate(Address!)
            ? "This code is for people on the host’s own network. If you aren’t on it, ask for the code under “Over the internet”."
            : "The code itself is right. The server may have stopped, or its router doesn’t let you in. You can still join and the game will try to connect.");

    public static async Task<GameServer?> AskAsync(ServerQueryClient query, string address, CancellationToken cancellationToken)
    {
        await Task.Delay(TimeSpan.FromMilliseconds(600), cancellationToken).ConfigureAwait(false);
        return await query.ServerAsync(address, cancellationToken).ConfigureAwait(false);
    }
}
