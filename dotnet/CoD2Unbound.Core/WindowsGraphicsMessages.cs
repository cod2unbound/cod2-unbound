using System.Collections.Immutable;
using System.Globalization;

namespace CoD2Unbound.Core;

/// <summary>Which of the Windows graphics start messages Home shows. Windows only: the Mac has no twin.</summary>
public enum GraphicsMessageKind
{
    Direct3D9Unavailable, NoUsableAdapter, DeviceRefused, TwoChips, OtherModeOffer, OtherModeKept, BothModesFailed
}

/// <summary>What a message's button does. The launcher opens <see cref="GraphicsMessageButton.Address"/> as it opens any link.</summary>
public enum GraphicsMessageAction { OpenAddress, TryOtherMode, OpenDisplaySettings, SaveProblemReport }

public sealed record GraphicsMessageButton(string Title, GraphicsMessageAction Action, string? Address = null);

/// <summary>Title, at most two sentences, and the buttons for one graphics start message.</summary>
public sealed record GraphicsMessage(GraphicsMessageKind Kind, string Title, string Text, bool Information,
    ImmutableArray<GraphicsMessageButton> Buttons, WindowsRenderMode? OtherMode = null);

/// <summary>
/// The words Home shows when the game stopped while starting its graphics, chosen from the graphics start record:
/// the two-chip case first, then the reported error and the maker. Before the graphics device existed both modes would
/// fail at the same step, so only a failure after it offers the other mode, once.
/// </summary>
public static class WindowsGraphicsMessages
{
    public const string WindowsUpdateAddress = "ms-settings:windowsupdate";
    public const string GraphicsSettingsAddress = "ms-settings:display-advancedgraphics";
    public const string DetailsTitle = "Graphics start details";
    public const string DetailsText = "What the game wrote down while its graphics started. Copy it for whoever is helping you. Nothing is sent.";
    public const string CopyDetails = "Copy Details";
    public const string Done = "Done";
    public const string DetailsButton = "Details…";
    private const string Product = "CoD2\u00a0Unbound";
    private const string WindowsUpdateFix = "Installing the latest updates from Windows Update usually adds the right driver.";

    public static string? DriverAddress(GraphicsVendor vendor) => vendor switch
    {
        GraphicsVendor.Intel => "https://www.intel.com/content/www/us/en/download-center/home.html",
        GraphicsVendor.Amd => "https://www.amd.com/en/support/download/drivers.html",
        GraphicsVendor.Nvidia => "https://www.nvidia.com/en-us/drivers/",
        _ => null
    };

    public static string? MakerName(GraphicsVendor vendor) => vendor switch
    {
        GraphicsVendor.Intel => "Intel",
        GraphicsVendor.Amd => "AMD",
        GraphicsVendor.Nvidia => "NVIDIA",
        _ => null
    };

    /// <summary>The adapter's name for a message: without the "(R)" and "(TM)" marks. Details keep the record's text.</summary>
    public static string? AdapterName(string? description)
    {
        if (string.IsNullOrWhiteSpace(description))
            return null;
        string name = description;
        foreach (string mark in new[] { "(R)", "(TM)" })
            name = name.Replace(mark, " ", StringComparison.OrdinalIgnoreCase);
        name = string.Join(' ', name.Split(' ', StringSplitOptions.RemoveEmptyEntries));
        return name.Length == 0 ? null : name;
    }

    /// <summary>The message for a classified exit, or null when the record does not explain it (the ordinary crash notice then shows).</summary>
    public static GraphicsMessage? For(GraphicsRecoveryResult result)
    {
        if (result.Record is not { } record)
            return null;
        string? name = AdapterName(record.Description);
        bool twoChips = record.IntegratedWithAnotherAdapter && name is not null;
        switch (result.Failure)
        {
            case GraphicsStartFailure.BeforeDevice:
                if (twoChips)
                    return TwoChips(name!);
                // A stop with no reported error is named by how far the start got: the next step is the one that failed.
                var error = result.Error != GraphicsStartError.None ? result.Error : record.Stage switch
                {
                    GraphicsStartStage.Starting => GraphicsStartError.Direct3D9Unavailable,
                    GraphicsStartStage.Direct3D9Loaded => GraphicsStartError.NoUsableAdapter,
                    _ => GraphicsStartError.DeviceRefused
                };
                return error switch
                {
                    GraphicsStartError.Direct3D9Unavailable => Direct3D9Unavailable(),
                    GraphicsStartError.NoUsableAdapter => NoUsableAdapter(name, record.Vendor),
                    _ => DeviceRefused(name, record.Vendor)
                };
            case GraphicsStartFailure.AfterDevice when result.RetryMode is { } other:
                return Offer(other);
            case GraphicsStartFailure.AfterDevice:
                return twoChips ? TwoChips(name!) : BothModesFailed(record.Vendor);
            default:
                return result.RememberMode is { } kept ? OtherModeKept(kept) : null;
        }
    }

    public static GraphicsMessage Direct3D9Unavailable() => new(GraphicsMessageKind.Direct3D9Unavailable,
        "The game couldn’t start its graphics",
        "Windows couldn’t load Direct3D 9, which the game needs in both graphics modes. Installing the latest updates from Windows Update usually puts it back.",
        false, [WindowsUpdate()]);

