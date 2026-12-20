using System.Globalization;
using System.Text;

namespace CoD2Unbound.Core;

public enum GraphicsStartStage { Starting, Direct3D9Loaded, AdapterChosen, DeviceCreated, ShadersReady, FirstPresent, FirstMap }
public enum GraphicsStartError { None, Direct3D9Unavailable, NoUsableAdapter, DeviceRefused }
public enum GraphicsStartFailure { None, BeforeDevice, AfterDevice }
public enum GraphicsVendor { Unknown, Intel, Amd, Nvidia }

public sealed record GraphicsStartRecord(GameProcessIdentity Process, GraphicsStartStage Stage, GraphicsStartError Error,
    WindowsRenderMode? RequestedMode, WindowsRenderMode? ActiveMode, string? Description, uint? VendorId, uint? DeviceId,
    bool IntegratedWithAnotherAdapter)
{
    /// <summary>The record exactly as the game wrote it, for Details… on Home.</summary>
    public string Text { get; init; } = "";

    public GraphicsVendor Vendor => VendorId switch
    {
        0x8086 => GraphicsVendor.Intel,
        0x1002 => GraphicsVendor.Amd,
        0x10de => GraphicsVendor.Nvidia,
        _ => GraphicsVendor.Unknown
    };
}

public static class WindowsGraphicsProbe
{
    public const int MaximumBytes = 4096;

    public static string FileName(GameEdition edition) => edition switch
    {
        GameEdition.Original => "graphics-start-original.txt",
        GameEdition.Cod2x => "graphics-start-cod2x.txt",
        _ => throw new ArgumentOutOfRangeException(nameof(edition))
    };

    public static GraphicsStartRecord? Read(Stream stream)
    {
        try
        {
            Span<byte> bytes = stackalloc byte[MaximumBytes + 1];
            int length = stream.ReadAtLeast(bytes, bytes.Length, false);
            if (length == bytes.Length)
                return null;
            foreach (byte value in bytes[..length])
                if (value != '\n' && (value is < 32 or > 126))
                    return null;
            return Parse(Encoding.ASCII.GetString(bytes[..length]));
        }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException)
        {
            return null;
        }
    }

    private static GraphicsStartRecord? Parse(string text)
    {
        string[] lines = text.Split('\n');
        if (lines.Length < 9 || lines[0] != "graphics-start=1" || lines[^2] != "end=1" || lines[^1].Length != 0)
            return null;

        var fields = new Dictionary<string, string>(StringComparer.Ordinal);
        for (int index = 1; index < lines.Length - 2; index++)
        {
            string line = lines[index];
            int equals = line.IndexOf('=');
            if (equals is < 1 or > 40 || line.Length - equals > 257)
                return null;
            string key = line[..equals];
            string value = line[(equals + 1)..];
            if (key is "graphics-start" or "end" ||
                !key.All(c => char.IsAsciiLetterLower(c) || char.IsAsciiDigit(c) || c == '-') ||
                !value.All(c => char.IsAsciiLetterOrDigit(c) || " ._(),+-".Contains(c)) ||
                !fields.TryAdd(key, value))
                return null;
        }

        if (!int.TryParse(fields.GetValueOrDefault("pid"), NumberStyles.None, CultureInfo.InvariantCulture, out int pid) ||
            pid <= 0 ||
            !long.TryParse(fields.GetValueOrDefault("created"), NumberStyles.None, CultureInfo.InvariantCulture, out long created) ||
            created <= 0 || created > DateTimeOffset.MaxValue.ToFileTime() ||
            !TryMode(fields.GetValueOrDefault("requested"), "auto", out var requested) ||
            !TryMode(fields.GetValueOrDefault("active"), "unknown", out var active) ||
            !TryId(fields, "vendor", out var vendor) || !TryId(fields, "device", out var device) ||
            fields.GetValueOrDefault("hybrid") is not (null or "0" or "1"))
            return null;

        GraphicsStartStage? stage = fields.GetValueOrDefault("stage") switch
        {
            "starting" => GraphicsStartStage.Starting,
            "d3d9-loaded" => GraphicsStartStage.Direct3D9Loaded,
            "adapter-chosen" => GraphicsStartStage.AdapterChosen,
            "device-created" => GraphicsStartStage.DeviceCreated,
            "shaders-ready" => GraphicsStartStage.ShadersReady,
            "first-present" => GraphicsStartStage.FirstPresent,
            "first-map" => GraphicsStartStage.FirstMap,
            _ => null
        };
        GraphicsStartError? error = fields.GetValueOrDefault("error") switch
        {
            "none" => GraphicsStartError.None,
            "d3d9-unavailable" when stage == GraphicsStartStage.Starting => GraphicsStartError.Direct3D9Unavailable,
            "no-usable-adapter" when stage is GraphicsStartStage.Direct3D9Loaded or GraphicsStartStage.AdapterChosen =>
                GraphicsStartError.NoUsableAdapter,
            "device-refused" when stage == GraphicsStartStage.AdapterChosen => GraphicsStartError.DeviceRefused,
            _ => null
        };
        if (stage is not { } validStage || error is not { } validError ||
            (active.HasValue && validStage < GraphicsStartStage.DeviceCreated))
            return null;

        return new(new(pid, DateTimeOffset.FromFileTime(created)), validStage, validError, requested, active,
            fields.GetValueOrDefault("description"), vendor, device, fields.GetValueOrDefault("hybrid") == "1") { Text = text };
    }

    private static bool TryMode(string? value, string unspecified, out WindowsRenderMode? mode)
    {
        mode = value switch
        {
            "dx9" => WindowsRenderMode.Direct3D9,
            "dx7" => WindowsRenderMode.DirectX7,
            _ => null
        };
        return mode.HasValue || value == unspecified;
    }

    private static bool TryId(Dictionary<string, string> fields, string key, out uint? id)
    {
        id = null;
        if (!fields.TryGetValue(key, out string? text))
            return true;
        if (text.Length != 4 || !uint.TryParse(text, NumberStyles.AllowHexSpecifier, CultureInfo.InvariantCulture, out uint value))
            return false;
        id = value;
        return true;
    }
}

