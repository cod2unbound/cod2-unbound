using System.Text.Json;
using CoD2Unbound.Core;

namespace CoD2Unbound.Linux.Tests;

internal static class InstallationCases
{
    internal static async Task RunAsync()
    {
        if (!OperatingSystem.IsLinux()) throw new PlatformNotSupportedException();
        var temp = Directory.CreateTempSubdirectory("launcher-install-");
        try
        {
            string root = temp.FullName;
            var config = LinuxFolders.Resolve(root).Config;
            var store = new LinuxPrivateStore(config);
            Check(!store.HasStoredKey, "New home");
            using var fixture = JsonDocument.Parse(await File.ReadAllBytesAsync(Path.Join(AppContext.BaseDirectory, "setup.json")));
            var row = fixture.RootElement.GetProperty("keys").EnumerateArray().First(r => r.GetProperty("valid").GetBoolean());
            await store.WriteAsync(SetupSession.KeySecret, row.GetProperty("input").GetString(), default);
            var file = Path.Join(config.Root, "multiplayer");
            Check(store.HasStoredKey && File.GetUnixFileMode(file) == (UnixFileMode.UserRead | UnixFileMode.UserWrite),
                "Presence and owner-only mode");
            try
            {
                await store.ReadAsync(SetupSession.KeySecret, default);
                throw new Exception("Launcher must not retrieve credentials for display");
            }
            catch (ArgumentException) { }
            var passwords = new ServerPasswordStore(store);
            const string address = "127.0.0.1:28960";
            await passwords.RememberAsync(address, "synthetic");
            Check(await passwords.ReadAsync(address) == "synthetic" && await passwords.ReadAsync("127.0.0.1:28961") is null,
                "Distinct server slots");
            await passwords.RememberAsync(address, null);
            Check(await passwords.ReadAsync(address) is null && store.HasStoredKey, "Independent removal");
            await store.WriteAsync(SetupSession.KeySecret, null, default);
            Check(!store.HasStoredKey && !File.Exists(file), "Removal");
            var target = Path.Join(root, "dummy");
            File.WriteAllBytes(target, new byte[28]);
            File.CreateSymbolicLink(file, target);
            Check(!store.HasStoredKey, "Ignore a linked file");
            Check(LinuxInstallation.Binaries(root).IsEmpty, "Missing editions");
            var plain = Directory.CreateDirectory(Path.Join(root, "engine", "plain")).FullName;
            var codx = Directory.CreateDirectory(Path.Join(root, "engine", "codx")).FullName;
            var client = Path.Join(plain, "cod2_linux");
            var server = Path.Join(codx, "cod2_lnxded");
            File.WriteAllText(client, "fixture");
            File.WriteAllText(server, "fixture");
            File.CreateSymbolicLink(Path.Join(codx, "cod2_linux"), client);
            Check(LinuxInstallation.Binaries(root).IsEmpty, "Reject non-executables");
            File.SetUnixFileMode(client, UnixFileMode.UserExecute | UnixFileMode.UserRead);
            File.SetUnixFileMode(server, UnixFileMode.UserExecute | UnixFileMode.UserRead);
            var installed = LinuxInstallation.Binaries(root);
            Check(installed.Length == 2 && installed[0] == new GameBinary(GameEdition.Original, EngineRole.Client, client)
                && installed[1] == new GameBinary(GameEdition.Cod2x, EngineRole.Dedicated, server), "Installed executable pairs");
            Check(LinuxInstallation.UpdatePolicy(root).AssetName is null, "Managed by default");
            foreach (var marker in new[] { "archive", "appimage", "flatpak" })
            {
                var path = Path.Join(root, marker);
                File.WriteAllText(path, "");
                var name = LinuxInstallation.UpdatePolicy(root).FileName("0.7.1");
                Check(marker switch
                {
                    "archive" => name == "CoD2-Unbound-0.7.1-linux-x86_64.tar.gz",
                    "appimage" => name == "CoD2-Unbound-0.7.1-x86_64.AppImage",
                    _ => name == ""
                }, "Package update selection");
                File.Delete(path);
            }
        }
        finally { temp.Delete(true); }
        Console.WriteLine("PASS: Linux package discovery, update selection and private storage");
    }

    private static void Check(bool condition, string message)
    {
        if (!condition) throw new InvalidOperationException(message);
    }
}
