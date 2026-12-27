using System.Globalization;
using System.Runtime.InteropServices;
using System.Security;
using CoD2Unbound.Core;
using static Gtk;

namespace CoD2Unbound.Linux;

internal sealed partial class Window
{
    [DllImport("libgtk-3.so.0")] static extern nint gtk_widget_get_accessible(nint widget);
    [DllImport("libatk-1.0.so.0")] static extern void atk_object_set_name(nint accessible, string name);
    [DllImport("libgtk-3.so.0")] static extern nint gtk_progress_bar_new();
    [DllImport("libgtk-3.so.0")] static extern void gtk_progress_bar_set_fraction(nint bar, double fraction);
    [DllImport("libgtk-3.so.0")] static extern void gtk_box_set_homogeneous(nint box, bool homogeneous);

    static void RecordingAccessible(nint widget, string words)
    {
        if (gtk_widget_get_accessible(widget) is var accessible && accessible != 0)
            atk_object_set_name(accessible, words);
    }

    nint RecordingName(string name)
    {
        nint label = Text("");
        var colors = lightAppearance ? PlayerLight : PlayerDark;
        string markup = string.Concat(RecordingText.Runs(name).Select(run =>
            $"<span foreground='{colors[run.Code]}' weight='bold'>{SecurityElement.Escape(run.Text)}</span>"));
        gtk_label_set_markup(label, RecordingText.Isolated(markup));
        gtk_widget_set_hexpand(label, true);
        return label;
    }

    // Only the chosen map changes with the round. Player counts always cover that whole map.
    void RecordingPlayers(List<nint> details, RecordingPage page)
    {
        var people = from part in page.PlayersIn(libraryRound)
                     from team in part.Teams from player in team.Players
                     select (Part: part, Player: player);
        int count = people.Count();
        if (count == 0)
        {
            details.Add(Text("No players recorded.", "muted"));
            return;
        }
        details.Add(LibraryPages(count, true));
        bool compact = gtk_widget_get_allocated_width(win) < 1120;
        nint Column(string value, string style)
        {
            nint label = Text(value, style);
            gtk_label_set_xalign(label, 1);
            gtk_widget_set_size_request(label, compact ? 43 : 80, -1);
            return label;
        }
        foreach (var group in people.Skip(libraryEventPage * 10).Take(10).GroupBy(row => row.Part.Id))
        {
            var part = group.First().Part;
            if (page.Parts.Length > 1) details.Add(Text(part.MapName, "heading"));
            var columns = RecordingPage.Columns(part);
            var heading = Text("Player", "muted");
            gtk_widget_set_hexpand(heading, true);
            details.Add(Row([heading, .. columns.Select(c => Column(compact ? c.Short : c.Title, "muted"))]));
            string? team = null;
            foreach (var (_, player) in group)
            {
                if (team != player.Team && player.Team is { } side) details.Add(Text(side, "heading"));
                team = player.Team;
                var name = RecordingName(player.Name);
                gtk_label_set_ellipsize(name, 3);
                List<nint> cells = [name];
                if (player.MadeRecording) cells.Add(Text(compact ? "recorder" : "made this recording", "muted"));
                foreach (var column in columns)
                {
                    int? number = column.Value(player);
                    cells.Add(Column(number?.ToString(CultureInfo.InvariantCulture) ?? "–", number is null or 0 ? "muted" : "code"));
                }
                nint button = Button("Player", () => ShowRecordingPlayer(part, player), "quiet");
                gtk_widget_destroy(gtk_bin_get_child(button));
                gtk_container_add(button, Row([.. cells]));
                gtk_widget_set_tooltip_text(button, "Show this player’s rounds, weapons and shots");
                RecordingAccessible(button, RecordingPage.Spoken(player));
                details.Add(button);
            }
            details.Add(Text(RecordingPage.PlayersNote(part), "muted"));
        }
    }

