using System.Collections.Immutable;
using System.Runtime.InteropServices;
using CoD2Unbound.Core;
using Microsoft.Win32;

namespace CoD2Unbound.Windows.Platform;

/// <summary>This PC's values for a new loadout, read the way the game reads them: the processor's nominal speed in the
/// registry and the physical memory Windows can use (win_system.c), and Direct3D 9's description of its default adapter
/// (win_d3d9.c). Read once, when the first loadout is made.</summary>
internal static unsafe class WindowsHardware
{
    private const uint Direct3DSdkVersion = 32;
    // IDirect3D9 follows IUnknown's three methods with RegisterSoftwareDevice and GetAdapterCount.
    private const int Release = 2;
    private const int GetAdapterIdentifier = 5;
    // D3DADAPTER_IDENTIFIER9 starts with char Driver[512], then char Description[512]; 1,104 bytes in all on x64.
    private const int DescriptionOffset = 512;
    private const int DescriptionLength = 512;
    private const int IdentifierRoom = 2048;

    private static readonly Lazy<ConfigHardware?> Hardware = new(ReadOnce);

    internal static ConfigHardware? Read() => Hardware.Value;

    /// <summary>Null when Direct3D 9 names no adapter: the game then asks as it always did.</summary>
    private static ConfigHardware? ReadOnce()
    {
        var memory = new MemoryStatus { Length = (uint)sizeof(MemoryStatus) };
        if (!GlobalMemoryStatusEx(ref memory) || ReadAdapter() is not { IsEmpty: false } adapter)
            return null;
        float speed = ProcessorMegahertz() / 1000f;
        return new(speed > 0 ? speed : 0.8f, (int)Math.Min(memory.TotalPhysicalBytes >> 20, 0x8000000), adapter);
    }

    private static uint ProcessorMegahertz()
    {
        try
        {
            return Registry.GetValue(@"HKEY_LOCAL_MACHINE\HARDWARE\DESCRIPTION\System\CentralProcessor\0", "~MHz", null) is int speed
                ? unchecked((uint)speed) : 0;
        }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException or System.Security.SecurityException)
        {
            return 0;
        }
    }

    internal static bool Direct3DAvailable() => ReadAdapter() is { IsEmpty: false };

    private static ImmutableArray<byte>? ReadAdapter()
    {
        nint direct3D;
        try { direct3D = Direct3DCreate9(Direct3DSdkVersion); }
        catch (Exception error) when (error is DllNotFoundException or EntryPointNotFoundException) { return null; }
        if (direct3D == 0)
            return null;
        nint* methods = *(nint**)direct3D;
        try
        {
            byte* identifier = stackalloc byte[IdentifierRoom];
            new Span<byte>(identifier, IdentifierRoom).Clear();
            var identify = (delegate* unmanaged[Stdcall]<nint, uint, uint, byte*, int>)methods[GetAdapterIdentifier];
            if (identify(direct3D, 0, 0, identifier) < 0)
                return null;
            var description = new ReadOnlySpan<byte>(identifier + DescriptionOffset, DescriptionLength);
            int end = description.IndexOf((byte)0);
            return end < 0 ? null : [.. description[..end]];
        }
        finally { ((delegate* unmanaged[Stdcall]<nint, uint>)methods[Release])(direct3D); }
    }

    [StructLayout(LayoutKind.Sequential)]
    private struct MemoryStatus
    {
        internal uint Length, Load;
        internal ulong TotalPhysicalBytes, AvailablePhysicalBytes, TotalPageFileBytes, AvailablePageFileBytes,
            TotalVirtualBytes, AvailableVirtualBytes, AvailableExtendedVirtualBytes;
    }

    [DllImport("d3d9.dll", ExactSpelling = true)]
    private static extern nint Direct3DCreate9(uint version);

    [DllImport("kernel32.dll", ExactSpelling = true)]
    [return: MarshalAs(UnmanagedType.Bool)]
    private static extern bool GlobalMemoryStatusEx(ref MemoryStatus status);
}
