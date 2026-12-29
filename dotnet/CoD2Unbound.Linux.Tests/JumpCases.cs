using System.Globalization;
using System.Collections.Immutable;
using CoD2Unbound.Core;

namespace CoD2Unbound.Linux.Tests;

internal static class JumpCases
{
    internal static void Run()
    {
        MenuActions();
        var catalog = ConfigCatalog.LoadBundled();
        foreach (var dialect in new[] { ConfigDialect.Stock, ConfigDialect.Cod2x })
        {
            var mode = dialect == ConfigDialect.Stock ? ConfigCatalogMode.Stock : ConfigCatalogMode.Cod2x;
            var model = new ConfigStudioModel(catalog, mode, CultureInfo.InvariantCulture);
            var results = LinuxJump.Loadout(catalog, model, spec => spec.Name != "m_filter").ToArray();
            Require(JumpIndex.Search(results, "m_filter", true).IsEmpty);
            Require(JumpIndex.Search(results, "sensitivity", true).First().Id == "sensitivity");
            Require(JumpIndex.Search(results, "", true).Length == 8);
            Require(JumpIndex.Search(results, "sensitivity").IsEmpty);
            var forward = JumpIndex.Search(LinuxJump.Bindings(catalog, dialect), "+forward").First();
            Require(forward.Group == JumpGroup.Bindings && forward.Id == "+forward");
        }

        var selection = new LinuxJumpSelection();
        var rows = JumpIndex.Search(LinuxJump.Settings(), "match");
        Require(rows.Length == 2 && rows.All(item => item.Id == "Privacy"));
        selection.Update(rows);
        selection.Move(false);
        Require(selection.Index == 0);
        selection.Move(true);
        selection.Move(true);
        Require(selection.Index == 1);
        selection.Update([rows[1], rows[0]], preserve: true);
        Require(selection.Index == 0 && selection.Selected == rows[1]);
        var server = new JumpTarget(JumpGroup.Servers, "localhost:28960", "Local");
        selection.Update([server]);
        selection.Update([rows[0], server with { Title = "Practice" }], preserve: true);
        Require(selection.Selected?.Title == "Practice");
        selection.Update([rows[0], server]);
        Require(selection.Index == 0);
        selection.Update([]);
        selection.Move(true);
        Require(selection.Selected is null && selection.Index == -1);
        Console.WriteLine("PASS: Jump to panes, bindings and loadout settings, keyboard navigation and selection after refresh");
    }

    static void MenuActions()
    {
        var actions = LinuxJump.Actions(_ => true, running: true, quitting: false).ToArray();
        Require(actions.DistinctBy(target => target.Id).Count() == actions.Length);
        Require(actions.All(target => target.Enabled && !target.Title.Contains("File Explorer", StringComparison.Ordinal)));
        foreach (var (query, expected) in new[]
        {
            ("paste config", ShellCommand.Paste), ("check-up", ShellCommand.Checkup),
            ("show history", ShellCommand.History), ("game data", ShellCommand.GameDataFolder),
            ("my files", ShellCommand.MyFilesFolder), ("show logs", ShellCommand.LogsFolder),
            ("check updates", ShellCommand.CheckUpdates), ("release notes", ShellCommand.ReleaseNotes),
            ("what's new", ShellCommand.ReleaseNotes),
            ("a problem", ShellCommand.ReportProblem), ("clear recent", ShellCommand.ClearRecent),
            ("join selected", ShellCommand.JoinSelectedServer), ("close game", ShellCommand.CloseGame),
            ("hosting delete", ShellCommand.DeleteHostedServer), ("hosting retry", ShellCommand.RetryHostedExport)
        })
            Require(JumpIndex.Search(actions, query).First().Id == expected.ToString());
        Require(!LinuxJump.Actions(_ => false, true, false).Any());
        Require(!LinuxJump.Actions(c => c == ShellCommand.CloseGame, true, true).Any());
        Require(!LinuxJump.HostingActions(c => c == ShellCommand.Launch).Any());
        Require(LinuxJump.HostingActions(c => c == ShellCommand.ExportHostedServer).Single().Keys == "Alt+X");
        Require(LinuxJump.Actions(c => c == ShellCommand.Paste, false, false).Single().Keys == "Ctrl+Shift+V");
        var server = LinuxJump.Server(new("127.0.0.1:29999",
            ImmutableDictionary<string, string>.Empty.Add("sv_hostname", "Practice"), 10, []));
        Require(JumpIndex.Search([server], "Practice 29999").Single().Title == "Practice");
        Require(JumpIndex.Search(LinuxJump.Settings(), "vertical sync").Single().Id == "Display");
        Require(JumpIndex.Search(LinuxJump.Settings(), "cod2x reports").Single().Id == "Privacy");
        Require(LinuxActivation.Paste(null) is LinuxActivation.Invalid);
        Require(LinuxActivation.Paste(" \n\t") is LinuxActivation.Invalid);
        Require(LinuxActivation.Paste(new string('x', 65_536)) is LinuxActivation.Invalid);
        Require(LinuxActivation.Paste("seta name Ω") is LinuxActivation.Invalid);
        Require(LinuxActivation.Paste("seta sensitivity 2").ToString() == nameof(LinuxActivation.Pasted));
        Console.WriteLine("PASS: Jump action availability, hosting commands, server address search and paste boundaries");
    }

    private static void Require(bool condition)
    {
        if (!condition) throw new InvalidOperationException("Unexpected Jump to result or selection.");
    }
}
