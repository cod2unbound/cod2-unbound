using System.Collections.Immutable;
using CoD2Unbound.Core;

namespace CoD2Unbound.Linux;

// The loadout search is scoped to the open document. The main search uses only
// local choices and the existing server list, even when the network is available.
internal static class LinuxJump
{
    internal static JumpTarget Server(GameServer server)
    {
        var target = JumpIndex.Server(server);
        return target with { SearchName = $"{target.SearchName} {server.Address}" };
    }

    // Keep the most useful actions first for an empty query. The palette also
    // includes commands with no key chord and commands local to the current page.
    private static readonly (ShellCommand Command, string Title)[] Menu =
    [
        (ShellCommand.Connect, "Connect to Address…"),
        (ShellCommand.RefreshServers, "Refresh Server List"),
        (ShellCommand.Launch, "Launch"),
        (ShellCommand.RejoinLastServer, "Rejoin Last Server"),
        (ShellCommand.JoinSelectedServer, "Join Selected Server"),
        (ShellCommand.Import, "Import Config…"),
        (ShellCommand.Paste, "Paste Config"),
        (ShellCommand.Home, "Home"),
        (ShellCommand.Servers, "Servers"),
        (ShellCommand.Library, "Library"),
        (ShellCommand.Configs, "Configs"),
        (ShellCommand.Settings, "Settings…"),
        (ShellCommand.Checkup, "Run Check-up"),
        (ShellCommand.History, "Show History"),
        (ShellCommand.GameDataFolder, "Show Game Data in Files"),
        (ShellCommand.MyFilesFolder, "Show My Files"),
        (ShellCommand.LogsFolder, "Show Logs in Files"),
        (ShellCommand.CheckUpdates, "Check for Updates…"),
        (ShellCommand.ShortcutHelp, "Keyboard Shortcuts"),
        (ShellCommand.ReleaseNotes, "What's New"),
        (ShellCommand.ReportProblem, "Report a Problem…"),
        (ShellCommand.ClearRecent, "Clear Recent Servers")
    ];

    internal static IEnumerable<JumpTarget> Actions(Func<ShellCommand, bool> enabled, bool running, bool quitting)
    {
        foreach (var (command, title) in Menu)
            if (enabled(command))
                yield return new(JumpGroup.Actions, command.ToString(), title,
                    SearchName: command == ShellCommand.ReleaseNotes ? "Release Notes" : "", Keys: LauncherShortcuts.Keys(command));
        foreach (var target in JumpIndex.GameActions(running, quitting))
            if (target.Enabled && enabled(Enum.Parse<ShellCommand>(target.Id))) yield return target;
        foreach (var target in HostingActions(enabled)) yield return target;
        foreach (var item in LauncherShortcuts.All)
            if (item.Command is ShellCommand.ToggleSidebar or ShellCommand.FilterServers or ShellCommand.Favorite or
                ShellCommand.CopyAddress or ShellCommand.FullScreen or ShellCommand.Help or ShellCommand.Close &&
                enabled(item.Command))
                yield return new(JumpGroup.Actions, item.Command.ToString(), item.Title, Keys: item.Keys);
    }

    internal static IEnumerable<JumpTarget> HostingActions(Func<ShellCommand, bool> enabled)
    {
        foreach (var target in JumpIndex.HostingActions(enabled))
            if (target.Enabled)
                yield return target.Id == nameof(ShellCommand.RevealHostedServer)
                    ? target with { Title = "Show Server Folder in Files" } : target;
    }

    internal static IEnumerable<JumpTarget> Settings()
    {
        foreach (var pane in LinuxSettingsSession.Panes)
        {
            string[] rows = pane switch
            {
                "General" => ["Game version", "Hide CoD2 Unbound while the game is running", "Appearance",
                    "Refresh the server list when Servers opens"],
                "Display" => ["Mode", "Graphics", "Native resolution", "Vertical sync", "Refresh Displays", "Restore Defaults"],
                "Game Data" => ["Change Folder…", "Set Up Again…", "Verify Game Files", "CD key", Cod2xMenuSession.Title, "Loadouts, demos and screenshots",
                    "Server Downloads…", "Game versions installed"],
                "Privacy" => ["Match summaries", "Delete Match Summaries…", "CoD2 Unbound crash reports and usage data",
                    "Send CoD2x crash reports to the CoD2x project"],
                "Updates" => ["Check for updates automatically", "What's New"],
                "Advanced" => ["Extra launch options", "Local game logs", "Show dismissed warnings again", "Reset Warnings", "Reset Settings…"],
                "About" => ["Acknowledgements", "Review Problem Report…", "Help"],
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
