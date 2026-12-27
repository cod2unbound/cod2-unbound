using CoD2Unbound.Core;

namespace CoD2Unbound.Linux;

internal sealed partial class Window
{
    bool libraryMatches;
    RecordingPage.RoundId? libraryRound;
    string librarySearch = "", libraryRename = "";
    int libraryPage, libraryEventPage, libraryEventKind;
    MatchLibrary? libraryHistory;

    nint LibraryPage()
    {
        var media = launcher.Library;
        if (launcher.Desktop.Review is LinuxActivation.Demo demo)
            return Stack(Text("Library", "title"), Card(Text("Open recording", "heading"),
                Text(Path.GetFileName(demo.Path), "code"),
                Text("Add this recording to your demos and review it here. Playback starts only when you choose Watch."),
                Row(Button("Cancel", () => { CloseReview(); return Task.CompletedTask; }),
                    Button("Add to Library", async () =>
                    {
                        string path = await app.Media.StageOpenedDemoAsync(demo.Path);
                        CloseReview();
                        await LibraryTabAsync(MediaKind.Demo);
                        if (media.Search.Length > 0) await media.FilterAsync("");
                        librarySearch = "";
                        await LibraryOpenAsync(Path.GetFileName(path));
                    }, "primary"))));

        if (libraryEventKind == MapSection && !libraryMatches && media.Selected is not null &&
            media.Recording is { Page: { Parts.Length: > 0 } page, Reading.Facts: { Parts.Length: > 0 } facts } recording)
            return LibraryMap(page, facts, recording.State == RecordingState.StopsEarly);

        nint Tab(string name, MediaKind? kind) => Button(name, () => LibraryTabAsync(kind),
            (libraryMatches ? kind is null : kind == media.Kind) ? "selected" : "quiet");
        List<nint> body = [Row(Text("Library", "title"), Space(),
            Button("Open Recording…", async () =>
            {
                if (await dialogs.OpenFileAsync("Open a recording", [".dm_1"]) is { } path)
                    launcher.Desktop.Receive(LinuxActivation.Parse([path]));
            })),
            Row(Tab("Matches", null), Tab("Demos", MediaKind.Demo), Tab("Screenshots", MediaKind.Screenshot), Space(),
                Button("Refresh", () => LibraryTabAsync(libraryMatches ? null : media.Kind), "quiet"))];

        if (libraryMatches && libraryHistory is { } history)
        {
            body.Add(LibraryMatches(history));
            return Stack([.. body]);
        }

        bool demos = media.Kind == MediaKind.Demo;
        body.Add(Row(Entry(librarySearch, demos ? "Search demos" : "Search screenshots", value => librarySearch = value),
            Button("Search", async () => { libraryPage = 0; await media.FilterAsync(librarySearch); }),
            Button("Clear", async () => { libraryPage = 0; librarySearch = ""; await media.FilterAsync(""); }, "quiet"),
            Button("Open Folder", () => dialogs.ShowFolderAsync(app.Media.Folder(media.Kind)))));
        if (media.CanUndo)
            body.Add(Row(Text("Moved to Trash."), Button("Undo", async () =>
            {
                await media.UndoAsync();
                librarySearch = media.Search;
                if (media.Selected is { } restored) await LibraryOpenAsync(restored.Name);
            })));
        if (media.Selected is { } selected)
            body.Add(LibrarySelected(selected, demos));
        if (media.Rows.IsEmpty)
        {
            if (demos && !media.Unavailable && media.Search.Length == 0)
                body.Add(Card(Text("Record a match in the game or open a .dm_1 file.", "heading"),
                    Row(Text("1   In a match, open the console with the tilde key."), Text("~", "code")),
                    Row(Text("2   Start recording."), Text("/record", "code")),
                    Row(Text("3   Stop recording when you’re done."), Text("/stoprecord", "code")),
                    Text("Choose Refresh to see the new demo here.", "muted")));
            else
                body.Add(Card(Text(media.Unavailable ? "This folder couldn’t be read." :
                    media.Search.Length > 0 ? "No files match your search." :
                    "Take a screenshot in the game to see it here.", "muted")));
        }
        else
        {
            body.Add(LibraryPages(media.Rows.Length, false));
            List<nint> rows = [];
            foreach (var item in media.Rows.Skip(libraryPage * 10).Take(10))
            {
                var info = Stack(Text(demos ? item.DemoDetail : item.ScreenshotTitle, "heading"),
                    Text(item.Name, "code"), Text($"{item.Facts.ReadableStamp}  ·  {item.Facts.Size}", "muted"));
                rows.Add(Row(demos ? info : Row(ScreenshotThumbnail(item.Name), info), Space(),
                    Button(demos ? "Details" : "View", () => LibraryOpenAsync(item.Name),
                        media.Selected == item ? "selected" : "button")));
            }
            body.Add(Card([.. rows]));
        }
        return Stack([.. body]);
    }

