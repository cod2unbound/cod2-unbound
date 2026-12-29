using CoD2Unbound.Core;

namespace CoD2Unbound.Linux.Tests;

// Opt-in only. Run under the isolated client fixture with a disposable HOME and loopback networking.
internal static class ClientCases
{
    internal static async Task RunAsync(string edition, string executable, string data)
    {
        if (Environment.GetEnvironmentVariable("COD2X_TEST_SERVICE_URL") != "http://127.0.0.1:9" ||
            Environment.GetEnvironmentVariable("COD2X_TEST_UPDATER_ADDRESS") != "127.0.0.1:9" ||
            Environment.GetEnvironmentVariable("COD2X_TEST_UPDATER_URL") != "http://127.0.0.1:9/api/updater/check" ||
            Environment.GetEnvironmentVariable("COD2_SETUP_NONINTERACTIVE") != "1" ||
            Environment.GetEnvironmentVariable("COD2_SETUP_GAME_DIR") != data)
            throw new InvalidOperationException("Run the isolated client fixture with its test environment.");

        var version = edition switch
        {
            "plain" => GameEdition.Original,
            "codx" => GameEdition.Cod2x,
            _ => throw new ArgumentException("Expected plain or codx.")
        };
        var paths = LinuxFolders.FromEnvironment();
        var binary = new GameBinary(version, EngineRole.Client, executable);
        string home = paths.Data.Root, logs = Path.Join(paths.State.Root, "logs");
        if (Directory.Exists(home) || Directory.Exists(logs) || Directory.Exists(paths.Config.Root))
            throw new InvalidOperationException("Use a fresh private game home and log directory.");
        var settings = new GameSettings
        {
            Engine = version, Resolution = "640x480", Fullscreen = "windowed", IntroFilmsPlayed = true, Fps = 30
        };
        await new GameSettingsStorage(paths.Config).WriteAsync(settings);
        await paths.Config.WriteAsync(SetupSession.DataPathFile, [.. System.Text.Encoding.UTF8.GetBytes(data)], default);
        await paths.Config.WriteAsync(SetupSession.CompletionFile, [.. "prepared\n"u8.ToArray()], default);
        var app = new LinuxLauncherSession(paths, Path.GetDirectoryName(executable)!, [binary],
            new SessionCases.Unavailable(), f => f());
        await app.InitializeAsync(false);
        if (!app.Ready || app.Setup.DataPath != data || app.Settings.Engine != version)
            throw new InvalidOperationException("Failed to restore the isolated setup.");
        var game = app.Game;
        var request = new ClientLaunchRequest(app.Settings.Engine, app.Settings, app.Setup.DataPath, app.Home)
        {
            Forwarded = ["+set", "net_ip", "127.0.0.1", "+set", "net_port", "29715", "+set", "developer", "1",
                         "+set", "name", "trial", "+set", "r_aaSamples", "1", "+wait", "30", "+screenshot", "launcher"]
        };
        using var limit = new CancellationTokenSource(TimeSpan.FromSeconds(110));
        var state = await game.StartAsync(request, app.Ready, limit.Token);
        if (state != GameStartState.Started || game.State.ActiveGame is not { } identity)
            throw new InvalidOperationException($"Expected an owned client, got {state}.");
        Console.WriteLine($"Started {edition} via GameLifecycle");
        try
        {
            string shot = Path.Join(home, "main/screenshots/launcher.tga");
            while (!File.Exists(shot) || new FileInfo(shot).Length < 18 + 640 * 480 * 3)
            {
                await Task.Delay(250, limit.Token);
                await game.ReconcileAsync(limit.Token);
                if (!game.State.Running)
                    throw new InvalidOperationException($"Game exited before menu capture ({game.State.ExitedClient?.Code}).");
            }
            byte[] image = await File.ReadAllBytesAsync(shot, limit.Token);
            var colors = new HashSet<int>();
            for (int i = 18; i + 2 < image.Length; i += 93)
                colors.Add(image[i] | image[i + 1] << 8 | image[i + 2] << 16);
            if (colors.Count < 64 || image[2] != 2 || image[16] != 24 ||
                BitConverter.ToUInt16(image, 12) != 640 || BitConverter.ToUInt16(image, 14) != 480)
                throw new InvalidDataException("Expected a nonblank 640x480 game screenshot.");
            Console.WriteLine($"Captured {colors.Count} sampled colors, SHA256 {Convert.ToHexStringLower(System.Security.Cryptography.SHA256.HashData(image))}");
            if (await game.StartAsync(request, true, limit.Token) != GameStartState.AlreadyRunning)
                throw new InvalidOperationException("The launcher allowed a second start.");
        }
        finally
        {
            if (!await game.QuitGameAsync(identity))
                throw new InvalidOperationException("The game did not quit.");
        }
        if (game.State.Running || game.State.ExitedClient?.Code != 0)
            throw new InvalidOperationException($"Expected clean shutdown, got {game.State.ExitedClient?.Code}.");
        Console.WriteLine("PASS: launcher started the client, observed the game, refused a duplicate start and quit normally");
    }
}
