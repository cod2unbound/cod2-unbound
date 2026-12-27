using System.Collections.Immutable;
using CoD2Unbound.Core;

namespace CoD2Unbound.Linux;

// The Connect form is independent of the filtered list. Never retain the
// original input, a ServerConnectEntry or its password across a GTK redraw.
internal sealed class LinuxServerEntry
{
    internal string Address { get; }
    internal string Input { get; }

    private LinuxServerEntry(string address, string input) => (Address, Input) = (address, input);

    internal static LinuxServerEntry? From(ServerConnectEntry entry)
    {
        if (entry.Target is not { } target || ServerBrowser.TryAddress(target.Address) is not { } address)
            return null;
        string? input = entry.IsJoinCode ? JoinCode.For(address) :
            entry.Edition is { } edition ? ServerAddress.JoinLink(address, edition) : address;
        return input is null ? null : new(address, input);
    }
}

internal static class LinuxServerSelection
{
    internal const int PageSize = 8;

    // Home can show a recent server outside the results without changing the saved
    // filters or making a hidden row eligible for keyboard commands.
    internal static GameServer? Details(LauncherLibrary library, GameServer? visible, string? address, bool fromHome) =>
        visible ?? (fromHome && address is not null && library.Recent.Contains(address)
            ? ServerBrowser.SavedServer(library, address) : null);

    // Always resolve against the same filtered rows as the list. A refresh
    // can reorder them, and a Home link can point beyond the first page.
    internal static (GameServer? Row, int Offset) Resolve(ImmutableArray<GameServer> rows,
        string? address, int offset, int move = 0)
    {
        if (address is not null)
        {
            for (int index = 0; index < rows.Length; index++)
            {
                if (rows[index].Address != address) continue;
                int next = Math.Clamp(index + move, 0, rows.Length - 1);
                return (rows[next], next / PageSize * PageSize);
            }
        }
        int last = Math.Max(0, rows.Length - 1) / PageSize * PageSize;
        return (null, Math.Clamp(offset, 0, last));
    }
}