    async Task LibraryInitialAsync()
    {
        try
        {
            if (libraryMatches) await RefreshLibraryMatchesAsync();
            else await launcher.Library.RefreshAsync(launcher.Library.Kind);
        }
        catch (Exception) { Notice("Couldn’t load your recordings."); Invalidate(); }
    }

    async Task LibraryTabAsync(MediaKind? kind)
    {
        libraryPage = 0;
        var media = launcher.Library;
        media.Select(null);
        if (kind is null)
        {
            libraryMatches = true;
            await RefreshLibraryMatchesAsync();
            return;
        }
        libraryMatches = false;
        libraryHistory = null;
        await media.RefreshAsync(kind.Value);
        librarySearch = media.Search;
    }

    nint LibraryPages(int count, bool events)
    {
        int page = Math.Clamp(events ? libraryEventPage : libraryPage, 0, Math.Max(0, (count - 1) / 10));
        Task Move(int to)
        {
            if (events) libraryEventPage = to;
            else libraryPage = to;
            return Task.CompletedTask;
        }
        _ = Move(page);
        return Row(Text($"{page * 10 + 1}–{Math.Min(count, page * 10 + 10)} of {count}", "muted"), Space(),
            Button("Previous", () => Move(page - 1), "quiet", page > 0),
            Button("Next", () => Move(page + 1), "quiet", (page + 1) * 10 < count));
    }

    // Also called from Privacy when recording changes or the history is cleared.
    async Task RefreshLibraryMatchesAsync()
    {
        libraryHistory = null;
        if (!libraryMatches) return;
        libraryPage = 0;
        bool enabled = app.Settings.MatchSummariesEnabled;
        libraryHistory = await Task.Run(() => LinuxLibrarySession.ReadMatches(app.Home, enabled));
    }

    nint LibraryMatches(MatchLibrary history)
    {
        if (history.State == MatchLibraryState.Unavailable)
            return Card(Text("Matches unavailable", "heading"),
                Text("Your match summaries couldn’t be read. Check your game home and try again.", "warning"),
                Row(Button("Try Again", RefreshLibraryMatchesAsync)));
        if (history.State == MatchLibraryState.Off)
            return Card(Text("Match summaries are off", "heading"),
                Text("Turn them on to see how each match ran. They stay on this computer.", "muted"),
                Row(Button("Turn On in Settings…", () => HomeSettings(3))));
        if (history.State == MatchLibraryState.Empty)
            return Card(Text("No matches yet", "heading"),
                Text("After your first match, Check-up can show you how it ran.", "muted"),
                Row(Button("Find a Server", () => HomeNavigate(LinuxPage.Servers))));

        bool off = history.State == MatchLibraryState.OffWithHistory;
        List<nint> rows = [Row(
            Text($"Kept on this computer · the last {MatchSummaries.RecordLimit} matches", "muted"), Space(),
            Button(off ? "Turn On in Settings…" : "Privacy settings…", () => HomeSettings(3), "quiet"),
            Button("Delete Summaries…", DeleteMatchSummariesAsync, "quiet", history.CanDelete(launcher.Game.Running)))];
        if (off) rows.Add(Text("Match summaries are off. Your previous matches are still here.", "muted"));
        rows.Add(LibraryPages(history.Matches.Length, false));
        var now = DateTimeOffset.UtcNow;
        foreach (var match in history.Matches.Skip(libraryPage * 10).Take(10))
        {
            string duration = MatchFacts.Duration(match.DurationSeconds);
            string stamp = MatchFacts.Date(match.EndedAt) is { } date
                ? $"{MatchFacts.Played(date, now, TimeZoneInfo.Local, true)}  ·  {duration}" : duration;
            var connection = MatchFacts.Connection(match.PacketsReceived > 0 ? 1 : 0, match.PacketLossPercent);
            string ping = match.PingAverageMS is { } ms ? $"{ms:F0} ms" : "Not measured";
            rows.Add(Separator());
            rows.Add(Row(
                Stack(Text($"{MapCatalog.DisplayName(match.Map)}  ·  {GameModes.Long(match.Mode)}", "heading"),
                    Text(stamp, "muted")), Space(),
                Stack(Text("Ping", "muted"), Text(ping, "code")),
                Stack(Text("Connection", "muted"), Text(MatchFacts.ConnectionText(connection), connection switch
                {
                    MatchConnection.Steady => "success", MatchConnection.Dips => "warning", _ => "muted"
                })),
                Button("Check-up", () => OpenCheckupForMatchAsync(match))));
        }
        return Card([.. rows]);
    }

