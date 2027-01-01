using CoD2Unbound.Core;
using System.Globalization;
using static Gtk;

namespace CoD2Unbound.Linux;

internal sealed partial class Window
{
    readonly Lazy<ConfigCatalog> configCatalog = new(ConfigCatalog.LoadBundled);
    ConfigStudioSession? configStudio;
    ConfigStudioModel? configModel;
    string configGroup = "", configQuery = "", configSearch = "";
    int configTab, configOffset, configImportOffset;

    ConfigStudioSession OpenStudio()
    {
        if (failedSetting != null && configStudio != null) return configStudio;
        var dialect = app.Settings.Engine == GameEdition.Original ? ConfigDialect.Stock : ConfigDialect.Cod2x;
        if (configStudio is null || configStudio.Dialect != dialect)
        {
            configStudio = app.Configs.Open(app.Settings.Engine);
            configModel = null;
            expertPlayer = null;
            expertDifferences = false;
            configOffset = 0;
            InvalidateCheckupMatches();
            checkupRules = null;
        }
        configStudio.Refresh();
        return configStudio;
    }

    nint ConfigsPage()
    {
        if (configTab == DirectoryTab && launcher.Desktop.Review is null)
            return DirectoryPanel();
        try
        {
            var studio = OpenStudio();
            if (failedSetting is { } failed) return SettingRecovery(studio, failed.Title);
            if (launcher.Desktop.Import is { } review)
                return ConfigReview(studio, review);
            if (installedProfiles is { } profiles)
                return InstalledProfilesPage(studio, profiles);
            return ConfigLoadouts(studio);
        }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException or InvalidOperationException)
        {
            return Card(Text("Configs", "title"), Text("Couldn’t read this loadout. Check folder access and try again.", "warning"),
                launcher.Desktop.Import is not null ? Button("Cancel", ConfigCloseReview)
                    : Button("Retry", () => Task.CompletedTask));
        }
    }

    Task ConfigCloseReview()
    {
        configImportOffset = 0;
        CloseReview();
        return Task.CompletedTask;
    }

    nint ConfigLoadouts(ConfigStudioSession studio)
    {
        var state = studio.State;
        var current = state.Current;
        bool edit = !state.ReadOnly;
        List<nint> body = [];
        if (!edit) body.Add(Text(ConfigProfileException.ReadOnlyWhilePlaying, "warning"));
        if (state.ReadProblem is { } issue) body.Add(ReadRecovery(studio, issue));
        if (lastImport is { } undo && undo.Dialect == studio.Dialect) body.Add(UndoImportPanel(studio, undo));
        if (app.Configs.NeedsLoadoutChoice) body.Add(Text("Choose a loadout for your next game.", "warning"));
        async Task NameAction(string action)
        {
            string name = action == "Rename" ? current?.Profile.DisplayName ?? "" : "";
            nint dialog = Dialog();
            try
            {
                string title = action == "New" ? "New Loadout" : $"{action} Loadout";
                gtk_window_set_title(dialog, title);
                gtk_window_set_transient_for(dialog, win);
                gtk_window_set_modal(dialog, true);
                var field = Entry(name, "Loadout name", text => name = text);
                gtk_entry_set_width_chars(field, 28);
                gtk_entry_set_activates_default(field, true);
                gtk_container_add(gtk_dialog_get_content_area(dialog), Card(Text("Loadout name", "name"), field));
                DialogAction(dialog, "Cancel", -6);
                Widget(DialogAction(dialog, action == "New" ? "Create" : action, -3), "primary");
                gtk_dialog_set_default_response(dialog, -3);
                gtk_widget_show_all(dialog);
                gtk_widget_grab_focus(field);
                if (gtk_dialog_run(dialog) != -3) return;
            }
            finally { gtk_widget_destroy(dialog); }
            name = name.Trim();
            var others = state.Profiles.Where(p => action != "Rename" || p.Id != current?.Profile.Id);
            if (LoadoutName.Problem(name, others.Select(p => p.DisplayName), studio.IsReadOnly) is { } problem)
            {
                Notice(problem);
                return;
            }
            if (!await LeaveAdvancedBindsAsync()) return;
            if (action == "Rename" && current is not null)
                studio.Mutate(current.Profile.Id, store => store.Update(current.Profile.Id, current.Document, current.Version,
                    current.Metadata with { DisplayName = name }, "Renamed loadout"));
            else
            {
                string id = LoadoutName.Identifier(name, state.Profiles.Select(p => p.Id));
                if (action == "Duplicate") studio.Duplicate(id, name);
                else studio.Create(id, name);
                studio.Focus(id);
            }
            configOffset = 0;
        }

        nint Tab(string title, int index) => Button(title, async () =>
        {
            if (index != 4 && !await LeaveAdvancedBindsAsync()) return;
            if (index is 4 or 2) await ReadBindingsAsync(studio.Dialect);
            if (index == 5) await ReadCheckupAsync(OpenStudio());
            if (index == 6) await PrepareExportAsync(OpenStudio());
            configTab = index;
            configOffset = 0;
        }, configTab == index ? "selected" : "quiet");
        static nint Aligned(nint button)
        {
            gtk_button_set_alignment(button, 0, .5f);
            return button;
        }
        var rail = new List<nint> { Text("Configs", "title"), Text("Discover", "muted"),
            Aligned(Button("Player Setups", OpenDirectoryAsync, "quiet")), Aligned(Tab("Check a Config", 7)),
            Separator(), Text("My loadouts", "muted") };
        foreach (var profile in state.Profiles)
        {
            var name = SingleLine(profile.DisplayName, "name");
            gtk_label_set_max_width_chars(name, 16);
            rail.Add(Tile(profile.DisplayName, Row(Icon("layers"), Grow(Box(true, 2, name,
                Text(profile.IsActive ? "In use" : "Ready to use", "muted"))),
                profile.IsActive ? Widget(Icon("check"), "success") : Space()), async () =>
            {
                if (!await LeaveAdvancedBindsAsync()) return;
                studio.Focus(profile.Id);
                if (configTab is 3 or 7) configTab = 0;
                configOffset = 0;
            }, current?.Profile.Id == profile.Id && configTab is not (3 or 7) ? "selected" : "quiet"));
        }
        rail.Add(Aligned(Button("New Loadout", () => NameAction("New"), "quiet", edit, "plus")));
        rail.Add(Aligned(ActionMenu("Add a Config", "file-input",
            Button("Import Profile…", PickInstalledAsync, "quiet", edit),
            Button("Paste Config", () => Execute(ShellCommand.Paste), "quiet", edit),
            Button("Import Config…", async () =>
            {
                if (await dialogs.OpenFileAsync("Import a config", [".cfg"]) is { } path)
                    launcher.Desktop.Receive(LinuxActivation.Parse([path]));
            }, "quiet"))));
        rail.Add(Aligned(Tab("Trash", 3)));
        var tabs = Segments(Tab("Guided", 0), Tab("Expert", 1), Tab("Binds", 4), Tab("Check-up", 5),
            Tab("History", 2), Tab("Share", 6));
        body.Add(Row(tabs, Space(), Button("Refresh", () =>
            configTab == 5 ? ReadCheckupAsync(OpenStudio()) : Task.CompletedTask, "quiet")));
        if (current != null && configTab is not (3 or 7))
        {
            var actions = ActionMenu("Loadout actions", "ellipsis",
                Button("Duplicate", () => NameAction("Duplicate"), "quiet", edit),
                Button("Rename", () => NameAction("Rename"), "quiet", edit),
                Button("Move to Trash", async () =>
                {
                    if (await AskAsync("Move this loadout to Trash?", current.Profile.DisplayName, "Move to Trash") &&
                        await LeaveAdvancedBindsAsync())
                        studio.Trash(current.Profile.Id, app.Configs.Profiles);
                }, "danger", ConfigStudioModel.DeleteBlock(state, current.Profile.Id) is null));
            body.Add(Row(Grow(SingleLine(current.Profile.DisplayName, "title")),
                current.Profile.IsActive ? Row(Widget(Icon("check"), "success"), Text("In use for your next game", "success"))
                    : Button("Use for Next Game", async () =>
                    {
                        if (await LeaveAdvancedBindsAsync()) app.Configs.Select(studio, current.Profile.Id);
                    }, "primary", edit), actions));
        }
        else if (current == null && configTab is not (3 or 7))
            body.Add(Text("Create a loadout or import a local config to get started.", "muted"));
        if (configTab == 3)
        {
            var removed = app.Configs.Profiles.Trashed().ToArray();
            if (removed.Length == 0) body.Add(Empty("trash-2", "No deleted loadouts.", "Loadouts you move to Trash appear here."));
            else body.Add(ConfigPages(removed.Length));
            foreach (var item in removed.Skip(configOffset).Take(8))
                body.Add(Row(Text(item.Id), Space(), Button("Restore", async () =>
                {
                    if (!await LeaveAdvancedBindsAsync()) return;
                    studio.RestoreTrash(item.Id, item.Handle, app.Configs.Profiles);
                    configTab = configOffset = 0;
                }, "button", edit)));
        }
        else if (configTab == 7) body.Add(CheckerPage(studio));
        else if (current is not null)
            body.Add(configTab switch
            {
                2 => HistoryPanel(studio, current),
                6 => ExportPage(studio, current),
                4 => BindingsPage(studio, current),
                5 => CheckupPage(studio, current),
                _ => ConfigSettings(studio, current)
            });
        return WithSectionRail("Loadouts", rail, Stack([.. body]));
    }

    nint ConfigPages(int count, bool import = false)
    {
        int offset = Math.Clamp(import ? configImportOffset : configOffset, 0, Math.Max(0, (count - 1) / 8 * 8));
        Task Move(int to)
        {
            if (import) configImportOffset = to;
            else configOffset = to;
            return Task.CompletedTask;
        }
        _ = Move(offset);
        return Row(Text($"{offset + 1}–{Math.Min(count, offset + 8)} of {count}", "muted"), Space(),
            Button("Previous", () => Move(offset - 8), "quiet", offset > 0),
            Button("Next", () => Move(offset + 8), "quiet", offset + 8 < count));
    }

    bool Supported(ConfigSettingSpec spec) => (display!=null && spec.Name=="r_mode") || spec.Type is "int" or "bool" or "float" || spec.Type == "enum" && !spec.Choices.IsEmpty;

    nint ConfigSettings(ConfigStudioSession studio, ConfigProfileRead current)
    {
        var catalog = configCatalog.Value;
        var model = configModel ??= new(catalog, studio.Dialect == ConfigDialect.Stock ? ConfigCatalogMode.Stock : ConfigCatalogMode.Cod2x,
            CultureInfo.CurrentCulture);
        bool guided = configTab == 0;
        var groups = catalog.Groups.Where(group => model.Specs.Any(spec => spec.Setting.Group == group.Id && Supported(spec)
            && (!guided || spec.Setting.Guided && !spec.LauncherOwned))).ToArray();
        if (groups.Length == 0) return Text("No settings available.");
        if (!groups.Any(group => group.Id == configGroup))
            configGroup = groups.FirstOrDefault(group => model.Guided(group.Id).Any(spec => spec.Name == "sensitivity"))?.Id ?? groups[0].Id;
        Task SelectGroup(int index)
        {
            configGroup = groups[index].Id;
            expertDifferences = false;
            expertFilter = ConfigExpertFilter.Group;
            configOffset = 0;
            configSearch = configQuery = "";
            return Task.CompletedTask;
        }
        var picker = Select([.. groups.Select(group => group.Title)],
            Array.FindIndex(groups, group => group.Id == configGroup), SelectGroup);
        RecordingAccessible(picker, "Settings group");
        var categories = Widget(Box(true, 4, [.. groups.Select((group, i) =>
        {
            string icon = group.Id switch
            {
                "aim" => "mouse", "net" => "wifi", "vis" => "eye", "hud" => "crosshair",
                "audio" => "volume-2", "gfx" => "monitor", "frame" => "gauge", _ => "ellipsis"
            };
            var button = Button(group.Title, () => SelectGroup(i),
                group.Id == configGroup ? "selected" : "quiet", icon: icon);
            gtk_button_set_alignment(button, 0, .5f);
            return button;
        })]), "categories");
        gtk_widget_set_valign(categories, 1);
        gtk_widget_set_no_show_all(categories, true);
        // Start with the compact selector. The category list and selector
        // change the same setting, so only one belongs in the focus chain.
        var navigation = Box(true, 0, picker, categories);
        List<nint> rows = [];
        firstNote = 0;
        if (!guided) rows.Add(ExpertTools(studio, current));
        var comparison = !guided && expertComparison != null ? studio.ReadProfile(expertComparison) : null;
        if (!guided)
        {
            Task Search()
            {
                configSearch = configQuery;
                expertDifferences = false;
                configOffset = 0;
                return Task.CompletedTask;
            }
            rows.Add(Row(SearchEntry(configQuery, "Search all settings", value => configQuery = value, Search),
                Button("Search", Search)));
        }
        ConfigSettingSpec[] specs;
        if (!guided && expertDifferences && configSearch.Length == 0 && expertPlayer is { } player)
        {
            var editor = new LinuxExpertSettings(studio, model, current);
            specs = [.. model.Specs.Where(spec => player.Values.ContainsKey(spec.Name) && Supported(spec) &&
                editor.Compare(spec, player) != null)];
            if (specs.Length == 0) rows.Add(Text("No differences in the settings available here.", "muted"));
        }
        else
        {
            specs = (guided ? model.Guided(configGroup).AsEnumerable() :
                model.Expert(configGroup, expertFilter, configSearch, current.Document, current.Metadata)
                    .SelectMany(group => group.Rows)).Where(Supported).ToArray();
            if (specs.Length == 0) rows.Add(Empty("search", "No matching settings.", "Try another name or group."));
        }
        if (guided && configGroup == "gfx" && configOffset == 0)
        {
            var effects = PictureEffects.Read(current);
            var caption = Box(true, 4, Text(PictureEffects.Title, "name"), Text(effects.Detail, "muted"));
            gtk_widget_set_hexpand(caption, true);
            Task SetEffects(bool on)
            {
                if (PictureEffects.Set(current, on) is { } document)
                    SaveSetting(studio, current, document, "picture effects",
                        on ? LinuxHistoryReview.EffectsOn : LinuxHistoryReview.EffectsOff);
                return Task.CompletedTask;
            }
            var toggle = Switch(PictureEffects.Title, effects.On, SetEffects);
            gtk_widget_set_sensitive(toggle, !effects.Locked && !studio.State.ReadOnly && studio.State.Draft == null);
            rows.Add(Row(caption, toggle));
        }
        if (specs.Length > 8) rows.Add(ConfigPages(specs.Length));
        foreach (var spec in specs.Skip(configOffset).Take(8))
        {
            var setting = ConfigStudioModel.State(spec, current.Document, current.Metadata);
            Task Save(string value)
            {
                if (model.TakeTheirsBlock(spec, studio.State, expertRules.Value, checkupRules ?? [], "the selected rules") is { } reason) Notice(reason);
                else
                {
                    var document = current.Document.SetSetting(spec.Name, value);
                    if (!document.Serialized.AsSpan().SequenceEqual(current.Version.Config.AsSpan()))
                        SaveSetting(studio, current, document, spec.Title);
                }
                return Task.CompletedTask;
            }
            if (rows.Count > 0) rows.Add(Separator());
            var caption = Box(true, 4, Text(guided ? spec.Title : $"{spec.Title}  ·  {spec.Name}", "name"),
                Text(spec.Setting.Summary, "muted"));
            gtk_widget_set_hexpand(caption, true);
            if (guided && spec.Name == "sensitivity")
            {
                rows.Add(caption);
                rows.Add(SpeedPanel(studio, model, current, spec));
                continue;
            }
            if (model.TakeTheirsBlock(spec, studio.State, expertRules.Value, checkupRules ?? [], "the selected rules") is { } block)
                rows.Add(Row(caption, Text(block, "muted")));
            else if (spec.Name == "r_mode" && display is { } screen)
            {
                var resolutions=screen.Choices;
                rows.Add(Row(caption, Select([..resolutions.Select(resolution=>LauncherText.Resolution(resolution.ToString()))],
                    Array.FindIndex(resolutions.ToArray(),resolution=>resolution.ToString()==setting.Value),
                    index=>Save(resolutions[index].ToString()))));
            }
            else if (spec.Type == "bool")
                rows.Add(Row(caption, Switch(spec.Title, ConfigValues.Integer(setting.Value ?? "0") is not (null or 0),
                    on => Save(on ? "1" : "0"))));
            else if (spec.Type == "enum")
            {
                var choices = spec.Choices.ToArray();
                rows.Add(Row(caption, Select(choices, Array.FindIndex(choices, choice => ConfigValues.Same(spec, setting.Value ?? "", choice)),
                    index => Save(choices[index]))));
            }
            else
            {
                string number = ConfigValues.Number(setting.Value ?? "", spec.Type) is { } old ? ConfigValues.Format(old, spec.Type == "int") : "";
                var input = Entry(number, spec.Unit ?? "Value", value => number = value);
                RecordingAccessible(input, spec.Title);
                gtk_widget_set_hexpand(input, false);
                gtk_entry_set_width_chars(input, 9);
                string original = number;
                Task ApplyNumber()
                {
                    if (!double.TryParse(number, NumberStyles.Float, CultureInfo.InvariantCulture, out double value) ||
                        !double.IsFinite(value) || spec.Type == "int" && (value != Math.Truncate(value) || value is < int.MinValue or > int.MaxValue) ||
                        value < spec.Minimum || value > spec.Maximum || spec.Type == "float" && !float.IsFinite((float)value))
                    {
                        Notice($"Enter a valid {spec.Type} value for {spec.Title}.");
                        return Task.CompletedTask;
                    }
                    return Save(ConfigValues.Clamped(value, spec));
                }
                CommitEntry(spec.Name, input, () => number != original, ApplyNumber);
                rows.Add(Row(caption, input));
            }
            if (!guided && !spec.LauncherOwned) rows.Add(ExpertActions(studio, model, current, setting, comparison));
        }
        var settings = guided
            ? Stack(Text(groups.First(group => group.Id == configGroup).Title, "heading"), Card([.. rows]),
                Text("Changes save to this loadout as you make them. Undo them in History.", "muted"))
            : Card([.. rows]);
        gtk_widget_set_hexpand(settings, true);
        return Adaptive(navigation, settings, guided ? 890 : 1180, 12, onLayout: wide =>
        {
            gtk_widget_set_visible(picker, !wide);
            gtk_widget_set_no_show_all(categories, !wide);
            if (wide) gtk_widget_show_all(categories);
            else gtk_widget_hide(categories);
        });
    }
}
