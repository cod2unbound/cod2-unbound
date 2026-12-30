using CoD2Unbound.Core;
using System.Collections.Immutable;
using System.Runtime.InteropServices;
using static Gtk;

namespace CoD2Unbound.Linux;

internal sealed partial class Window
{
    (string Folder, ConfigDialect Dialect, ImmutableDictionary<int, string> Keys)? bindingDefaults;
    bool bindingVisual;
    string bindingSearch = "", bindingQuery = "", bindingAction = "+forward";
    EngineKey bindingKey = new('w');
    readonly HashSet<(string Profile, EngineKey Key, string Title)> bindingKept = [];

    async Task ReadBindingsAsync(ConfigDialect dialect)
    {
        string folder = app.Setup.DataPath;
        bindingDefaults = (folder, dialect, await Task.Run(() => LinuxBindings.ReadGameKeys(folder, dialect)));
    }

    nint BindingsPage(ConfigStudioSession studio, ConfigProfileRead current)
    {
        if (bindingDefaults is not { } defaults || defaults.Folder != app.Setup.DataPath || defaults.Dialect != studio.Dialect)
            return Button("Reload Binds", () => ReadBindingsAsync(studio.Dialect));
        if (advancedOpen) return AdvancedBindsPage(studio, current);
        LinuxBindings editor;
        try { editor = new(current, configCatalog.Value, defaults.Keys); }
        catch (ConfigChainException error) { return Card(Text(error.Message, "warning")); }
        bool writable = !studio.IsReadOnly;
        nint Mode(string name, bool visual) => Button(name, () =>
        {
            bindingVisual = visual;
            configOffset = 0;
            return Task.CompletedTask;
        }, visual == bindingVisual ? "selected" : "quiet");
        List<nint> body = [Row(Text(current.Profile.DisplayName, "heading"),
            Text(current.Profile.IsActive ? "In use for your next game" : "Editing only", "muted"),
            Space(), Segments(Mode("List", false), Mode("Visual", true)),
            Button("Advanced", () => { advancedOpen = true; configOffset = 0; return Task.CompletedTask; }, "quiet"))];
        if (bindingVisual)
        {
            body.Add(BindingVisual(studio, current, editor, writable));
            return Stack([.. body]);
        }

        Task Search() { bindingSearch = bindingQuery; configOffset = 0; return Task.CompletedTask; }
        body.Add(Row(SearchEntry(bindingQuery, "Find an action or key", value => bindingQuery = value, Search),
            Button("Search", Search),
            Button("Clear", () => { bindingSearch = bindingQuery = ""; configOffset = 0; return Task.CompletedTask; }, "quiet")));
        foreach (var item in editor.Shared.Where(item => !item.Advanced))
        {
            var id = (current.Profile.Id, item.Key, item.Title);
            if (bindingKept.Contains(id)) continue;
            var keep = item.Actions[^1];
            body.Add(Card(Text($"{LinuxBindings.Label(item.Key)} runs {item.Title} in one press.", "warning"),
                Row(Button("Keep " + keep.Title, () => BindingSaveAsync(studio, editor, () => editor.Set(item.Key, keep.Name)),
                        "button", writable),
                    Button("Keep Both", () => { bindingKept.Add(id); return Task.CompletedTask; }, "quiet"))));
        }

        var rows = editor.Rows(bindingSearch);
        if (!rows.IsEmpty) body.Add(ConfigPages(rows.Length));
        var advanced = editor.Entries.Where(entry => entry.Advanced).Select(entry => entry.Key).ToHashSet();
        foreach (var group in rows.Skip(configOffset).Take(8).GroupBy(row => row.Action.Group))
        {
            string label = group.Key == ConfigBindingGroup.GameUI ? "GAME AND UI" : group.Key.ToString().ToUpperInvariant();
            List<nint> actions = [Row(Text(label, "eyebrow"), Space(), Text("Primary                     Second", "muted"))];
            foreach (var row in group)
            {
                nint Slot(EngineKey? old, ConfigBindingSlot? slot)
                {
                    bool managed = old.HasValue && advanced.Contains(old.Value);
                    var button = Button(old is { } key ? LinuxBindings.Label(key) : "Assign…", () =>
                    {
                        var capture = BindingCapture("Bind " + row.Action.Title, old);
                        if (capture.Clear && old is { } previous)
                            return BindingSaveAsync(studio, editor, () => editor.Clear(previous));
                        if (capture.Key is not { } next) return Task.CompletedTask;
                        return BindingSaveAsync(studio, editor, () => slot is { } position
                            ? editor.Assign(row.Action.Name, position, next) : editor.Move(old!.Value, next));
                    }, "button", writable && !managed);
                    gtk_widget_set_size_request(button, 112, -1);
                    return button;
                }

                nint title = editor.GameKeyWords(row) is { } note ? Stack(Text(row.Action.Title), Text(note, "muted"))
                    : Text(row.Action.Title);
                actions.Add(Row(title, Space(), BindingLock(studio, current, action: row.Action),
                    Slot(row.Primary, ConfigBindingSlot.Primary), Slot(row.Secondary, ConfigBindingSlot.Secondary)));
                foreach (var extra in row.Additional)
                    actions.Add(Row(Text("Additional key", "muted"), Space(), Slot(extra, null)));
            }
            body.Add(Card([.. actions]));
        }
        var other = editor.Entries.Where(entry => entry.Advanced || entry.Actions.IsEmpty || entry.Actions.Length > 1)
            .Where(item => item.Title.Contains(bindingSearch.Trim(), StringComparison.OrdinalIgnoreCase) ||
                LinuxBindings.Label(item.Key).Contains(bindingSearch.Trim(), StringComparison.OrdinalIgnoreCase)).ToArray();
        if (other.Length > 0)
        {
            List<nint> extras = [Text("ADVANCED AND CUSTOM BINDS", "eyebrow")];
            foreach (var item in other)
                extras.Add(Row(Text(item.Title), Space(), Button(LinuxBindings.Label(item.Key), () =>
                {
                    bindingKey = item.Key;
                    bindingVisual = true;
                    return Task.CompletedTask;
                })));
            body.Add(Card([.. extras]));
        }
        if (rows.IsEmpty && other.Length == 0) body.Add(Text("No matching actions or keys.", "muted"));
        return Stack([.. body]);
    }

