using System.Text;
using CoD2Unbound.Core;

namespace CoD2Unbound.Core.Tests;

internal static partial class Program
{
    private static void GraphicsMessageCases()
    {
        var game = new GameProcessIdentity(7316, DateTimeOffset.FromFileTime(134433712051836220));
        string Text(string stage, string error, string extra = "", string requested = "dx9", string active = "unknown") =>
            $"graphics-start=1\npid={game.Id}\ncreated={game.CreatedAt.ToFileTime()}\nrequested={requested}\n" +
            $"active={active}\nstage={stage}\nerror={error}\n{extra}end=1\n";
        GraphicsStartRecord Read(string text) => WindowsGraphicsProbe.Read(new MemoryStream(Encoding.ASCII.GetBytes(text)))!;
        GraphicsMessage? Message(string text, bool retry = false, bool unexpected = true, int seconds = 2,
            WindowsRenderMode mode = WindowsRenderMode.Direct3D9) =>
            WindowsGraphicsMessages.For(new WindowsGraphicsRecovery().Observe(Read(text), game, mode,
                TimeSpan.FromSeconds(seconds), unexpected, retry));
        const string Amd = "description=AMD Radeon RX 580 Series\nvendor=1002\ndevice=67df\n";
        const string Intel = "description=Intel(R) UHD Graphics 620\nvendor=8086\ndevice=5917\n";
        const string Nvidia = "description=NVIDIA GeForce GTX 1060\nvendor=10de\ndevice=1c03\n";
        const string Basic = "description=Microsoft Basic Display Adapter\nvendor=1414\ndevice=008c\n";
        const string IrisHybrid = "description=Intel(R) Iris(R) Xe Graphics\nvendor=8086\ndevice=9a49\nhybrid=1\n";

        Check("Direct3D 9 that could not load points to Windows Update and never offers the other mode", () =>
        {
            var message = Message(Text("starting", "d3d9-unavailable"))!;
            Equal(GraphicsMessageKind.Direct3D9Unavailable, message.Kind);
            Equal("The game couldn’t start its graphics", message.Title);
            Equal("Windows couldn’t load Direct3D 9, which the game needs in both graphics modes. Installing the latest updates from Windows Update usually puts it back.", message.Text);
            Equal(1, message.Buttons.Length);
            Equal(new GraphicsMessageButton("Open Windows Update", GraphicsMessageAction.OpenAddress, "ms-settings:windowsupdate"), message.Buttons[0]);
            Equal(null, message.OtherMode);
            Equal(false, message.Information);
        });
        Check("No usable graphics names the adapter without its marks and links the maker's driver page", () =>
        {
            var message = Message(Text("d3d9-loaded", "no-usable-adapter", Intel))!;
            Equal(GraphicsMessageKind.NoUsableAdapter, message.Kind);
            Equal("The game couldn’t find graphics it can use", message.Title);
            Equal("Windows reported “Intel UHD Graphics 620”, but the game couldn’t draw with it. Installing the latest driver from Intel usually fixes this.", message.Text);
            Equal(new GraphicsMessageButton("Get Drivers from Intel", GraphicsMessageAction.OpenAddress,
                "https://www.intel.com/content/www/us/en/download-center/home.html"), message.Buttons.Single());
        });
        Check("No usable graphics without a reported name or maker points to Windows Update", () =>
        {
            var unnamed = Message(Text("d3d9-loaded", "no-usable-adapter"))!;
            Equal("Windows didn’t report graphics the game can use. Installing the latest updates from Windows Update usually fixes this.", unnamed.Text);
            Equal("Open Windows Update", unnamed.Buttons.Single().Title);
            var other = Message(Text("adapter-chosen", "no-usable-adapter", Basic))!;
            Equal("Windows reported “Microsoft Basic Display Adapter”, but the game couldn’t draw with it. Installing the latest updates from Windows Update usually adds the right driver.", other.Text);
            Equal("ms-settings:windowsupdate", other.Buttons.Single().Address);
        });
        Check("A refused device names the maker's driver page, or Windows Update for another maker", () =>
        {
            var amd = Message(Text("adapter-chosen", "device-refused", Amd))!;
            Equal(GraphicsMessageKind.DeviceRefused, amd.Kind);
            Equal("The graphics driver didn’t let the game start", amd.Title);
            Equal("“AMD Radeon RX 580 Series” turned down the game’s graphics start. Updating its driver from AMD usually fixes this.", amd.Text);
            Equal(new GraphicsMessageButton("Get Drivers from AMD", GraphicsMessageAction.OpenAddress,
                "https://www.amd.com/en/support/download/drivers.html"), amd.Buttons.Single());
            var basic = Message(Text("adapter-chosen", "device-refused", Basic))!;
            Equal("The graphics driver didn’t let the game start", basic.Title);
            Equal("“Microsoft Basic Display Adapter” turned down the game’s graphics start. Installing the latest updates from Windows Update usually adds the right driver.", basic.Text);
            Equal(new GraphicsMessageButton("Open Windows Update", GraphicsMessageAction.OpenAddress, "ms-settings:windowsupdate"), basic.Buttons.Single());
            var nvidia = Message(Text("adapter-chosen", "device-refused", Nvidia))!;
            Equal(new GraphicsMessageButton("Get Drivers from NVIDIA", GraphicsMessageAction.OpenAddress,
                "https://www.nvidia.com/en-us/drivers/"), nvidia.Buttons.Single());
            Equal("The graphics driver turned down the game’s graphics start. Updating its driver from AMD usually fixes this.",
                Message(Text("adapter-chosen", "device-refused", "vendor=1002\n"))!.Text);
        });
        Check("The two-chip case wins over the driver message and opens Windows' graphics settings", () =>
        {
            foreach (string text in new[] { Text("adapter-chosen", "device-refused", IrisHybrid),
                         Text("adapter-chosen", "no-usable-adapter", IrisHybrid), Text("adapter-chosen", "none", IrisHybrid) })
            {
                var message = Message(text)!;
                Equal(GraphicsMessageKind.TwoChips, message.Kind);
                Equal("Windows isn’t using the graphics card for the game", message.Title);
                Equal("It started the game on “Intel Iris Xe Graphics”, the built-in chip. Choose High performance for the game in Windows Settings › System › Display › Graphics.", message.Text);
                Equal(new GraphicsMessageButton("Open Graphics Settings", GraphicsMessageAction.OpenAddress,
                    "ms-settings:display-advancedgraphics"), message.Buttons.Single());
            }
            // Without a name the two-chip sentence has nothing to say, so the driver message stays.
            Equal(GraphicsMessageKind.DeviceRefused, Message(Text("adapter-chosen", "device-refused", "vendor=8086\nhybrid=1\n"))!.Kind);
            Equal(GraphicsMessageKind.DeviceRefused, Message(Text("adapter-chosen", "device-refused", Intel + "hybrid=0\n"))!.Kind);
        });
        Check("A stop before the device with no reported error is named by how far the start got", () =>
        {
            Equal(GraphicsMessageKind.Direct3D9Unavailable, Message(Text("starting", "none"))!.Kind);
            Equal(GraphicsMessageKind.NoUsableAdapter, Message(Text("d3d9-loaded", "none"))!.Kind);
            Equal(GraphicsMessageKind.DeviceRefused, Message(Text("adapter-chosen", "none", Amd))!.Kind);
        });
        Check("A stop after the device offers the other mode once, in either direction", () =>
        {
            var dx7 = Message(Text("device-created", "none", Nvidia, active: "dx9"))!;
            Equal(GraphicsMessageKind.OtherModeOffer, dx7.Kind);
            Equal("The game stopped while starting its graphics", dx7.Title);
            Equal("It may start with DirectX 7, the older way the game draws on Windows. If it does, CoD2\u00a0Unbound keeps using it.", dx7.Text);
            Equal(new GraphicsMessageButton("Try DirectX 7", GraphicsMessageAction.TryOtherMode), dx7.Buttons.Single());
            Equal(WindowsRenderMode.DirectX7, dx7.OtherMode);
            var dx9 = Message(Text("shaders-ready", "none", Nvidia, requested: "dx7", active: "dx7"), mode: WindowsRenderMode.DirectX7)!;
            Equal("It may start with Direct3D 9, the newer way the game draws on Windows. If it does, CoD2\u00a0Unbound keeps using it.", dx9.Text);
            Equal("Try Direct3D 9", dx9.Buttons.Single().Title);
            Equal(WindowsRenderMode.Direct3D9, dx9.OtherMode);
            // The offer is not a driver message, so the two-chip flag does not replace it.
            Equal(GraphicsMessageKind.OtherModeOffer, Message(Text("device-created", "none", IrisHybrid, active: "dx9"))!.Kind);
        });
        Check("When the other mode failed too there is no further offer, only the report and the driver page", () =>
        {
            var both = Message(Text("device-created", "none", Nvidia, requested: "dx7", active: "dx7"), retry: true,
                mode: WindowsRenderMode.DirectX7)!;
            Equal(GraphicsMessageKind.BothModesFailed, both.Kind);
            Equal("The game couldn’t start its graphics in either mode", both.Title);
            Equal("Updating the graphics driver from NVIDIA usually fixes this. If it doesn’t, save a problem report for whoever is helping you.", both.Text);
            Equal(2, both.Buttons.Length);
            Equal(new GraphicsMessageButton("Save Problem Report…", GraphicsMessageAction.SaveProblemReport), both.Buttons[0]);
            Equal(new GraphicsMessageButton("Get Drivers from NVIDIA", GraphicsMessageAction.OpenAddress, "https://www.nvidia.com/en-us/drivers/"), both.Buttons[1]);
            Equal(false, both.Buttons.Any(button => button.Action == GraphicsMessageAction.TryOtherMode));
            var other = Message(Text("first-present", "none", Basic, requested: "dx7", active: "dx7"), retry: true,
                mode: WindowsRenderMode.DirectX7)!;
            Equal("Installing the latest updates from Windows Update usually adds the right driver. If it doesn’t, save a problem report for whoever is helping you.", other.Text);
            Equal("Open Windows Update", other.Buttons[1].Title);
            // The game already fell back to the other mode by itself: that counts as both modes failing.
            Equal(GraphicsMessageKind.BothModesFailed, Message(Text("device-created", "none", Amd, active: "dx7"))!.Kind);
            Equal(GraphicsMessageKind.TwoChips, Message(Text("device-created", "none", IrisHybrid, active: "dx7"))!.Kind);
        });
        Check("A kept trial says once which mode is now used, with Display settings", () =>
        {
            var kept = Message(Text("first-map", "none", Nvidia, requested: "dx7", active: "dx7"), retry: true, unexpected: false,
                seconds: 300, mode: WindowsRenderMode.DirectX7)!;
            Equal(GraphicsMessageKind.OtherModeKept, kept.Kind);
            Equal("Now using DirectX 7", kept.Title);
            Equal("The game started with it, so CoD2\u00a0Unbound keeps it. You can change it in Settings › Display.", kept.Text);
            Equal(true, kept.Information);
            Equal(new GraphicsMessageButton("Open Display Settings", GraphicsMessageAction.OpenDisplaySettings), kept.Buttons.Single());
            Equal("Now using Direct3D 9", WindowsGraphicsMessages.OtherModeKept(WindowsRenderMode.Direct3D9).Title);
        });
        Check("An exit the record does not explain shows no graphics message", () =>
        {
            Equal(null, Message(Text("first-map", "none", Nvidia, active: "dx9")));
            Equal(null, Message(Text("device-created", "none", Nvidia, active: "dx9"), unexpected: false));
            Equal(null, Message(Text("device-created", "none", Nvidia, active: "dx9"), seconds: 30));
            Equal(null, WindowsGraphicsMessages.For(default));
        });
        Check("Adapter names lose only the (R) and (TM) marks", () =>
        {
            Equal("Intel Core Graphics", WindowsGraphicsMessages.AdapterName("Intel(R) Core(TM) Graphics"));
            Equal("Intel Iris Xe Graphics", WindowsGraphicsMessages.AdapterName("Intel(R) Iris(R) Xe Graphics"));
            Equal("Radeon (Vega 8)", WindowsGraphicsMessages.AdapterName("Radeon (tm) (Vega 8)"));
            Equal(null, WindowsGraphicsMessages.AdapterName("(R)"));
            Equal(null, WindowsGraphicsMessages.AdapterName("  "));
            Equal(null, WindowsGraphicsMessages.AdapterName(null));
        });
        Check("Details hold the two summary lines and the record exactly as written", () =>
        {
            string text = Text("adapter-chosen", "device-refused", Intel + "driver-date=2024-05-14\n");
            var record = Read(text);
            Equal(text, record.Text);
            string details = WindowsGraphicsMessages.Details(
                WindowsGraphicsMessages.SummaryVersions("0.5.2", GameEdition.Cod2x, "Windows 11 24H2"),
                WindowsGraphicsMessages.SummaryExit(TimeSpan.FromMilliseconds(2400), 3), record.Text);
            Equal("CoD2 Unbound 0.5.2 · CoD2x " + Cod2xFiles.Version + " · Windows 11 24H2\nStopped 2 seconds after Launch, exit code 3\n\n" +
                text.TrimEnd('\n'), details);
            Equal(true, details.Contains("description=Intel(R) UHD Graphics 620"));
            Equal("CoD2 Unbound 0.5.2 · Original 1.3 · Windows 10 22H2",
                WindowsGraphicsMessages.SummaryVersions("0.5.2", GameEdition.Original, "Windows 10 22H2"));
            Equal("Stopped less than a second after Launch, exit code 0xC0000005",
                WindowsGraphicsMessages.SummaryExit(TimeSpan.FromMilliseconds(400), unchecked((int)0xC0000005)));
            Equal("Stopped 1 second after Launch, exit code 1", WindowsGraphicsMessages.SummaryExit(TimeSpan.FromSeconds(1.9), 1));
            Equal("Stopped 1 minute after Launch, exit code 0", WindowsGraphicsMessages.SummaryExit(TimeSpan.FromSeconds(75), 0));
            Equal("Stopped 5 minutes after Launch, exit code 0", WindowsGraphicsMessages.SummaryExit(TimeSpan.FromSeconds(300), 0));
            Equal("Graphics start details", WindowsGraphicsMessages.DetailsTitle);
            Equal("What the game wrote down while its graphics started. Copy it for whoever is helping you. Nothing is sent.",
                WindowsGraphicsMessages.DetailsText);
        });
        Check("Every graphics message has a title, at most two sentences and one or two buttons", () =>
        {
            var all = new[]
            {
                WindowsGraphicsMessages.Direct3D9Unavailable(), WindowsGraphicsMessages.NoUsableAdapter("A", GraphicsVendor.Intel),
                WindowsGraphicsMessages.NoUsableAdapter(null, GraphicsVendor.Unknown), WindowsGraphicsMessages.DeviceRefused("A", GraphicsVendor.Amd),
                WindowsGraphicsMessages.DeviceRefused("A", GraphicsVendor.Unknown), WindowsGraphicsMessages.TwoChips("A"),
                WindowsGraphicsMessages.Offer(WindowsRenderMode.DirectX7), WindowsGraphicsMessages.Offer(WindowsRenderMode.Direct3D9),
                WindowsGraphicsMessages.OtherModeKept(WindowsRenderMode.DirectX7), WindowsGraphicsMessages.BothModesFailed(GraphicsVendor.Nvidia),
                WindowsGraphicsMessages.BothModesFailed(GraphicsVendor.Unknown)
            };
            foreach (var message in all)
            {
                Equal(true, message.Title.Length > 0 && !message.Title.EndsWith('.'));
                Equal(2, message.Text.Count(c => c == '.'));
                Equal(true, message.Buttons.Length is 1 or 2);
                Equal(true, message.Buttons.All(button => button.Action != GraphicsMessageAction.OpenAddress || button.Address is not null));
            }
        });
    }
}
