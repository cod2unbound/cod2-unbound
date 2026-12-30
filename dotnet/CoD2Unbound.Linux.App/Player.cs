using CoD2Unbound.Core;
using System.Runtime.InteropServices;
using System.Security;
using System.Text;
using static Gtk;

namespace CoD2Unbound.Linux;

internal sealed partial class Window
{
    LinuxPlayerCard? playerCard;
    nint playerInput;
    bool playerColors;
    int playerStart, playerEnd;
    bool PlayerOpen => playerCard is not null;

    [DllImport("libgtk-3.so.0")] static extern void gtk_label_set_markup(nint label, string markup);
    [DllImport("libgtk-3.so.0")] static extern nint gtk_bin_get_child(nint bin);
    [DllImport("libgtk-3.so.0")] static extern void gtk_widget_set_tooltip_text(nint widget, string text);
    [DllImport("libgtk-3.so.0")] static extern void gtk_widget_set_no_show_all(nint widget, bool noShow);
    [DllImport("libgtk-3.so.0")] static extern int gtk_editable_get_position(nint entry);
    [DllImport("libgtk-3.so.0")] static extern int gtk_editable_get_selection_bounds(nint entry, out int start, out int end);
    [DllImport("libgtk-3.so.0")] static extern void gtk_editable_select_region(nint entry, int start, int end);

    async Task TogglePlayer()
    {
        if (PlayerOpen) { await LeavePlayerAsync(); return; }
        if (!await LeaveAdvancedBindsAsync()) return;
        var card = new LinuxPlayerCard(app);
        await card.LoadAsync();
        playerCard = card;
        playerColors = false;
        playerStart = playerEnd = card.Name.EnumerateRunes().Count();
        jumpOpen = showHelp = false;
    }

    nint PlayerName(string value)
    {
        var label = SingleLine(QuakeColors.Plain(value), "name");
        var palette = lightAppearance ? PlayerLight : PlayerDark;
        gtk_label_set_markup(label, string.Concat(QuakeColors.Runs(value).Select(run =>
            $"<span foreground='{palette[run.Code]}'>{SecurityElement.Escape(run.Text)}</span>")));
        return label;
    }

    nint PlayerButton(bool plate = false)
    {
        var name = PlayerName(homePlayer);
        var detail = home?.ActiveLoadout is { } loadout ? loadout + " loadout" :
            home?.NeedsKey == true ? "CD key needed" : "Player card";
        var face = plate
            ? Box(false, 10, Widget(Icon("dog-tag", 29), "dog-tag"),
                Grow(Box(true, 3, name, SingleLine(detail, "muted"))), Icon("chevron-right", 13))
            : Box(false, 6, Icon("dog-tag", 18), name);
        var button = Tile("Player", face, TogglePlayer, plate ? "player-plate" : "quiet",
            PlayerOpen || launcher.Desktop.Review is null);
        gtk_widget_set_tooltip_text(button, QuakeColors.Plain(homePlayer) + " · " + detail);
        return button;
    }

    async Task<bool> LeavePlayerAsync()
    {
        if (playerCard is { HasChanges: true } && !await AskAsync("Discard name changes?",
            "Your changes to the player name haven’t been saved.", "Discard")) return false;
        playerCard = null;
        playerInput = 0;
        return true;
    }

    // The preview uses the board's name colours on each background. Team colours
    // use their usual blue and red until the game supplies the current teams.
    static readonly string[] PlayerDark =
        ["#b4ab96", "#d9765c", "#8fbf7a", "#d9b25c", "#7fa6e6", "#7fb6d9", "#c59ad9", "#f3eddf", "#7fa6e6", "#d9765c"];
    static readonly string[] PlayerLight =
        ["#161610", "#a8412a", "#3b7429", "#85600c", "#2c5ba6", "#1c6a90", "#77469a", "#26251d", "#2c5ba6", "#a8412a"];

