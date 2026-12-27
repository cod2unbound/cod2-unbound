using System.Collections.Immutable;
using CoD2Unbound.Core;

namespace CoD2Unbound.Linux.Tests;

internal static class ServerSelectionCases
{
    internal static void Run()
    {
        const string address = "127.0.0.1:28961";
        foreach (var edition in new[] { GameEdition.Original, GameEdition.Cod2x })
        {
            string scheme = edition == GameEdition.Original ? "cod2://" : "cod2x://";
            var pasted = ServerConnectEntry.Parse(scheme + "%2Bconnect+" + address + "+%2Bpassword+fixture-only/", "");
            var draft = LinuxServerEntry.From(pasted);
            Check(draft?.Input == ServerAddress.JoinLink(address, edition), "rebuild only the public link");
            var checkedEntry = ServerConnectEntry.Parse(draft!.Input, "");
            Check(checkedEntry.Address == address && checkedEntry.Edition == edition &&
                checkedEntry.Target is { Password: null }, "preserve endpoint and edition after checking a link");
        }
        string code = JoinCode.For("192.0.2.1:28961") ?? throw new InvalidOperationException("Missing synthetic code");
        Check(LinuxServerEntry.From(ServerConnectEntry.Parse(code, ""))?.Input == code, "join code round trip");
        Check(LinuxServerEntry.From(ServerConnectEntry.Parse(address, "fixture-only"))?.Input == address,
            "typed address stays independent of the separate input");
        Check(LinuxServerEntry.From(ServerConnectEntry.Parse("cod2x://", "")) is null,
            "incomplete edits never restore an old endpoint");

        var rows = Enumerable.Range(0, 10).Select(i => new GameServer($"127.0.0.1:{28960 + i}",
            ImmutableDictionary<string, string>.Empty, 30, [])).ToImmutableArray();
        Check(LinuxServerSelection.Resolve(rows, rows[9].Address, 0) == (rows[9], 8), "jump to the selected page");
        Check(LinuxServerSelection.Resolve(rows, rows[7].Address, 0, 1) == (rows[8], 8) &&
            LinuxServerSelection.Resolve(rows, rows[8].Address, 8, -1) == (rows[7], 0), "move across pages");
        Check(LinuxServerSelection.Resolve(rows, rows[0].Address, 0, -1).Row == rows[0] &&
            LinuxServerSelection.Resolve(rows, rows[9].Address, 8, 1).Row == rows[9], "stop at the edges");
        var filtered = rows.RemoveRange(7, 3);
        var removed = LinuxServerSelection.Resolve(filtered, rows[8].Address, 8);
        Check(removed.Row is null && removed.Offset == 0 &&
            LinuxServerSelection.Resolve([], address, 8).Row is null, "removed or filtered selection has no actions");
        Check(LinuxServerSelection.Resolve(rows.Reverse().ToImmutableArray(), address, 0).Offset == 8,
            "selection follows the same address after sorting");
        Console.WriteLine("PASS Linux Connect edition, code and safe redraw, visible server selection and keyboard paging");
    }

    private static void Check(bool success, string scenario)
    {
        if (!success) throw new InvalidOperationException("Server selection failed for " + scenario);
    }
}