    async Task LibraryOpenAsync(string name)
    {
        var media = launcher.Library;
        media.Select(name);
        if (media.Selected is not { } selected) { Notice("This file is no longer available."); return; }
        libraryPage = media.Rows.IndexOf(selected) / 10;
        libraryRename = Path.GetFileNameWithoutExtension(name);
        libraryRound = null;
        libraryEventKind = libraryEventPage = 0;
        if (media.Kind == MediaKind.Demo) await media.OpenRecordingAsync();
        else await PreviewImageAsync(name);
    }

    nint LibrarySelected(LinuxMediaRow item, bool demos)
    {
        var media = launcher.Library;
        List<nint> details = [
            Row(Text(item.Name, "heading"), Space(),
                Button("Close", () => { media.Select(null); return Task.CompletedTask; }, "quiet")),
            Text($"{item.Facts.ReadableStamp}  ·  {item.Facts.Size}", "muted"),
            Row(demos ? Button(media.Recording?.State == RecordingState.CannotBeRead ? "Try to Watch" : "Watch", () => LibraryWatchAsync(null), "primary", media.CanWatch)
                      : Button("Preview", () => PreviewImageAsync(item.Name), "primary"),
                Button("Copy File", () => CopyMediaFileAsync(item.Name)),
                Button("Show in Folder", () => dialogs.ShowInFolderAsync(app.Media.Existing(media.Kind, item.Name))),
                Button("Move to Trash", async () =>
                {
                    if (await AskAsync("Move to Trash?", item.Name, "Move to Trash")) await media.RecycleSelectedAsync();
                }, "danger", !launcher.Game.Running))];
        if (!demos)
        {
            int index = media.Rows.IndexOf(item);
            details.Add(Row(Button("Copy Image", () => CopyScreenshotAsync(item.Name)),
                Button("Previous Image", () => LibraryOpenAsync(media.Rows[index - 1].Name), "quiet", index > 0),
                Button("Next Image", () => LibraryOpenAsync(media.Rows[index + 1].Name), "quiet", index + 1 < media.Rows.Length)));
            return Card([.. details]);
        }
        details.Add(Row(Entry(libraryRename, "Recording name", value => libraryRename = value),
            Button("Rename", async () =>
            {
                await media.RenameSelectedAsync(libraryRename);
                librarySearch = media.Search;
                if (media.Selected is { } renamed) libraryRename = Path.GetFileNameWithoutExtension(renamed.Name);
            }, "button", !launcher.Game.Running)));
        if (media.Recording?.Notice is { } problem) details.Add(Text(problem, "warning"));
        if (media.Recording is { Page: { } page } recording)
        {
            details.Add(Row(Text(page.Title, "heading"), Space(),
                Button("Save Statistics…", () => SaveStatisticsAsync(item.Name, recording), "button",
                    recording.Reading?.Facts is not null)));
            if (page.Server.Length > 0) details.Add(RecordingName(page.Server));
            details.Add(Text(page.Facts, "muted"));
            var chosen = libraryRound is { } selected
                ? page.Parts.SelectMany(part => part.Rounds).FirstOrDefault(round => round.Id == selected) : null;
            libraryRound = chosen?.Id;
            int first = page.HasRounds ? 0 : 1;
            libraryEventKind = Math.Clamp(libraryEventKind, first, 2);
            string[] sections = ["Rounds", page.KillsTitle(libraryRound), "Players"];
            var eventsMenu = Select(sections[first..], libraryEventKind - first, index =>
            {
                libraryEventKind = index + first;
                libraryEventPage = 0;
                return Task.CompletedTask;
            });
            Gtk.gtk_widget_set_hexpand(eventsMenu, true);
            details.Add(Row(eventsMenu, Button("Map", () =>
            {
                OpenRecordingMap();
                return Task.CompletedTask;
            }, enabled: !page.Parts.IsEmpty && recording.Reading?.Facts is not null)));
            if (libraryEventKind == 0)
            {
                var rounds = page.Parts.SelectMany(part => part.Rounds.Select(round => (part.MapName, Round: round))).ToArray();
                details.Add(LibraryPages(rounds.Length, true));
                foreach (var (map, round) in rounds.Skip(libraryEventPage * 10).Take(10))
                {
                    string why = round.Why.Length > 0 ? $"  ·  {round.Why}" : "";
                    var summary = Text($"{map}  ·  Round {round.Id.Number}  ·  {round.Score}{why}  ·  {round.Length}");
                    RecordingAccessible(summary, round.Spoken);
                    details.Add(Row(summary, Space(),
                        Button("Show on Map", () =>
                        {
                            libraryRound = round.Id;
                            OpenRecordingMap();
                            return Task.CompletedTask;
                        }, "quiet"),
                        Button("Show Kills", () =>
                        {
                            libraryRound = round.Id;
                            libraryEventKind = 1;
                            libraryEventPage = 0;
                            return Task.CompletedTask;
                        }, libraryRound == round.Id ? "selected" : "quiet"),
                        Button("Watch Here", () => LibraryWatchAsync(round.Start), "quiet", media.CanWatch)));
                }
                return Card([.. details]);
            }
            if (chosen is not null)
            {
                string ended = libraryEventKind == 1 && chosen.Ended.Length > 0 ? $"  ·  {chosen.Ended}" : "";
                details.Add(Row(Text($"Round {chosen.Id.Number}{ended}"), Space(), Button("All Rounds", () =>
                {
                    libraryRound = null;
                    libraryEventPage = 0;
                    return Task.CompletedTask;
                })));
            }
            if (libraryEventKind == 2)
                RecordingPlayers(details, page);
            else
            {
                if (page.HasKillCams) details.Add(Text(RecordingPage.KillCamNote, "muted"));
                var events = from groupInMap in page.KillsIn(libraryRound) from kill in groupInMap.Kills
                             select (groupInMap.Part.MapName, Kill: kill);
                int count = events.Count();
                if (count == 0) details.Add(Text(libraryRound is null ? RecordingPage.NobodyKilled : "No kills in this round.", "muted"));
                else details.Add(LibraryPages(count, true));
                foreach (var (map, kill) in events.Skip(libraryEventPage * 10).Take(10))
                    details.Add(Row(Text($"{map}  ·  {kill.Spoken}"), Space(),
                        Button("Watch Here", () => LibraryWatchAsync(kill.Start), "quiet", media.CanWatch)));
            }
        }
        return Card([.. details]);
    }

    async Task LibraryWatchAsync(long? milliseconds)
    {
        if (!await LeaveOptionsAsync()) return;
        await RunGameStartAsync(() => launcher.WatchAsync(milliseconds), recording: true);
    }
}