    nint PlayerPanel(nint body)
    {
        if (playerCard is not { } card) return body;
        searchBox = jumpBox = 0;
        bool readOnly = card.ReadOnly;
        bool editable = !readOnly && card.Active is not null;
        var colors = lightAppearance ? PlayerLight : PlayerDark;
        nint tag = Text(card.Tag, "code");
        gtk_label_set_max_width_chars(tag, 14);
        gtk_label_set_xalign(tag, .5f);
        gtk_label_set_justify(tag, 2);
        nint version = Text(app.Settings.Engine == GameEdition.Original ? "COD2 · 1.3" : "COD2X · 1.4", "muted");
        gtk_label_set_xalign(version, .5f);
        nint plate = Widget(Box(true, 5, Icon("tags", 26), tag, version), "plate");
        gtk_widget_set_size_request(plate, 120, 94);
        gtk_widget_set_valign(plate, 1);

        nint preview = Text("");
        nint problem = Text("", "warning");
        nint done = Button("Done", async () =>
        {
            if (await CommitAsync(null)) await LeavePlayerAsync();
        }, "primary");
        nint selection = 0;

        async Task<bool> CommitAsync(string? id)
        {
            if (card.HasChanges && card.Problem is { } issue) { Notice(issue); return false; }
            try
            {
                if (id is null) await card.SaveAsync();
                else await card.SelectAsync(id);
                playerStart = playerEnd = card.Name.EnumerateRunes().Count();
                return true;
            }
            catch (ConfigProfileException error) { Notice(error.Message); }
            catch (ConfigEditException error) { Notice(error.Message); }
            return false;
        }

        void Preview()
        {
            gtk_label_set_text(tag, card.Tag);
            string markup = string.Concat(card.Preview.Select(run =>
                $"<span foreground='{colors[run.Code]}' weight='bold'>{SecurityElement.Escape(run.Text)}</span>"));
            gtk_label_set_markup(preview, markup);
            string? issue = card.Problem;
            gtk_label_set_text(problem, issue ?? "");
            bool valid = !card.HasChanges || issue is null;
            gtk_widget_set_sensitive(done, valid && (!card.HasChanges || editable));
            if (selection != 0) gtk_widget_set_sensitive(selection, valid && !readOnly);
        }

        nint input = playerInput = Entry(card.Name, SetupPlayer.Unknown, text =>
        {
            if (card.Edit(text)) Preview();
            else gtk_label_set_text(problem, "Close the game before editing your player name.");
        });
        gtk_widget_set_sensitive(input, editable);
        On(input, "activate", (Click)((_, _) => Queue(async () =>
        {
            if (await CommitAsync(null)) await LeavePlayerAsync();
        })));
        On(input, "map", (Click)((widget, _) =>
        {
            if (!editable) return;
            gtk_widget_grab_focus(widget);
            gtk_editable_select_region(widget, playerStart, playerEnd);
        }));

        void RememberSelection()
        {
            if (gtk_editable_get_selection_bounds(playerInput, out playerStart, out playerEnd) == 0)
                playerStart = playerEnd = gtk_editable_get_position(playerInput);
        }
        nint palette = Button(playerColors ? "Hide Colours" : "Add Colours…", () =>
        {
            RememberSelection();
            playerColors = !playerColors;
            return Task.CompletedTask;
        }, "quiet", editable);
        var editor = Stack(Text("PLAYER", "eyebrow"), Text("Name other players see", "muted"), input,
            Row(Text("Shows as", "muted"), preview, Space(), palette));
        gtk_widget_set_hexpand(editor, true);
        List<nint> fields = [Row(plate, editor)];
        if (playerColors)
        {
            List<nint> swatches = [];
            for (int i = 0; i < LinuxPlayerCard.Colors.Length; ++i)
            {
                int code = i;
                nint chip = Button($"^{code}", () =>
                {
                    RememberSelection();
                    // GTK positions are Unicode scalar offsets, the editor uses UTF-16.
                    int start = PlayerOffset(card.Name, playerStart);
                    int end = PlayerOffset(card.Name, playerEnd);
                    int caret = card.InsertColor(code, start, end - start);
                    playerStart = playerEnd = card.Name[..caret].EnumerateRunes().Count();
                    return Task.CompletedTask;
                }, "button", editable);
                gtk_widget_set_tooltip_text(chip, $"^{code} · {LinuxPlayerCard.Colors[code]}");
                gtk_label_set_markup(gtk_bin_get_child(chip), $"<span foreground='{colors[code]}' weight='bold'>● ^{code}</span>");
                swatches.Add(chip);
            }
            fields.Add(Row([.. swatches]));
            fields.Add(Text("Colour codes ^0 to ^9 colour the letters after them.", "muted"));
        }

        fields.Add(problem);
        fields.Add(Separator());
        if (!card.Choices.IsEmpty)
        {
            var choices = card.Choices.ToArray();
            selection = Select([.. choices.Select(profile => profile.DisplayName)],
                Array.FindIndex(choices, profile => profile.IsActive), async i => { await CommitAsync(choices[i].Id); });
            fields.Add(Row(Text("Loadout for your next game"), Space(), selection));
        }
        fields.Add(KeyActions());
        string note = readOnly ? "Close the game before editing your player name." :
            card.Active is { } profile ? $"Done saves your name to {profile.DisplayName}. Switching loadouts saves it first." :
            "Choose a loadout to save your name.";
        fields.Add(Row(Text(note, "muted"), Space(), Button("Cancel", async () => { await LeavePlayerAsync(); }, "quiet"), done));
        Preview();
        nint panel = Card([.. fields]);
        gtk_widget_set_size_request(panel, 680, -1);
        gtk_widget_set_halign(panel, 3);
        gtk_widget_set_margin_top(panel, 28);
        if (body == 0) return panel;
        // Keep a supplied page owned by the window until the next render.
        gtk_widget_set_no_show_all(body, true);
        gtk_widget_set_visible(body, false);
        return Stack(panel, body);
    }

    static int PlayerOffset(string text, int position)
    {
        int offset = 0;
        foreach (Rune rune in text.EnumerateRunes())
        {
            if (position-- <= 0) break;
            offset += rune.Utf16SequenceLength;
        }
        return offset;
    }
}
