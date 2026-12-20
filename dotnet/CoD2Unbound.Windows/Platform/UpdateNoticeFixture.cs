using CoD2Unbound.Core;

namespace CoD2Unbound.Windows.Platform;

/// Fixture builds only: the record the version before would have left, so Home's "Updated to …" line and Settings ›
/// Updates can be pictured without a real update. COD2_UNBOUND_TEST_UPDATE_INSTALLED is the version before (older than
/// this build's release number, which the record names as the new version), then
/// optional ids of hosted servers the update stopped, separated by colons (they must be in the home's Hosting
/// list). The launcher then reads and removes the record as it does after a real update. Public builds compile the
/// empty half.
internal static class UpdateNoticeFixture
{
#if UPDATE_FIXTURES
    internal static async Task PrepareAsync(ISettingsFolder folder, string version)
    {
        if (!WindowsLauncherSession.HasFixtureHome ||
            Environment.GetEnvironmentVariable("COD2_UNBOUND_TEST_UPDATE_INSTALLED") is not { Length: > 0 } value)
            return;
        string[] parts = value.Split(':');
        var record = new UpdateInstalledRecord(parts[0], version.Split('+')[0], [.. parts.Skip(1)]);
        await folder.WriteAsync(UpdateInstalledRecord.FileName, [.. record.Serialize()], default);
        StartupTrace.Mark($"update notice fixture from={parts[0]} stopped={parts.Length - 1}");
    }
#else
    internal static Task PrepareAsync(ISettingsFolder folder, string version) => Task.CompletedTask;
#endif
}