    public static GraphicsMessage NoUsableAdapter(string? name, GraphicsVendor vendor)
    {
        const string title = "The game couldn’t find graphics it can use";
        if (name is null)
            return new(GraphicsMessageKind.NoUsableAdapter, title,
                "Windows didn’t report graphics the game can use. Installing the latest updates from Windows Update usually fixes this.",
                false, [WindowsUpdate()]);
        string reported = $"Windows reported “{name}”, but the game couldn’t draw with it.";
        return MakerName(vendor) is { } maker
            ? new(GraphicsMessageKind.NoUsableAdapter, title,
                $"{reported} Installing the latest driver from {maker} usually fixes this.", false, [Drivers(vendor)])
            : new(GraphicsMessageKind.NoUsableAdapter, title, $"{reported} {WindowsUpdateFix}", false, [WindowsUpdate()]);
    }

    public static GraphicsMessage DeviceRefused(string? name, GraphicsVendor vendor)
    {
        const string title = "The graphics driver didn’t let the game start";
        string refused = name is null ? "The graphics driver turned down the game’s graphics start." :
            $"“{name}” turned down the game’s graphics start.";
        return MakerName(vendor) is { } maker
            ? new(GraphicsMessageKind.DeviceRefused, title,
                $"{refused} Updating its driver from {maker} usually fixes this.", false, [Drivers(vendor)])
            : new(GraphicsMessageKind.DeviceRefused, title, $"{refused} {WindowsUpdateFix}", false, [WindowsUpdate()]);
    }

    public static GraphicsMessage TwoChips(string name) => new(GraphicsMessageKind.TwoChips,
        "Windows isn’t using the graphics card for the game",
        $"It started the game on “{name}”, the built-in chip. Choose High performance for the game in Windows Settings › System › Display › Graphics.",
        false, [new("Open Graphics Settings", GraphicsMessageAction.OpenAddress, GraphicsSettingsAddress)]);

    public static GraphicsMessage Offer(WindowsRenderMode other)
    {
        string mode = WindowsDisplays.GraphicsName(other);
        string which = other == WindowsRenderMode.DirectX7 ? "the older way" : "the newer way";
        return new(GraphicsMessageKind.OtherModeOffer, "The game stopped while starting its graphics",
            $"It may start with {mode}, {which} the game draws on Windows. If it does, {Product} keeps using it.",
            false, [new($"Try {mode}", GraphicsMessageAction.TryOtherMode)], other);
    }

    public static GraphicsMessage OtherModeKept(WindowsRenderMode mode) => new(GraphicsMessageKind.OtherModeKept,
        $"Now using {WindowsDisplays.GraphicsName(mode)}",
        $"The game started with it, so {Product} keeps it. You can change it in Settings › Display.",
        true, [new("Open Display Settings", GraphicsMessageAction.OpenDisplaySettings)], mode);

    public static GraphicsMessage BothModesFailed(GraphicsVendor vendor)
    {
        const string report = "If it doesn’t, save a problem report for whoever is helping you.";
        var problem = new GraphicsMessageButton(ProblemReportWords.Action, GraphicsMessageAction.SaveProblemReport);
        return MakerName(vendor) is { } maker
            ? new(GraphicsMessageKind.BothModesFailed, "The game couldn’t start its graphics in either mode",
                $"Updating the graphics driver from {maker} usually fixes this. {report}", false, [problem, Drivers(vendor)])
            : new(GraphicsMessageKind.BothModesFailed, "The game couldn’t start its graphics in either mode",
                $"{WindowsUpdateFix} {report}", false, [problem, WindowsUpdate()]);
    }

    private static GraphicsMessageButton WindowsUpdate() =>
        new("Open Windows Update", GraphicsMessageAction.OpenAddress, WindowsUpdateAddress);

    private static GraphicsMessageButton Drivers(GraphicsVendor vendor) =>
        new($"Get Drivers from {MakerName(vendor)}", GraphicsMessageAction.OpenAddress, DriverAddress(vendor));

    /// <summary>The first summary line: launcher version, game version and Windows version.</summary>
    public static string SummaryVersions(string launcherVersion, GameEdition edition, string windows) =>
        $"CoD2 Unbound {launcherVersion} · {(edition == GameEdition.Cod2x ? "CoD2x " + Cod2xFiles.Version : "Original 1.3")} · {windows}";

    /// <summary>The second summary line: how long after Launch the game stopped, and its exit code.</summary>
    public static string SummaryExit(TimeSpan elapsed, int code)
    {
        int seconds = (int)Math.Max(0, Math.Floor(elapsed.TotalSeconds));
        string when = seconds switch
        {
            0 => "less than a second",
            1 => "1 second",
            < 60 => seconds.ToString(CultureInfo.InvariantCulture) + " seconds",
            < 120 => "1 minute",
            _ => (seconds / 60).ToString(CultureInfo.InvariantCulture) + " minutes"
        };
        // Windows reports a crash as an NTSTATUS value, which reads best in hexadecimal.
        string status = code is >= 0 and < 0x10000 ? code.ToString(CultureInfo.InvariantCulture) :
            "0x" + unchecked((uint)code).ToString("X8", CultureInfo.InvariantCulture);
        return $"Stopped {when} after Launch, exit code {status}";
    }

    /// <summary>Details…: the two summary lines, a blank line, then the record exactly as the game wrote it.</summary>
    public static string Details(string versions, string exit, string record) =>
        $"{versions}\n{exit}\n\n{record.TrimEnd('\n')}";
}
