using System.Runtime.InteropServices;
using System.Text;
using static Gtk;
using CoD2Unbound.Core;

namespace CoD2Unbound.Linux;

internal sealed partial class Window
{
    readonly Lazy<ConfigRules> expertRules = new(ConfigRules.LoadBundled);
    string? expertComparison;
    LinuxSetupComparison? expertPlayer;
    bool expertDifferences;
    ConfigExpertFilter expertFilter;
    nint firstNote;

    nint ExpertTools(ConfigStudioSession studio, ConfigProfileRead current)
    {
        var others = studio.State.Profiles.Where(p => p.Id != current.Profile.Id).ToArray();
        int index = Array.FindIndex(others, p => p.Id == expertComparison);
        if (index < 0) expertComparison = null;
        if (expertPlayer?.Dialect != studio.Dialect)
        {
            expertPlayer = null;
            expertDifferences = false;
        }
        Task FilterBy(ConfigExpertFilter mode, bool differences = false)
        {
            expertDifferences = differences;
            expertFilter = mode;
            configOffset = 0;
            configQuery = configSearch = "";
            return Task.CompletedTask;
        }
        nint Filter(string title, ConfigExpertFilter mode) => Button(title, () => FilterBy(mode),
            !expertDifferences && expertFilter == mode && configSearch == "" ? "selected" : "quiet");
        List<string> labels = ["None", ..others.Select(p => p.DisplayName)];
        if (expertPlayer != null) labels.Add($"{expertPlayer.Player} · Player Setups");
        var tools = Row(Filter("By Group", ConfigExpertFilter.Group), Filter("Changed", ConfigExpertFilter.Changed),
            Filter("Locked", ConfigExpertFilter.Locked), Button("Edit as Text", () =>
            {
                EditLoadoutText(studio, current);
                return Task.CompletedTask;
            }, "quiet"), Space(),
            Text("Compare with"), Select([.. labels], expertPlayer == null ? index + 1 : labels.Count - 1, i =>
            {
                if (i > others.Length) return Task.CompletedTask;
                expertPlayer = null;
                expertDifferences = false;
                expertComparison = i == 0 ? null : others[i - 1].Id;
                configOffset = 0;
                return Task.CompletedTask;
            }));
        if (expertPlayer is not { } player) return tools;
        return Stack(tools, Row(Button("Differences", () => FilterBy(ConfigExpertFilter.Group, true),
            expertDifferences ? "selected" : "quiet"), Text($"{player.Player} · {player.Credit}", "muted")),
            Text($"Take Theirs copies one setting to {current.Profile.DisplayName}. History keeps the previous value.", "muted"));
    }

    nint ExpertActions(ConfigStudioSession studio, ConfigStudioModel model, ConfigProfileRead current,
        ConfigSettingState setting, ConfigProfileRead? other)
    {
        var spec = setting.Spec;
        var editor = new LinuxExpertSettings(studio, model, current);
        bool edit = !studio.IsReadOnly && studio.State.Draft == null;
        var policies = checkupRules ?? [];
        bool change = edit && model.TakeTheirsBlock(spec, studio.State, expertRules.Value, policies, "the selected rules") == null;
        Task Update(Action work)
        {
            try { work(); }
            catch (InvalidDataException e) { Notice(e.Message); }
            catch (Exception e) when (e is IOException or InvalidOperationException or UnauthorizedAccessException or ConfigEditException)
            {
                Notice("Couldn’t save this setting. Check the current loadout and try again.");
            }
            return Task.CompletedTask;
        }
        List<nint> actions = [
            Button(setting.Locked ? "Unlock" : "Lock", () => Update(() => editor.Lock(spec, !setting.Locked)), "quiet", edit),
            Button("Restore Default", () => Update(() => editor.Reset(spec)), "quiet", change && setting.Changed)];
        var compared = expertPlayer is { } player ? editor.Compare(spec, player) :
            other != null ? editor.Compare(spec, other) : null;
        if (compared is { } difference)
        {
            actions.Add(Text($"{difference.Source}  ·  {difference.Label}", "muted"));
            actions.Add(Button(expertPlayer != null ? "Take Theirs" : "Take Value",
                () => Update(() => editor.Take(difference, expertRules.Value, policies)), "button", change));
        }
        string note = setting.Note ?? "";
        if (!LinuxExpertSettings.Visible(note))
            return Stack(Row([.. actions]), Text("This note contains private text and is hidden.", "muted"));
        var entry = Entry(note, "Why it’s set this way", value => note = value);
        if (firstNote == 0) firstNote = entry;
        return Stack(Row([.. actions]), Row(entry, Button("Save Note", () => Update(() => editor.Note(spec, note)), "quiet", edit),
            Button("Remove Note", () => Update(() => editor.Note(spec, "")), "quiet", edit && setting.Note != null)));
    }
    // GtkTextIter is caller-owned opaque storage. GTK 3 needs 80 bytes on
    // 64-bit Linux. The iterators only live until the buffer is next edited.
    [StructLayout(LayoutKind.Sequential, Size = 80)] struct TextIter { }
    const string EditorGtk = "libgtk-3.so.0";
    [DllImport(EditorGtk)] static extern nint gtk_text_view_new();
    [DllImport(EditorGtk)] static extern nint gtk_text_view_get_buffer(nint view);
    [DllImport(EditorGtk)] static extern void gtk_text_view_set_monospace(nint view, bool monospace);
    [DllImport(EditorGtk)] static extern void gtk_text_view_set_editable(nint view, bool editable);
    [DllImport(EditorGtk)] static extern void gtk_text_buffer_set_text(nint buffer, string value, int length);
    [DllImport(EditorGtk)] static extern int gtk_text_buffer_get_char_count(nint buffer);
    [DllImport(EditorGtk)] static extern void gtk_text_buffer_get_bounds(nint buffer, out TextIter start, out TextIter end);
    [DllImport(EditorGtk)] static extern nint gtk_text_buffer_get_text(nint buffer, in TextIter start, in TextIter end, bool hidden);

