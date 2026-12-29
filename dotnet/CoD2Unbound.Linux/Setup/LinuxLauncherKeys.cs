using CoD2Unbound.Core;

namespace CoD2Unbound.Linux;

internal sealed partial class LinuxLauncherSession
{
    // Core holds the pending value until Ready. Keep only the original presence
    // flag here so returning to the key page can discard a proposed replacement.
    private WeakReference<SetupSession>? keyDraft;
    private bool hadKey;
    internal bool HasKeyDraft => keyDraft is not null && keyDraft.TryGetTarget(out var setup) && setup == Setup && !Ready;
    internal bool DraftReplacesKey => HasKeyDraft && hadKey;

    internal async Task<bool> ReviewKeyAsync(string input, CancellationToken token = default)
    {
        var setup = Setup;
        if (setup.Step != SetupStep.Key || !setup.KeyReady(input)) return false;
        bool changing = !setup.HasStoredKey || setup.ReplacingKey;
        bool original = HasKeyDraft ? hadKey : setup.HasStoredKey;
        if (!await setup.ContinueAsync(input, token)) return false;
        if (changing)
        {
            hadKey = original;
            keyDraft = new(setup);
        }
        return true;
    }

    internal void DiscardKeyDraft()
    {
        if (Setup.Step != SetupStep.Key || !HasKeyDraft) return;
        // A fresh deferred review abandons Core's pending value without
        // touching the private store or changing the selected folder.
        Setup = new(files, paths.Config, credentials, Setup.DataPath, hadKey, canCancel: Setup.CanCancel,
            step: SetupStep.Key, deferWrites: true, look: files.Look, inOwnFolder: OwnFolder,
            hasReportService: Setup.Steps.Contains(SetupStep.CrashReports),
            hasUsageService: Setup.Steps.Contains(SetupStep.UsageData),
            unfinishedSteam: LinuxGameDiscovery.SteamDownloadUnfinished);
        keyDraft = null;
    }

    internal Task<bool> ReplaceKeyAsync(string key, CancellationToken token = default) =>
        CdKey.IsValid(key) ? ChangeKeyAsync(CdKey.Normalize(key), token) : Task.FromResult(false);

    internal Task<bool> RemoveKeyAsync(bool confirmed, CancellationToken token = default) =>
        confirmed && Setup.HasStoredKey ? ChangeKeyAsync(null, token) : Task.FromResult(false);

    private async Task<bool> ChangeKeyAsync(string? value, CancellationToken token)
    {
        var current = Setup;
        if (!Ready) return false;
        await using var launch = await LinuxGameSession.OpenLeaseAsync(Home, ".launcher-start.lock", token);
        if (!Ready || Setup != current || Game.State.Running || Running()) return false;
        var updated = new SetupSession(files, paths.Config, credentials, current.DataPath, value is not null,
            step: SetupStep.Complete, initialDataIsRemembered: true,
            unfinishedSteam: LinuxGameDiscovery.SteamDownloadUnfinished);
        if (updated.Step != SetupStep.Complete) return false;
        await credentials.WriteAsync(SetupSession.KeySecret, value, token);
        Setup = updated;
        return true;
    }
}