    nint BindingLock(ConfigStudioSession studio, ConfigProfileRead profile, EngineKey? key = null,
        ConfigBindingAction? action = null)
    {
        string id = key is { } input ? "bind:" + input.Spelling : "action:" + action!.Name;
        string title = key is { } bound ? LinuxBindings.Label(bound) : action!.Title;
        var locks = profile.Metadata.Locks;
        // Imports can contain decimal key aliases and older bare action names.
        bool Matches(string name) => key is { } physical
            ? name.StartsWith("bind:", StringComparison.OrdinalIgnoreCase) && EngineKey.Parse(name[5..]) == physical
            : name.Equals(id, StringComparison.OrdinalIgnoreCase) || name.Equals(action!.Name, StringComparison.OrdinalIgnoreCase);
        bool locked = locks.Any(Matches);
        string verb = locked ? "Unlock" : "Lock";
        string kind = key.HasValue ? "Key" : "Action";
        var button = Button($"{verb} {kind}", () => AdvancedRun(() =>
        {
            var changed = locked ? locks.Except(locks.Where(Matches)) : locks.Add(id.ToLowerInvariant());
            studio.Mutate(profile.Profile.Id, store => store.Update(profile.Profile.Id, profile.Document, profile.Version,
                profile.Metadata with { Locks = changed }, $"{verb}ed {title} binding"));
        }), locked ? "selected" : "quiet", !studio.IsReadOnly);
        gtk_widget_set_tooltip_text(button, $"{verb} {title} in this loadout.");
        return button;
    }

    nint BindingVisual(ConfigStudioSession studio, ConfigProfileRead current, LinuxBindings editor, bool writable)
    {
        var keys = new List<nint> { VisualKeyboard(editor) };
        var item = editor.Entries.FirstOrDefault(entry => entry.Key == bindingKey);
        bool edit = writable && item is not { Advanced: true };
        keys.Add(Row(Text(LinuxBindings.Label(bindingKey), "heading"), Text(editor.Describe(bindingKey)),
            Space(), BindingLock(studio, current, bindingKey), Button("Choose Key…", () =>
            {
                if (BindingCapture("Choose a key", null).Key is { } key) bindingKey = key;
                return Task.CompletedTask;
            })));
        var rows = editor.Rows();
        if (item is not null)
            foreach (var action in item.Actions)
            {
                var related = rows.FirstOrDefault(row => row.Action.Name == action.Name);
                string names = string.Join(" · ", (related?.Keys ?? []).Append(bindingKey).Distinct().Select(LinuxBindings.Label));
                keys.Add(Row(Text(action.Title), Text(names, "muted"), Space(), BindingLock(studio, current, action: action)));
            }
        if (item?.FromGame == true) keys.Add(Text("The game’s own key", "muted"));
        var owned = LinuxBindingEditor.Entries(current).FirstOrDefault(entry => entry.Key == bindingKey);
        keys.Add(Row(Text(owned is null ? "Run several actions, toggle a setting or cycle through steps." : owned.Title, "muted"),
            Space(), Button(owned is null ? "New Advanced Bind" : "Edit Advanced Bind",
                () => OpenAdvancedAsync(studio, current, owned?.Id, bindingKey), enabled: writable)));
        int index = Array.FindIndex(rows.ToArray(), row => row.Action.Name == bindingAction);
        keys.Add(Row(Select([.. rows.Select(row => row.Action.Title)], index, i =>
        {
            bindingAction = rows[i].Action.Name;
            return Task.CompletedTask;
        }), Button("Assign", () => BindingSaveAsync(studio, editor, () => editor.Set(bindingKey, bindingAction)), "primary", edit && index >= 0),
            Button("Move…", () =>
            {
                var capture = BindingCapture("Move this binding", null);
                return capture.Key is { } next ? BindingSaveAsync(studio, editor, () => editor.Move(bindingKey, next))
                    : Task.CompletedTask;
            }, enabled: edit && item is not null),
            Button("Clear Key", () => BindingSaveAsync(studio, editor, () => editor.Clear(bindingKey)), "danger", edit && item is not null)));
        return Stack(Card([.. keys]), VisualMouse(studio, current, editor));
    }

