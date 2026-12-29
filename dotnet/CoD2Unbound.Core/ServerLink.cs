namespace CoD2Unbound.Core;

/// <summary>One group on a running host. The address and edition must survive
/// a round trip through the Mac and Windows launchers without reinterpretation.</summary>
public sealed record PrivateInvitation
{
    private const string Prefix = "cod2x://invite/";
    public string Address { get; }
    public GameEdition Edition { get; }
    public string Id { get; }
    public string EnvironmentValue => Address + "/" + Id;
    public string Url => Prefix + (Edition == GameEdition.Original ? "original/" : "cod2x/") + EnvironmentValue;
    public override string ToString() => Address;

    private PrivateInvitation(string address, GameEdition edition, string id) =>
        (Address, Edition, Id) = (address, edition, id);

    public static PrivateInvitation? Create(string address, GameEdition edition, string id) =>
        JoinCode.For(address) is { } code && JoinCode.TryRead(code, out var canonical) && canonical == address &&
        id.Length == 32 && id.All(c => c is >= '0' and <= '9' or >= 'a' and <= 'f')
            ? new(address, edition, id) : null;

    internal static PrivateInvitation? Parse(string input)
    {
        if (input.Length > 100 || !input.StartsWith(Prefix, StringComparison.Ordinal))
            return null;
        var parts = input[Prefix.Length..].Split('/');
        if (parts.Length != 3 || parts[0] is not ("original" or "cod2x"))
            return null;
        return Create(parts[1], parts[0] == "original" ? GameEdition.Original : GameEdition.Cod2x, parts[2]);
    }
}

/// <summary>A shell link requests an edition and a validated connect target.</summary>
public sealed record ServerLink(GameEdition Edition, ServerAddress Target)
{
    public static ServerLink? Parse(string input)
    {
        if (PrivateInvitation.Parse(input) is { } invite)
            return new(invite.Edition, new(invite.Address, null) { Invitation = invite });
        const string cod2x = "cod2x://";
        const string original = "cod2://";
        GameEdition edition;
        string rest;
        if (input.StartsWith(cod2x, StringComparison.OrdinalIgnoreCase))
            (edition, rest) = (GameEdition.Cod2x, input[cod2x.Length..]);
        else if (input.StartsWith(original, StringComparison.OrdinalIgnoreCase))
            (edition, rest) = (GameEdition.Original, input[original.Length..]);
        else
            return null;

        if (LaunchLink.TryParse(cod2x + rest, out var command))
            return new(edition, new(LaunchLink.CanonicalAddress(command.Address),
                command.Password.Length == 0 ? null : command.Password));

        // The Mac also accepts a bare address, with connect/ and a trailing slash optional.
        if (rest.EndsWith('/'))
            rest = rest[..^1];
        if (rest.StartsWith("connect/", StringComparison.OrdinalIgnoreCase))
            rest = rest[8..];
        string address = Uri.UnescapeDataString(rest);
        return address.Length <= 255 && LaunchLink.ValidAddress(address)
            ? new(edition, new(LaunchLink.CanonicalAddress(address), null))
            : null;
    }
}
