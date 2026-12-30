using CoD2Unbound.Core;
using System.Globalization;
using System.Runtime.InteropServices;
using static Gtk;

namespace CoD2Unbound.Linux;

internal sealed partial class Window
{
    static readonly KeyboardSize[] BindingSizes =
        [KeyboardSize.Full, KeyboardSize.Tkl, KeyboardSize.Percent75, KeyboardSize.Percent65, KeyboardSize.Percent60];
    KeyboardSize bindingSize = KeyboardSize.Full;
    KeyboardShape bindingShape = KeyboardShape.Ansi;
    bool bindingVerified, bindingTouchpad;
    readonly record struct BindingCap(int Code, string? Legend = null, int Width = 4);

    // Linux evdev positions. GTK's XKB keycodes include an offset of eight.
    // The printed characters come from the current desktop keymap.
    IEnumerable<BindingCap[]> BindingRows()
    {
        static IEnumerable<BindingCap> Range(int first, int count) =>
            Enumerable.Range(first, count).Select(code => new BindingCap(code));

        bool iso = bindingShape == KeyboardShape.Iso, jis = bindingShape == KeyboardShape.Jis;
        bool full = bindingSize == KeyboardSize.Full, wide = full || bindingSize == KeyboardSize.Tkl;
        bool arrows = bindingSize != KeyboardSize.Percent60;
        BindingCap[] pad = full ? [new(0, Width: 2), new(69, "Num"), new(98, "/"), new(55, "*"), new(74, "−")] : [];
        if (wide || bindingSize == KeyboardSize.Percent75)
        {
            BindingCap[] extra = wide ? [new(0, Width: 2), new(99, "Prt"), new(70, "Scr"), new(119, "Pse")] : [];
            yield return [new(1, "Esc"), new(0, Width: 4), .. Range(59, 4), new(0, Width: 2),
                .. Range(63, 4), new(0, Width: 2), new(67), new(68), new(87), new(88), .. extra];
        }
        BindingCap[] nav = wide ? [new(0, Width: 2), new(110, "Ins"), new(102, "Home"), new(104, "Pg↑")]
            : arrows ? [new(111, "Del")] : [];
        yield return [new(arrows ? 41 : 1, arrows ? "`" : "Esc"), .. Range(2, 12), new(14, "Back", 8), .. nav, .. pad];
        nav = wide ? [new(0, Width: 2), new(111, "Del"), new(107, "End"), new(109, "Pg↓")] : [];
        pad = full ? [new(0, Width: 2), new(71, "7"), new(72, "8"), new(73, "9"), new(78, "+")] : [];
        yield return [new(15, "Tab", 6), .. Range(16, 12), new(iso ? 28 : 43, iso ? "↵" : null, 6), .. nav, .. pad];
        BindingCap[] enter = iso ? [new(43), new(0, Width: 5)] : [new(28, "Enter", 9)];
        pad = full ? [new(0, Width: 16), new(75, "4"), new(76, "5"), new(77, "6")] : [];
        yield return [new(58, "Caps", 7), .. Range(30, 11), .. enter, .. pad];
        BindingCap[] extraLeft = iso ? [new(86)] : [];
        BindingCap[] right = jis ? [new(89), new(54, "Shift", 7)] : [new(54, "Shift", 11)];
        nav = wide ? [new(0, Width: 6), new(103, "↑"), new(0)] : arrows ? [new(103, "↑")] : [];
        pad = full ? [new(0, Width: 2), new(79, "1"), new(80, "2"), new(81, "3"), new(96, "↵")] : [];
        yield return [new(42, "Shift", iso ? 5 : 9), .. extraLeft, .. Range(44, 10), .. right, .. nav, .. pad];
        BindingCap[] space = jis ? [new(94, "無変換", 6), new(57, "Space", 13), new(92, "変換", 6), new(93, "かな", 5)]
            : [new(57, "Space", 25), new(126, "Super", 5)];
        nav = wide ? [new(0, Width: 2), new(105, "←"), new(108, "↓"), new(106, "→")] :
            arrows ? [new(105, "←"), new(108, "↓"), new(106, "→")] : [];
        pad = full ? [new(0, Width: 2), new(82, "0", 8), new(83, ".")] : [];
        yield return [new(29, "Ctrl", 5), new(125, "Super", 5), new(56, "Alt", 5), .. space,
            new(100, "Alt", 5), new(127, "Menu", 5), new(97, "Ctrl", 5), .. nav, .. pad];
    }

