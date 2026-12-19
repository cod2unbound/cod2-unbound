using System.Net;
using System.Net.Sockets;
using System.Text;
using CoD2Unbound.Windows.Platform;

namespace CoD2Unbound.Core.Tests;

internal static partial class Program
{
    private static async Task HostingLiveAsync(string install, string data, string fixture, string output)
    {
        if (!OperatingSystem.IsWindows() || Directory.Exists(output) || File.Exists(output))
            throw new InvalidOperationException("The live hosting check needs Windows and a new private output folder.");
        string homeRoot = Path.GetFullPath(output);
        string gameHome = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "CoD2 Unbound");
        if (!homeRoot.StartsWith(gameHome + Path.DirectorySeparatorChar, StringComparison.OrdinalIgnoreCase))
            throw new InvalidOperationException("Put the live check’s private output folder under LocalAppData\\CoD2 Unbound.");
        if (Environment.GetEnvironmentVariable("COD2X_TEST_SERVICE_URL") != "http://127.0.0.1:9" ||
            Environment.GetEnvironmentVariable("COD2X_TEST_UPDATER_ADDRESS") != "127.0.0.1:9" ||
            Environment.GetEnvironmentVariable("COD2X_TEST_UPDATER_URL") != "http://127.0.0.1:9/api/updater/check")
            throw new InvalidOperationException("Set all three CoD2x test service addresses to the local stand-ins before starting.");
        Directory.CreateDirectory(homeRoot);
        var gameFiles = new WindowsFiles();
        var inventory = new WindowsEngineInventory(install, gameFiles);
        var binaries = inventory.Installed;
        var udp = new WindowsUdpTransport(loopbackOnly: true);
        foreach (var edition in Enum.GetValues<GameEdition>())
        {
            string root = Path.Combine(homeRoot, edition.ToString().ToLowerInvariant());
            var storage = new WindowsHostingFiles(root, loopbackOnly: true);
            var editor = new HostedContentEditor(storage.ContentStore);
            var processes = new WindowsProcessSupervisor(inventory, root, hostedServer: true);
            var hosting = new HostingSession(processes, storage, gameFiles, udp, TimeProvider.System, PortFree, "127.0.0.1");
            var server = HostedServer.New("custom", "Custom test", edition) with
            {
                Port = edition == GameEdition.Original ? 28996 : 28995,
                GameType = "unbtdm",
                Maps = ["mp_unbound_yard", "mp_toujane"],
                DownloadAddress = "http://127.0.0.1:9/cod2/"
            };
            string serverHome = Path.Combine(root, "servers", server.Id);
            var added = editor.Add(server, serverHome, HostedContent.None,
                [Path.Combine(fixture, "unbound_pack.iwd"), Path.Combine(fixture, "unboundmod")], running: false);
            if (added.Problem is not null || added.Notice is not null)
                throw new IOException(added.Notice ?? added.Problem!.Title);
            server = added.Server;
            Equal("unboundmod", server.Mod);
            Equal("Unbound TDM", added.Content.Mod(server.Mod)?.GameTypeTitle("unbtdm"));
            Equal("Unbound Yard", added.Content.MapTitle("mp_unbound_yard"));
            var binary = binaries.Single(item => item.Edition == edition && item.Role == EngineRole.Dedicated);
            try
            {
                using var timeout = new CancellationTokenSource(TimeSpan.FromSeconds(75));
                var state = await hosting.StartAsync(server, binary, data, root, timeout.Token);
                Equal(HostedPhase.Starting, state.Phase);
                await WaitForMap("mp_unbound_yard");
                var config = await File.ReadAllTextAsync(Path.Combine(serverHome, "main", HostingConfig.ConfigName), timeout.Token);
                Equal(true, config.Contains("set sv_maprotation \"gametype unbtdm map mp_unbound_yard gametype unbtdm map mp_toujane\"", StringComparison.Ordinal));
                using var receipt = File.CreateText(Path.Combine(root, "rcon-answers.txt"));
                foreach (var (dvar, value) in new[] { ("fs_game", "unboundmod"), ("sv_allowDownload", "1"),
                             ("sv_wwwDownload", "1"), ("sv_wwwBaseURL", "http://127.0.0.1:9/cod2") })
                {
                    await Task.Delay(700, timeout.Token);
                    var answer = await Query($"rcon {server.AdminPassword} {dvar}");
                    await receipt.WriteLineAsync(answer);
                    Equal(true, answer.Contains($"\"{dvar}\" is: \"{value}^7\"", StringComparison.Ordinal));
                    Console.WriteLine($"{edition} {dvar}={value}");
                }
                await Task.Delay(700, timeout.Token);
                Equal(true, await hosting.NextMapAsync(server.Id, timeout.Token));
                await WaitForMap("mp_toujane");
                await Task.Delay(700, timeout.Token);
                _ = await Query($"rcon {server.AdminPassword} quit");
                while ((await hosting.SnapshotAsync(timeout.Token))[server.Id].Phase == HostedPhase.Running)
                {
                    await hosting.PollAsync(timeout.Token);
                    await Task.Delay(100, timeout.Token);
                }
                Equal(HostedPhase.Stopped, (await hosting.SnapshotAsync(timeout.Token))[server.Id].Phase);
                Equal(true, PortFree(server.Port));

                async Task WaitForMap(string map)
                {
                    while (true)
                    {
                        await hosting.PollAsync(timeout.Token);
                        var current = (await hosting.SnapshotAsync(timeout.Token))[server.Id];
                        if (current.Phase == HostedPhase.Failed)
                            throw new IOException(current.Problem);
                        if (current.Status is { GameType: "unbtdm" } status && status.Map == map)
                            return;
                        await Task.Delay(200, timeout.Token);
                    }
                }

                async Task<string> Query(string command)
                {
                    var wait = TimeSpan.FromSeconds(2);
                    var replies = await udp.ExchangeAsync(new(new("127.0.0.1", server.Port),
                        [.. WireParser.Marker, .. Encoding.UTF8.GetBytes(command)], wait, wait, 1, 16_384), timeout.Token);
                    return replies.Packets.IsEmpty ? "" : Encoding.Latin1.GetString(replies.Packets[0].AsSpan()[4..]);
                }
            }
            finally { await hosting.ShutdownAsync(); }
        }
    }

    private static bool PortFree(int port)
    {
        using var udp = new Socket(AddressFamily.InterNetwork, SocketType.Dgram, ProtocolType.Udp) { ExclusiveAddressUse = true };
        try
        {
            udp.Bind(new IPEndPoint(IPAddress.Loopback, port));
            return true;
        }
        catch (SocketException) { return false; }
    }
}
