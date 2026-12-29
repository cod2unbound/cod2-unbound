using CoD2Unbound.Core;
using System.Collections.Immutable;
using System.ComponentModel;
using System.Diagnostics;
using System.Reflection;
using System.Runtime.InteropServices;

namespace CoD2Unbound.Linux;

internal readonly record struct LinuxDisplayMode(DisplayResolution Size, int Hz);

internal sealed record LinuxDisplay(int Monitor, string Driver, DisplayResolution Desktop, float PixelDensity,
    float ContentScale, DisplayResolution Native, ImmutableArray<LinuxDisplayMode> Fullscreen)
{
    internal ImmutableArray<DisplayResolution> Modes => [.. Fullscreen.Select(mode => mode.Size).Distinct()];
    internal ImmutableArray<DisplayResolution> Choices => DisplayResolutions.Offered(Native, Modes);
    internal DisplayResolution Initial => DisplayResolutions.Fitting(DisplayResolutions.Initial(Native).ToString(), Choices);
}

// SDL video changes process-wide state, including Xlib handlers. Only a separate, short-lived
// instance of this apphost initializes SDL, on its main thread before any GTK initialization.
// The probe never creates a window or sets a mode. Only numeric display data crosses the pipe.
internal static class LinuxDisplays
{
    private const string Probe = "--query-displays", Child = "COD2_DISPLAY_PROBE";
    private const int MaxDisplays = 8, MaxModes = 1024; // r_monitor is 1..8, or 0 for automatic.
    private const int MaxBytes = 1 + MaxDisplays * (24 + MaxModes * 12);

    internal static LinuxDisplay? Selected(ImmutableArray<LinuxDisplay> displays, int monitor = 0) =>
        displays.IsDefaultOrEmpty ? null : displays.FirstOrDefault(display => display.Monitor == monitor) ?? displays[0];

    internal static LinuxDisplay? Describe(int monitor, string driver, DisplayResolution desktop, float density,
        float contentScale, IEnumerable<LinuxDisplayMode> modes)
    {
        if (monitor is < 1 or > MaxDisplays || driver is not ("wayland" or "x11") ||
            desktop.Width is <= 0 or > 32768 || desktop.Height is <= 0 or > 32768 ||
            !float.IsFinite(density) || density <= 0 || !float.IsFinite(contentScale) || contentScale <= 0)
            return null;

        var native = desktop;
        var valid = new List<LinuxDisplayMode>();
        foreach (var mode in modes)
        {
            if (mode.Size.Width is < 640 or > 32768 || mode.Size.Height is < 480 or > 32768 || mode.Hz is < 0 or > 10000)
                continue;
            // Match MacPlatform_SelectMonitor's Linux path. SDL exposes the unscaled Wayland
            // output alongside the logical desktop. Content scale is a UI preference, not
            // another multiplier. A rounded fractional scale need not reproduce exact pixels.
            if (driver == "wayland" && native.Fits(mode.Size)) native = mode.Size;
            valid.Add(mode with { Hz = mode.Hz == 0 ? 60 : mode.Hz }); // sdl2-compat default.
        }
        if (native.Width < 640 || native.Height < 480) return null;
        return new(monitor, driver, desktop, density, contentScale, native,
            [.. valid.Distinct().OrderBy(mode => mode.Size).ThenByDescending(mode => mode.Hz)]);
    }

    private static string? AppHost()
    {
        string? executable = Environment.ProcessPath;
        string? entry = Assembly.GetEntryAssembly()?.GetName().Name;
        return OperatingSystem.IsLinux() && entry is not null && entry != "dotnet" &&
            executable == Path.Join(AppContext.BaseDirectory, entry) ? executable : null;
    }

