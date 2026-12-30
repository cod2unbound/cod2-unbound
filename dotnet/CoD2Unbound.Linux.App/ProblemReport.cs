using System.Runtime.InteropServices;
using CoD2Unbound.Core;
using static Gtk;

namespace CoD2Unbound.Linux;

internal sealed partial class Window
{
    // Only the last reviewed, cleaned description survives closing the dialog.
    // It never goes to disk or into the diagnostic ZIP.
    PlayerReport? reportDraft;

    async Task<LinuxProblemReport> CurrentReportAsync()
    {
        var settings = app.Settings;
        try
        {
            if ((await DisplayProfileAsync())?.RequestedResolution is { } size)
                settings = settings with { Resolution = size };
        }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException or InvalidDataException)
        {
            settings = settings with { Resolution = "" };
        }
        return LinuxProblemReport.Create(launcher.Version, settings);
    }

    static bool CopyReportText(string text)
    {
        if (ProblemReportBlanker.CarriesKey(text)) return false;
        nint clipboard = gtk_clipboard_get(gdk_atom_intern("CLIPBOARD", 0));
        if (clipboard == 0) return false;
        gtk_clipboard_set_text(clipboard, text, -1);
        return true;
    }

    [DllImport(EditorGtk)] static extern void gtk_text_view_set_wrap_mode(nint view, int mode);
    [DllImport(EditorGtk)] static extern void gtk_text_view_set_input_hints(nint view, int hints);
    [DllImport(EditorGtk)] static extern void gtk_text_view_set_accepts_tab(nint view, bool value);

    static nint ReportEditor(string title, bool editable)
    {
        nint field = Widget(gtk_text_view_new(), "report-words");
        gtk_text_view_set_wrap_mode(field, 3); // GTK_WRAP_WORD_CHAR
        gtk_text_view_set_accepts_tab(field, false);
        gtk_text_view_set_editable(field, editable);
        // GTK 3 rejects the entire hint set if it contains the GTK 4 private flag.
        gtk_text_view_set_input_hints(field, 1 << 1); // GTK_INPUT_HINT_NO_SPELLCHECK
        RecordingAccessible(field, title);
        return field;
    }

    static nint ReportChoices(string title, IEnumerable<string> values, int index)
    {
        var box = gtk_combo_box_text_new();
        gtk_combo_box_text_append_text(box, "Not sure");
        foreach (var item in values) gtk_combo_box_text_append_text(box, item);
        gtk_combo_box_set_active(box, index + 1);
        RecordingAccessible(box, title);
        return box;
    }

    async Task OpenReportFormAsync()
    {
        var report = await CurrentReportAsync();
        var draft = reportDraft ?? report.Draft;
        nint dialog = Dialog();
        nint style = gtk_css_provider_new();
        try
        {
            string css = "#report-words, #report-words text { padding: 5px; background-color: " +
                (lightAppearance ? "#fffdf7; caret-color: #6b4a12;" : "#0d0f0b; caret-color: #e4c782;") + " }";
            gtk_css_provider_load_from_data(style, css, -1, 0);
            gtk_style_context_add_provider_for_screen(gdk_screen_get_default(), style, 600);
            gtk_window_set_title(dialog, "Report a problem");
            gtk_window_set_transient_for(dialog, win);
            gtk_window_set_modal(dialog, true);
            gtk_window_set_default_size(dialog, Math.Min(680, gtk_widget_get_allocated_width(win) - 48),
                Math.Min(680, gtk_widget_get_allocated_height(win) - 72));
            nint clear = gtk_dialog_add_button(dialog, "Clear Draft", 1);
            gtk_dialog_add_button(dialog, "Close", -6);
            nint back = gtk_dialog_add_button(dialog, "Back", 2);
            nint review = WithSymbol(Widget(gtk_dialog_add_button(dialog, "Preview Report", 3), "primary"), "eye");
            nint copy = WithSymbol(Widget(gtk_dialog_add_button(dialog, "Copy Text", 4), "primary"), "copy");
            gtk_dialog_set_default_response(dialog, -6);

            List<nint> rows = [
                Row(Icon("bug", 22), Text("Describe the problem", "heading")),
                Text("Nothing is sent. Leave out personal information. Review the text before copying it."),
                Text("Only the last preview stays in memory until you clear it or quit. Closing discards unreviewed changes.", "muted")
            ];
            var fields = new Dictionary<ReportWords, (nint View, nint Buffer)>();
            foreach (var words in Enum.GetValues<ReportWords>())
            {
                string title = PlayerReport.Title(words);
                nint field = ReportEditor(title, true);
                nint buffer = gtk_text_view_get_buffer(field);
                fields[words] = (field, buffer);
                nint hint = Text("", "muted");
                int limit = PlayerReport.Limit(words);
                void Count()
                {
                    int count = gtk_text_buffer_get_char_count(buffer);
                    gtk_label_set_text(hint, count > limit ? $"Shorten to {limit:N0} letters" :
                        PlayerReport.Note(words, ReadEditor(buffer)));
                }
                gtk_text_buffer_set_text(buffer, draft[words], -1);
                Count();
                On(buffer, "changed", (Click)((_, _) => Count()));
                var scroll = Scroll(field);
                gtk_widget_set_vexpand(scroll, false);
                gtk_widget_set_size_request(scroll, -1, words == ReportWords.What ? 78 : 58);
                rows.Add(Row(Text(title), Space(), hint));
                rows.Add(scroll);
            }
            var places = Enum.GetValues<ReportPlace>();
            var frequencies = Enum.GetValues<ReportOften>();
            nint where = ReportChoices("Where", places.Select(p => PlayerReport.Title(p)),
                Array.FindIndex(places, p => p == draft.Place));
            nint often = ReportChoices("How often", frequencies.Select(p => p.ToString()),
                Array.FindIndex(frequencies, p => p == draft.Often));
            rows.Add(Row(Text("Where"), where, Space(), Text("How often"), often));
            rows.Add(Separator());
            rows.Add(Text("Include these details in the copied text", "heading"));
            var choices = new Dictionary<ReportFact, nint>();
            foreach (var (key, value) in report.Facts.OrderBy(pair => pair.Key))
            {
                nint toggle = gtk_check_button_new_with_label(PlayerReport.Title(key));
                choices.Add(key, toggle);
                gtk_toggle_button_set_active(toggle, draft.Facts.ContainsKey(key));
                rows.Add(Row(toggle, Text(value, "muted")));
            }

            nint editor = Scroll(Card([.. rows]));
            nint text = ReportEditor("Text to copy", false);
            nint preview = Card(Text("Review the text to copy", "heading"),
                Text("Check for private details before sharing. Other apps may keep a clipboard history. The diagnostics ZIP is separate.", "muted"),
                Scroll(text));
            gtk_widget_set_vexpand(preview, true);
            nint notice = Text("", "warning");
            var body = gtk_dialog_get_content_area(dialog);
            gtk_box_pack_start(body, editor, true, true, 0);
            gtk_box_pack_start(body, preview, true, true, 0);
            gtk_box_pack_start(body, notice, false, false, 6);
            gtk_widget_show_all(dialog);

            string? reviewed = null;
            void Stage(string? content)
            {
                reviewed = content;
                gtk_label_set_text(notice, "");
                gtk_text_buffer_set_text(gtk_text_view_get_buffer(text), content ?? "", -1);
                foreach (var item in new[] { editor, review, clear }) gtk_widget_set_visible(item, content is null);
                foreach (var item in new[] { preview, back, copy }) gtk_widget_set_visible(item, content is not null);
                gtk_widget_grab_focus(content is null ? fields[ReportWords.What].View : text);
            }
            Stage(null);
            while (true)
            {
                switch (gtk_dialog_run(dialog))
                {
                    case 1:
                        reportDraft = null;
                        foreach (var field in fields.Values) gtk_text_buffer_set_text(field.Buffer, "", -1);
                        gtk_combo_box_set_active(where, 0);
                        gtk_combo_box_set_active(often, 0);
                        Stage(null);
                        break;
                    case 2:
                        Stage(null);
                        break;
                    case 3:
                        Validate();
                        break;
                    case 4 when reviewed is not null:
                        gtk_label_set_text(notice, CopyReportText(reviewed) ? "Text copied." :
                            "Couldn’t copy the text. Select it in the preview and copy it manually.");
                        break;
                    default:
                        return;
                }
            }

            void Validate()
            {
                int place = gtk_combo_box_get_active(where) - 1, frequency = gtk_combo_box_get_active(often) - 1;
                var selected = report.Facts.RemoveRange(choices.Where(pair =>
                    gtk_toggle_button_get_active(pair.Value) == 0).Select(pair => pair.Key));
                var input = new PlayerReport
                {
                    Place = place >= 0 ? places[place] : null,
                    Often = frequency >= 0 ? frequencies[frequency] : null,
                    Facts = selected
                };
                foreach (var (words, field) in fields)
                {
                    // GTK counts Unicode characters. Core also enforces its UTF-16
                    // limit after redaction, which may expand a short value.
                    if (gtk_text_buffer_get_char_count(field.Buffer) > PlayerReport.Limit(words))
                    {
                        gtk_label_set_text(notice, PlayerReport.Title(words) + "  Shorten this field before previewing.");
                        gtk_widget_grab_focus(field.View);
                        return;
                    }
                    input = input.With(words, ReadEditor(field.Buffer));
                }
                var result = report.ReviewDescription(input);
                if (result.Text is null)
                {
                    var first = result.Problems.Keys.Min();
                    gtk_label_set_text(notice, PlayerReport.Title(first) + "  " + result.Problems[first]);
                    gtk_widget_grab_focus(fields[first].View);
                    return;
                }
                reportDraft = result.Clean;
                foreach (var (words, field) in fields)
                    gtk_text_buffer_set_text(field.Buffer, result.Clean[words], -1);
                Stage(result.Text);
            }
        }
        finally
        {
            gtk_widget_destroy(dialog);
            gtk_style_context_remove_provider_for_screen(gdk_screen_get_default(), style);
            g_object_unref(style);
        }
    }
}