    Task SelectBindingKey(EngineKey key)
    {
        bindingKey = key;
        return Task.CompletedTask;
    }

    nint VisualKeyboard(LinuxBindings editor)
    {
        nint map = gdk_keymap_get_for_display(gdk_display_get_default());
        int group = (int)(gdk_keymap_get_modifier_state(map) >> 13) & 3;
        nint css = gtk_css_provider_new();
        gtk_css_provider_load_from_data(css, """
            button { padding: 2px 1px; border-radius: 6px; min-height: 28px; min-width: 0; }
            #Movement { background: rgba(57,149,220,.35); }
            #Combat { background: rgba(226,102,70,.35); }
            #Communication { background: rgba(171,109,220,.35); }
            #GameUI { background: rgba(105,177,106,.35); }
            #custom { background: rgba(194,157,73,.35); }
            button:hover { border-color: #e7bf70; }
            """, -1, 0);
        var keys = new List<(nint Widget, int Units)>();
        nint Tile(BindingCap cap)
        {
            int width = cap.Width * 7 - 3;
            if (cap.Code == 0)
            {
                var gap = gtk_box_new(0, 0);
                keys.Add((gap, cap.Width));
                gtk_widget_set_size_request(gap, width, -1);
                return gap;
            }
            gdk_keymap_translate_keyboard_state(map, (uint)(cap.Code + 8), 0, group, out uint symbol, out _, out _, out _);
            EngineKey? key = cap.Code == 41 ? LinuxBindings.Key(0, 53) : BindingSymbol(symbol);
            bool enabled = LinuxBindings.Capture(key) == LinuxBindCapture.Accepted;
            var entry = editor.Entries.FirstOrDefault(item => item.Key == key);
            string label = cap.Legend ?? (key is { } known ? LinuxBindings.Label(known) : "—");
            string style = key == bindingKey ? "primary" : entry is null ? "button" :
                entry.Actions.FirstOrDefault()?.Group.ToString() ?? "custom";
            nint button = Button(label, () => SelectBindingKey(key!.Value), style, enabled, icon: "");
            gtk_style_context_add_provider(gtk_widget_get_style_context(button), css, 610);
            keys.Add((button, cap.Width));
            gtk_widget_set_size_request(button, width, 34);
            string hint = key switch
            {
                { Reserved: true } => "The console uses this key.",
                { Number: 27 } => "Escape cancels key capture.",
                { } actual => $"{LinuxBindings.Label(actual)} · {editor.Describe(actual)}",
                _ => "The game cannot bind this key."
            };
            gtk_widget_set_tooltip_text(button, hint);
            return button;
        }
        var scroller = gtk_scrolled_window_new(0, 0);
        gtk_scrolled_window_set_policy(scroller, 1, 2);
        gtk_widget_set_hexpand(scroller, true);
        nint legend;
        try
        {
            var layout = BindingRows().ToArray();
            int units = layout.Max(row => row.Sum(cap => cap.Width));
            var rows = layout.Select(row => Box(false, 3, [.. row.Select(Tile)])).ToArray();
            gtk_container_add(scroller, Box(true, 3, rows));
            int pitch = 7;
            On(scroller, "size-allocate", (SizeCallback)((widget, _, _) =>
            {
                int next = Math.Clamp((gtk_widget_get_allocated_width(widget) - 24) / units, 7, 11);
                if (next == pitch) return;
                pitch = next;
                foreach (var key in keys)
                    gtk_widget_set_size_request(key.Widget, key.Units * pitch - 3, -1);
            }));
            nint Swatch(string groupName, string title)
            {
                nint mark = Widget(gtk_box_new(0, 0), groupName);
                gtk_widget_set_size_request(mark, 14, 14);
                gtk_style_context_add_provider(gtk_widget_get_style_context(mark), css, 610);
                return Box(false, 5, mark, Text(title, "muted"));
            }
            legend = Row([.. Enum.GetValues<ConfigBindingGroup>().Select(name =>
                Swatch(name.ToString(), name == ConfigBindingGroup.GameUI ? "Game and UI" : name.ToString())),
                Swatch("custom", "Custom")]);
        }
        finally { g_object_unref(css); }
        return Stack(Row(Text("Keyboard", "heading"), Space(),
            Select(["ANSI", "ISO", "JIS"], (int)bindingShape, i =>
            {
                bindingVerified = false;
                bindingShape = (KeyboardShape)i;
                return Task.CompletedTask;
            }),
            Select([.. BindingSizes.Select(PcKeyboardVerification.SizeName)], Array.IndexOf(BindingSizes, bindingSize), i =>
            {
                bindingVerified = false;
                bindingSize = BindingSizes[i];
                return Task.CompletedTask;
            }),
            Button("Verify Keyboard…", VerifyKeyboardAsync)),
            Text(bindingVerified ? "You confirmed this layout by pressing keys." :
                "Choose the shape and size or press keys to verify them. The console key and Escape are reserved.", "muted"),
            scroller, legend, Separator());
    }

