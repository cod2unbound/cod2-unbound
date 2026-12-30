using System.Globalization;
using System.Runtime.InteropServices;
using CoD2Unbound.Core;
using static Gtk;

namespace CoD2Unbound.Linux;

internal sealed partial class Window
{
    [DllImport("libgtk-3.so.0")] static extern nint gtk_scale_new_with_range(int axis,double lo,double hi,double step);
    [DllImport("libgtk-3.so.0")] static extern void gtk_range_set_value(nint range,double value);
    [DllImport("libgtk-3.so.0")] static extern double gtk_range_get_value(nint range);
    [DllImport("libgtk-3.so.0")] static extern void gtk_scale_set_draw_value(nint scale,int draw);
    nint dpiBox, speedBox, distanceBox;
    LinuxMouseSpeed? mouse;

    nint SpeedPanel(ConfigStudioSession studio, ConfigStudioModel model, ConfigProfileRead current, ConfigSettingSpec spec)
    {
        if (mouse == null || !mouse.Matches(studio, current))
            mouse = new(studio, model, expertRules.Value, () => checkupRules ?? []);
        var editor = mouse;
        static string Number(double? x) => x?.ToString("0.#####",CultureInfo.CurrentCulture) ?? "";
        bool writing = false;
        var problem = Text(editor.Problem ?? editor.SpeedBlock ?? "", "muted");
        Task ApplySpeed()
        {
            if (!editor.Save()) Notice(editor.Problem ?? editor.SpeedBlock ?? "Check your mouse settings.");
            return Task.CompletedTask;
        }
        var cancel = Button("Undo Edits", () => { editor.Cancel(); return Task.CompletedTask; }, "quiet");
        nint scale = 0;
        void Sync(int field)
        {
            writing = true;
            if (field != 1 && editor.Problem == null) gtk_entry_set_text(speedBox, Number(editor.Sensitivity));
            if (field != 2) gtk_entry_set_text(distanceBox, Number(editor.Centimetres));
            if (scale != 0 && field != 3 && editor.Sensitivity is { } speed) gtk_range_set_value(scale, speed);
            gtk_label_set_text(problem, editor.Problem ?? editor.SpeedBlock ?? "");
            gtk_widget_set_sensitive(cancel, editor.HasChanges);
            gtk_widget_set_sensitive(distanceBox, editor.SpeedBlock == null && editor.Dpi != null);
            writing = false;
        }
        speedBox = Entry(Number(editor.Sensitivity), "Speed", value =>
        {
            if (!writing) { editor.EditSensitivity(value); Sync(1); }
        });
        dpiBox = Entry(Number(editor.Dpi), "Optional", value =>
        {
            if (!writing) { editor.EditDpi(value); Sync(0); }
        });
        distanceBox = Entry(Number(editor.Centimetres), "cm", value =>
        {
            if (!writing) { editor.EditDistance(value); Sync(2); }
        });
        gtk_widget_set_sensitive(dpiBox, editor.DpiBlock == null);
        gtk_widget_set_sensitive(speedBox, editor.SpeedBlock == null);
        void NumberField(nint field, string label)
        {
            RecordingAccessible(field, label);
            gtk_entry_set_width_chars(field, 8);
            gtk_widget_set_hexpand(field, false);
            CommitEntry(label, field, () => editor.CanSave, ApplySpeed);
        }
        NumberField(speedBox, "Sensitivity");
        NumberField(dpiBox, "Mouse DPI");
        NumberField(distanceBox, "Centimetres per turn");
        var lines = new List<nint>();
        if (spec.SliderRange is { } range)
        {
            scale = gtk_scale_new_with_range(0, Math.Min(range.Min, editor.Sensitivity ?? range.Min),
                Math.Max(range.Max, editor.Sensitivity ?? range.Max), 0.01);
            gtk_widget_set_hexpand(scale, true);
            gtk_widget_set_sensitive(scale, editor.SpeedBlock == null);
            gtk_scale_set_draw_value(scale, 0);
            On(scale, "value-changed", (Click)((widget, _) =>
            {
                if (!writing) { editor.EditSensitivity(Number(gtk_range_get_value(widget))); Sync(3); }
            }));
            RecordingAccessible(scale, "Sensitivity");
            settingEditors["Sensitivity slider"] = scale;
            var page = shown;
            int EndAdjustment(nint widget, nint ev, nint data)
            {
                if (!writing && page == shown && editor.CanSave) Queue(ApplySpeed, keepEditorFocus: true);
                return 0;
            }
            On(scale, "button-release-event", (CloseCallback)EndAdjustment);
            On(scale, "key-release-event", (CloseCallback)EndAdjustment);
            On(scale, "scroll-event", (CloseCallback)((_, _, _) =>
            {
                // GTK applies a wheel step in the default handler after this signal.
                ui.Post(_ => EndAdjustment(0, 0, 0), null);
                return 0;
            }));
            lines.Add(Row(Text("Sensitivity"), scale, speedBox));
        }
        else lines.Add(Row(Text("Sensitivity"), speedBox));
        lines.Add(Row(Text("Mouse DPI"), dpiBox, Space(), Text("cm per turn"), distanceBox));
        lines.Add(Text("DPI helps estimate the distance for one full turn. It doesn’t change your mouse.", "muted"));
        lines.Add(Row(Grow(problem), cancel));
        Sync(1);
        return Box(true, 6, [.. lines]);
    }
}
