using CoD2Unbound.Core;

namespace CoD2Unbound.Linux.Tests;

internal static class ShortcutCases
{
    internal static void Run()
    {
        static void Expect(ShellCommand? expected, string key, bool ctrl = false, bool shift = false,
            bool alt = false, bool editing = false, bool menu = false, bool available = true)
        {
            if (LinuxShortcuts.Resolve(key, ctrl, shift, alt, editing, menu, _ => available) != expected)
                throw new InvalidOperationException($"Unexpected shortcut for {key}.");
        }
        Expect(ShellCommand.Launch, "Return", ctrl: true, editing: true);
        Expect(ShellCommand.RejoinLastServer, "KP_Enter", ctrl: true, shift: true);
        Expect(null, "KP_Enter", ctrl: true, shift: true, alt: true);
        Expect(null, "Ctrl+Enter");
        Expect(null, "Return", editing: true);
        Expect(null, "Delete", editing: true);
        Expect(null, "c", ctrl: true, editing: true);
        Expect(null, "z", ctrl: true, editing: true);
        Expect(null, "d", alt: true);
        Expect(ShellCommand.DeleteHostedServer, "d", alt: true, menu: true);
        Expect(ShellCommand.RevealHostedServer, "F", alt: true, menu: true);
        Expect(null, "f", alt: true, menu: true, available: false);
        Expect(null, "Enter", ctrl: true, menu: true);
        Expect(ShellCommand.ContextMenu, "Menu");
        Expect(ShellCommand.ContextMenu, "F10", shift: true);
        Expect(ShellCommand.ShortcutHelp, "slash", ctrl: true);
        Expect(ShellCommand.Settings, "comma", ctrl: true);
        Expect(ShellCommand.Jump, "k", ctrl: true);
        Expect(ShellCommand.ToggleSidebar, "S", ctrl: true, shift: true);
        Expect(ShellCommand.RefreshServers, "F5");
        Expect(null, "F5", available: false);
        var pages = new[] { LinuxPage.Home, LinuxPage.Servers, LinuxPage.Library, LinuxPage.Configs };
        for (int i = 0; i < pages.Length; i++)
        {
            var command = LinuxShortcuts.Resolve((i + 1).ToString(), true, false, false, false, false, _ => true);
            if (!command.HasValue || LinuxShortcuts.Page(command.Value) != pages[i])
                throw new InvalidOperationException("Wrong sidebar page.");
        }
        Console.WriteLine("PASS: launcher keyboard shortcuts, editor focus and hosted menu");
    }
}