    static (int Scan, bool Extended) VerificationScan(int code) => code switch
    {
        // Core expects the PC make code and the extended bit. Linux splits
        // navigation and keypad keys into distinct evdev codes.
        94 => (0x7b, false), 102 => (0x47, true), 103 => (0x48, true), 104 => (0x49, true),
        105 => (0x4b, true), 106 => (0x4d, true), 107 => (0x4f, true), 108 => (0x50, true), 109 => (0x51, true),
        >= 1 and <= 86 => (code, false), _ => (0, false)
    };

    Task VerifyKeyboardAsync()
    {
        var flow = new PcKeyboardVerification();
        nint dialog = BindingDialog("Verify keyboard");
        var prompt = Text(flow.Prompt);
        var note = Text("", "muted");
        gtk_container_add(gtk_dialog_get_content_area(dialog), Card(Text("Verify keyboard", "heading"), prompt, note));
        nint skip = gtk_dialog_add_button(dialog, "I don’t have this key", 1);
        On(dialog, "key-press-event", (CloseCallback)((_, ev, _) =>
        {
            if (gdk_event_get_keycode(ev, out ushort code) == 0) return 1;
            if (code == 9) gtk_dialog_response(dialog, -6);
            else if (!flow.Sizes.IsEmpty) return 0;
            else
            {
                var (scan, extended) = VerificationScan(code - 8);
                flow.Press(scan, extended);
                gtk_dialog_response(dialog, 2);
            }
            return 1;
        }));
        try
        {
            while (true)
            {
                gtk_label_set_text(prompt, flow.Prompt);
                gtk_label_set_text(note, flow.Note ?? "");
                gtk_widget_set_sensitive(skip, flow.CanSkip);
                for (int i = 0; i < flow.Sizes.Length; i++)
                    gtk_dialog_add_button(dialog, PcKeyboardVerification.SizeName(flow.Sizes[i]), 10 + i);
                gtk_widget_show_all(dialog);
                int result = gtk_dialog_run(dialog);
                if (result == 1) flow.Skip();
                else if (result != 2)
                {
                    if (result >= 10 && result - 10 < flow.Sizes.Length)
                    {
                        bindingShape = flow.Shape;
                        bindingSize = flow.Sizes[result - 10];
                        bindingVerified = true;
                    }
                    break;
                }
            }
        }
        finally { gtk_widget_destroy(dialog); }
        return Task.CompletedTask;
    }

    nint BindingDialog(string title)
    {
        nint dialog = Dialog();
        gtk_window_set_title(dialog, title);
        gtk_window_set_transient_for(dialog, win);
        gtk_window_set_modal(dialog, true);
        gtk_window_set_default_size(dialog, 480, -1);
        gtk_dialog_add_button(dialog, "Cancel", -6);
        return dialog;
    }

    [DllImport(BindGdk)] static extern nint gdk_display_get_default();
    [DllImport(BindGdk)] static extern nint gdk_keymap_get_for_display(nint display);
    [DllImport(BindGdk)] static extern uint gdk_keymap_get_modifier_state(nint keymap);
    [DllImport(BindGdk)] static extern int gdk_keymap_translate_keyboard_state(nint keymap, uint code, uint state, int group,
        out uint keyval, out int effectiveGroup, out int level, out uint consumed);
    [DllImport("libgtk-3.so.0")] static extern void gtk_style_context_add_provider(nint context, nint provider, uint priority);

