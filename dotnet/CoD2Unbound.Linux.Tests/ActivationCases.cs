using CoD2Unbound.Core;

namespace CoD2Unbound.Linux.Tests;

internal static class ActivationCases
{
    internal static void Run()
    {
        Check(LinuxActivation.Parse([]) is null && LinuxActivation.Parse(["--"]) is null, "Ordinary startup");
        Check(LinuxActivation.Parse(["cod2://CONNECT/LOCALhost%3A28961/"]) is LinuxActivation.Connect
            { Link.Edition: GameEdition.Original, Link.Target.Address: "localhost:28961" }, "Original server link");
        var link = LinuxActivation.Parse(["--", "COD2X://%2Bconnect+LOCALhost+password+%22fixture%2Bonly%22/"]);
        Check(link is LinuxActivation.Connect { Link.Edition: GameEdition.Cod2x,
            Link.Target.Address: "localhost:28960", Link.Target.Password: "fixture+only" }, "CoD2x command link");
        Check(link?.ToString() == "Connect", "Link diagnostics omit the target and password");
        Check(LinuxActivation.Parse(["cod2unbound://setup/team-north-2/"]) is LinuxActivation.Setup("team-north-2"),
            "Setup links are distinct from server links");

        const string local = "/run/user/1000/doc/abc/100%2B + Ω.CFG";
        const string url = "file:///run/user/1000/doc/abc/100%252B%20+%20%CE%A9.CFG";
        Check(LinuxActivation.Parse([local]) is LinuxActivation.Config(local), "Absolute path stays literal");
        var config = LinuxActivation.Parse(["--", url]);
        Check(config is LinuxActivation.Config(local), "Portal URI decoded once");
        Check(config?.ToString() == "Config", "File diagnostics omit private paths");
        Check(LinuxActivation.Parse(["file:/tmp/%23one%3F.cfg"]) is LinuxActivation.Config("/tmp/#one?.cfg"),
            "Escaped filename characters");
        Check(LinuxActivation.Parse(["FILE://LOCALHOST/tmp/round%20(1).DM_1"]) is LinuxActivation.Demo("/tmp/round (1).DM_1"),
            "Local recording");

        Check(LinuxActivation.Parse(["cod2://localhost", "extra"]) is LinuxActivation.Invalid &&
            LinuxActivation.Parse(["--", url, local]) is LinuxActivation.Invalid, "No extra arguments");
        foreach (string input in new[]
        {
            "", "--data", "relative.cfg", "~/test.cfg", "//host/test.cfg", "/tmp/file.cfg.bak", "/tmp/../other.cfg",
            "/tmp/./other.cfg", "/tmp/file.cfg/", "/tmp/a\\b.cfg", "/tmp/a\nb.cfg", "/tmp/cod2key.cfg",
            "file:relative.cfg", "file:////host/test.cfg", "file://elsewhere/test.cfg", "file://user@localhost/tmp/test.cfg",
            "file:///tmp/%2e%2e/test.cfg", "file:///tmp/a%2Fb.cfg", "file:///tmp/a%5Cb.cfg", "file:///tmp/a%00.cfg",
            "file:///tmp/a%0d.cfg", "file:///tmp/%ff.cfg", "file:///tmp/%xz.cfg", "file:///tmp/a.cfg?b.cfg",
            "file:///tmp/a.cfg#b.cfg", "file:///tmp/%63dkey.cfg", "https://example.invalid/test.cfg",
            "cod2:bad", "cod2://localhost:65536", "cod2x://localhost%3Bquit", "cod2://localhost?password=fixture",
            "cod2x://connect+localhost+quit/", "cod2unbound://setup/%2e%2e"
        })
            Check(LinuxActivation.Parse([input]) is LinuxActivation.Invalid, "Rejected unsupported activation");
        Console.WriteLine("PASS: Linux desktop server, setup, config and recording activations");
    }

    private static void Check(bool success, string scenario)
    {
        if (!success)
            throw new InvalidOperationException($"Linux activation failed: {scenario}");
    }
}
