using CoD2Unbound.Core;

namespace CoD2Unbound.Linux;

internal sealed partial class Window
{
    WindowsProfileDiscovery? installedProfiles;
    (ConfigImportSession Session, string Label)? installedReview;

    async Task PickInstalledAsync()
    {
        if (await dialogs.PickFolderAsync("Choose a game, players or profile folder") is { } folder)
            await BrowseInstalledAsync(folder);
    }

    async Task BrowseInstalledAsync(string folder)
    {
        if (ConfigImportLoader.IsCredentialFile(folder))
        {
            Notice("Choose a game, players or profile folder.");
            return;
        }
        installedProfiles = await FindInstalledProfilesAsync(folder);
        installedReview = null;
        configImportOffset = 0;
    }

    static async Task<WindowsProfileDiscovery> FindInstalledProfilesAsync(string folder)
    {
        if (ConfigImportLoader.IsCredentialFile(folder)) return new([], false, 0);
        var found = await LinuxInstalledProfiles.BrowseAsync(folder);
        return found with
        {
            Profiles = [.. found.Profiles.Where(profile =>
                !ConfigImportLoader.IsCredentialFile(profile.ConfigPath) &&
                !profile.ConfigPath.Any(char.IsControl)).OrderBy(profile => profile.IsBackup)]
        };
    }

    Task CloseInstalledAsync()
    {
        installedProfiles = null;
        installedReview = null;
        configImportOffset = 0;
        return Task.CompletedTask;
    }

    nint InstalledProfilesPage(ConfigStudioSession studio, WindowsProfileDiscovery found)
    {
        if (installedReview is { } review && review.Session.Dialect == studio.Dialect)
            return ConfigReview(studio, review.Session, review.Label);
        installedReview = null;

        List<nint> body = [Row(Text("Import a profile", "title"), Space(),
            Button("Choose Another Folder…", PickInstalledAsync), Button("Cancel", CloseInstalledAsync, "quiet")),
            Text("Review a profile or backup before importing it as a new loadout. The original files stay unchanged.")];
        if (found.Truncated) body.Add(Text("Search stopped early. Choose a specific profile folder to narrow the search.", "warning"));
        if (found.UnreadableDirectories > 0) body.Add(Text("Some folders or files couldn’t be read. Check access and try again.", "warning"));
        if (studio.IsReadOnly) body.Add(Text(ConfigProfileException.ReadOnlyWhilePlaying, "warning"));
        if (found.Profiles.IsEmpty)
            body.Add(Text("No profiles found. Choose a folder with config_mp.cfg or a backup.", "muted"));
        else if (found.Profiles.Length > 8)
            body.Add(ConfigPages(found.Profiles.Length, true));
        else configImportOffset = 0;

        foreach (var profile in found.Profiles.Skip(configImportOffset).Take(8))
        {
            string kind = profile.IsBackup ? "Backup" : profile.IsActive ? "Active profile" : "Profile";
            string relative = Path.GetRelativePath(profile.PlayersPath, profile.ConfigPath);
            string label = $"{kind}  ·  {PlayerReport.Clean(GameSessionLog.Filter(relative, [], ""))}";
            body.Add(Row(Text(label), Space(), Button(profile.IsBackup ? "Review Backup" : "Review Profile",
                () => ReviewInstalledAsync(studio, profile, label), enabled: !studio.IsReadOnly)));
        }
        return Stack([.. body]);
    }

    static ConfigImportInput.Folder? ProfileImportSource(WindowsProfileCandidate profile)
    {
        // Keep backups out of file activation. Config references resolve only beside the chosen file.
        string? directory = Path.GetDirectoryName(profile.ConfigPath);
        if (!Uri.TryCreate(directory, UriKind.Absolute, out var root) || !root.IsFile ||
            root.Host.Length != 0 || root.LocalPath != directory || ConfigImportLoader.IsCredentialFile(profile.ConfigPath))
            return null;
        return new(root, Path.GetFileName(profile.ConfigPath));
    }

    async Task ReviewInstalledAsync(ConfigStudioSession studio, WindowsProfileCandidate profile, string label)
    {
        if (studio.IsReadOnly)
        {
            Notice(ConfigProfileException.ReadOnlyWhilePlaying);
            return;
        }
        if (ProfileImportSource(profile) is not {} source)
        {
            Notice("Choose a local profile folder.");
            return;
        }
        string name = PlayerReport.Clean(GameSessionLog.Filter(profile.Name, [], "")).Trim();
        if (name.Length == 0) name = "Imported profile";
        if (profile.IsBackup) name += " backup";
        var existing = studio.State.Profiles.Select(item => item.DisplayName);
        if (LoadoutName.Problem(name, existing, false) is not null) name = LoadoutName.CopyOf(name, existing);
        try
        {
            var review = await LinuxConfigImportFiles.ReviewAsync(source, studio.Dialect, name);
            installedReview = (review, label);
            configImportOffset = 0;
        }
        catch (ConfigImportException error)
        {
            Notice(error.Message);
        }
    }
}
