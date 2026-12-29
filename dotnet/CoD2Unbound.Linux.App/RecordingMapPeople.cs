using System.Collections.Immutable;
using CoD2Unbound.Core;
using static Gtk;

namespace CoD2Unbound.Linux;

internal sealed partial class Window
{
    sealed partial class RecordingMapView
    {
        static readonly PlaceSide[] Sides = [PlaceSide.Allies, PlaceSide.Axis, PlaceSide.None];
        readonly List<(int Part, int? Round, string Title)> periods = [];
        readonly Dictionary<PlaceSide, (nint Box, nint Title, nint Detail)> teams = [];
        readonly Dictionary<PlaceSide, List<PersonRow>> rows = [];
        readonly Dictionary<HeatKind, nint> kinds = [];
        nint heatOptions, heatRounds, legend, shows, lacks, foot, everyone;
        sealed record PersonRow(nint Box, nint Name, nint Status, nint Eye)
        {
            internal int Player;
        }

        string Name(int player) => review.Names.GetValueOrDefault(player, "Player");
        void Follow(int? player)
        {
            if (player is null && review.Followed is null) return;
            review.Followed = player == review.Followed ? null : player;
            if (review.Followed is { } id) review.Hidden.Remove(id);
            Picture();
            ShowPeople();
        }

        void FollowNext(int step)
        {
            var marks = Moment.Players(Clock.Time);
            int[] order = [.. Sides.SelectMany(side => marks.Where(mark => mark.Side == side)).Select(mark => mark.Player)];
            int at = review.Followed is { } id ? Array.IndexOf(order, id) + step : step > 0 ? 0 : order.Length - 1;
            Follow(at >= 0 && at < order.Length ? order[at] : null);
        }

        nint PeoplePanel()
        {
            bool several = review.Page.Parts.Length > 1;
            foreach (var part in review.Page.Parts)
            {
                periods.Add((part.Id, null, several ? part.MapName : "All rounds"));
                periods.AddRange(review.Facts.Parts[part.Id].Rounds.Select((round, index) =>
                    (part.Id, (int?)index, (several ? part.MapName + " · " : "") + $"Round {round.Number}")));
            }
            heatRounds = Choice("Rounds", periods.Select(option => option.Title), -1, index =>
            {
                if (review.Heat is not { } choice) return;
                var (part, round, _) = periods[index];
                if (review.Part != part)
                {
                    review.Heat = choice with { Of = default, Round = round };
                    Clock.Seek(review.Facts.Parts[part].Start);
                }
                else ChangeHeat(choice with { Round = round });
            });
            foreach (var option in Enum.GetValues<HeatKind>())
                kinds[option] = ActionButton(option.ToString(), () =>
                {
                    if (review.Heat is { } heat) ChangeHeat(heat with { Kind = option });
                });
            var kind = Box(false, 2, [.. kinds.Values]);
            RecordingAccessible(kind, "What to add up");
            RecordingAccessible(kinds[HeatKind.Kills], "Heat Map of Kills");
            everyone = ActionButton("Everyone", () => Choose(default));
            heatOptions = Box(true, 5, Text("Show", "muted"), kind, heatRounds, Text("Of", "muted"), everyone);
            var people = Box(true, 5, heatOptions);
            foreach (var side in Sides)
            {
                nint title = ActionButton("", () => Choose(new(Side: side)));
                nint detail = Text("", "muted");
                nint box = Box(true, 2, title, detail);
                teams[side] = (box, title, detail);
                rows[side] = [];
                gtk_box_pack_start(people, box, false, true, 0);
            }
            var scroll = Scroll(people);
            gtk_widget_set_size_request(scroll, 270, 250);
            gtk_widget_set_hexpand(scroll, false);
            gtk_widget_set_vexpand(scroll, false);
            RecordingAccessible(scroll, "Players on the map");
            foot = Text("", "muted");
            return scroll;
        }

        void Choose(HeatOf of)
        {
            if (review.Heat is { } heat) ChangeHeat(heat with { Of = of });
        }

        PersonRow AddPerson(PlaceSide side)
        {
            // Reuse a row at its position as people join, leave and change sides.
            int index = rows[side].Count;
            int Id() => rows[side][index].Player;
            nint name = ActionButton("", () =>
            {
                if (review.Heat is null) Follow(Id());
                else Choose(new(Player: Id()));
            });
            gtk_widget_set_hexpand(name, true);
            gtk_label_set_ellipsize(gtk_bin_get_child(name), 3);
            nint status = Text("", "muted");
            nint eye = ActionButton("Hide", () =>
            {
                int player = Id();
                if (!review.Hidden.Remove(player)) review.Hidden.Add(player);
                if (review.Followed == player) review.Followed = null;
                Picture();
                ShowPeople();
            });
            nint box = Box(false, 3, name, status, eye);
            var row = new PersonRow(box, name, status, eye);
            rows[side].Add(row);
            gtk_box_pack_start(teams[side].Box, box, false, true, 0);
            gtk_widget_show_all(box);
            return row;
        }

