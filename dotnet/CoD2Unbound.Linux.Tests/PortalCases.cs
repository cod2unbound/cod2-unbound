namespace CoD2Unbound.Linux.Tests;

// Opt in only through tests/linux/portal.sh. Never fall back to a desktop session.
internal static class PortalCases
{
    internal static async Task RunAsync(string root)
    {
        string? address = Environment.GetEnvironmentVariable("DBUS_SESSION_BUS_ADDRESS");
        if (!OperatingSystem.IsLinux() || !root.StartsWith("/tmp/cod2-portal.", StringComparison.Ordinal) ||
            Path.GetFullPath(root) != root || root != Environment.GetEnvironmentVariable("HOME") ||
            root != Environment.GetEnvironmentVariable("XDG_RUNTIME_DIR") || address is null ||
            address.Contains(';') || address.Split(',')[0] != $"unix:path={root}/bus" ||
            !File.Exists(Path.Join(root, "ready")))
            throw new InvalidOperationException("Run through the isolated desktop portal fixture.");

        using var limit = new CancellationTokenSource(TimeSpan.FromSeconds(30));
        var token = limit.Token;
        var dialogs = new LinuxFileDialogs("x11:123");
        string folder = Path.Join(root, "Folder");
        string config = Path.Join(folder, "100%2B + #1.CFG");
        Check(await dialogs.PickFolderAsync("Folder", token) == folder, "selected folder");
        Check(await dialogs.OpenFileAsync("Config", [".cfg"], token) == config, "escaped file URI");
        string save = Path.Join(folder, "fixture.zip");
        Check(await dialogs.SaveFileAsync("Save", "fixture.zip", token) == save && !File.Exists(save), "save choice");
        await dialogs.ShowFolderAsync(folder, token);
        await dialogs.ShowInFolderAsync(config, token);
        Check(await dialogs.PickFolderAsync("Dismiss", token) is null, "desktop dismissal");

        using var cancel = CancellationTokenSource.CreateLinkedTokenSource(token);
        var pending = dialogs.PickFolderAsync("Cancel", cancel.Token);
        while (!File.Exists(Path.Join(root, "waiting")))
        {
            if (pending.IsCompleted)
            {
                await pending;
                throw new InvalidOperationException("The pending dialog closed unexpectedly.");
            }
            await Task.Delay(20, token);
        }
        cancel.Cancel();
        try
        {
            await pending;
            throw new InvalidOperationException("The picker did not signal cancellation.");
        }
        catch (OperationCanceledException) when (!token.IsCancellationRequested) { }
        Check(File.Exists(Path.Join(root, "closed")), "Request.Close reached the matching desktop request");
        Console.WriteLine("PASS private GIO desktop portal folder, file, save, early response, both descriptors, dismissal and cancellation");
    }

    private static void Check(bool success, string scenario)
    {
        if (!success) throw new InvalidOperationException($"Linux desktop portal failed for {scenario}");
    }
}
