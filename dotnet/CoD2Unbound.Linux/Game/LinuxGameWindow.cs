namespace CoD2Unbound.Linux;

internal enum GameWindowAction { None, Minimize, Restore, Remap }

// Only restore a launcher that we minimized for this game.
internal sealed class LinuxGameWindow
{
    bool playing, minimized;

    internal GameWindowAction Update(bool running, bool hideWhilePlaying, string? displayType, bool active)
    {
        if (running == playing) return GameWindowAction.None;
        playing = running;
        if (running)
        {
            minimized = hideWhilePlaying;
            return minimized ? GameWindowAction.Minimize : GameWindowAction.None;
        }
        if (!minimized) return GameWindowAction.None;
        minimized = false;
        if (active) return GameWindowAction.None;
        return displayType == "GdkWaylandDisplay" ? GameWindowAction.Remap : GameWindowAction.Restore;
    }
}