    private static ProcessStartInfo? StartInfo()
    {
        if (AppHost() is not { } executable) return null;
        string? x = Environment.GetEnvironmentVariable("DISPLAY");
        string? wayland = Environment.GetEnvironmentVariable("WAYLAND_DISPLAY");
        if (x is not { Length: > 1 } || x[0] != ':' || !x[1..].All(c => char.IsAsciiDigit(c) || c == '.')) x = null;
        if (string.IsNullOrEmpty(wayland)) wayland = null;
        if (wayland is null && x is null) return null;

        var info = new ProcessStartInfo(executable)
        {
            UseShellExecute = false, RedirectStandardOutput = true, RedirectStandardError = true,
            RedirectStandardInput = true, WorkingDirectory = AppContext.BaseDirectory
        };
        info.ArgumentList.Add(Probe);
        info.Environment.Clear();
        info.Environment[Child] = "1";
        // Keep the probe on the bundled SDL, independently of the caller’s
        // library path. The probe clears the environment before it starts.
        string libraries = Path.Join(AppContext.BaseDirectory, "lib");
        if (new LinuxGameFiles().IsRegularFile(libraries, "libSDL3.so.0"))
            info.Environment["LD_LIBRARY_PATH"] = libraries;
        // A framework-dependent apphost can be using a private SDK installation.
        var runtime = new DirectoryInfo(RuntimeEnvironment.GetRuntimeDirectory());
        if (runtime.Parent?.Name == "Microsoft.NETCore.App" && runtime.Parent.Parent?.Parent is { } sdk)
            info.Environment["DOTNET_ROOT"] = sdk.FullName;

        if (x is not null)
        {
            info.Environment["DISPLAY"] = x;
            if (Environment.GetEnvironmentVariable("XAUTHORITY") is { Length: > 0 } authority)
                info.Environment["XAUTHORITY"] = authority;
            else if (Environment.GetEnvironmentVariable("HOME") is { Length: > 0 } home)
                info.Environment["HOME"] = home;
        }
        if (wayland is not null)
        {
            info.Environment["WAYLAND_DISPLAY"] = wayland;
            if (Environment.GetEnvironmentVariable("XDG_RUNTIME_DIR") is { Length: > 0 } runtimeDir)
                info.Environment["XDG_RUNTIME_DIR"] = runtimeDir;
        }
        string? preferred = Environment.GetEnvironmentVariable("SDL_VIDEO_DRIVER") ??
            Environment.GetEnvironmentVariable("SDL_VIDEODRIVER");
        info.Environment["SDL_VIDEO_DRIVER"] = preferred is "x11" or "wayland" or "x11,wayland" or "wayland,x11"
            ? preferred : wayland is null ? "x11" : x is null ? "wayland" : "wayland,x11";
        info.Environment["SDL_VIDEO_WAYLAND_SCALE_TO_DISPLAY"] =
            Environment.GetEnvironmentVariable("SDL_VIDEO_WAYLAND_SCALE_TO_DISPLAY") == "1" ? "1" : "0";
        info.Environment["SDL_VIDEO_ALLOW_SCREENSAVER"] = "1";
        info.Environment["SDL_NO_SIGNAL_HANDLERS"] = "1";
        return info;
    }

    // No discovery is preferable to replacing a saved resolution with a guessed one.
    internal static async Task<ImmutableArray<LinuxDisplay>> ReadAsync(CancellationToken token = default)
    {
        token.ThrowIfCancellationRequested();
        if (StartInfo() is not { } start) return [];
        using var limit = CancellationTokenSource.CreateLinkedTokenSource(token);
        limit.CancelAfter(TimeSpan.FromSeconds(5));
        try
        {
            using var child = Process.Start(start);
            if (child is null) return [];
            try
            {
                child.StandardInput.Close();
                var discard = child.StandardError.BaseStream.CopyToAsync(Stream.Null, limit.Token);
                byte[] buffer = new byte[MaxBytes + 1];
                int length = await child.StandardOutput.BaseStream.ReadAtLeastAsync(buffer, buffer.Length,
                    throwOnEndOfStream: false, cancellationToken: limit.Token).ConfigureAwait(false);
                if (length > MaxBytes) return [];
                await child.WaitForExitAsync(limit.Token).ConfigureAwait(false);
                await discard.ConfigureAwait(false);
                return child.ExitCode == 0 ? Decode(buffer, length) : [];
            }
            finally
            {
                if (!child.HasExited)
                {
                    try { child.Kill(); }
                    catch (InvalidOperationException) { }
                }
            }
        }
        catch (OperationCanceledException) when (!token.IsCancellationRequested) { return []; }
        catch (Exception error) when (error is IOException or Win32Exception or UnauthorizedAccessException) { return []; }
    }

