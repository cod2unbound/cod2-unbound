namespace CoD2Unbound.Linux;

// Gamescope sets the desktop name even when nested in a normal desktop.
// Its Steam mode also advertises features to the client. Neither the device
// model nor the presence of a controller identifies the current session.
internal readonly record struct SteamSession(bool GamingMode, bool SteamInputMethod, bool Sandboxed)
{
    internal static SteamSession Current => Detect(Environment.GetEnvironmentVariable);

    internal static SteamSession Detect(Func<string, string?> variable)
    {
        bool gamescope = variable("XDG_CURRENT_DESKTOP")?.Split(':')
            .Contains("gamescope", StringComparer.OrdinalIgnoreCase) == true ||
            !string.IsNullOrWhiteSpace(variable("GAMESCOPE_WAYLAND_DISPLAY"));
        bool input = variable("GTK_IM_MODULE")?.Split(':').Contains("Steam", StringComparer.Ordinal) == true;
        bool steam = input || variable("STEAM_GAMESCOPE_NIS_SUPPORTED") == "1" ||
            variable("STEAM_GAMESCOPE_VRR_SUPPORTED") == "1" || variable("SteamGamepadUI") == "1";
        return new(gamescope && steam, input, variable("container") == "flatpak");
    }

    // GTK's Steam input method already requests a keyboard on focus. A sandbox
    // cannot run the host client with its "only if running" switch.
    internal bool OfferKeyboard(bool loopbackOnly, bool secret) =>
        GamingMode && !SteamInputMethod && !Sandboxed && !loopbackOnly && !secret;

    internal bool RequestKeyboard(bool loopbackOnly, bool secret, bool activated, bool focused, Func<bool> request) =>
        activated && focused && OfferKeyboard(loopbackOnly, secret) && request();
}
