using CoD2Unbound.Core;

namespace CoD2Unbound.Linux.Tests;

internal static class DisplayCases
{
    internal static void Run()
    {
        var desktop = new DisplayResolution(1280, 720);
        var native = new DisplayResolution(2560, 1440);
        LinuxDisplayMode[] modes =
        [
            new(native, 120), new(native, 60), new(native, 120), new(desktop, 0), new(new(320, 200), 60),
            new(new(1024, 768), 75), new(new(65536, 65536), 60)
        ];
        var wayland = LinuxDisplays.Describe(2, "wayland", desktop, 2, 1, modes)!;
        Check(wayland.Native == native && wayland.Desktop == desktop && wayland.Initial == native &&
            wayland.PixelDensity == 2 && wayland.Modes.Length == 3, "Wayland reports the unscaled output");
        Check(wayland.Fullscreen.Where(mode => mode.Size == native).Select(mode => mode.Hz).SequenceEqual([120, 60]) &&
            wayland.Fullscreen.Single(mode => mode.Size == desktop).Hz == 60, "Refresh rates and SDL2 fallback");
        var x11 = LinuxDisplays.Describe(1, "x11", desktop, 1, 2, modes)!;
        Check(x11.Native == desktop && x11.Initial == desktop && !x11.Choices.Contains(native) &&
            x11.Modes.Contains(native), "X11 UI scaling does not increase the desktop pixel count");
        Check(LinuxDisplays.Selected([x11, wayland], 2) == wayland && LinuxDisplays.Selected([x11, wayland], 3) == x11 &&
            LinuxDisplays.Selected([]) is null, "Monitor numbering and disconnected fallback");
        var fractional = LinuxDisplays.Describe(1, "wayland", new(1707, 960), 1.5f, 1, modes)!;
        Check(fractional.Native == native, "Fractional scaling uses the exact advertised pixels");
        var scaled = LinuxDisplays.Describe(1, "wayland", native, 1, 2, modes)!;
        Check(scaled.Native == native, "Already scaled desktop isn't scaled a second time");
        var ultra = LinuxDisplays.Describe(1, "wayland", new(2560, 1440), 2, 1, [new(new(5120, 2880), 60)])!;
        Check(ultra.Initial == native, "Core initial resolution on high-density 5K displays");
        Check(LinuxDisplays.Describe(0, "x11", desktop, 1, 1, modes) is null &&
            LinuxDisplays.Describe(1, "dummy", desktop, 1, 1, modes) is null &&
            LinuxDisplays.Describe(1, "wayland", desktop, float.NaN, 1, modes) is null &&
            LinuxDisplays.Describe(1, "x11", new(300, 240), 1, 1, []) is null,
            "Invalid display snapshots are discarded");

        using var buffer = new MemoryStream();
        using var output = new BinaryWriter(buffer);
        output.Write((byte)2);
        output.Write(2);
        output.Write(desktop.Width);
        output.Write(desktop.Height);
        output.Write(2f);
        output.Write(1f);
        output.Write(1);
        output.Write(native.Width);
        output.Write(native.Height);
        output.Write(120);
        var bytes = buffer.ToArray();
        Check(LinuxDisplays.Decode(bytes, bytes.Length).Single() is { Monitor: 2, Driver: "wayland" } display &&
            display.Native == native && display.Choices.Contains(native), "Numeric probe data");
        Check(LinuxDisplays.Decode(bytes, bytes.Length - 1).IsEmpty &&
            LinuxDisplays.Decode(bytes, int.MaxValue).IsEmpty, "Reject truncated and oversized replies");
        bytes[24] = 127;
        Check(LinuxDisplays.Decode(bytes, bytes.Length).IsEmpty, "Reject oversized mode count before allocation");
        Console.WriteLine("PASS: synthetic Linux display modes, scaling, monitor selection and bounded probe data");
    }

    // Only the explicit --check-display fixture touches the display server. Use the native
    // apphost, with the shipped libSDL3.so.0 beside it, on a dedicated Xvfb or Weston display.
    internal static async Task CheckAsync(string driver, string logical, string pixels)
    {
        if (driver is not ("x11" or "wayland") || !DisplayResolution.TryParse(pixels, out var expected))
            throw new ArgumentException("Expected x11 or wayland, desktop size and pixel size.");
        var displays = await LinuxDisplays.ReadAsync();
        var primary = LinuxDisplays.Selected(displays) ?? throw new InvalidOperationException("No display returned by the SDL3 apphost probe.");
        Console.WriteLine(FormattableString.Invariant(
            $"SDL3 {primary.Driver} monitor={primary.Monitor} desktop={primary.Desktop} density={primary.PixelDensity} content={primary.ContentScale} pixels={primary.Native} modes={primary.Fullscreen.Length}"));
        Check(primary.Driver == driver && primary.Desktop.ToString() == logical && primary.Native == expected,
            "Desktop and native pixel dimensions");
        Check(primary.Monitor == 1 && primary.Modes.Contains(expected) && primary.Choices.Contains(expected) &&
            primary.Choices.All(size => size.Fits(expected)), "Usable primary display modes");
        var again = LinuxDisplays.Selected(await LinuxDisplays.ReadAsync());
        Check(again is not null && again.Driver == driver && again.Desktop == primary.Desktop &&
            again.Native == primary.Native && again.Fullscreen.SequenceEqual(primary.Fullscreen), "Repeated read-only probe");
        Console.WriteLine($"PASS: isolated {driver} SDL3 display probe");
    }

    private static void Check(bool success, string message)
    {
        if (!success) throw new InvalidOperationException(message);
    }
}
