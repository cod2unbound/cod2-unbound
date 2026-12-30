using System.Runtime.InteropServices;
using CoD2Unbound.Core;
using static Gtk;

namespace CoD2Unbound.Linux;

internal sealed partial class Window
{
    sealed partial class RecordingMapView
    {
        bool showingPause;
        nint now, feed, timeline, transport, speed, play, next, time, keys, matchButton, heatButton;
        delegate int Frame(nint widget, nint clock, nint data);
        Frame? tick;
        uint tickId;

        // These buttons operate on the drawing already on screen. Running a
        // launcher command for each press would replace the page while dragging.
        nint ActionButton(string label, Action click, string style = "quiet")
        {
            nint button = Widget(gtk_button_new_with_label(label), style);
            if (ActionSymbol(label) is { } icon) owner.WithSymbol(button, icon);
            owner.On(button, "clicked", (Click)((_, _) =>
            {
                if (Active && !owner.working) click();
            }));
            return button;
        }

        nint Choice(string title, IEnumerable<string> values, int index, Action<int> change)
        {
            nint menu = gtk_combo_box_text_new();
            foreach (string value in values) gtk_combo_box_text_append_text(menu, value);
            gtk_combo_box_set_active(menu, index);
            RecordingAccessible(menu, title);
            owner.On(menu, "changed", (Click)((widget, _) =>
            {
                int selected = gtk_combo_box_get_active(widget);
                if (Active && !filling && selected >= 0) change(selected);
            }));
            return menu;
        }

        nint BuildControls()
        {
            matchButton = ActionButton("Match", () => ChangeHeat(null));
            heatButton = ActionButton("Heat Map", () => ChangeHeat(review.Heat ?? new HeatChoice()));
            var what = owner.Segments(matchButton, heatButton);
            RecordingAccessible(what, "What the map shows");
            floor = Choice("Floor", ["Ground", "Upstairs"], review.Upper ? 1 : 0, index =>
            {
                review.Upper = index == 1;
                Picture();
            });
            now = Text("", "heading");
            note = Text("", "warning");
            feed = Text("", "muted");
            keys = Text("Space plays or pauses. Left and Right move 5 seconds. Hold Shift to change rounds. " +
                "Use − and + for speed, Up and Down to follow players, 0 for the whole map and Enter to watch from here.", "muted");
            var smaller = ActionButton("−", () => canvas.Zoom(1 / 1.5));
            var larger = ActionButton("+", () => canvas.Zoom(1.5));
            RecordingAccessible(smaller, "Zoom out");
            RecordingAccessible(larger, "Zoom in");
            var toolbar = Row(what, floor, Space(), smaller, larger, ActionButton("Whole Map", Whole),
                ActionButton("Keys", () => gtk_widget_set_visible(keys, gtk_widget_get_visible(keys) == 0)));
            var side = PeoplePanel();
            var stage = owner.Adaptive(canvas.Widget, side, 700);
            transport = Transport();
            var legend = HeatLegend();
            return Box(true, 7, toolbar, keys, now, stage, note, transport, legend, feed, foot);
        }

        nint Transport()
        {
            timeline = gtk_scale_new_with_range(0, Clock.Start, Math.Max(Clock.Start + 1, Clock.End), 1);
            gtk_widget_set_hexpand(timeline, true);
            gtk_scale_set_draw_value(timeline, 0);
            gtk_range_set_increments(timeline, 1000, 5000);
            gtk_widget_set_sensitive(timeline, Clock.End > Clock.Start);
            owner.On(timeline, "value-changed", (Click)((widget, _) =>
            {
                if (Active && !filling) Clock.Seek((long)gtk_range_get_value(widget));
            }));
            time = Text("", "code");
            speed = Choice("Speed", MapClock.Speeds.Select(pair => pair.Title), 1,
                index => Clock.SetSpeed(MapClock.Speeds[index].Value));
            play = ActionButton("Play", TogglePlay, "button");
            var previous = ActionButton("Previous Round", PreviousRound);
            next = ActionButton("Next Round", NextRound);
            var watch = ActionButton("Watch From Here", Watch, "primary");
            gtk_widget_set_sensitive(watch, owner.launcher.Library.CanWatch);
            var seek = Row(ActionButton("−5 s", () => Jump(-5000)), play, ActionButton("+5 s", () => Jump(5000)));
            nint rounds = Row(previous, next);
            var actions = Row(seek, speed, Space(), watch);
            var position = Row(time, Space(), rounds);
            gtk_widget_set_hexpand(position, true);
            var controls = Box(true, 3, TimelineMarks(), timeline, owner.Adaptive(position, actions, 1020, 6));
            if (!review.Segments.Any(piece => piece.Round.HasValue)) gtk_widget_set_no_show_all(rounds, true);
            return controls;
        }

        void TogglePlay()
        {
            Clock.Toggle();
            if (!Clock.Playing)
            {
                StopTick();
                return;
            }
            tick ??= (_, frame, _) =>
            {
                if (Active && Clock.Playing) Clock.Step(gdk_frame_clock_get_frame_time(frame) / 1_000_000d);
                if (Active && Clock.Playing) return 1;
                tickId = 0;
                return 0;
            };
            tickId = gtk_widget_add_tick_callback(canvas.Widget, Marshal.GetFunctionPointerForDelegate(tick), 0, 0);
        }

