using CoD2Unbound.Core;

namespace CoD2Unbound.Linux;

// The window translates key symbols to their Latin names. Use the same chord table
// for the help page and dispatch. Page commands are enabled by the focused view.
internal static class LinuxShortcuts
{
    private static readonly Dictionary<string, ShellCommand> Commands = LauncherShortcuts.All
        .SelectMany(shortcut => shortcut.Chords.Select(chord => (Chord: chord, shortcut.Command)))
        .Where(item => !item.Chord.Contains(", then ", StringComparison.Ordinal))
        .ToDictionary(item => item.Chord, item => item.Command, StringComparer.OrdinalIgnoreCase);

    internal static LinuxPage? Page(ShellCommand command) => command switch
    {
        ShellCommand.Home => LinuxPage.Home,
        ShellCommand.Servers => LinuxPage.Servers,
        ShellCommand.Library => LinuxPage.Library,
        ShellCommand.Configs => LinuxPage.Configs,
        ShellCommand.Settings => LinuxPage.Settings,
        _ => null
    };

    internal static ShellCommand? Resolve(string symbol, bool control, bool shift, bool alt, bool editing,
        bool inHostedMenu, Func<ShellCommand, bool> enabled)
    {
        string key = symbol switch
        {
            "Return" or "KP_Enter" => "Enter",
            "comma" => ",",
            "slash" => "/",
            "Menu" => "Menu key",
            _ => symbol
        };
        if (key.Contains('+') || key.Length == 0) return null;
        var chord = (control ? "Ctrl+" : "") + (shift ? "Shift+" : "") + (alt ? "Alt+" : "") + key;
        ShellCommand action;
        if (inHostedMenu)
        {
            // Alt+D and Alt+F are mnemonic keys only inside the server menu.
            if (control || shift || !alt) return null;
            if (key.Equals("d", StringComparison.OrdinalIgnoreCase)) action = ShellCommand.DeleteHostedServer;
            else if (key.Equals("f", StringComparison.OrdinalIgnoreCase)) action = ShellCommand.RevealHostedServer;
            else return null;
        }
        else if (!Commands.TryGetValue(chord, out action)) return null;

        if (editing && action is ShellCommand.Open or ShellCommand.PreviewMedia or ShellCommand.Delete
            or ShellCommand.Rename or ShellCommand.Undo or ShellCommand.CopyFile or ShellCommand.Paste
            or ShellCommand.ContextMenu or ShellCommand.Favorite)
            return null;
        return enabled(action) ? action : null;
    }
}