    Task ShowRecordingPlayer(RecordingPage.Part part, RecordingPage.Player player)
    {
        var stats = player.Statistics;
        nint dialog = gtk_dialog_new();
        try
        {
            gtk_window_set_title(dialog, RecordingText.Plain(player.Name));
            gtk_window_set_transient_for(dialog, win);
            gtk_window_set_modal(dialog, true);
            gtk_window_set_default_size(dialog, Math.Min(820, gtk_widget_get_allocated_width(win) - 48),
                Math.Min(680, gtk_widget_get_allocated_height(win) - 80));
            nint back = gtk_dialog_add_button(dialog, "Players", -7);
            gtk_dialog_add_button(dialog, "Show on the Map", 3);
            gtk_dialog_set_default_response(dialog, -7);
            // Bound widget counts even for unusually long or modded recordings.
            int pages = Math.Max((stats.Rounds.Length + 47) / 48, (stats.Weapons.Length + 11) / 12);
            nint previous = 0, next = 0;
            if (pages > 1)
            {
                previous = gtk_dialog_add_button(dialog, "Previous", 1);
                next = gtk_dialog_add_button(dialog, "Next", 2);
            }
            int page = 0;
            while (true)
            {
                List<nint> body = [Row(RecordingName(player.Name), Text(RecordingPage.About(player), "muted")),
                    Text(part.MapName, "muted")];
                foreach (var figures in RecordingPage.Figures(player).Chunk(4))
                {
                    var values = Row([.. figures.Select(f => Box(true, 3, Text(f.Title, "muted"), Text(f.Value, "heading")))]);
                    gtk_box_set_homogeneous(values, true);
                    body.Add(values);
                }
                if (pages > 1)
                {
                    body.Add(Text($"Page {page + 1} of {pages}", "muted"));
                    gtk_widget_set_sensitive(previous, page > 0);
                    gtk_widget_set_sensitive(next, page + 1 < pages);
                }
                if (stats.Rounds.Length > page * 48)
                {
                    body.Add(Text("Round by round", "heading"));
                    foreach (var line in stats.Rounds.Skip(page * 48).Take(48).Chunk(6))
                    {
                        List<nint> cells = [.. line.Select(RecordingRound)];
                        while (cells.Count < 6) cells.Add(Text(""));
                        var row = Row([.. cells]);
                        gtk_box_set_homogeneous(row, true);
                        body.Add(row);
                    }
                    body.Add(Text(RecordingPage.RoundsNote, "muted"));
                }
                if (page == 0 || stats.Weapons.Length > page * 12)
                {
                    body.Add(Text("Kills by weapon", "heading"));
                    foreach (var weapon in stats.Weapons.Skip(page * 12).Take(12))
                    {
                        nint bar = gtk_progress_bar_new();
                        gtk_progress_bar_set_fraction(bar, (double)weapon.Kills / stats.Weapons[0].Kills);
                        gtk_widget_set_hexpand(bar, true);
                        gtk_widget_set_valign(bar, 3);
                        var name = Text(RecordingText.Isolated(weapon.Name));
                        gtk_widget_set_size_request(name, 180, -1);
                        gtk_label_set_max_width_chars(name, 20);
                        body.Add(Row(name, bar, Text(weapon.Kills.ToString(CultureInfo.InvariantCulture), "code")));
                    }
                    if (RecordingPage.WeaponsNote(player) is { Length: > 0 } note) body.Add(Text(note, "muted"));
                }
                body.Add(Text(RecordingPage.ShotsTitle(player), "heading"));
                body.Add(Text(RecordingPage.ShotsNote(player, part)));
                nint scroll = Scroll(Card([.. body]));
                gtk_container_add(gtk_dialog_get_content_area(dialog), scroll);
                gtk_widget_show_all(dialog);
                gtk_widget_grab_focus(back);
                int response = gtk_dialog_run(dialog);
                if (response == 3) OpenRecordingMap((part.Id, player.Id));
                if (response is not (1 or 2)) break;
                page += response == 1 ? -1 : 1;
                gtk_widget_destroy(scroll);
            }
        }
        finally { gtk_widget_destroy(dialog); }
        return Task.CompletedTask;
    }

    static nint RecordingRound(RecordingStatistics.Round round)
    {
        string marks = round.Kills > 6 ? round.Kills.ToString(CultureInfo.InvariantCulture) :
            new string('■', round.Kills - round.GrenadeKills) + new string('○', round.GrenadeKills);
        var cell = Box(true, 3, Text(round.Number.ToString(CultureInfo.InvariantCulture), "muted"),
            Text(marks, "code"), Text(round.Word, round.Died == false ? "success" : "body"));
        RecordingAccessible(cell, round.Spoken);
        gtk_widget_set_tooltip_text(cell, round.Spoken);
        return cell;
    }
}
