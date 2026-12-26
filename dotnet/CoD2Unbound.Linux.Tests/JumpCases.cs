using System.Globalization;
using CoD2Unbound.Core;

namespace CoD2Unbound.Linux.Tests;

internal static class JumpCases
{
    internal static void Run()
    {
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

    private static void Require(bool condition)
    {
        if (!condition) throw new InvalidOperationException("Unexpected Jump to result or selection.");
    }
}