    readonly record struct BindingMouse(nint Id, string Name);
    readonly Dictionary<BindingMouse, PointerButtonMap> bindingMice = [];
    BindingMouse? bindingMouse;
    static readonly string[] MousePositions = ["Left", "Right", "Wheel", "Back", "Forward"];
    static readonly string[] MousePrompts =
    [
        "Click the left button.", "Click the right button.", "Press down on the wheel.",
        "Click the side button nearer your wrist.", "Click the side button further forward."
    ];

    static EngineKey? BindingMouseButton(uint button) =>
        LinuxBindings.Button(button switch { 1 or 2 or 3 => (int)button, 8 => 4, 9 => 5, _ => 0 });

    static List<BindingMouse> BindingPointers()
    {
        var devices = new List<BindingMouse>();
        var seat = gdk_display_get_default_seat(gdk_display_get_default());
        nint list = seat == 0 ? 0 : gdk_seat_get_slaves(seat, 1);
        try
        {
            for (var node = list; node != 0; node = Marshal.ReadIntPtr(node, IntPtr.Size))
            {
                nint device = Marshal.ReadIntPtr(node);
                if (gdk_device_get_source(device) != 0) continue;
                string name = Marshal.PtrToStringUTF8(gdk_device_get_name(device)) ?? "Mouse";
                devices.Add(new(device, name));
            }
        }
        finally { if (list != 0) g_list_free(list); }
        // Some compositors expose only a single logical pointer.
        if (devices.Count == 0) devices.Add(new(0, "Mouse"));
        return devices;
    }

    nint VisualMouse(ConfigStudioSession studio, ConfigProfileRead current, LinuxBindings editor)
    {
        var mice = BindingPointers();
        int index = bindingMouse is { } saved ? Math.Max(0, mice.IndexOf(saved)) : 0;
        var chosen = mice[index];
        bindingMice.TryGetValue(chosen, out var learned);
        nint Point(string title, EngineKey? key)
        {
            string label = key is { } found ? LinuxBindings.Label(found) : "Unavailable";
            nint button = Button($"{title} · {label}", () => SelectBindingKey(key!.Value),
                key == bindingKey ? "primary" : "button", key.HasValue);
            if (key is { } physical) gtk_widget_set_tooltip_text(button, editor.Describe(physical));
            return button;
        }
        nint Position(PointerButtonPosition where)
        {
            int number = learned is null ? (int)where : learned.Buttons.GetValueOrDefault(where, -1);
            return Point(MousePositions[(int)where], number is >= 0 and < 5 ? new EngineKey(200 + number) : null);
        }
        var body = new List<nint>
        {
            Row(Text("Pointing device", "heading"), Space(),
                Button("Mouse", () => { bindingTouchpad = false; return Task.CompletedTask; }, bindingTouchpad ? "quiet" : "selected"),
                Button("Touchpad", () => { bindingTouchpad = true; return Task.CompletedTask; }, bindingTouchpad ? "selected" : "quiet"))
        };
        if (bindingTouchpad)
        {
            body.Add(Text("Primary and secondary clicks use the first two mouse binds. Two-finger scrolling uses the wheel.", "muted"));
            body.Add(Row(Point("Primary", LinuxBindings.Button(1)), Point("Secondary", LinuxBindings.Button(3))));
        }
        else
        {
            body.Add(Row(Select([.. mice.Select(mouse => ServerShort(mouse.Name, 40))], index, i =>
            {
                bindingMouse = mice[i];
                return Task.CompletedTask;
            }), Space(), Button("Learn Buttons…", () => LearnMouseAsync(chosen)),
                Button("Reset Buttons", () => { bindingMice.Remove(chosen); return Task.CompletedTask; }, "quiet", learned is not null)));
            body.Add(Row(Position(PointerButtonPosition.Left), Position(PointerButtonPosition.Wheel), Position(PointerButtonPosition.Right)));
            body.Add(Row(Position(PointerButtonPosition.Back), Position(PointerButtonPosition.Forward)));
            if (learned is not null)
                foreach (int extra in learned.Extras)
                    body.Add(extra < 5 ? Point("Extra", new EngineKey(200 + extra)) :
                        Text($"Button {extra + 1} needs a key mapping in your mouse software.", "muted"));
        }
        body.Add(Row(Point("Scroll", LinuxBindings.Wheel(1)), Point("Scroll", LinuxBindings.Wheel(-1))));
        body.Add(Separator());
        body.Add(Text("DPI is saved with the loadout. Button positions and keyboard size apply to this launcher session.", "muted"));
        string dpi = current.Metadata.Dpi?.ToString(CultureInfo.CurrentCulture) ?? "";
        body.Add(Row(Text("Mouse DPI"), Entry(dpi, "Not entered", value => dpi = value), Button("Save DPI", () => AdvancedRun(() =>
        {
            double? parsed = null;
            if (!string.IsNullOrWhiteSpace(dpi))
            {
                if (!double.TryParse(dpi, NumberStyles.Float, CultureInfo.CurrentCulture, out var value) ||
                    !double.IsFinite(value) || value is < 1 or > 100_000)
                {
                    Notice("Enter a DPI from 1 to 100000, or leave it blank.");
                    return;
                }
                parsed = value;
            }
            if (parsed != current.Metadata.Dpi) ConfigMouseDpi.Save(studio, current, parsed);
        }), enabled: !studio.IsReadOnly && studio.State.Draft is null)));
        return Card([.. body]);
    }