    async Task BindingSaveAsync(ConfigStudioSession studio, LinuxBindings editor, Func<ConfigBindingEdit> prepare)
    {
        try
        {
            var edit = prepare();
            if (!edit.HasChanges) return;
            if (edit.Conflict is { } conflict && !await AskAsync("Replace binding?",
                $"{LinuxBindings.Label(conflict.Key)} already runs {editor.Describe(conflict.Key)}. Replace it with {edit.Action?.Title ?? "this binding"}?",
                "Replace")) return;
            if (edit.Key is null && edit.OldKey is { } old &&
                !await AskAsync("Clear binding?", $"Remove {editor.Describe(old)} from {LinuxBindings.Label(old)}?", "Clear")) return;
            editor.Apply(studio, edit, replaceConflict: edit.Conflict is not null);
            if (edit.Key is { } key) bindingKey = key;
        }
        catch (ConfigBindingException error)
        {
            Notice(error.Failure == ConfigBindingFailure.Locked ? "Unlock the key or action before changing it." : error.Message);
        }
        catch (ConfigProfileException error) { Notice(error.Message); }
        catch (ConfigEditException error) { Notice(error.Message); }
        catch (InvalidOperationException) { Notice("This key can’t be changed here."); }
    }

    const string BindGdk = "libgdk-3.so.0";
    [DllImport(BindGdk)] static extern int gdk_event_get_keyval(nint ev, out uint value);
    [DllImport(BindGdk)] static extern int gdk_event_get_keycode(nint ev, out ushort code);
    [DllImport(BindGdk)] static extern int gdk_event_get_button(nint ev, out uint button);
    [DllImport(BindGdk)] static extern int gdk_event_get_scroll_direction(nint ev, out int direction);
    [DllImport(BindGdk)] static extern int gdk_event_get_scroll_deltas(nint ev, out double deltaX, out double deltaY);
    [DllImport(BindGdk)] static extern nint gdk_keyval_name(uint value);
    [DllImport(BindGdk)] static extern uint gdk_keyval_to_lower(uint value);
    [DllImport(BindGdk)] static extern uint gdk_keyval_to_unicode(uint value);
    [DllImport("libgtk-3.so.0")] static extern nint gtk_event_box_new();
    [DllImport("libgtk-3.so.0")] static extern void gtk_widget_add_events(nint widget, int mask);
    [DllImport("libgtk-3.so.0")] static extern void gtk_dialog_response(nint dialog, int response);

    static EngineKey? BindingKeyboard(nint ev)
    {
        if (gdk_event_get_keyval(ev, out uint value) == 0) return null;
        // XKB uses evdev KEY_GRAVE (41) plus eight. Match SDL's physical console override.
        if (gdk_event_get_keycode(ev, out ushort code) != 0 && code == 49) return LinuxBindings.Key(0, 53);
        return BindingSymbol(value);
    }

