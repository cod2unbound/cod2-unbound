using System.Collections.Immutable;
using System.ComponentModel;
using System.Diagnostics;
using CoD2Unbound.Core;

namespace CoD2Unbound.Windows.Platform;

internal sealed class WindowsEngineInventory(string installRoot, IGameFiles files)
{
    internal ImmutableArray<GameBinary> Installed =>
        [.. from edition in Enum.GetValues<GameEdition>()
            from role in Enum.GetValues<EngineRole>()
            let folder = edition == GameEdition.Cod2x ? "cod2x" : "original"
            let name = role == EngineRole.Client ? "cod2_win32.exe" : "cod2_win32_ded.exe"
            let relative = folder + "/" + name
            where files.IsRegularFile(installRoot, relative)
            select new GameBinary(edition, role, WindowsFiles.Under(installRoot, relative))];

    internal bool CampaignRunning()
    {
        // The controller can hold the save between missions without a client.
        string[] programs = ["launcher/Campaign/campaign_client.exe", "launcher/Campaign/campaign/campaign.exe"];
        var paths = programs.Where(relative => files.IsRegularFile(installRoot, relative))
            .Select(relative => WindowsFiles.Under(installRoot, relative)).ToHashSet(StringComparer.OrdinalIgnoreCase);
        return !FindImages(paths, default).IsEmpty;
    }

    internal ImmutableArray<GameProcessIdentity> FindRunning(EngineRole? role, CancellationToken cancellationToken)
    {
        var paths = Installed.Where(binary => role is null || binary.Role == role)
            .Select(binary => binary.Path).ToHashSet(StringComparer.OrdinalIgnoreCase);
        return FindImages(paths, cancellationToken);
    }

    private static ImmutableArray<GameProcessIdentity> FindImages(HashSet<string> paths, CancellationToken cancellationToken)
    {
        var identities = ImmutableArray.CreateBuilder<GameProcessIdentity>();
        foreach (string name in paths.Select(path => Path.GetFileNameWithoutExtension(path)).Distinct(StringComparer.OrdinalIgnoreCase))
        {
            foreach (var process in Process.GetProcessesByName(name))
            {
                using (process)
                {
                    cancellationToken.ThrowIfCancellationRequested();
                    try
                    {
                        if (!process.HasExited && process.MainModule?.FileName is { } image && paths.Contains(image))
                            identities.Add(new(process.Id, WindowsEngineProcess.CreationTime(process.SafeHandle)));
                    }
                    catch (Exception error) when (error is InvalidOperationException or Win32Exception or IOException) { }
                }
            }
        }
        return identities.ToImmutable();
    }
}