        void ShowPeople()
        {
            var heat = review.Heat;
            var word = review.Words;
            bool live = heat is null;
            var people = live ? Moment.Players(Clock.Time)
                : Moment.Everyone.Select(id => new PlayerMark(id, Moment.Places.SideOf(id, Moment.Places.End), Presence.Seen)).ToImmutableArray();
            gtk_label_set_text(foot, word.Foot(gtk_widget_get_allocated_width(owner.win) < 1120));
            Widget(everyone, heat?.Of == default(HeatOf) ? "selected" : "quiet");
            foreach (var side in Sides)
            {
                var mine = people.Where(mark => mark.Side == side).ToArray();
                var (group, title, share) = teams[side];
                gtk_widget_set_visible(group, mine.Length != 0);
                if (mine.Length == 0) continue;
                string heading = RecordingMapWords.SideName(side) ?? "Players";
                gtk_button_set_label(title, live ? heading + " · " + RecordingMapWords.Alive(mine) : heading);
                gtk_widget_set_sensitive(title, !live && side != PlaceSide.None);
                Widget(title, heat?.Of.Side == side ? "selected" : "quiet");
                string coverage = RecordingMapWords.ShareWord(word.Share(side));
                gtk_label_set_text(share, coverage);
                gtk_widget_set_visible(share, coverage.Length != 0);
                for (int i = 0; i < mine.Length; ++i)
                {
                    var row = i < rows[side].Count ? rows[side][i] : AddPerson(side);
                    var mark = mine[i];
                    row.Player = mark.Player;
                    string person = RecordingText.Plain(Name(mark.Player));
                    bool selected = live ? review.Followed == mark.Player : heat!.Of.Player == mark.Player;
                    bool hidden = review.Hidden.Contains(mark.Player);
                    string wordNow = live ? RecordingMapWords.PresenceWord(mark) : "";
                    gtk_widget_set_visible(row.Box, true);
                    gtk_button_set_label(row.Name, RecordingText.Isolated(person));
                    Widget(row.Name, selected ? "selected" : "quiet");
                    gtk_label_set_text(row.Status, wordNow);
                    gtk_widget_set_visible(row.Status, wordNow.Length > 0);
                    gtk_widget_set_visible(row.Eye, live);
                    string visibility = hidden ? "Show" : "Hide";
                    gtk_button_set_label(row.Eye, visibility);
                    RecordingAccessible(row.Eye, visibility + " " + person);
                    string spoken = live ? RecordingMapWords.SpokenPresence(person, mark,
                        mark.At is { } at && plan?.IsUpstairs(at) == true) : person;
                    RecordingAccessible(row.Name, spoken + (selected ? live ? ", following" : ", chosen" : ""));
                    gtk_widget_set_tooltip_text(row.Name, live ? selected ? "Stop Following" : "Follow" : person);
                }
                for (int i = mine.Length; i < rows[side].Count; i++) gtk_widget_set_visible(rows[side][i].Box, false);
            }
        }

        nint HeatLegend()
        {
            shows = Text("");
            lacks = Text("", "muted");
            legend = Box(true, 4, Row(Text("Less", "muted"), RecordingMapCanvas.HeatRamp(!owner.lightAppearance),
                Text("More", "muted"), shows), lacks);
            return legend;
        }

        void SetHeatOptions()
        {
            bool heat = review.Heat is not null;
            Widget(matchButton, heat ? "quiet" : "selected");
            Widget(heatButton, heat ? "selected" : "quiet");
            foreach (var (option, button) in kinds)
                Widget(button, review.Heat?.Kind == option ? "selected" : "quiet");
            gtk_widget_set_visible(transport, !heat);
            gtk_widget_set_visible(heatOptions, heat);
            gtk_widget_set_visible(legend, heat);
            gtk_widget_set_visible(now, !heat);
            gtk_widget_set_visible(heatRounds, periods.Count > 1);
            filling = true;
            gtk_combo_box_set_active(heatRounds, periods.FindIndex(option => option.Part == review.Part && option.Round == review.Heat?.Round));
            filling = false;
        }

        void ChangeHeat(HeatChoice? choice)
        {
            if (choice == review.Heat) return;
            Clock.Pause();
            StopTick();
            review.Heat = choice;
            SetHeatOptions();
            Picture();
            Tell();
        }

        MapHeat MakeHeat(HeatChoice heat, ref string? message)
        {
            var places = Moment.Places;
            var words = review.Words;
            string? player = heat.Of.Player is { } id ? Name(id) : null;
            PlaceSide? side = heat.Of.Player is { } one ? places.SideOf(one, places.End) : heat.Of.Side;
            var rounds = review.Facts.Parts[review.Part].Rounds;
            var sum = RecordingHeat.Of(places, heat.Kind, heat.Of,
                heat.Round is { } index && index < places.Rounds.Length ? places.Rounds[index] : null);
            string round = RecordingMapWords.Rounds(rounds.Length,
                heat.Round is { } at && at < rounds.Length ? rounds[at].Number : null);
            var (description, partial) = words.Heat(heat.Kind, player, side, round, sum.Count, sum.Points.Length);
            gtk_label_set_text(shows, description);
            gtk_label_set_text(lacks, partial);
            gtk_widget_set_visible(lacks, partial.Length > 0);
            message ??= words.HeatNote(heat.Kind, player, side);
            return new MapHeat(sum, heat.Kind, heat.Kind == HeatKind.Places && words.IsPartial(player, side));
        }
    }
}
