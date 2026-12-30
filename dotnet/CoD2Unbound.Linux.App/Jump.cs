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
        bool settings = ShowsLoadout;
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
        var panel = Card(Row(Icon("search"), Text("Jump to…", "heading"), Space(),
            Button("Cancel", () => Execute(ShellCommand.Jump), "quiet")),
            jumpBox, jumpHolder, Separator(), Text("↑ ↓  Move     Enter  Open     Esc  Cancel", "muted"));
        gtk_widget_set_size_request(panel, 620, -1);
        gtk_widget_set_halign(panel, 3);
        gtk_widget_set_margin_top(panel, 52);
        return panel;
    }

    // Replace just the result rows. Keep the text field, insertion point and
    // input method alive as the query changes.
    void ShowResults()
    {
        if (jumpList != 0) gtk_widget_destroy(jumpList);
        jumpHandlers.Clear();
        var rows = new List<nint>();
        if (jump.Results.IsEmpty) rows.Add(Empty("search", "No results.", "Try another name or command."));
        int first = Math.Max(0, Math.Min(jump.Index - 3, jump.Results.Length - 8));
        foreach (var target in jump.Results.Skip(first).Take(8))
        {
            bool selected = target == jump.Selected;
            var button = Widget(gtk_button_new_with_label(target.Title), selected ? "selected" : "quiet");
            WithSymbol(button, target.Group switch
            {
                JumpGroup.Servers => "radio",
                JumpGroup.Bindings => "keyboard",
                JumpGroup.Loadouts => "layers",
                JumpGroup.ConfigSettings => "sliders-horizontal",
                JumpGroup.Settings => ActionSymbol(target.Title) ?? "settings",
                _ => ActionSymbol(target.Title) ?? "arrow-right"
            });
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
                installedProfiles = null;
                OpenStudio().Focus(target.Id);
                configTab = configOffset = 0;
                configModel = null;
                Navigate(LinuxPage.Configs);
                break;
            case JumpGroup.Settings:
                await SettingsPaneAsync(LinuxSettingsSession.Panes.IndexOf(target.Id));
                if (target.Id == "About")
                {
                    aboutSection = target.Title switch
                    {
                        "Acknowledgements" => AboutSection.Credits,
                        "Help" => AboutSection.Help,
                        _ => AboutSection.Overview
                    };
                    settingsReportOpen = target.Title == "Review Problem Report…";
                    if (aboutSection == AboutSection.Credits) await SelectCredit(0);
                }
                Navigate(LinuxPage.Settings);
                break;
            case JumpGroup.Bindings:
                installedProfiles = null;
                await ReadBindingsAsync(OpenStudio().Dialect);
                bindingQuery = bindingSearch = target.Id;
                bindingVisual = advancedOpen = false;
                configOffset = 0;
                configTab = 4;
                focusSearch = true;
                Navigate(LinuxPage.Configs);
                break;
            case JumpGroup.ConfigSettings:
                configTab = 1;
                configOffset = 0;
                configQuery = configSearch = target.Id;
                expertFilter = ConfigExpertFilter.Group;
                expertDifferences = false;
                focusSearch = true;
                Navigate(LinuxPage.Configs);
                break;
            case JumpGroup.Actions:
                var command = Enum.Parse<ShellCommand>(target.Id);
                if (Enabled(command)) await Execute(command);
                break;
        }
    }

    bool ShowsLoadout => launcher.Desktop.Page == LinuxPage.Configs && configStudio?.State.Current is not null &&
        configTab != DirectoryTab && installedProfiles is null && failedSetting is null;

    async Task FindInLoadoutAsync()
    {
        if (!ShowsLoadout) return;
        if (configTab == 4)
        {
            if (!await LeaveAdvancedBindsAsync()) return;
            advancedOpen = bindingVisual = false;
            await ReadBindingsAsync(OpenStudio().Dialect);
        }
        else configTab = 1;
        configOffset = 0;
        focusSearch = true;
    }

    async Task OpenLoadoutToolAsync(ShellCommand action)
    {
        if (!await LeaveAdvancedBindsAsync()) return;
        var studio = OpenStudio();
        if (studio.State.Current is null) { Notice("Choose a loadout first."); return; }
        installedProfiles = null;
        configOffset = 0;
        if (action == ShellCommand.History)
        {
            await ReadBindingsAsync(studio.Dialect);
            configTab = 2;
        }
        else
        {
            checkupMatchId = null;
            await ReadCheckupAsync(studio);
            configTab = 5;
        }
        Navigate(LinuxPage.Configs);
    }

    async Task ClearRecentAsync()
    {
        if (!await AskAsync("Clear recent servers?", "This removes the recent list and dates played. Favorites stay saved.", "Clear Recent"))
            return;
        await launcher.Servers.ClearRecentAsync();
        if (launcher.Servers.Scope == ServerScope.Recent) ServerScopeChanged(ServerScope.Recent);
    }

    [DllImport("libgtk-3.so.0")] static extern nint gtk_clipboard_wait_for_text(nint clipboard);

    // Called only for an explicit Paste Config. GTK owns the clipboard, but
    // the returned text must be released even if reading fails.
    void PasteConfig()
    {
        nint clipboard = gtk_clipboard_get(gdk_atom_intern("CLIPBOARD", 0));
        nint text = clipboard == 0 ? 0 : gtk_clipboard_wait_for_text(clipboard);
        try { launcher.Desktop.Receive(LinuxActivation.Paste(Marshal.PtrToStringUTF8(text))); }
        finally { if (text != 0) g_free(text); }
    }
}
