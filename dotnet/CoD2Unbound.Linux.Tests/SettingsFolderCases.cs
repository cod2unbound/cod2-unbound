using System.Collections.Immutable;
using CoD2Unbound.Core;

namespace CoD2Unbound.Linux.Tests;

internal static class SettingsFolderCases
{
    internal static async Task RunAsync()
    {
        if (!OperatingSystem.IsLinux())
            throw new PlatformNotSupportedException();
        var sandbox = Directory.CreateTempSubdirectory("launcher-folders-");
        try
        {
            string root = sandbox.FullName;
            string home = Path.Join(root, "home");
            var defaults = LinuxFolders.Resolve(home, "", "relative", null);
            Check(defaults.Config.Root == Path.Join(home, ".config/cod2-unbound") &&
                defaults.Data.Root == Path.Join(home, ".local/share/cod2-unbound") &&
                defaults.State.Root == Path.Join(home, ".local/state/cod2-unbound"), "XDG defaults");
            var paths = LinuxFolders.Resolve(home, Path.Join(root, "config space"), Path.Join(root, "data"),
                Path.Join(root, "state"));
            var config = paths.Config;
            Check(config.Root == Path.Join(root, "config space/cod2-unbound") &&
                paths.Data.Root == Path.Join(root, "data/cod2-unbound") &&
                paths.State.Root == Path.Join(root, "state/cod2-unbound"), "XDG overrides");

            var settings = new GameSettingsStorage(config);
            Check((await settings.ReadAsync()).Volume == new GameSettings().Volume, "missing settings");
            await config.DeleteAsync(SetupSession.DataPathFile, default);
            Check(!Directory.Exists(config.Root), "no side effects on absent settings");
            await settings.WriteAsync(new GameSettings { Volume = 0.25 });
            Check((await settings.ReadAsync()).Volume == 0.25, "portable settings round trip");
            const UnixFileMode fileMode = UnixFileMode.UserRead | UnixFileMode.UserWrite;
            Check(File.GetUnixFileMode(config.Root) == (fileMode | UnixFileMode.UserExecute), "private directory");
            Check(File.GetUnixFileMode(Path.Join(config.Root, GameSettingsStorage.FileName)) == fileMode, "private file");

            const string name = SetupSession.DataPathFile;
            await config.WriteAsync(name, [1], default);
            using (var reader = LinuxGameFiles.Open(config.Root, name))
            {
                await config.WriteAsync(name, [2], default);
                Check(reader.ReadByte() == 1 && reader.ReadByte() == -1, "old reader sees the old version");
                Check((await config.ReadAsync(name, default) ?? []) is [2], "new reader sees the replacement");
            }
            var canceled = new CancellationToken(canceled: true);
            await Canceled(() => config.WriteAsync(name, [3], canceled));
            await Canceled(() => config.DeleteAsync(name, canceled));
            Check((await config.ReadAsync(name, default) ?? []) is [2], "canceled changes leave original");
            Check(!Directory.EnumerateFiles(config.Root, "*.tmp").Any(), "temporary file cleanup");

            const string nested = "main/maps/fixture.txt";
            await Refused(() => config.WriteAsync(nested, [9], default));
            await paths.Data.WriteAsync(nested, [4, 5], default);
            Check((await paths.Data.ReadAsync(nested, default) ?? []) is [4, 5], "nested data");
            Check(await paths.State.ReadAsync(nested, default) is null, "state is separate");
            foreach (string unsafeName in new[] { "", ".", "..", "../file", "/absolute", "a//b", "a/../b", @"a\b", "a\0b" })
            {
                await Refused(() => paths.Data.WriteAsync(unsafeName, [0], default));
                await Refused(() => paths.Data.DeleteAsync(unsafeName, default));
            }

            string outside = Path.Join(root, "unrelated");
            Directory.CreateDirectory(outside);
            string witness = Path.Join(outside, "witness");
            File.WriteAllBytes(witness, [7]);
            File.CreateSymbolicLink(Path.Join(paths.Data.Root, "leaf"), witness);
            Directory.CreateSymbolicLink(Path.Join(paths.Data.Root, "parent"), outside);
            foreach (string linked in new[] { "leaf", "parent/witness" })
            {
                await Refused(() => paths.Data.WriteAsync(linked, [8], default));
                await Refused(() => paths.Data.DeleteAsync(linked, default));
                try
                {
                    _ = await paths.Data.ReadAsync(linked, default);
                    throw new InvalidOperationException("Accepted a linked settings path");
                }
                catch (IOException) { }
            }
            Check(File.ReadAllBytes(witness) is [7], "link target unchanged");

            var large = ImmutableArray.CreateRange(new byte[1024 * 1024 + 1]);
            await Refused(() => config.WriteAsync(name, large, default));
            await config.WriteAsync(LauncherLibrary.FileName, large, default);
            Check((await config.ReadAsync(LauncherLibrary.FileName, default))?.Length == large.Length,
                "saved library size allowance");
            await paths.Data.WriteAsync(ConfigStudioSession.ArchivePath, large, default);
            Check((await paths.Data.ReadAsync(ConfigStudioSession.ArchivePath, default))?.Length == large.Length,
                "studio archive size allowance");
            await config.DeleteAsync(name, default);
            Check(await config.ReadAsync(name, default) is null, "deletion");
        }
        finally { sandbox.Delete(recursive: true); }
        Console.WriteLine("PASS Linux XDG folders, private atomic settings, cancellation and link handling");
    }

    private static async Task Refused(Func<ValueTask> action)
    {
        try { await action(); }
        catch (IOException) { return; }
        throw new InvalidOperationException("Expected a settings file refusal");
    }

    private static async Task Canceled(Func<ValueTask> action)
    {
        try { await action(); }
        catch (OperationCanceledException) { return; }
        throw new InvalidOperationException("Expected cancellation");
    }

    private static void Check(bool success, string scenario)
    {
        if (!success) throw new InvalidOperationException($"Linux settings failed for {scenario}");
    }
}
