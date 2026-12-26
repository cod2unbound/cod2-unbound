using CoD2Unbound.Core;
using System.Runtime.InteropServices;
using static Gtk;

namespace CoD2Unbound.Linux;

internal sealed partial class Window
{
    readonly LinuxJumpSelection jump = new();
    nint jumpHolder, jumpList;
    List<Delegate> jumpHandlers = [];
    [DllImport("libgtk-3.so.0")] static extern void gtk_editable_set_position(nint entry, int where);

    nint JumpPanel()
    {
        var studio = OpenStudio();
        bool settings = launcher.Desktop.Page == LinuxPage.Configs && studio.State.Current != null && installedProfiles == null;
        var catalog = configCatalog.Value;
        var model = configModel ??= new(catalog, studio.Dialect == ConfigDialect.Stock ?
            ConfigCatalogMode.Stock : ConfigCatalogMode.Cod2x, System.Globalization.CultureInfo.CurrentCulture);
        var choices = settings ? LinuxJump.Loadout(catalog, model, Supported).ToArray() :
            LinuxJump.Settings().Concat(studio.State.Profiles.IsEmpty ? [] : LinuxJump.Bindings(catalog, studio.Dialect)).ToArray();
        void Search(bool preserve)
        {
            var results = settings ? JumpIndex.Search(choices, jumpText, true) :
                launcher.Desktop.Search(jumpText, launcher.Servers.Library, studio.State.Profiles, choices, Enabled);
            jump.Update(results, preserve);
            ShowResults();
        }

        jumpHolder = Stack();
        jumpList = 0;
        jumpBox = Entry(jumpText, settings ? "Setting or console name" : "Servers, loadouts, settings and actions",
            value => { jumpText = value; Search(false); });
        On(jumpBox, "activate", (Click)((_, _) => { if (jump.Selected is { } target) Queue(() => OpenJump(target)); }));
        Search(true);
        return Card(Row(Text("Jump to…", "heading"), Space(), Button("Cancel", () => Execute(ShellCommand.Jump))),
            jumpBox, jumpHolder, Text("↑ ↓  Move     Enter  Open     Esc  Cancel", "muted"));
    }

    // Replace just the result rows. Keep the text field, insertion point and
    // input method alive as the query changes.
    void ShowResults()
    {
        if (jumpList != 0) gtk_widget_destroy(jumpList);
        jumpHandlers.Clear();
        var rows = new List<nint>();
        if (jump.Results.IsEmpty) rows.Add(Text("No results.", "muted"));
        int first = Math.Max(0, Math.Min(jump.Index - 3, jump.Results.Length - 8));
        foreach (var target in jump.Results.Skip(first).Take(8))
        {
            bool selected = target == jump.Selected;
            var button = Widget(gtk_button_new_with_label(target.Title), selected ? "selected" : "quiet");
            Click click = (_, _) => Queue(() => OpenJump(target));
            jumpHandlers.Add(click);
            g_signal_connect_data(button, "clicked", Marshal.GetFunctionPointerForDelegate(click), 0, 0, 0);
            rows.Add(Row(button, Space(), Text(target.Detail, "muted"), Text(target.Keys, "code")));
        }
        if (!jump.Results.IsEmpty) rows.Add(Text($"{jump.Index + 1} of {jump.Results.Length}", "muted"));
        jumpList = Box(true, 5, [.. rows]);
        gtk_box_pack_start(jumpHolder, jumpList, false, false, 0);
        gtk_widget_show_all(jumpHolder);
    }

    async Task OpenJump(JumpTarget target)
    {
        if (!jumpOpen || !jump.Results.Contains(target)) return;
        if (target.Group is JumpGroup.Bindings or JumpGroup.ConfigSettings or JumpGroup.Loadouts &&
            !await LeaveAdvancedBindsAsync()) return;
        jumpOpen = false;
        switch (target.Group)
        {
            case JumpGroup.Servers:
                ServerScopeChanged(ServerScope.All);
                serverSelection = target.Id;
                Navigate(LinuxPage.Servers);
                if (ServerAllowed(target.Id)) await ServerJoinAsync(target.Id);
                break;
            case JumpGroup.Loadouts:
                OpenStudio().Focus(target.Id);
                configTab = configOffset = 0;
                configModel = null;
                Navigate(LinuxPage.Configs);
                break;
            case JumpGroup.Settings:
                if (target.Id == "About") aboutSection = AboutSection.Overview;
                await SettingsPaneAsync(LinuxSettingsSession.Panes.IndexOf(target.Id));
                Navigate(LinuxPage.Settings);
                break;
            case JumpGroup.Bindings:
                await ReadBindingsAsync(OpenStudio().Dialect);
                bindingQuery = bindingSearch = target.Id;
                bindingVisual = advancedOpen = false;
                configOffset = 0;
                configTab = 4;
                Navigate(LinuxPage.Configs);
                break;
            case JumpGroup.ConfigSettings:
                configTab = 1;
                configOffset = 0;
                configQuery = configSearch = target.Id;
                expertFilter = ConfigExpertFilter.Group;
                Navigate(LinuxPage.Configs);
                break;
            case JumpGroup.Actions:
                var command = Enum.Parse<ShellCommand>(target.Id);
                if (Enabled(command)) await Execute(command);
                break;
        }
    }
}