    Task LearnMouseAsync(BindingMouse device)
    {
        var flow = new PointerButtonLearning();
        nint dialog = BindingDialog("Learn mouse buttons");
        var prompt = Text("", "heading");
        var note = Text("", "muted");
        var pad = gtk_event_box_new();
        gtk_widget_set_size_request(pad, 460, 162);
        gtk_widget_add_events(pad, 1 << 8);
        gtk_container_add(pad, Card(Text(ServerShort(device.Name, 48), "eyebrow"), prompt, note));
        gtk_container_add(gtk_dialog_get_content_area(dialog), pad);
        nint step = gtk_dialog_add_button(dialog, "I don’t have this button", 1);
        On(dialog, "key-press-event", (CloseCallback)((_, ev, _) =>
        {
            if (BindingKeyboard(ev) is not { } key) return 0;
            if (key.Number == 27) gtk_dialog_response(dialog, -6);
            else if (key.Number is 13 or 191) gtk_dialog_response(dialog, 1);
            else return 0;
            return 1;
        }));
        On(pad, "button-press-event", (CloseCallback)((_, ev, _) =>
        {
            if (flow.IsDone || gdk_event_get_button(ev, out uint button) == 0) return 1;
            if (device.Id != 0 && gdk_event_get_source_device(ev) != device.Id)
            {
                gtk_label_set_text(note, "Use the mouse you selected.");
                return 1;
            }
            if (BindingMouseButton(button) is { } key) flow.Click(key.Number - 200);
            else if (button is >= 10 and <= 255) flow.Click((int)button - 5);
            else return 1;
            gtk_dialog_response(dialog, 2);
            return 1;
        }));
        try
        {
            while (true)
            {
                string instruction = flow.Position is { } position ? MousePrompts[(int)position] :
                    flow.IsCollectingExtras ? "Press any extra buttons, then finish learning." : "Check the buttons you learned.";
                gtk_label_set_text(prompt, instruction);
                string summary = flow.Result is { } result
                    ? string.Join("  ·  ", result.Buttons.OrderBy(pair => pair.Key).Select(pair =>
                        MousePositions[(int)pair.Key] + (pair.Value < 5 ? $" · Mouse {pair.Value + 1}" : " · unavailable")))
                    : flow.Note ?? "Click in this panel. Enter skips a missing button. Escape cancels.";
                gtk_label_set_text(note, summary);
                gtk_button_set_label(step, flow.IsDone ? "Done" : flow.IsCollectingExtras ? "Finish Learning" : "I don’t have this button");
                gtk_widget_show_all(dialog);
                int response = gtk_dialog_run(dialog);
                if (response == 2) continue;
                if (response != 1) break;
                if (flow.Result is { } completed)
                {
                    bindingMice[device] = completed;
                    break;
                }
                flow.Skip();
            }
        }
        finally { gtk_widget_destroy(dialog); }
        return Task.CompletedTask;
    }

    [DllImport(BindGdk)] static extern nint gdk_display_get_default_seat(nint display);
    [DllImport(BindGdk)] static extern nint gdk_seat_get_slaves(nint seat, uint capabilities);
    [DllImport(BindGdk)] static extern int gdk_device_get_source(nint device);
    [DllImport(BindGdk)] static extern nint gdk_device_get_name(nint device);
    [DllImport(BindGdk)] static extern nint gdk_event_get_source_device(nint ev);
    [DllImport("libglib-2.0.so.0")] static extern void g_list_free(nint list);
}
