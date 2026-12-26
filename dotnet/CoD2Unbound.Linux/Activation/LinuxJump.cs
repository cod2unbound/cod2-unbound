using System.Collections.Immutable;
using CoD2Unbound.Core;

namespace CoD2Unbound.Linux;

// The loadout search is scoped to the open document. The main search uses only
// local choices and the existing server list, even when the network is available.
internal static class LinuxJump
{
    internal static IEnumerable<JumpTarget> Settings()
    {
        foreach (var pane in LinuxSettingsSession.Panes)
        {
            string[] rows = pane switch
            {
                "General" => ["Game version", "Hide CoD2 Unbound while the game is running", "Appearance",
                    "Refresh the server list when Servers opens"],
                "Display" => ["Mode", "Graphics", "Native resolution", "Refresh Displays", "Restore Defaults"],
                "Game Data" => ["Change Folder…", "Set Up Again…", "Verify Game Files", "Loadouts, demos and screenshots",
                    "Server Downloads…", "Game versions installed"],
                "Privacy" => ["Match summaries", "Delete Match Summaries…", "Crash reports and usage data"],
                "Updates" => ["Check for updates automatically", "What’s New"],
                "Advanced" => ["Extra launch options", "Local game logs", "Reset Warnings", "Reset Settings…"],
                "About" => ["Acknowledgements", "Report a Problem", "Keyboard Shortcuts"],
                _ => []
            };
            foreach (string title in rows.Prepend(pane))
                yield return new(JumpGroup.Settings, pane, title, $"Settings › {pane}");
        }
    }

    internal static IEnumerable<JumpTarget> Bindings(ConfigCatalog catalog, ConfigDialect dialect)
    {
        var mode = dialect == ConfigDialect.Stock ? ConfigCatalogMode.Stock : ConfigCatalogMode.Cod2x;
        var bindings = ConfigBindingDetails.ForWindows(new ConfigDocument([], dialect), catalog, mode);
        return bindings.Actions.Select(action => new JumpTarget(JumpGroup.Bindings, action.Name, action.Title,
            "Configs › Binds", action.Name));
    }

    internal static IEnumerable<JumpTarget> Loadout(ConfigCatalog catalog, ConfigStudioModel model,
        Func<ConfigSettingSpec, bool> visible)
    {
        var titles = catalog.Groups.ToDictionary(group => group.Id, group => group.Title);
        return model.Specs.Where(visible).OrderByDescending(spec => spec.Setting.Guided)
            .Select(spec => new JumpTarget(JumpGroup.ConfigSettings, spec.Name, spec.Title,
                $"{spec.Name} · {titles[spec.Setting.Group]}", spec.Name));
    }
}

internal sealed class LinuxJumpSelection
{
    internal ImmutableArray<JumpTarget> Results { get; private set; } = [];
    internal int Index { get; private set; } = -1;
    internal JumpTarget? Selected => Index < 0 ? null : Results[Index];

    // Refreshes can change the order, player counts and titles while the field
    // has focus. A new search, in contrast, starts on the highest ranked result.
    internal void Update(ImmutableArray<JumpTarget> results, bool preserve = false)
    {
        var previous = preserve ? Selected : null;
        Results = results;
        Index = results.IsEmpty ? -1 : 0;
        if (previous is null) return;
        for (int i = 0; i < results.Length; ++i)
        {
            var row = results[i];
            if (row.Group == previous.Group && row.Id == previous.Id &&
                (row.Group != JumpGroup.Settings || row.Title == previous.Title))
            {
                Index = i;
                break;
            }
        }
    }

    internal void Move(bool down)
    {
        if (!Results.IsEmpty)
            Index = Math.Clamp(Index + (down ? 1 : -1), 0, Results.Length - 1);
    }
}