public readonly record struct GraphicsRecoveryResult(GraphicsStartFailure Failure, GraphicsStartError Error,
    GraphicsStartRecord? Record, WindowsRenderMode? RetryMode, WindowsRenderMode? RememberMode);

public sealed class WindowsGraphicsRecovery
{
    public static readonly TimeSpan StartupWindow = TimeSpan.FromSeconds(15);

    public GraphicsRecoveryResult Last { get; private set; }

    public GraphicsRecoveryResult Observe(GraphicsStartRecord? record, GameProcessIdentity process, WindowsRenderMode mode,
        TimeSpan elapsed, bool unexpected, bool isRetry)
    {
        if (record is null || record.Process != process || record.RequestedMode != mode || elapsed < TimeSpan.Zero)
            return Last = default;

        bool earlyExit = unexpected && elapsed <= StartupWindow && record.Stage < GraphicsStartStage.FirstMap;
        if (earlyExit && record.Stage < GraphicsStartStage.DeviceCreated)
            return Last = new(GraphicsStartFailure.BeforeDevice, record.Error, record, null, null);
        if (earlyExit)
        {
            var alternate = mode == WindowsRenderMode.Direct3D9 ? WindowsRenderMode.DirectX7 : WindowsRenderMode.Direct3D9;
            var offer = isRetry || record.ActiveMode == alternate ? (WindowsRenderMode?)null : alternate;
            return Last = new(GraphicsStartFailure.AfterDevice, GraphicsStartError.None, record, offer, null);
        }

        var remember = isRetry && record.Stage >= GraphicsStartStage.FirstPresent && record.ActiveMode == mode
            ? mode : (WindowsRenderMode?)null;
        return Last = new(GraphicsStartFailure.None, GraphicsStartError.None, record, null, remember);
    }

    public WindowsRenderMode? TakeRetry()
    {
        var mode = Last.RetryMode;
        Last = Last with { RetryMode = null };
        return mode;
    }

    public void Clear() => Last = default;
}
