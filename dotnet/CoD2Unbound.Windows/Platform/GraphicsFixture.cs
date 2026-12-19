using CoD2Unbound.Core;

namespace CoD2Unbound.Windows.Platform;

/// Fixture builds only: made-up graphics start records, fed through the real reader and classifier, so every Home
/// message, Details… and both outcomes of Try can be pictured without a broken graphics driver.
/// COD2_UNBOUND_TEST_GRAPHICS_VIEW names the record the launcher finds at start (d3d9, noadapter, noadapter-unnamed,
/// refused, refused-other, refused-unnamed, hybrid, offer, offer-dx9, kept, both, both-other);
/// COD2_UNBOUND_TEST_GRAPHICS_RETRY (kept or failed) is what the trial reports when Try is clicked; with
/// engine-kept, Try starts the real fixture game once more without its forced failure, so a real trial can draw.
/// Public builds compile the empty half.
internal static class GraphicsFixture
{
    internal sealed record Exit(string Record, GameEdition Edition, TimeSpan Elapsed, int Code, bool Retry);

#if UPDATE_FIXTURES
    private const string Header = "graphics-start=1\npid=7316\ncreated=134433712051836220\n";
    private const string Amd = "adapter-count=1\nadapter-ordinal=0\ndescription=AMD Radeon RX 580 Series\nvendor=1002\ndevice=67df\n" +
        "driver-version=31.0.21921.1000\nhybrid=0\ndriver-date=2024-05-14\n";
    private const string Intel = "adapter-count=1\nadapter-ordinal=0\ndescription=Intel(R) UHD Graphics 620\nvendor=8086\ndevice=5917\n" +
        "driver-version=31.0.101.2125\nhybrid=0\ndriver-date=2023-06-30\n";
    private const string Basic = "adapter-count=1\nadapter-ordinal=0\ndescription=Microsoft Basic Display Adapter\nvendor=1414\n" +
        "device=008c\ndriver-version=10.0.26100.1\nhybrid=0\n";
    private const string Hybrid = "adapter-count=2\nadapter-ordinal=0\ndescription=Intel(R) Iris(R) Xe Graphics\nvendor=8086\n" +
        "device=9a49\ndriver-version=31.0.101.5186\nhybrid=1\ndriver-date=2024-01-17\n";
    private const string Nvidia = "adapter-count=1\nadapter-ordinal=0\ndescription=NVIDIA GeForce GTX 1060 6GB\nvendor=10de\n" +
        "device=1c03\ndriver-version=32.0.15.6094\nhybrid=0\ndriver-date=2024-08-14\n";
    private const string Buffer = "buffer-requested=2560x1440,22,0\nbuffer-attempted=2560x1440,22,0\nbuffer-actual=0x0,0,0\n";
    private const string Drawn = "pixel-shader=3.0\nvertex-shader=3.0\nbuffer-requested=2560x1440,22,0\nbuffer-attempted=2560x1440,22,0\n" +
        "buffer-actual=2560x1440,22,0\n";

    private static string? Variable(string name) =>
        WindowsLauncherSession.HasFixtureHome ? Environment.GetEnvironmentVariable(name) : null;

    private static string Mode(WindowsRenderMode mode) => mode == WindowsRenderMode.DirectX7 ? "dx7" : "dx9";

    private static string Record(string requested, string active, string stage, string error, string adapter, string buffer) =>
        $"{Header}requested={requested}\nactive={active}\nstage={stage}\nerror={error}\n{adapter}{buffer}end=1\n";

    private static Exit Failed(string record, bool retry = false) => new(record, GameEdition.Cod2x, TimeSpan.FromSeconds(2.4), 3, retry);

    internal static Exit? Start() => Variable("COD2_UNBOUND_TEST_GRAPHICS_VIEW") switch
    {
        "d3d9" => Failed(Record("dx9", "unknown", "starting", "d3d9-unavailable", "", "")),
        "noadapter" => Failed(Record("dx9", "unknown", "d3d9-loaded", "no-usable-adapter", Intel, "")),
        "noadapter-unnamed" => Failed(Record("dx9", "unknown", "d3d9-loaded", "no-usable-adapter", "adapter-count=0\n", "")),
        "refused" => Failed(Record("dx9", "unknown", "adapter-chosen", "device-refused", Amd, Buffer)),
        "refused-other" => Failed(Record("dx9", "unknown", "adapter-chosen", "device-refused", Basic, Buffer)),
        "refused-unnamed" => Failed(Record("dx9", "unknown", "adapter-chosen", "device-refused", "vendor=1002\n", Buffer)),
        "hybrid" => Failed(Record("dx9", "unknown", "adapter-chosen", "device-refused", Hybrid, Buffer)),
        "offer" => Failed(Record("dx9", "dx9", "device-created", "none", Nvidia, "")),
        "offer-dx9" => Failed(Record("dx7", "dx7", "shaders-ready", "none", Nvidia, "")),
        "kept" => new(Record("dx7", "dx7", "first-map", "none", Nvidia, Drawn), GameEdition.Cod2x, TimeSpan.FromSeconds(312), 0, true),
        "both" => Failed(Record("dx7", "dx7", "device-created", "none", Nvidia, ""), retry: true),
        "both-other" => Failed(Record("dx7", "dx7", "device-created", "none", Basic, ""), retry: true),
        _ => null
    };

    /// What the trial started by Try reports, in place of starting the game.
    internal static Exit? Trial(WindowsRenderMode mode) => Variable("COD2_UNBOUND_TEST_GRAPHICS_RETRY") switch
    {
        "kept" => new(Record(Mode(mode), Mode(mode), "first-map", "none", Nvidia, Drawn), GameEdition.Cod2x,
            TimeSpan.FromSeconds(312), 0, true),
        "failed" => Failed(Record(Mode(mode), Mode(mode), "device-created", "none", Nvidia, ""), retry: true),
        _ => null
    };

    /// Before a real trial: the fixture game's forced failure is left out of this one start when asked.
    internal static void BeforeTrial()
    {
        if (Variable("COD2_UNBOUND_TEST_GRAPHICS_RETRY") == "engine-kept")
            Environment.SetEnvironmentVariable("COD2_UNBOUND_TEST_GRAPHICS_FAILURE", null);
    }
#else
    internal static Exit? Start() => null;

    internal static void BeforeTrial() { }

    internal static Exit? Trial(WindowsRenderMode mode) => null;
#endif
}