        void StopTick()
        {
            if (tickId != 0) gtk_widget_remove_tick_callback(canvas.Widget, tickId);
            tickId = 0;
        }

        void Watch()
        {
            if (!owner.launcher.Library.CanWatch) return;
            Clock.Pause();
            StopTick();
            long chosen = Clock.Time;
            owner.Queue(() => owner.LibraryWatchAsync(chosen));
        }

        void Whole()
        {
            Follow(null);
            canvas.ShowWhole();
        }

        void Jump(int offset) => Clock.Seek((long)Clock.Exact + offset);
        void PreviousRound() => Clock.Seek(RecordingSegment.Previous(review.Segments, Clock.Time));
        void NextRound()
        {
            if (RecordingSegment.Next(review.Segments, Clock.Time) is { } start) Clock.Seek(start);
        }

        internal bool Press(string symbol, uint state, nint ev)
        {
            if (canvas is null || (state & 12) != 0) return false;
            if (symbol == "Escape")
            {
                owner.libraryEventKind = review.Page.HasRounds ? 0 : 1;
                owner.Invalidate();
                return true;
            }
            nint focus = gtk_window_get_focus(owner.win);
            if (focus != canvas.Widget && focus != timeline && focus != 0 &&
                !(symbol is "Up" or "Down" && rows.Values.Any(team => team.Any(row => row.Name == focus || row.Eye == focus))))
                return false;
            if (symbol is "0" or "KP_0") { Whole(); return true; }
            if (review.Heat is not null) return false;
            bool shift = (state & 1) != 0;
            switch (symbol)
            {
                case "Left" when shift: PreviousRound(); break;
                case "Right" when shift: NextRound(); break;
                case "Left": Jump(-5000); break;
                case "Right": Jump(5000); break;
                case "Down": FollowNext(1); break;
                case "Up": FollowNext(-1); break;
                case "plus" or "equal" or "KP_Add": Clock.ChangeSpeed(1); break;
                case "minus" or "KP_Subtract": Clock.ChangeSpeed(-1); break;
                case "space" or "Return" or "KP_Enter":
                    if (gdk_event_get_keycode(ev, out ushort code) != 0 && !owner.pressed.Add(code)) break;
                    if (symbol == "space") TogglePlay();
                    else Watch();
                    break;
                default: return false;
            }
            return true;
        }

        void Tell()
        {
            bool changed = shownPart != review.Part;
            if (changed)
            {
                shownPart = review.Part;
                plan = null;
                planRead = false;
                SetHeatOptions();
                Picture();
                _ = ReadPlanAsync(shownPart);
            }
            int index = Moment.RoundAt(Clock.Time);
            var rounds = review.Facts.Parts[shownPart].Rounds;
            int? round = index >= 0 && index < rounds.Length ? rounds[index].Number : null;
            var part = review.Page.Parts.First(p => p.Id == shownPart);
            string title = round is { } number ? $"Round {number}" : "";
            string score = round is { } before ? RecordingMapWords.ScoreBefore(review.Facts, shownPart, before) : "";
            gtk_label_set_text(now, string.Join("  ·  ", new[] { part.MapName, title, score }.Where(s => s.Length > 0)));
            gtk_label_set_text(time, $"{RecordingText.Time(Clock.Time)} / {RecordingText.Time(Clock.End)}");
            RecordingAccessible(time, $"{RecordingText.SpokenTime(Clock.Time)} of {RecordingText.SpokenTime(Clock.End)}");
            // Avoid announcing a changing slider name every quarter-second.
            if (!Clock.Playing)
                RecordingAccessible(timeline, "Timeline, " + RecordingMapWords.SpokenMoment(Moment, Clock.Time, round));
            filling = true;
            gtk_range_set_value(timeline, Clock.Time);
            gtk_combo_box_set_active(speed, Array.FindIndex(MapClock.Speeds, speed => speed.Value == Clock.Speed));
            filling = false;
            if (Clock.Playing != showingPause)
            {
                showingPause = Clock.Playing;
                gtk_button_set_label(play, showingPause ? "Pause" : "Play");
                owner.WithSymbol(play, showingPause ? "pause" : "play");
            }
            gtk_widget_set_sensitive(next, RecordingSegment.Next(review.Segments, Clock.Time) is not null);
            ShowPeople();
            var kills = Moment.Recent(Clock.Time, RecordingPlaces.Feed).TakeLast(3)
                .Select(kill => Moment.Places.Kills.IndexOf(kill)).Where(i => i >= 0 && i < part.Kills.Length)
                .Select(i => part.Kills[i].Spoken);
            string recent = string.Join("\n", kills);
            gtk_label_set_text(feed, recent);
            gtk_widget_set_visible(feed, review.Heat is null && recent.Length > 0);
            gtk_widget_queue_draw(marks);
        }

        [DllImport("libgtk-3.so.0")] static extern int gtk_widget_get_visible(nint widget);
        [DllImport("libgtk-3.so.0")] static extern void gtk_range_set_increments(nint range, double step, double page);
        [DllImport("libgtk-3.so.0")] static extern uint gtk_widget_add_tick_callback(nint widget, nint function, nint data, nint notify);
        [DllImport("libgtk-3.so.0")] static extern void gtk_widget_remove_tick_callback(nint widget, uint id);
        [DllImport("libgdk-3.so.0")] static extern long gdk_frame_clock_get_frame_time(nint clock);
    }
}