    internal static ImmutableArray<LinuxDisplay> Decode(byte[] data, int length)
    {
        if (length is <= 0 or > MaxBytes || length > data.Length) return [];
        using var input = new BinaryReader(new MemoryStream(data, 0, length, writable: false));
        try
        {
            var driver = input.ReadByte() switch { 1 => "x11", 2 => "wayland", _ => "" };
            var result = ImmutableArray.CreateBuilder<LinuxDisplay>();
            int previous = 0;
            while (input.BaseStream.Position < length)
            {
                int monitor = input.ReadInt32();
                var desktop = new DisplayResolution(input.ReadInt32(), input.ReadInt32());
                float density = input.ReadSingle(), scale = input.ReadSingle();
                int count = input.ReadInt32();
                if (monitor <= previous || monitor > MaxDisplays || count is < 0 or > MaxModes) return [];
                previous = monitor;
                var modes = new LinuxDisplayMode[count];
                for (int i = 0; i < count; ++i)
                    modes[i] = new(new(input.ReadInt32(), input.ReadInt32()), input.ReadInt32());
                if (Describe(monitor, driver, desktop, density, scale, modes) is { } display) result.Add(display);
            }
            return result.ToImmutable();
        }
        catch (EndOfStreamException) { return []; }
    }

    // Dispatch this exact argument before opening the desktop instance or running tests.
    internal static bool TryRunProbe(string[] args)
    {
        if (args is not [Probe]) return false;
        if (AppHost() is null || Environment.GetEnvironmentVariable(Child) != "1") return true;
        try
        {
            if (SDL_GetVersion() != 3_004_010 || !SDL_InitSubSystem(0x20)) return true;
            try
            {
                var driver = Marshal.PtrToStringUTF8(SDL_GetCurrentVideoDriver());
                if (driver is not ("x11" or "wayland")) return true;
                using var output = new BinaryWriter(Console.OpenStandardOutput());
                output.Write((byte)(driver == "x11" ? 1 : 2));
                nint displays = SDL_GetDisplays(out int count);
                if (displays == 0) return true;
                try
                {
                    for (int i = 0; i < Math.Min(count, MaxDisplays); ++i)
                    {
                        uint id = unchecked((uint)Marshal.ReadInt32(displays, i * 4));
                        if (id != 0) WriteDisplay(output, i + 1, id);
                    }
                }
                finally { SDL_free(displays); }
            }
            finally { SDL_Quit(); }
        }
        catch (Exception error) when (error is DllNotFoundException or EntryPointNotFoundException or
            BadImageFormatException or IOException) { }
        return true;
    }

    private static void WriteDisplay(BinaryWriter output, int monitor, uint id)
    {
        nint desktop = SDL_GetDesktopDisplayMode(id);
        if (desktop == 0) return;
        var current = Marshal.PtrToStructure<Mode>(desktop);
        nint list = SDL_GetFullscreenDisplayModes(id, out int count);
        if (list == 0) return;
        try
        {
            if (count is < 0 or > MaxModes) return;
            output.Write(monitor);
            output.Write(current.Width);
            output.Write(current.Height);
            output.Write(current.Density);
            output.Write(SDL_GetDisplayContentScale(id));
            output.Write(Math.Max(1, count));
            for (int i = 0; i < Math.Max(1, count); ++i)
            {
                var mode = count == 0 ? current : Marshal.PtrToStructure<Mode>(Marshal.ReadIntPtr(list, i * IntPtr.Size));
                output.Write(mode.Width);
                output.Write(mode.Height);
                output.Write((int)MathF.Round(mode.RefreshRate, MidpointRounding.AwayFromZero));
            }
        }
        finally { SDL_free(list); }
    }

    // SDL 3.4.10 SDL_DisplayMode. Only copy the fixed, public prefix of the borrowed mode.
    [StructLayout(LayoutKind.Explicit)]
    private struct Mode
    {
        [FieldOffset(8)] internal int Width;
        [FieldOffset(12)] internal int Height;
        [FieldOffset(16)] internal float Density;
        [FieldOffset(20)] internal float RefreshRate;
    }

    private const string Library = "libSDL3.so.0";
    [DllImport(Library)] private static extern int SDL_GetVersion();
    [DllImport(Library)] [return: MarshalAs(UnmanagedType.I1)]
    private static extern bool SDL_InitSubSystem(uint flags);
    [DllImport(Library)] private static extern void SDL_Quit();
    [DllImport(Library)] private static extern nint SDL_GetCurrentVideoDriver();
    [DllImport(Library)] private static extern nint SDL_GetDisplays(out int count);
    [DllImport(Library)] private static extern nint SDL_GetDesktopDisplayMode(uint display);
    [DllImport(Library)] private static extern float SDL_GetDisplayContentScale(uint display);
    [DllImport(Library)] private static extern nint SDL_GetFullscreenDisplayModes(uint display, out int count);
    [DllImport(Library)] private static extern void SDL_free(nint value);
}
