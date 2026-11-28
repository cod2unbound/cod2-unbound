#if UPDATE_FIXTURES
using System.Runtime.InteropServices;
using System.Text.Json;

namespace CoD2Unbound.Windows.Platform;

internal static class WindowsFixtureLaunch
{
    private const string RecordName = "fixture-launch-environment.json";
    private const string HomeVariable = "COD2_UNBOUND_TEST_HOME";
    private const string KeySlotVariable = "COD2_UNBOUND_TEST_KEY_SLOT";
    private static readonly string[] RecordVariables =
    [
        HomeVariable, KeySlotVariable, "COD2_UNBOUND_TEST_MASTER_PORT", "COD2_UNBOUND_TEST_UPDATE_ORIGIN",
        "COD2_UNBOUND_TEST_RELEASES", "COD2_UNBOUND_TEST_CONFIG_DIRECTORY", "COD2_UNBOUND_TEST_UPDATE_VISUAL",
        "COD2_UNBOUND_TEST_WINDOWS_CREDENTIALS", "COD2_USAGE_URL", "COD2_CRASH_URL",
        "HOME", "CFFIXED_USER_HOME", "COD2_PROFILE_CHOSEN", "COD2X_TEST_ISOLATE_REGISTRY",
        "COD2X_TEST_SERVICE_URL", "COD2X_TEST_UPDATER_ADDRESS", "COD2X_TEST_UPDATER_URL"
    ];

    internal static bool Initialize()
    {
        try
        {
            string gameRoot = Path.Join(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "CoD2 Unbound");
            string kitRoot = Path.Join(gameRoot, "Windows Kit");
            var record = ReadRecord(kitRoot);
            string? explicitHome = Environment.GetEnvironmentVariable(HomeVariable);
            string? requestedHome = explicitHome ?? record.GetValueOrDefault(HomeVariable);
            if (string.IsNullOrWhiteSpace(requestedHome) || !ValidSlot(Value(KeySlotVariable)))
                return false;

            string home = WindowsFiles.NormalizeFolder(requestedHome);
            // Kit records may only select a profile in kit scratch. Explicit test runs can
            // also use a standalone scratch directory or the reserved Fixture profile.
            bool inKit = IsChildOf(home, kitRoot);
            string fixtureRoot = Path.Join(gameRoot, "Fixture");
            if (explicitHome is null ? !inKit :
                !inKit && !SamePath(home, fixtureRoot) && !IsChildOf(home, fixtureRoot) &&
                    (SamePath(home, gameRoot) || SamePath(home, kitRoot) || IsChildOf(home, gameRoot) || IsChildOf(gameRoot, home)))
                return false;
            using var safeHome = new WindowsFiles.DirectoryHandles(home, create: true);

            foreach (string name in RecordVariables)
                if (Environment.GetEnvironmentVariable(name) is null && record.GetValueOrDefault(name) is { } value)
                    Environment.SetEnvironmentVariable(name, value);

            Environment.SetEnvironmentVariable(HomeVariable, home);
            Default("HOME", home);
            Default("CFFIXED_USER_HOME", home);
            Default("COD2_PROFILE_CHOSEN", "1");
            Default("COD2_UNBOUND_TEST_MASTER_PORT", "9");
            Default("COD2X_TEST_ISOLATE_REGISTRY", "1");
            Default("COD2X_TEST_SERVICE_URL", "http://127.0.0.1:9");
            Default("COD2X_TEST_UPDATER_ADDRESS", "127.0.0.1:9");
            Default("COD2X_TEST_UPDATER_URL", "http://127.0.0.1:9/api/updater/check");
            return true;

            string? Value(string name) => Environment.GetEnvironmentVariable(name) ?? record.GetValueOrDefault(name);
        }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException or ArgumentException or JsonException)
        {
            return false;
        }
    }

    internal static string? KeySlot =>
        Environment.GetEnvironmentVariable(KeySlotVariable) is { } slot && ValidSlot(slot) ? slot : null;

    private static bool ValidSlot(string? slot) => slot is { Length: >= 1 and <= 32 } &&
        slot.All(ch => ch is (>= 'a' and <= 'z') or (>= '0' and <= '9') or '-');

    private static Dictionary<string, string?> ReadRecord(string kitRoot)
    {
        try
        {
            using var input = WindowsFiles.Open(kitRoot, RecordName);
            if (input.Length > 32 * 1024)
                return [];
            // Unpackaged Windows publishes disable reflection-based JSON serialization.
            using var document = JsonDocument.Parse(input);
            if (document.RootElement.ValueKind != JsonValueKind.Object)
                return [];
            var values = new Dictionary<string, string?>();
            foreach (string name in RecordVariables)
                if (document.RootElement.TryGetProperty(name, out var item) && item.ValueKind == JsonValueKind.String)
                    values[name] = item.GetString();
            return values;
        }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException or JsonException)
        {
            // A complete explicit environment still works when no usable record exists.
            return [];
        }
    }

    private static void Default(string name, string value)
    {
        if (Environment.GetEnvironmentVariable(name) is null)
            Environment.SetEnvironmentVariable(name, value);
    }

    private static bool IsChildOf(string path, string parent) =>
        path.StartsWith(Path.EndsInDirectorySeparator(parent) ? parent : parent + Path.DirectorySeparatorChar,
            StringComparison.OrdinalIgnoreCase) && !SamePath(path, parent);

    private static bool SamePath(string left, string right) => string.Equals(left, right, StringComparison.OrdinalIgnoreCase);

    internal static void ExplainMissingSettings() => _ = MessageBox(0,
        "CoD2 Unbound Test needs a private profile and test key slot. Run the Windows test kit to set them up.",
        "CoD2 Unbound Test", 0x40);

    [DllImport("user32.dll", EntryPoint = "MessageBoxW", CharSet = CharSet.Unicode, ExactSpelling = true)]
    private static extern int MessageBox(nint window, string text, string caption, uint type);
}
#endif