    static EngineKey? BindingSymbol(uint value)
    {
        string? name = Marshal.PtrToStringUTF8(gdk_keyval_name(value));
        string? alias = name switch
        {
            "BackSpace" => "backspace", "Tab" or "ISO_Left_Tab" => "tab", "Return" => "enter", "Escape" => "escape",
            "Shift_L" or "Shift_R" => "shift", "Alt_L" or "Alt_R" or "ISO_Level3_Shift" => "alt",
            "Control_L" or "Control_R" => "ctrl", "Super_L" or "Super_R" => "command", "Caps_Lock" => "capslock",
            "Up" => "uparrow", "Down" => "downarrow", "Left" => "leftarrow", "Right" => "rightarrow",
            "Insert" => "ins", "Delete" => "del", "Page_Up" or "Prior" => "pgup", "Page_Down" or "Next" => "pgdn",
            "Home" or "End" or "Pause" => name,
            "KP_Home" or "KP_7" => "kp_home", "KP_Up" or "KP_8" => "kp_uparrow",
            "KP_Page_Up" or "KP_Prior" or "KP_9" => "kp_pgup", "KP_Left" or "KP_4" => "kp_leftarrow",
            "KP_Begin" or "KP_5" => "kp_5", "KP_Right" or "KP_6" => "kp_rightarrow",
            "KP_End" or "KP_1" => "kp_end", "KP_Down" or "KP_2" => "kp_downarrow",
            "KP_Page_Down" or "KP_Next" or "KP_3" => "kp_pgdn", "KP_Insert" or "KP_0" => "kp_ins",
            "KP_Delete" or "KP_Decimal" => "kp_del", "KP_Enter" => "kp_enter", "Num_Lock" => "kp_numlock",
            "KP_Divide" => "kp_slash", "KP_Subtract" => "kp_minus", "KP_Add" => "kp_plus",
            "KP_Multiply" => "kp_star", "KP_Equal" => "kp_equals",
            ['F', >= '1' and <= '9'] or ['F', '1', >= '0' and <= '5'] => name,
            _ => null
        };
        if (alias is not null) return EngineKey.Parse(alias);
        uint symbol = gdk_keyval_to_unicode(gdk_keyval_to_lower(value));
        return symbol is >= 32 and <= 255 ? LinuxBindings.Key((int)symbol) : null;
    }

    (EngineKey? Key, bool Clear) BindingCapture(string title, EngineKey? old)
    {
        nint dialog = gtk_dialog_new();
        gtk_window_set_title(dialog, title);
        gtk_window_set_transient_for(dialog, win);
        gtk_window_set_modal(dialog, true);
        nint status = Text("Press a key, click here or scroll here. Escape cancels.", "muted");
        nint pad = gtk_event_box_new();
        gtk_widget_set_size_request(pad, 456, 112);
        gtk_widget_add_events(pad, (1 << 8) | (1 << 21) | (1 << 23)); // button, scroll, smooth scroll
        gtk_container_add(pad, Card(Text(title, "heading"), status));
        gtk_container_add(gtk_dialog_get_content_area(dialog), pad);
        gtk_dialog_add_button(dialog, "Cancel", -6);
        if (old.HasValue) gtk_dialog_add_button(dialog, "Clear Key", 1);

        EngineKey? result = null;
        int Capture(EngineKey? key)
        {
            switch (LinuxBindings.Capture(key))
            {
                case LinuxBindCapture.Cancelled: gtk_dialog_response(dialog, -6); break;
                case LinuxBindCapture.Accepted: result = key; gtk_dialog_response(dialog, -3); break;
                case LinuxBindCapture.Reserved: gtk_label_set_text(status, "The console uses this key. Choose another."); break;
                default: gtk_label_set_text(status, "The game can’t use this key. Choose another."); break;
            }
            return 1;
        }
        // A key pressed after switching back to the launcher must not replace a bind.
        On(dialog, "focus-out-event", (CloseCallback)((_, _, _) =>
        {
            gtk_dialog_response(dialog, -6);
            return 0;
        }));
        On(dialog, "key-press-event", (CloseCallback)((_, ev, _) => Capture(BindingKeyboard(ev))));
        On(pad, "button-press-event", (CloseCallback)((_, ev, _) =>
        {
            if (gdk_event_get_button(ev, out uint button) == 0) return 1;
            return Capture(BindingMouseButton(button));
        }));
        On(pad, "scroll-event", (CloseCallback)((_, ev, _) =>
        {
            if (gdk_event_get_scroll_deltas(ev, out _, out double y) != 0)
                return y == 0 ? 1 : Capture(LinuxBindings.Wheel(-y));
            if (gdk_event_get_scroll_direction(ev, out int direction) == 0 || direction is not (0 or 1)) return 1;
            return Capture(LinuxBindings.Wheel(direction == 0 ? 1 : -1));
        }));
        gtk_widget_show_all(dialog);
        int response = gtk_dialog_run(dialog);
        gtk_widget_destroy(dialog);
        return (response == -3 ? result : null, response == 1 && old.HasValue);
    }
}
