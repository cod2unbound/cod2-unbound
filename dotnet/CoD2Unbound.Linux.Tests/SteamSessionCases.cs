namespace CoD2Unbound.Linux.Tests;

internal static class SteamSessionCases
{
    internal static void Run()
    {
        var env = new Dictionary<string, string>(StringComparer.Ordinal);
        SteamSession Detect() => SteamSession.Detect(name => env.GetValueOrDefault(name));
        Check(!Detect().GamingMode, "Plain desktop");
        env["XDG_CURRENT_DESKTOP"] = "KDE";
        env["SteamGamepadUI"] = "1";
        Check(!Detect().GamingMode, "Big Picture on the desktop");
        env["XDG_CURRENT_DESKTOP"] = "nested-gamescope";
        Check(!Detect().GamingMode, "Desktop token must match");
        env["XDG_CURRENT_DESKTOP"] = "KDE:gamescope";
        env["SteamGamepadUI"] = "0";
        Check(!Detect().GamingMode, "Gamescope alone");
        env["STEAM_GAMESCOPE_NIS_SUPPORTED"] = "1";
        var session = Detect();
        Check(session.GamingMode && session.OfferKeyboard(false, false), "Steam gamescope session");

        int calls = 0;
        bool Request() { calls++; return true; }
        Check(!session.RequestKeyboard(true, false, true, true, Request), "Offline");
        Check(!session.RequestKeyboard(false, true, true, true, Request), "Private field");
        Check(!session.RequestKeyboard(false, false, false, true, Request), "Focus alone");
        Check(!session.RequestKeyboard(false, false, true, false, Request), "Lost focus");
        env["GTK_IM_MODULE"] = "Steam:xim";
        Check(!Detect().RequestKeyboard(false, false, true, true, Request), "Let GTK handle the keyboard");
        env.Remove("GTK_IM_MODULE");
        env["container"] = "flatpak";
        Check(Detect().GamingMode && !Detect().RequestKeyboard(false, false, true, true, Request),
            "Sandbox uses the shortcut");
        env.Clear();
        Check(!Detect().RequestKeyboard(false, false, true, true, Request) && calls == 0, "No unexpected request");
        env["GAMESCOPE_WAYLAND_DISPLAY"] = "gamescope-0";
        env["SteamGamepadUI"] = "1";
        Check(Detect().RequestKeyboard(false, false, true, true, Request) && calls == 1, "Deliberate activation");
        Check(!session.RequestKeyboard(false, false, true, true, () => false), "Unavailable client");
        Console.WriteLine("PASS: Steam session detection and on-screen keyboard policy");
    }

    private static void Check(bool value, string scenario)
    {
        if (!value) throw new InvalidOperationException($"Steam session failed: {scenario}");
    }
}