    static string ReadEditor(nint buffer)
    {
        gtk_text_buffer_get_bounds(buffer, out var first, out var last);
        nint text = gtk_text_buffer_get_text(buffer, in first, in last, true);
        try { return Marshal.PtrToStringUTF8(text) ?? ""; }
        finally { g_free(text); }
    }

    bool PrivateConfig(ConfigDocument document, string text)
    {
        if (text.Contains('\0') || text.Split('\n').Any(line => GameSessionLog.Filter(line, [], "") != line)) return true;
        var safety = new ConfigImportSafety(new ConfigImportCatalogAdapter(configCatalog.Value));
        return safety.Review(new(new(ConfigImportSourceKind.Paste), "loadout.cfg", [new("loadout.cfg", document)], []))
            .Candidates.Any(row => row.Reasons.Contains(ConfigImportRisk.Credential));
    }

    void EditLoadoutText(ConfigStudioSession studio, ConfigProfileRead source)
    {
        var mode = studio.Dialect == ConfigDialect.Stock ? ConfigCatalogMode.Stock : ConfigCatalogMode.Cod2x;
        string original = "", newline = "";
        bool Load(ConfigProfileRead version)
        {
            string bytes = Encoding.Latin1.GetString(version.Document.Serialized.AsSpan());
            if (PrivateConfig(version.Document, bytes)) return false;
            source = version;
            newline = bytes.Contains("\r\n", StringComparison.Ordinal) ? "\r\n" : "\n";
            original = bytes.ReplaceLineEndings("\n");
            return true;
        }
        if (!Load(source))
        {
            Notice("This loadout contains private or hidden text. Use the setting controls or Check a Config to review it safely.");
            return;
        }

        nint dialog = gtk_dialog_new();
        try
        {
            gtk_window_set_title(dialog, "Loadout as text");
            gtk_window_set_transient_for(dialog, win);
            gtk_window_set_modal(dialog, true);
            gtk_window_set_default_size(dialog, 760, 550);
            gtk_dialog_add_button(dialog, "Show Controls", -6);
            gtk_dialog_add_button(dialog, "Revert", 1);
            nint apply = Widget(gtk_dialog_add_button(dialog, "Apply Edits", -3), "primary");
            var editor = gtk_text_view_new();
            gtk_text_view_set_monospace(editor, true);
            gtk_text_view_set_editable(editor, !studio.IsReadOnly);
            nint buffer = gtk_text_view_get_buffer(editor);
            var view = Scroll(editor);
            gtk_scrolled_window_set_policy(view, 1, 1);
            var status = Text("", "muted");
            var issues = Text("", "warning");
            var report = Scroll(issues);
            gtk_widget_set_size_request(report, -1, 90);
            gtk_widget_set_vexpand(report, false);
            var content = Card(Text(source.Profile.DisplayName, "heading"), view, status, report);
            gtk_widget_set_vexpand(content, true);
            gtk_container_add(gtk_dialog_get_content_area(dialog), content);

            bool changed = false, canApply = false;
            string draft = "";
            void Inspect()
            {
                canApply = false;
                changed = true;
                gtk_widget_set_sensitive(apply, false);
                try
                {
                    if (gtk_text_buffer_get_char_count(buffer) > 65_535)
                    {
                        gtk_label_set_text(status, "The game reads up to 65,535 bytes.");
                        gtk_label_set_text(issues, "Shorten this config before saving.");
                        return;
                    }
                    string value = ReadEditor(buffer);
                    changed = value != original;
                    draft = value.ReplaceLineEndings(newline);
                    var review = ConfigTextCheck.Inspect(draft, studio.Dialect, configCatalog.Value, mode);
                    gtk_label_set_text(status, $"{draft.Length:N0} / 65,535  ·  {review.Issues.Length} findings");
                    gtk_label_set_text(issues, string.Join("\n", review.Issues.OrderByDescending(row => row.Blocking)
                        .Select(row => $"Line {row.Line}, column {row.Column}  ·  {row.Message}")));
                    canApply = changed && review.CanApply && !studio.IsReadOnly;
                    gtk_widget_set_sensitive(apply, canApply);
                }
                catch (Exception)
                {
                    gtk_label_set_text(status, "Couldn’t check your changes.");
                    gtk_label_set_text(issues, "Revert or check this text before saving.");
                }
            }
            On(buffer, "changed", (Click)((_, _) => Inspect()));
            On(dialog, "key-press-event", (CloseCallback)((_, ev, _) =>
            {
                if (gdk_event_get_keyval(ev, out uint key) == 0 || gdk_keyval_to_lower(key) != 's' ||
                    gdk_event_get_state(ev, out uint state) == 0 || (state & 4) == 0) return 0;
                if (canApply) gtk_dialog_response(dialog, -3);
                return 1;
            }));
            gtk_text_buffer_set_text(buffer, original, -1);
            Inspect();
            gtk_widget_show_all(dialog);
            while (true)
            {
                gtk_widget_grab_focus(editor);
                int response = gtk_dialog_run(dialog);
                try
                {
                    if (response == 1)
                    {
                        if (!Load(studio.ReadProfile(source.Profile.Id)))
                        {
                            gtk_label_set_text(issues, "The new version contains private or hidden text. Use the setting controls.");
                            continue;
                        }
                        gtk_text_buffer_set_text(buffer, original, -1);
                        Inspect();
                        continue;
                    }
                    if (!changed) return;
                    if (response != -3)
                    {
                        int answer = ConfirmTextExit(dialog, canApply);
                        if (answer == 1) return;
                        if (answer != -3) continue;
                    }
                    if (!canApply || studio.IsReadOnly) continue;
                    if (PrivateConfig(new ConfigDocument(ConfigDocument.Encode(draft), studio.Dialect), draft))
                    {
                        gtk_label_set_text(issues, "Remove private details before saving this loadout.");
                        continue;
                    }
                    ConfigExpertEdits.ApplyText(studio, source, draft, configCatalog.Value, mode);
                    Notice("Text edits saved to this loadout’s History.");
                    return;
                }
                catch (ConfigProfileException error) when (error.Failure == ConfigProfileFailure.Conflict)
                {
                    gtk_label_set_text(issues, "This loadout changed on disk. Revert to load the new version and discard your text edits.");
                }
                catch (Exception error) when (error is IOException or UnauthorizedAccessException or ConfigEditException or InvalidDataException)
                {
                    gtk_label_set_text(issues, "Couldn’t update this loadout. Close the game and check the folder before trying again.");
                }
            }
        }
        finally { gtk_widget_destroy(dialog); }
    }

    static int ConfirmTextExit(nint parent, bool canApply)
    {
        nint dialog = gtk_dialog_new();
        try
        {
            gtk_window_set_title(dialog, "Apply your text edits?");
            gtk_window_set_modal(dialog, true);
            gtk_window_set_transient_for(dialog, parent);
            gtk_container_add(gtk_dialog_get_content_area(dialog), Card(Text("Your text edits haven’t been saved.")));
            gtk_dialog_add_button(dialog, "Keep Editing", -6);
            gtk_dialog_add_button(dialog, "Discard Edits", 1);
            gtk_widget_set_sensitive(gtk_dialog_add_button(dialog, "Apply Edits", -3), canApply);
            gtk_dialog_set_default_response(dialog, -6);
            gtk_widget_show_all(dialog);
            return gtk_dialog_run(dialog);
        }
        finally { gtk_widget_destroy(dialog); }
    }
}
