using System.Collections.Immutable;
using CoD2Unbound.Core;
using static Gtk;

namespace CoD2Unbound.Linux;

internal sealed partial class Window
{
    const int MapSection = 3;
    MapReview? mapReview;
    RecordingMapView? mapView;

    void OpenRecordingMap((int Part, int Player)? follow = null)
    {
        if (launcher.Library.Recording is not { Page: { Parts.Length: > 0 } page, Reading.Facts: { Parts.Length: > 0 } facts } recording)
            return;
        libraryEventKind = MapSection;
        libraryEventPage = 0;
        var review = ReviewMap(page, facts, recording.State == RecordingState.StopsEarly);
        if (follow is { } one)
        {
            var part = facts.Parts[one.Part];
            review.Heat = null;
            if (review.Clock.Time < part.Start || review.Clock.Time >= part.End) review.Clock.Seek(part.Start);
            review.Followed = one.Player;
            review.Hidden.Remove(one.Player);
        }
        else if (libraryRound is { } id && facts.Parts[id.Part].Rounds.FirstOrDefault(r => r.Number == id.Number) is { } round &&
            (review.Clock.Time < round.Start || review.Clock.Time >= round.Until))
        {
            review.Heat = null;
            review.Clock.Seek(round.Start);
        }
    }

    MapReview ReviewMap(RecordingPage page, RecordingFacts facts, bool cut)
    {
        if (!ReferenceEquals(mapReview?.Facts, facts)) mapReview = new(page, facts, cut);
        return mapReview!;
    }

    nint LibraryMap(RecordingPage page, RecordingFacts facts, bool cut)
    {
        mapView = new RecordingMapView(this, ReviewMap(page, facts, cut));
        return mapView.Open();
    }

    // Render replaces the whole widget tree. Preserve the moment while the
    // same recording is open, but drop every reference to the old controls.
    void LibraryMapClosed()
    {
        mapView?.Stop();
        mapView = null;
        if (closed || launcher.Desktop.Page != LinuxPage.Library ||
            !ReferenceEquals(mapReview?.Facts, launcher.Library.Recording?.Reading?.Facts))
            mapReview = null;
    }

    bool RecordingMapKey(string symbol, uint state, nint ev) =>
        mapView?.Press(symbol, state, ev) == true;

    sealed record HeatChoice(HeatKind Kind = HeatKind.Places, HeatOf Of = default, int? Round = null);
    sealed record MapPart(RecordingMoment Moment, RecordingMapWords Words, (long Time, PlaceSide Side)[] Kills);

    sealed class MapReview(RecordingPage page, RecordingFacts facts, bool cut)
    {
        internal readonly RecordingFacts Facts = facts;
        internal readonly RecordingPage Page = page;
        internal readonly MapClock Clock = new(facts.Parts[0].Start, facts.Parts[^1].End,
            facts.Parts[0].Rounds.FirstOrDefault()?.Start);
        internal readonly Dictionary<int, string> Names = facts.Players.DistinctBy(p => p.Id)
            .ToDictionary(p => p.Id, p => RecordingText.Runs(p.Name).IsEmpty ? "Player" : RecordingText.Clean(p.Name));
        internal readonly ImmutableArray<RecordingSegment> Segments =
            RecordingSegment.All(facts, [.. page.Parts.Select(part => part.Id)], cut);
        internal MapPart[] Parts = [];
        internal readonly HashSet<int> Hidden = [];
        internal int? Followed;
        internal HeatChoice? Heat;
        internal bool Upper;

        internal int Part => Page.Parts.LastOrDefault(p => Facts.Parts[p.Id].Start <= Clock.Time)?.Id ?? Page.Parts[0].Id;
        internal RecordingMoment Moment => Parts[Part].Moment;
        internal RecordingMapWords Words => Parts[Part].Words;
    }

    sealed partial class RecordingMapView(Window owner, MapReview review)
    {
        readonly CancellationTokenSource lifetime = new();
        CancellationTokenSource? planRequest;
        RecordingMapCanvas canvas = null!;
        MapClock Clock => review.Clock;
        RecordingMoment Moment => review.Moment;
        MapPlan? plan;
        int shownPart = -1;
        bool planRead, filling;
        nint area, wait, note, floor;
        bool Active => ReferenceEquals(owner.mapView, this) && !owner.closed;

