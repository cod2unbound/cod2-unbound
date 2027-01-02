using CoD2Unbound.Core;

namespace CoD2Unbound.Linux.Tests;

internal static class FileDialogCases
{
    internal static async Task RunAsync()
    {
        if (!OperatingSystem.IsLinux())
            throw new PlatformNotSupportedException();
        var sandbox = Directory.CreateTempSubdirectory("launcher-dialog-");
        try
        {
            string root = sandbox.FullName;
            string folder = Directory.CreateDirectory(Path.Join(root, "Team Ω")).FullName;
            string config = Path.Join(folder, "100%2B + #1.CFG");
            File.WriteAllText(config, "fixture");
            string demo = Path.Join(folder, "match.dm_1");
            File.WriteAllBytes(demo, [1]);
            string? reply = null;
            var calls = new List<LinuxDialogRequest>();
            var dialogs = new LinuxFileDialogs("x11:123", (request, _) =>
            {
                calls.Add(request);
                return Task.FromResult(reply);
            });

            Check(await dialogs.PickFolderAsync("Choose a folder") is null, "dismissed");
            reply = LocalUri(folder) + "/";
            Check(await dialogs.PickFolderAsync("Choose a folder") == folder &&
                calls[^1] is { Parent: "x11:123", Kind: LinuxDialogKind.Folder }, "local directory");
            Check(!calls[^1].Writable && await dialogs.PickWritableFolderAsync("Save to") == folder &&
                calls[^1] is { Kind: LinuxDialogKind.Folder, Writable: true }, "only the destination needs write access");
            reply = LocalUri(config).Replace("%2B", "+", StringComparison.Ordinal);
            Check(await dialogs.OpenFileAsync("Config", [".cfg"]) == config &&
                calls[^1].Extensions.SequenceEqual([".cfg"]), "one decode, literal plus and case-insensitive extension");
            reply = LocalUri(demo);
            Check(await dialogs.OpenFileAsync("Open", [".cfg", ".dm_1"]) == demo, "multiple supported types");
            await Refused(() => dialogs.OpenFileAsync("Config", [".cfg"]));
            await Refused(() => dialogs.PickFolderAsync("Choose a folder"));

            string name = ProblemReportWords.FileName("2026-12-19 14.02");
            string target = Path.Join(folder, name);
            reply = LocalUri(target);
            Check(await dialogs.SaveFileAsync("Save", name) == target && !File.Exists(target) &&
                calls[^1] is { Kind: LinuxDialogKind.Save } && calls[^1].Name == name, "save selection creates no file");
            reply = null;
            await dialogs.ShowInFolderAsync(config);
            Check(calls[^1] is { Kind: LinuxDialogKind.ShowInFolder } && calls[^1].Path == config &&
                calls[^1].ToString() == "ShowInFolder", "reveal one file without path diagnostics");
            await dialogs.ShowFolderAsync(folder);
            Check(calls[^1] is { Kind: LinuxDialogKind.ShowFolder } && calls[^1].Path == folder, "open a folder");

            string link = Path.Join(folder, "linked.cfg");
            File.CreateSymbolicLink(link, config);
            string linkedFolder = Path.Join(root, "linked");
            Directory.CreateSymbolicLink(linkedFolder, folder);
            foreach (string input in new[]
            {
                LocalUri(link), LocalUri(Path.Join(linkedFolder, Path.GetFileName(config))),
                LocalUri(Path.Join(folder, "missing.cfg")), "file://elsewhere/one.cfg", "file:relative.cfg",
                "https://example.invalid/fixture.cfg", "file:///tmp/%2e%2e/one.cfg", "file:///tmp/two%2Fone.cfg",
                "file:///tmp/one%00.cfg", "file:///tmp/%FF.cfg", "file:///tmp/one.cfg?query", "file:///tmp/one.cfg#extra"
            })
            {
                reply = input;
                await Refused(() => dialogs.OpenFileAsync("Open", [".cfg"]));
            }
            reply = LocalUri(Path.Join(linkedFolder, name));
            await Refused(() => dialogs.SaveFileAsync("Save", name));
            int previous = calls.Count;
            await Refused(() => dialogs.ShowInFolderAsync("file://remote/fixture.cfg"));
            await Refused(() => dialogs.ShowFolderAsync(root + "/../folder"));
            await Refused(() => dialogs.ShowInFolderAsync(root + "/cod2key.cfg"));
            await Refused(() => dialogs.SaveFileAsync("Save", "../fixture.zip"));
            await Refused(() => dialogs.OpenFileAsync("Open", [".*"]));
            await Cancelled(() => dialogs.PickFolderAsync("Open", new CancellationToken(canceled: true)));
            Check(calls.Count == previous, "rejected before dispatch");

            using var cancel = new CancellationTokenSource();
            var interrupted = new LinuxFileDialogs(request: (_, token) =>
            {
                Check(token == cancel.Token, "cancellation forwarded");
                cancel.Cancel();
                return Task.FromResult<string?>(LocalUri(config));
            });
            await Cancelled(() => interrupted.OpenFileAsync("Open", [".cfg"], cancel.Token));
        }
        finally { sandbox.Delete(recursive: true); }
        Console.WriteLine("PASS Linux file and folder requests, local selections, reveal and cancellation with a synthetic portal");
    }

    private static string LocalUri(string path) => "file://localhost" + string.Join('/', path.Split('/').Select(Uri.EscapeDataString));

    private static async Task Cancelled(Func<Task> action)
    {
        try { await action(); }
        catch (OperationCanceledException) { return; }
        throw new InvalidOperationException("Expected picker cancellation");
    }

    private static async Task Refused(Func<Task> action)
    {
        try { await action(); }
        catch (Exception error) when (error is IOException or ArgumentException) { return; }
        throw new InvalidOperationException("Expected a file selection refusal");
    }

    private static void Check(bool success, string scenario)
    {
        if (!success) throw new InvalidOperationException($"Linux file dialogs failed for {scenario}");
    }
}
