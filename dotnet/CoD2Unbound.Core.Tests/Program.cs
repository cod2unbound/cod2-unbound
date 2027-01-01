using System.Security.Cryptography;
using System.Text.Json;

namespace CoD2Unbound.Core.Tests;

internal static partial class Program
{
    private static int passed;
    private static int failed;

    private static int Main(string[] args)
    {
        if (args is [.., var last] && last.StartsWith(StandIn, StringComparison.Ordinal))
            return RecordingStandIn(last[StandIn.Length..]);
        if (args is ["--recordings", var tool, var recordings])
            return CompareRecordings(tool, recordings);
        if (args is ["--graphics-probe", var record, var exitCode, var elapsedMs, var expected])
            return ReadGraphicsProbeEvidence(record, exitCode, elapsedMs, expected);
        if (args is ["--hosting-live", var install, var data, var fixture, var output])
        {
            Check("Windows dedicated servers load the custom fixture and report their download settings",
                () => HostingLiveAsync(install, data, fixture, output).GetAwaiter().GetResult());
            return failed == 0 ? 0 : 1;
        }
        if (args is ["--game-files", var game])
            return MeasureGameFiles(game);
        if (args is ["--hosting-only"])
        {
            HostingCases();
            HostingPackageCases();
            Console.WriteLine($"{passed} passed, {failed} failed");
            return failed == 0 ? 0 : 1;
        }

        Check("Swift reference files match the generated revision and digests", SwiftReferenceFiles);
        if (failed != 0)
            return 1;

        Check("the core library carries the release's version", () =>
            Equal(File.ReadAllText(Path.Combine(AppContext.BaseDirectory, "Fixtures/shared/RELEASE_VERSION")).Trim(),
                typeof(PlayerReport).Assembly.GetName().Version!.ToString(3)));
        ConfigCases();
        WireCases();
        ServerRefreshCases();
        ActivationCases();
        LaunchCases();
        SettingsCases();
        WindowsSettingsCases();
        GraphicsProbeCases();
        GraphicsMessageCases();
        DirectoryCases();
        ImportCases();
        ImportSessionCases();
        WindowsImportIconCases();
        ProfileCases();
        ProfileLifecycleCases();
        ShareCases();
        HostingCases();
        HostingPackageCases();
        SetupCases();
        SetupWorkflowCases();
        GameFilesCases();
        WindowsConfigCases();
        SteamCases();
        LifecycleCases();
        LifecycleFlowCases();
        StudioCases();
        CheckerCases();
        ReadyCases();
        LibraryCases();
        RecordingCases();
        ChainCases();
        WindowsBindsCases();
        CheckupCases();
        ConfigChecksCases();
        ExtraCases();
        if (OperatingSystem.IsWindows())
            Check("Windows CoD2x file placement", () =>
                Cod2xFileCases.Run((home, game) => new Windows.Platform.WindowsCod2xStorage(home, game)));
        WorkflowCases();
        WindowsUpdateCases();
        ProblemReportCases();
        ProblemReportFileCases();
        PlayerReportCases();
        UsageCases();
        ShellCases();
        NewsCases();
        RecycleBinCases();
        UninstallCases();
        Console.WriteLine($"{passed} passed, {failed} failed");
        return failed == 0 ? 0 : 1;
    }

    private static JsonDocument Fixtures(string file)
        => JsonDocument.Parse(File.ReadAllBytes(Path.Combine(AppContext.BaseDirectory, "Fixtures", file + ".json")));

    private static void SwiftReferenceFiles()
    {
        string folder = Path.Combine(AppContext.BaseDirectory, "Fixtures");
        string[] manifest = File.ReadAllLines(Path.Combine(folder, "swift-reference.sha256"));
        string revision = manifest[0];
        if (revision.Length != 40 || !revision.All(Uri.IsHexDigit))
            throw new InvalidDataException("Missing Swift source revision in the digest list.");

        var actual = new List<string>();
        foreach (string path in Directory.GetFiles(folder, "*.json").Order(StringComparer.Ordinal))
        {
            byte[] bytes = File.ReadAllBytes(path);
            using var fixture = JsonDocument.Parse(bytes);
            string file = Path.GetFileName(path);
            if (fixture.RootElement.GetProperty("swiftRevision").GetString() != revision)
                throw new InvalidDataException($"Swift reference {file} records a different source revision.");
            actual.Add($"{Convert.ToHexStringLower(SHA256.HashData(bytes))}  {file}");
        }
        if (!actual.SequenceEqual(manifest.Skip(1)))
            throw new InvalidDataException("Swift reference files differ from the generated digest list. Run tests/launcher/core_parity.sh on macOS.");
    }

    private static void Check(string name, Action test)
    {
        try
        {
            test();
            passed++;
        }
        catch (Exception error)
        {
            failed++;
            Console.Error.WriteLine($"FAIL {name}: {error}");
        }
    }

    private static void Equal<T>(T expected, T actual)
    {
        if (!EqualityComparer<T>.Default.Equals(expected, actual))
            throw new InvalidDataException($"Expected {expected}, got {actual}");
    }

    private static void Sequence<T>(IEnumerable<T> expected, IEnumerable<T> actual)
    {
        if (!expected.SequenceEqual(actual))
            throw new InvalidDataException("Sequence differs from the Swift expectation.");
    }
}