        internal nint Open()
        {
            nint Leave(string title, int section) => owner.Button(title, () =>
            {
                owner.libraryEventKind = section;
                owner.libraryEventPage = 0;
                return Task.CompletedTask;
            }, "quiet");
            var tabs = Row(owner.Icon("map", 20), Text(review.Page.Title, "heading"), Space(),
                Leave("Kills", 1), Leave("Players", 2), Leave("Back", review.Page.HasRounds ? 0 : 1));
            wait = Text(RecordingMapWords.Reading, "muted");
            area = Box(true, 8, tabs, wait);
            owner.ui.Post(async _ => { if (Active) await ReadAsync(); }, null);
            return area;
        }

        async Task ReadAsync()
        {
            var token = lifetime.Token;
            nint initialFocus = gtk_window_get_focus(owner.win);
            if (review.Parts.Length == 0)
            {
                try
                {
                    var answer = await owner.launcher.Library.ReadPlacesAsync(token);
                    var read = await Task.Run(() =>
                    {
                        if (RecordingPlaces.Read(answer, review.Facts.Parts) is not { } places) return null;
                        return places.Select(part =>
                        {
                            token.ThrowIfCancellationRequested();
                            var moment = new RecordingMoment(part);
                            return new MapPart(moment, new RecordingMapWords(moment, review.Names),
                                [.. part.Kills.Select(kill => (kill.Time, kill.Attacker is { } attacker
                                    ? part.SideOf(attacker, kill.Time) : PlaceSide.None))]);
                        }).ToArray();
                    }, token);
                    if (!Active || token.IsCancellationRequested) return;
                    if (read is { Length: > 0 })
                    {
                        review.Parts = read;
                        if (!Moment.Places.Stays.IsEmpty && Moment.Places.Stays.Min(stay => stay.Start) is var first &&
                            Clock.Time < first) Clock.Seek(first);
                    }
                }
                catch (Exception error) when (error is IOException or UnauthorizedAccessException or OperationCanceledException)
                {
                    if (!Active || token.IsCancellationRequested) return;
                }
            }
            if (review.Parts.Length == 0)
            {
                gtk_label_set_text(wait, RecordingMapWords.NoPlaces);
                var retry = owner.Button("Try Again", () => Task.CompletedTask);
                gtk_box_pack_start(area, Row(retry), false, true, 0);
                gtk_widget_show_all(area);
                return;
            }
            gtk_widget_destroy(wait);
            canvas = new RecordingMapCanvas();
            gtk_widget_set_size_request(canvas.Widget, -1, 350);
            canvas.Picked += player => { if (review.Heat is null) Follow(player); };
            canvas.Dragged += () => Follow(null);
            var view = BuildControls();
            gtk_box_pack_start(area, view, true, true, 0);
            gtk_widget_show_all(area);
            gtk_widget_set_visible(keys, false);
            Clock.Moved += canvas.Follow;
            Clock.Told += Tell;
            Tell();
            if (!owner.jumpOpen && !owner.showHelp && initialFocus == gtk_window_get_focus(owner.win))
                gtk_widget_grab_focus(canvas.Widget);
        }

        internal void Stop()
        {
            lifetime.Cancel();
            lifetime.Dispose();
            planRequest?.Cancel();
            Clock.Told -= Tell;
            if (canvas is not null) Clock.Moved -= canvas.Follow;
            Clock.Pause();
            StopTick();
        }

        async Task ReadPlanAsync(int part)
        {
            planRequest?.Cancel();
            using var request = new CancellationTokenSource();
            planRequest = request;
            try
            {
                var image = await owner.launcher.Library.ReadMapPlanAsync(review.Facts.Parts[part].Map, request.Token);
                if (Active && !request.IsCancellationRequested) plan = image;
            }
            catch (Exception error) when (error is IOException or UnauthorizedAccessException or OperationCanceledException) { }
            finally
            {
                if (planRequest == request) planRequest = null;
            }
            if (Active && !request.IsCancellationRequested)
            {
                planRead = true;
                Picture();
                ShowPeople();
            }
        }

        void Picture()
        {
            gtk_widget_set_visible(floor, plan?.Upstairs is not null);
            canvas.Upper = review.Upper && plan?.Upstairs is not null;
            string? message = planRead && plan is null ? RecordingMapWords.NoPicture : null;
            var heat = review.Heat is { } choice ? MakeHeat(choice, ref message) : null;
            gtk_label_set_text(note, message ?? "");
            gtk_widget_set_visible(note, message is not null);
            canvas.Set(new MapScene(review.Part, Moment, Clock, review.Names, plan, !owner.lightAppearance,
                review.Hidden, heat is null ? review.Followed : null, heat));
        }
    }
}
