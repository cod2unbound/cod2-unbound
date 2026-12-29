using CoD2Unbound.Core;

namespace CoD2Unbound.Linux;

/// <summary>One instance per owned client. Consume only complete filtered stderr lines.
/// Keep the diagnosis, never the line, a log path or a connection request.</summary>
internal sealed class LinuxGameRecovery(GameProcessIdentity process)
{
    private enum Failure { None, Display, Driver, Version, Features, Adapter, Memory, Graphics, LiveSystem, Ambiguous }
    private volatile Failure failure;

    internal void ObserveError(ReadOnlySpan<byte> line)
    {
        // LinuxGraphics_Error and Sys_Cod2xHwidRetry print fixed messages.
        // A driver warning, game chat or a partial line must never become launch advice.
        var observed = Identify(line);
        if (observed != Failure.None && observed != failure)
            failure = failure == Failure.None ? observed : Failure.Ambiguous;
    }

    private static Failure Identify(ReadOnlySpan<byte> line)
    {
        if (line.SequenceEqual("CoD2x can't run from a live system. Install Linux first.\n"u8))
            return Failure.LiveSystem;
        if (line.SequenceEqual("No video display is available. Start the game in an X11 or Wayland desktop session.\n"u8))
            return Failure.Display;
        if (line.SequenceEqual("No compatible Vulkan graphics driver was found. Install the 64-bit Vulkan loader and the driver for your GPU, then restart the game.\n"u8))
            return Failure.Driver;
        if (line.SequenceEqual("Your graphics driver is too old for this game. Vulkan 1.3 or later is required. Update the 64-bit Vulkan driver for your GPU, then restart the game.\n"u8))
            return Failure.Version;
        if (line.SequenceEqual("No compatible Vulkan graphics driver was found. The driver may be missing or too old. Install or update the 64-bit Vulkan driver for your GPU, then restart the game.\n"u8))
            return Failure.Adapter;
        if (line.SequenceEqual("This graphics chip or driver lacks Vulkan features the game needs. Update your 64-bit graphics driver or use a different graphics chip.\n"u8))
            return Failure.Features;
        if (line.SequenceEqual("Not enough memory to check Vulkan graphics support.\n"u8))
            return Failure.Memory;
        if (line.SequenceEqual("The game could not start Vulkan graphics. Check the display mode and the Vulkan driver for your GPU.\n"u8))
            return Failure.Graphics;
        return Failure.None;
    }

    internal LinuxHomeState OnHome(GameSessionState game, LinuxHomeState state)
    {
        var notice = Guide(game, state.Notice);
        if (notice == state.Notice) return state;
        return state with
        {
            Notice = notice,
            Activity = state.Activity with
            {
                Lead = failure == Failure.LiveSystem ? "Live system" : "Graphics problem",
                Detail = failure == Failure.LiveSystem
                    ? "Try Original 1.3 on this system."
                    : "After checking the display and graphics driver, choose Launch to try again."
            }
        };
    }

    internal LinuxHomeNotice? Guide(GameSessionState game, LinuxHomeNotice? notice)
    {
        if (game.Running || game.Quitting || game.ExitedClient is not { } exit ||
            exit.Process != process || exit.ObservedAt < process.CreatedAt)
            return notice;

        // Exit 1 is normally a clean exit. Only the exact refusal from this
        // client means CoD2x stopped before joining or opening the menu.
        if (failure == Failure.LiveSystem && exit.Code == 1)
            return new("CoD2x can't run from a live system. Install Linux first.");

        // Sys_DirectXFatalError exits with -1 (255 on Linux).
        if (notice is not { JoinAgain: null } || game.LastExit is not { Unexpected: true } || exit.Code != 255)
            return notice;
        return failure switch
        {
            Failure.Display => new("The game couldn’t open a display. Start it from an X11 or Wayland desktop session."),
            Failure.Driver => new("The game couldn’t find a compatible Vulkan driver. Check that the 64-bit Vulkan loader and your GPU’s driver are installed."),
            Failure.Version => new("The game requires Vulkan 1.3 or later. Check whether your GPU supports it and whether a newer 64-bit Vulkan driver is available."),
            Failure.Features => new("This graphics chip or driver lacks Vulkan features the game needs. Update your 64-bit graphics driver or use a different graphics chip."),
            Failure.Adapter => new("DXVK couldn’t find a usable graphics adapter. Check the 64-bit Vulkan driver for your GPU."),
            Failure.Memory => new("There wasn’t enough memory to check Vulkan support. Close unused apps before starting the game again."),
            Failure.Graphics => new("The game couldn’t start Vulkan graphics. Check the display mode in Settings and the Vulkan driver for your GPU."),
            _ => notice
        };
    }
}
