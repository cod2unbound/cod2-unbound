using System.Globalization;
using System.Runtime.InteropServices;

namespace CoD2Unbound.Windows.Platform;

internal static unsafe class WindowsGraphicsFacts
{
    private static readonly Guid Factory1Id = new("770aae78-f26f-4dba-a829-253c83d1b387");
    private static readonly Guid Factory6Id = new("c1b6694f-ff09-44a9-b03c-77900a0a1d17");
    private static readonly Guid Adapter1Id = new("29038f61-3839-4626-91fd-086879011a05");
    private static readonly Guid DeviceId = new("54ec77fa-1377-44e6-8c32-88fd5f44c84c");
    private const uint HighPerformance = 2;
    private const uint SoftwareAdapter = 2;
    private const int AdapterNotFound = unchecked((int)0x887a0002);
    // Slots include the inherited IUnknown and DXGI methods in dxgi.h and dxgi1_6.h.
    private const int EnumAdapterByGpuPreference = 29;
    private const int CheckInterfaceSupport = 9;
    private const int GetDesc1 = 10;

    internal static (string? Name, ulong DedicatedBytes, string? Driver) Read(uint preference = HighPerformance)
    {
        if (CreateDXGIFactory1(in Factory6Id, out nint factory) < 0)
            return default;
        try
        {
            var enumerate = (delegate* unmanaged[Stdcall]<nint, uint, uint, Guid*, nint*, int>)
                Method(factory, EnumAdapterByGpuPreference);
            Guid iid = Adapter1Id;
            var selected = SelectAdapter(index =>
            {
                Guid adapterId = iid;
                nint adapter;
                int result = enumerate(factory, index, preference, &adapterId, &adapter);
                if (result < 0)
                    return (result, null);
                try { return (result, ReadAdapter(adapter)); }
                finally { Marshal.Release(adapter); }
            });
            return selected is { } facts ? (facts.Name, facts.DedicatedBytes, facts.Driver) : default;
        }
        finally { Marshal.Release(factory); }
    }

    internal readonly record struct Adapter(string? Name, ulong DedicatedBytes, string? Driver, bool SoftwareFlag);

    internal static Adapter? SelectAdapter(Func<uint, (int Status, Adapter? Adapter)> enumerate)
    {
        Adapter? software = null;
        for (uint index = 0; ; index++)
        {
            var (status, adapter) = enumerate(index);
            if (status < 0)
                return status == AdapterNotFound ? software : null;
            if (adapter is not { } facts)
                continue;
            // Windows can expose its Basic Render Driver with the software flag clear.
            if (!facts.SoftwareFlag && facts.Name?.Trim() is not ("Microsoft Basic Render Driver" or "Microsoft Basic Display Adapter"))
                return facts;
            software ??= facts;
        }
    }

    private static Adapter? ReadAdapter(nint adapter)
    {
        var describe = (delegate* unmanaged[Stdcall]<nint, AdapterDescription*, int>)Method(adapter, GetDesc1);
        AdapterDescription description;
        if (describe(adapter, &description) < 0)
            return null;
        var text = new ReadOnlySpan<char>(description.Name, 128);
        int end = text.IndexOf('\0');
        return new(end < 0 ? null : text[..end].ToString(), (ulong)description.DedicatedVideoBytes, ReadDriver(adapter),
            (description.Flags & SoftwareAdapter) != 0);
    }

    internal static string? ChipChoices(IEnumerable<string> names, string? saving, string? performance,
        IEnumerable<(string Edition, string? Preference)> editions)
    {
        var chips = names.Where(name => name.Length > 0 && name is not
            ("Microsoft Basic Render Driver" or "Microsoft Basic Display Adapter")).ToHashSet(StringComparer.OrdinalIgnoreCase);
        if (chips.Count < 2)
            return null;
        string Choice(string? value)
        {
            var setting = value?.Split(';', StringSplitOptions.TrimEntries)
                .FirstOrDefault(part => part.StartsWith("GpuPreference=", StringComparison.OrdinalIgnoreCase));
            return setting switch
            {
                null or "GpuPreference=0" => "Let Windows decide",
                "GpuPreference=1" => saving is not null && chips.Contains(saving) ? $"Power saving · {saving}" : "Power saving",
                "GpuPreference=2" => performance is not null && chips.Contains(performance) ? $"High performance · {performance}" : "High performance",
                _ => "Check in Windows"
            };
        }
        var lines = editions.Select(item => $"{item.Edition} · {Choice(item.Preference)}").ToArray();
        return lines.Length == 0 ? null : string.Join("\n", lines);
    }

    internal static string[] AdapterNames()
    {
        if (CreateDXGIFactory1(in Factory1Id, out nint factory) < 0)
            return [];
        var names = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
        try
        {
            // IDXGIFactory1::EnumAdapters1 follows the base factory and IUnknown methods.
            var enumerate = (delegate* unmanaged[Stdcall]<nint, uint, nint*, int>)Method(factory, 12);
            for (uint index = 0; ; index++)
            {
                nint adapter;
                if (enumerate(factory, index, &adapter) < 0)
                    break;
                try
                {
                    var describe = (delegate* unmanaged[Stdcall]<nint, AdapterDescription*, int>)Method(adapter, GetDesc1);
                    AdapterDescription info;
                    if (describe(adapter, &info) >= 0 && (info.Flags & SoftwareAdapter) == 0)
                    {
                        var description = new ReadOnlySpan<char>(info.Name, 128);
                        int end = description.IndexOf('\0');
                        if (end > 0)
                            names.Add(description[..end].Trim().ToString());
                    }
                }
                finally { Marshal.Release(adapter); }
            }
            return [.. names];
        }
        finally { Marshal.Release(factory); }
    }

    private static string? ReadDriver(nint adapter)
    {
        var check = (delegate* unmanaged[Stdcall]<nint, Guid*, ulong*, int>)Method(adapter, CheckInterfaceSupport);
        Guid iid = DeviceId;
        ulong version;
        if (check(adapter, &iid, &version) < 0 || version == 0)
            return null;
        return string.Create(CultureInfo.InvariantCulture,
            $"{(ushort)(version >> 48)}.{(ushort)(version >> 32)}.{(ushort)(version >> 16)}.{(ushort)version}");
    }

    private static nint Method(nint instance, int index) => (*(nint**)instance)[index];

    [StructLayout(LayoutKind.Sequential)]
    private struct AdapterDescription
    {
        internal fixed char Name[128];
        internal uint Vendor, Device, Subsystem, Revision;
        internal nuint DedicatedVideoBytes, DedicatedSystemBytes, SharedSystemBytes;
        internal uint LuidLow;
        internal int LuidHigh;
        internal uint Flags;
    }

    [DllImport("dxgi.dll", ExactSpelling = true)]
    private static extern int CreateDXGIFactory1(in Guid iid, out nint factory);
}
