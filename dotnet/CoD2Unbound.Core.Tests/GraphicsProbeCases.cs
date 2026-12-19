using System.Text;
using CoD2Unbound.Core;

namespace CoD2Unbound.Core.Tests;

internal static partial class Program
{
    private static int ReadGraphicsProbeEvidence(string path, string exitCode, string elapsedMs, string expected)
    {
        if (!int.TryParse(exitCode, out var code) || !int.TryParse(elapsedMs, out var milliseconds) || milliseconds < 0 ||
            !Enum.TryParse<GraphicsStartFailure>(expected, ignoreCase: false, out var failure))
            return 2;

        using var stream = File.OpenRead(path);
        if (WindowsGraphicsProbe.Read(stream) is not { RequestedMode: { } mode } record)
            return 2;
        var result = new WindowsGraphicsRecovery().Observe(record, record.Process, mode,
            TimeSpan.FromMilliseconds(milliseconds), unexpected: code != 0, isRetry: false);
        Console.WriteLine($"{record.Stage} requested={mode} active={record.ActiveMode} failure={result.Failure} " +
            $"error={result.Error} retry={result.RetryMode}");
        return result.Failure == failure ? 0 : 1;
    }

    private static void GraphicsProbeCases()
    {
        var game = new GameProcessIdentity(4321, DateTimeOffset.FromFileTime(134420000000000000));
        GraphicsStartRecord? Read(string stage, string error = "none", string adapter = "", string active = "unknown") =>
            Parse($"graphics-start=1\npid={game.Id}\ncreated={game.CreatedAt.ToFileTime()}\nrequested=dx9\n" +
                $"active={active}\nstage={stage}\nerror={error}\n{adapter}end=1\n");
        GraphicsStartRecord? Parse(string record) => WindowsGraphicsProbe.Read(new MemoryStream(Encoding.UTF8.GetBytes(record)));
        GraphicsRecoveryResult Observe(GraphicsStartRecord? record, bool unexpected = true, int seconds = 2,
            bool retry = false, GameProcessIdentity? identity = null, WindowsRenderMode mode = WindowsRenderMode.Direct3D9) =>
            new WindowsGraphicsRecovery().Observe(record, identity ?? game, mode, TimeSpan.FromSeconds(seconds), unexpected, retry);

        Check("A Direct3D 9 load failure cannot offer a different rendering mode", () =>
        {
            var result = Observe(Read("starting", "d3d9-unavailable"));
            Equal(GraphicsStartFailure.BeforeDevice, result.Failure);
            Equal(GraphicsStartError.Direct3D9Unavailable, result.Error);
            Equal(null, result.RetryMode);
        });
        Check("Missing adapter and refused device are distinct early graphics failures", () =>
        {
            Equal(GraphicsStartError.NoUsableAdapter, Observe(Read("d3d9-loaded", "no-usable-adapter")).Error);
            var result = Observe(Read("adapter-chosen", "device-refused",
                "description=Intel(R) Graphics\nvendor=8086\ndevice=1616\nhybrid=1\n"));
            Equal(GraphicsStartError.DeviceRefused, result.Error);
            Equal(GraphicsVendor.Intel, result.Record!.Vendor);
            Equal("Intel(R) Graphics", result.Record!.Description);
            Equal(true, result.Record!.IntegratedWithAnotherAdapter);
            Equal(null, result.RetryMode);
        });
        Check("A crash during a stage with no explicit error still identifies the device boundary", () =>
        {
            Equal(GraphicsStartFailure.BeforeDevice, Observe(Read("adapter-chosen")).Failure);
            foreach (string stage in new[] { "device-created", "shaders-ready", "first-present" })
                Equal(GraphicsStartFailure.AfterDevice, Observe(Read(stage)).Failure);
        });
        Check("A late failure offers another mode once and cannot chain another retry", () =>
        {
            var recovery = new WindowsGraphicsRecovery();
            var failure = recovery.Observe(Read("device-created"), game, WindowsRenderMode.Direct3D9,
                TimeSpan.FromSeconds(2), unexpected: true, isRetry: false);
            Equal(WindowsRenderMode.DirectX7, failure.RetryMode);
            Equal(WindowsRenderMode.DirectX7, recovery.TakeRetry());
            Equal(null, recovery.TakeRetry());
            var dx7 = Read("shaders-ready")! with { RequestedMode = WindowsRenderMode.DirectX7 };
            Equal(null, Observe(dx7, retry: true, mode: WindowsRenderMode.DirectX7).RetryMode);
            Equal(WindowsRenderMode.Direct3D9, Observe(dx7, mode: WindowsRenderMode.DirectX7).RetryMode);
            var alreadyFallback = Read("shaders-ready", active: "dx7");
            Equal(null, Observe(alreadyFallback).RetryMode);
        });
        Check("Only an alternate mode that drew successfully is remembered", () =>
        {
            var dx7 = Read("first-present", active: "dx7")! with { RequestedMode = WindowsRenderMode.DirectX7 };
            Equal(WindowsRenderMode.DirectX7, Observe(dx7, unexpected: false, retry: true,
                mode: WindowsRenderMode.DirectX7).RememberMode);
            Equal(WindowsRenderMode.DirectX7, Observe(dx7, seconds: 40, retry: true,
                mode: WindowsRenderMode.DirectX7).RememberMode);
            Equal(null, Observe(dx7, retry: true, mode: WindowsRenderMode.DirectX7).RememberMode);
            Equal(null, Observe(dx7 with { ActiveMode = WindowsRenderMode.Direct3D9 }, unexpected: false,
                retry: true, mode: WindowsRenderMode.DirectX7).RememberMode);
        });
        Check("A remembered alternate mode feeds the next Windows launch after a storage round trip", () =>
        {
            var dx7 = Read("first-map", active: "dx7")! with { RequestedMode = WindowsRenderMode.DirectX7 };
            var result = Observe(dx7, unexpected: false, retry: true, mode: WindowsRenderMode.DirectX7);
            var settings = GameSettingsJson.Decode(GameSettingsJson.Encode(new GameSettings { WindowsRenderer = result.RememberMode }));
            var request = new ClientLaunchRequest(GameEdition.Original, settings, "C:/data", "C:/home");
            var binary = new GameBinary(GameEdition.Original, EngineRole.Client, "C:/game.exe");
            var plan = WindowsLaunchPlan.Client(request, binary, "C:/home", settings.WindowsRenderer!.Value);
            Equal(true, WindowsCommandLine.Format(plan.Start).Contains("+set r_rendererPreference \"dx7\""));
        });
        Check("Successful, old, unrelated, or missing graphics records do not trigger recovery", () =>
        {
            Equal(GraphicsStartFailure.None, Observe(Read("first-map", active: "dx9")).Failure);
            Equal(GraphicsStartFailure.None, Observe(Read("first-present"), unexpected: false).Failure);
            Equal(GraphicsStartFailure.None, Observe(Read("device-created"), seconds: 30).Failure);
            Equal(GraphicsStartFailure.None, Observe(null).Failure);
            Equal(GraphicsStartFailure.None, Observe(Read("device-created"), identity: game with { Id = 4322 }).Failure);
            Equal(GraphicsStartFailure.None, Observe(Read("device-created"),
                identity: game with { CreatedAt = game.CreatedAt.AddTicks(1) }).Failure);
            Equal(GraphicsStartFailure.None, Observe(Read("device-created"), mode: WindowsRenderMode.DirectX7).Failure);
        });
        Check("The graphics reader rejects partial, oversized, malformed and hostile records", () =>
        {
            const string start = "graphics-start=1\npid=4321\ncreated=134420000000000000\nrequested=dx9\nactive=unknown\n" +
                "stage=adapter-chosen\nerror=device-refused\n";
            foreach (string record in new[] { start, start + "end=1", start + new string('a', 8192) + "\nend=1\n",
                         start + "stage=first-map\nend=1\n", start + "description=https://example.com\nend=1\n",
                         start + "description=GPU\x1b[31m\nend=1\n", start + "description=<script>\nend=1\n",
                         start + "vendor=invalid\nend=1\n", start + "end=1\nextra=1\n",
                         start.Replace("graphics-start=1", "graphics-start=2") + "end=1\n" })
                Equal(null, Parse(record));
        });
        Check("Graphics vendor IDs map to neutral driver choices", () =>
        {
            foreach (var (id, vendor) in new[] { ("1002", GraphicsVendor.Amd), ("10de", GraphicsVendor.Nvidia),
                         ("8086", GraphicsVendor.Intel), ("1414", GraphicsVendor.Unknown) })
                Equal(vendor, Read("adapter-chosen", adapter: $"vendor={id}\n")!.Vendor);
        });
    }
}
