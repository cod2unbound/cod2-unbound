using System.Text;
using CoD2Unbound.Core;

namespace CoD2Unbound.Linux.Tests;

internal static class GameRecoveryCases
{
    internal static void Run()
    {
        var window = new LinuxGameWindow();
        Check(window.Update(false, true, "GdkWaylandDisplay", false) == GameWindowAction.None, "initial Home");
        Check(window.Update(true, true, "GdkWaylandDisplay", true) == GameWindowAction.Minimize, "hide for game");
        Check(window.Update(true, true, "GdkWaylandDisplay", false) == GameWindowAction.None, "hide only once");
        Check(window.Update(false, true, "GdkWaylandDisplay", false) == GameWindowAction.Remap, "restore after refusal");
        Check(window.Update(false, true, "GdkWaylandDisplay", false) == GameWindowAction.None, "restore only once");
        window.Update(true, true, "GdkWaylandDisplay", true);
        Check(window.Update(false, true, "GdkWaylandDisplay", true) == GameWindowAction.None, "already active");
        Check(window.Update(true, false, "GdkWaylandDisplay", true) == GameWindowAction.None, "keep launcher visible");
        Check(window.Update(false, true, "GdkWaylandDisplay", false) == GameWindowAction.None, "no automatic hide");
        window.Update(true, true, "GdkX11Display", true);
        Check(window.Update(false, true, "GdkX11Display", false) == GameWindowAction.Restore, "X11 deiconify");

        var client = new GameProcessIdentity(37, DateTimeOffset.UnixEpoch);
        var ended = client.CreatedAt.AddMinutes(2); // A graphics dialog may stay open past the startup window.
        var failed = new GameSessionState(null, [], GameExit.Classify(255, null, null))
        {
            ExitedClient = (client, ended, 255)
        };
        var home = new LinuxHome("0.7.0");
        LinuxHomeNotice? Notice(GameSessionState state) =>
            home.Read(new GameSettings(), [], state, new LauncherLibrary(), SetupDataState.Found, false).Notice;
        var original = Notice(failed) ?? throw new InvalidOperationException("Expected an unexpected exit notice.");
        const string display = "No video display is available. Start the game in an X11 or Wayland desktop session.";
        const string memory = "Not enough memory to check Vulkan graphics support.";
        (string Line, string Hint)[] cases =
        [
            (display, "X11 or Wayland"),
            ("No compatible Vulkan graphics driver was found. Install the 64-bit Vulkan loader and the driver for your GPU, then restart the game.", "64-bit Vulkan loader"),
            ("Your graphics driver is too old for this game. Vulkan 1.3 or later is required. Update the 64-bit Vulkan driver for your GPU, then restart the game.", "Vulkan 1.3"),
            ("No compatible Vulkan graphics driver was found. The driver may be missing or too old. Install or update the 64-bit Vulkan driver for your GPU, then restart the game.", "DXVK"),
            ("This graphics chip or driver lacks Vulkan features the game needs. Update your 64-bit graphics driver or use a different graphics chip.", "different graphics chip"),
            (memory, "memory"),
            ("The game could not start Vulkan graphics. Check the display mode and the Vulkan driver for your GPU.", "display mode")
        ];
        foreach (var (line, hint) in cases)
        {
            var recovery = new LinuxGameRecovery(client);
            var filter = new GameSessionLog([], "/fixture");
            filter.Append(Encoding.UTF8.GetBytes(line));
            recovery.ObserveError(filter.Append("\n"u8).AsSpan());
            var page = home.Read(new GameSettings(), [], failed, new LauncherLibrary(), SetupDataState.Found, false);
            Check(recovery.OnHome(failed, page).Activity.Lead == "Graphics problem", "No ready label on a graphics error");
            Check(recovery.Guide(failed, original) is { JoinAgain: null } guidance &&
                guidance.Message.Contains(hint, StringComparison.Ordinal), hint);
        }

        var live = new LinuxGameRecovery(client);
        var refused = new GameSessionState(null, [], GameExit.Classify(1, null, null))
        {
            ExitedClient = (client, ended, 1)
        };
        LinuxHomeState LivePage() => home.Read(new GameSettings(), [], refused, new LauncherLibrary(),
            SetupDataState.Found, false, recovery: live);
        Check(LivePage().Notice is null, "normal exit 1 stays quiet");
        var liveLog = new GameSessionLog([], "/fixture");
        live.ObserveError(liveLog.Append("CoD2x can't run from a live system. Install Linux first.\n"u8).AsSpan());
        var advice = LivePage();
        Check(advice.Notice?.Message == "CoD2x can't run from a live system. Install Linux first." &&
            advice.Activity.Lead == "Live system", "live system guidance after identity refusal");
        Check(live.Guide(failed, original) == original, "graphics exit is not a live system refusal");

        home.DismissExit(refused);
        Check(LivePage().Notice is null, "dismissed live system advice stays dismissed");

        var model = new LinuxGameRecovery(client);
        model.ObserveError(Encoding.UTF8.GetBytes(display));
        model.ObserveError(Encoding.UTF8.GetBytes("prefix " + display + "\n"));
        model.ObserveError(Encoding.UTF8.GetBytes(display + " trailing text\n"));
        Check(model.Guide(failed, original) == original, "partial and embedded messages ignored");
        model.ObserveError(Encoding.UTF8.GetBytes(display + "\n"));
        Check(model.Guide(failed, original) != original, "exact graphics failure");
        Check(model.Guide(failed with { ExitedClient = null }, original) == original, "externally opened game");
        var later = client with { CreatedAt = client.CreatedAt.AddSeconds(1) };
        Check(model.Guide(failed with { ExitedClient = (later, ended, 255) }, original) == original, "reused PID");
        Check(model.Guide(failed with { ExitedClient = (client, ended, 134) }, original) == original, "unrelated crash");
        Check(model.Guide(failed with { Quitting = true }, original) == original, "launcher quit");
        Check(model.Guide(failed with { Games = [later] }, original) == original, "another game running");
        var early = new GameSessionState(null, [], GameExit.Classify(1, null, null))
        {
            ExitedClient = (client, ended, 1), LeftEarly = "127.0.0.1:28960"
        };
        Check(model.Guide(early, Notice(early))?.JoinAgain == early.LeftEarly, "early leave keeps reconnect");
        home.DismissExit(failed);
        Check(model.Guide(failed, Notice(failed)) is null, "dismissed notice stays dismissed");
        model.ObserveError(Encoding.UTF8.GetBytes(memory + "\n"));
        Check(model.Guide(failed, original) == original, "conflicting diagnoses");
        Console.WriteLine("PASS: Linux startup guidance matches only the failed client and preserves dismissals");
    }

    private static void Check(bool success, string scenario)
    {
        if (!success) throw new InvalidOperationException($"Linux exit guidance failed for {scenario}");
    }
}
