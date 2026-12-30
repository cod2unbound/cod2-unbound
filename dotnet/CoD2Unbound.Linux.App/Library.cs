using CoD2Unbound.Core;
using static Gtk;

namespace CoD2Unbound.Linux;

internal sealed partial class Window
{
    bool libraryMatches, libraryTrash;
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
            !libraryTrash && (libraryMatches ? kind is null : kind == media.Kind) ? "selected" : "quiet");
        var tabs = Segments(Tab("Matches", null), Tab("Demos", MediaKind.Demo), Tab("Screenshots", MediaKind.Screenshot),
            Button("Trash", OpenLibraryTrashAsync, libraryTrash ? "selected" : "quiet"));
        var tools = Row(Space(), Button("Refresh", () =>
            libraryTrash ? OpenLibraryTrashAsync() : LibraryTabAsync(libraryMatches ? null : media.Kind), "quiet"),
            Button("Open Recording…", async () =>
            {
                if (await dialogs.OpenFileAsync("Open a recording", [".dm_1"]) is { } path)
                    launcher.Desktop.Receive(LinuxActivation.Parse([path]));
            }));
        string title = libraryTrash ? "Trash" : libraryMatches ? "Matches" :
            media.Kind == MediaKind.Demo ? "Demos" : "Screenshots";
        var body = new List<nint> { Adaptive(tabs, Grow(tools), 740, 6), Text(title, "title") };
        if (libraryTrash)
        {
            body.Add(LibraryTrashPanel());
            return Stack([.. body]);
        }

        if (libraryMatches && libraryHistory is { } history)
        {
            body.Add(LibraryMatches(history));
            return Stack([.. body]);
        }

        bool demos = media.Kind == MediaKind.Demo;
        bool firstRecording = demos && media.Rows.IsEmpty && !media.Unavailable && media.Search.Length == 0;
        var folder = Button(firstRecording ? "Show Demos Folder" : "Open Folder",
            () => dialogs.ShowFolderAsync(app.Media.Folder(media.Kind)));
        async Task Search()
        {
            libraryPage = 0;
            await media.FilterAsync(librarySearch);
        }
        List<nint> search = [SearchEntry(librarySearch, demos ? "Search demos" : "Search screenshots",
            value => librarySearch = value, Search), Button("Search", Search)];
        if (media.Search.Length > 0) search.Add(Button("Clear", async () =>
        {
            librarySearch = "";
            await Search();
        }, "quiet"));
        if (!firstRecording) search.Add(folder);
        body.Add(Row([.. search]));
        if (media.CanUndo)
            body.Add(Row(Text("Moved to Trash."), Button("Undo", () => RestoreMediaAsync(null),
                enabled: !launcher.Game.Running)));
        if (media.Selected is { } selected)
            body.Add(LibrarySelected(selected, demos));
        if (media.Rows.IsEmpty)
        {
            if (firstRecording)
                body.Add(RecordingSteps(folder));
            else
                body.Add(media.Unavailable
                    ? Empty("folder", "This folder couldn’t be read.", "Check the folder and choose Refresh.")
                    : media.Search.Length > 0 ? Empty("search", "No files match your search.", "Try another name or clear the search.")
                    : Empty("image", "No screenshots", "Take a screenshot in the game to see it here."));
        }
        else
        {
            if (media.Rows.Length > 10) body.Add(LibraryPages(media.Rows.Length, false));
            else libraryPage = 0;
            var items = media.Rows.Skip(libraryPage * 10).Take(10);
            if (demos)
            {
                foreach (var item in items)
                {
                    var info = Box(true, 4, SingleLine(item.Name, "name"), Text(item.DemoDetail, "muted"));
                    var open = Tile($"Open {item.Name}", Row(Scene(item.Header?.Map ?? item.Facts.Map ?? "", 92),
                        Grow(info), Text(item.Facts.ReadableStamp, "stamp"), Text(item.Facts.Size, "code")),
                        () => LibraryOpenAsync(item.Name), media.Selected == item ? "selected" : "tile");
                    gtk_widget_set_tooltip_text(open, $"Details for {item.Name}");
                    body.Add(Row(Grow(open), Button("Preview", () => DemoPreviewAsync(item), "quiet"),
                        Button("Details", () => LibraryOpenAsync(item.Name), "quiet", icon: "chevron-right")));
                }
            }
            else body.Add(ScreenshotGrid(items));
        }
        return Stack([.. body]);
    }

    nint RecordingSteps(nint folder)
    {
        static nint Center(nint widget)
        {
            gtk_widget_set_halign(widget, 3);
            return widget;
        }
        static nint Step(string number, string action, string command) =>
            Row(Text(number, "eyebrow"), Text(action), Space(), Text(command, "code"));

        var steps = Card(Step("1", "In a match, open the console with the tilde key.", "~"),
            Separator(), Step("2", "Start recording.", "/record"),
            Separator(), Step("3", "Stop when you’re done.", "/stoprecord"));
        var title = Text("No recordings", "empty-title");
        gtk_label_set_line_wrap(title, false);
        var panel = Stack(Center(Icon("film", 30)), Center(title),
            Center(Text("Record a match, then watch it back from any point.", "muted")),
            steps, Center(Text("Choose Refresh to see the new demo here.", "muted")), Center(folder));
        gtk_widget_set_margin_top(panel, 52);
        return Center(panel);
    }

    async Task LibraryInitialAsync()
    {
        try
        {
            if (libraryTrash) await OpenLibraryTrashAsync();
            else if (libraryMatches) await RefreshLibraryMatchesAsync();
            else await launcher.Library.RefreshAsync(launcher.Library.Kind);
        }
        catch (Exception) { Notice("Couldn’t load your recordings."); Invalidate(); }
    }

    async Task LibraryTabAsync(MediaKind? kind)
    {
        libraryTrash = false;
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

    async Task OpenLibraryTrashAsync()
    {
        var media = launcher.Library;
        media.Select(null);
        libraryMatches = false;
        libraryHistory = null;
        libraryPage = 0;
        libraryTrash = true;
        try { await media.ReviewTrashAsync(); }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException)
        {
            Notice("Couldn’t read Library Trash. Check the game home and refresh.");
        }
    }

    nint LibraryTrashPanel()
    {
        var media = launcher.Library;
        bool idle = !launcher.Game.Running;
        List<nint> body = [Text("Library Trash", "heading"),
            Text("Recordings and screenshots stay here until you restore or delete them.", "muted")];
        if (!idle) body.Add(Text("Close the game before restoring or deleting files.", "warning"));
        if (media.Trash.IsEmpty) body.Add(Empty("trash-2", "No files to restore.", "Your Library Trash is empty."));
        else body.Add(LibraryPages(media.Trash.Length, false));
        foreach (var item in media.Trash.Skip(libraryPage * 10).Take(10))
        {
            var facts = MediaFacts.From(item.File, TimeZoneInfo.Local);
            string label = $"{item.Kind}  ·  {facts.ReadableStamp}  ·  {facts.Size}";
            body.Add(Row(Stack(Text(item.File.Name, "code"), Text(label, "muted")), Space(),
                Button("Restore", () => RestoreMediaAsync(item), enabled: idle),
                Button("Delete Permanently…", async () =>
                {
                    if (!await AskAsync($"Delete “{item.File.Name}” permanently?",
                        $"{label}. This can’t be undone.", "Delete Permanently")) return;
                    try
                    {
                        if (await media.DeleteAsync(item, confirmed: true)) Notice("File deleted.");
                    }
                    catch (LinuxTrash.RecoveryRequired error) { Notice(error.Message); }
                    catch (Exception error) when (error is IOException or UnauthorizedAccessException)
                    {
                        Notice("Couldn’t delete this file. Close the game and refresh Trash before trying again.");
                    }
                }, "danger", idle)));
        }
        return Card([.. body]);
    }

    async Task RestoreMediaAsync(LinuxTrashedMedia? item)
    {
        var media = launcher.Library;
        try
        {
            if (item is null) await media.UndoAsync();
            else await media.RestoreAsync(item);
        }
        catch (MediaNameInUseException)
        {
            Notice("A file with this name already exists. The original stays in Library Trash.");
            return;
        }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException)
        {
            Notice("Couldn’t restore this file. Close the game and refresh Trash before trying again.");
            return;
        }
        libraryTrash = false;
        librarySearch = media.Search;
        Notice("File restored.");
        if (media.Selected is { } restored) await LibraryOpenAsync(restored.Name);
    }

    async Task DemoPreviewAsync(LinuxMediaRow row)
    {
        var media = launcher.Library;
        using var stop = new CancellationTokenSource();
        nint dialog = Dialog();
        bool watch;
        try
        {
            gtk_window_set_title(dialog, "Demo Preview");
            gtk_window_set_transient_for(dialog, win);
            gtk_window_set_modal(dialog, true);
            var length = Text("Reading length…");
            string? map = row.Header?.Map ?? row.Facts.Map;
            bool playable = !launcher.Game.Running &&
                (media.Selected?.File != row.File || media.CanWatch);
            List<nint> details = [Row(Scene(map ?? "", 96), Text(row.Name, "heading")),
                Text(string.IsNullOrEmpty(map) ? "Unknown map" : MapCatalog.DisplayName(map)), length,
                Text($"{row.Facts.ReadableStamp}  ·  {row.Facts.Size}", "muted")];
            if (!playable) details.Add(Text(launcher.Game.Running ? "Close the game to watch a recording." :
                "This game version can’t play this recording.", "warning"));
            gtk_container_add(gtk_dialog_get_content_area(dialog), Card([.. details]));
            DialogAction(dialog, "Done", -7);
            gtk_widget_set_sensitive(DialogAction(dialog, "Watch", -3), playable);
            gtk_dialog_set_default_response(dialog, -7);
            gtk_widget_show_all(dialog);
            async Task ReadLengthAsync()
            {
                try
                {
                    var duration = await media.PreviewDurationAsync(row.File, stop.Token);
                    if (!stop.IsCancellationRequested)
                        gtk_label_set_text(length, duration is { } value
                            ? $"Length · {MatchFacts.Duration(value.TotalSeconds)}" : "Length unknown");
                }
                catch (OperationCanceledException) when (stop.IsCancellationRequested) { }
            }
            var read = ReadLengthAsync();
            watch = gtk_dialog_run(dialog) == -3 && playable;
            stop.Cancel();
            await read;
        }
        finally { gtk_widget_destroy(dialog); }
        if (!watch) return;
        await LibraryOpenAsync(row.Name);
        if (media.Selected?.File == row.File && media.CanWatch) await LibraryWatchAsync(null);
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
        {
            var find = Button("Find a Server", () => HomeNavigate(LinuxPage.Servers), "primary");
            gtk_widget_set_halign(find, 3);
            return Stack(Empty("trophy", "No matches yet", "After your first match, Check-up can show you how it ran."), find);
        }

        bool off = history.State == MatchLibraryState.OffWithHistory;
        List<nint> rows = [Row(
            Text($"Kept on this computer · the last {MatchSummaries.RecordLimit} matches", "muted"), Space(),
            Button(off ? "Turn On in Settings…" : "Privacy settings…", () => HomeSettings(3), "quiet"),
            Button("Delete Summaries…", DeleteMatchSummariesAsync, "quiet", history.CanDelete(launcher.Game.Running)))];
        if (off) rows.Add(Text("Match summaries are off. Your previous matches are still here.", "muted"));
        if (history.Matches.Length > 10) rows.Add(LibraryPages(history.Matches.Length, false));
        else libraryPage = 0;
        static nint Column(string value, string style, int width)
        {
            var label = Text(value, style);
            gtk_widget_set_size_request(label, width, -1);
            return label;
        }
        rows.Add(Row(Column("Map", "muted", 84), Grow(Text("Match", "muted")),
            Column("Ping", "muted", 80), Column("Connection", "muted", 116), Column("", "muted", 100)));
        var now = DateTimeOffset.UtcNow;
        foreach (var match in history.Matches.Skip(libraryPage * 10).Take(10))
        {
            string duration = MatchFacts.Duration(match.DurationSeconds);
            string stamp = MatchFacts.Date(match.EndedAt) is { } date
                ? $"{MatchFacts.Played(date, now, TimeZoneInfo.Local, true)}  ·  {duration}" : duration;
            var connection = MatchFacts.Connection(match.PacketsReceived > 0 ? 1 : 0, match.PacketLossPercent);
            string ping = match.PingAverageMS is { } ms ? $"{ms:F0} ms" : "Not measured";
            rows.Add(Separator());
            rows.Add(Row(Scene(match.Map, 84),
                Grow(Box(true, 4, Text($"{MapCatalog.DisplayName(match.Map)}  ·  {GameModes.Long(match.Mode)}", "name"),
                    Text(stamp, "stamp"))),
                Column(ping, "code", 80),
                connection == MatchConnection.Steady
                    ? Box(false, 5, Widget(Icon("circle-check", 15), "success"), Column(MatchFacts.ConnectionText(connection), "success", 96))
                    : Column(MatchFacts.ConnectionText(connection), connection == MatchConnection.Dips ? "warning" : "muted", 116),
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
        var close = Button("Close", () => { media.Select(null); return Task.CompletedTask; }, "quiet");
        var description = Box(true, 4, SingleLine(item.Name, "name"),
            Text($"{item.Facts.ReadableStamp}  ·  {item.Facts.Size}", "stamp"));
        if (demos && media.Recording?.Page is { } summary)
            description = Box(true, 4, Text(summary.Title, "heading"), description);
        List<nint> details = [
            demos ? Row(Scene(item.Header?.Map ?? item.Facts.Map ?? "", 108), Grow(description), close)
                  : Row(Grow(description), close),
            Row(demos ? Button(media.Recording?.State == RecordingState.CannotBeRead ? "Try to Watch" : "Watch", () => LibraryWatchAsync(null), "primary", media.CanWatch)
                      : Button("Preview", () => PreviewImageAsync(item.Name), "primary"),
                Button("Copy File", () => CopyMediaFileAsync(item.Name)),
                Button("Show in Folder", () => dialogs.ShowInFolderAsync(app.Media.Existing(media.Kind, item.Name))),
                Button("Move to Trash", async () =>
                {
                    if (!await AskAsync("Move to Trash?", $"You can restore “{item.Name}” from Trash in the Library.",
                        "Move to Trash")) return;
                    try { await media.RecycleSelectedAsync(); }
                    catch (Exception error) when (error is IOException or UnauthorizedAccessException)
                    {
                        Notice("Couldn’t move this file. Close the game and refresh the Library before trying again.");
                    }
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
                if (MediaLibrary.Rename(item.File, libraryRename).Problem is { } renameProblem)
                {
                    Notice(renameProblem);
                    return;
                }
                try
                {
                    await media.RenameSelectedAsync(libraryRename);
                    librarySearch = media.Search;
                    if (media.Selected is { } renamed) libraryRename = Path.GetFileNameWithoutExtension(renamed.Name);
                }
                catch (MediaNameInUseException) { Notice("A recording already has that name. Choose another."); }
                catch (Exception error) when (error is IOException or UnauthorizedAccessException)
                {
                    Notice("Couldn’t rename this recording. Close the game and refresh the Library before trying again.");
                }
            }, "button", !launcher.Game.Running)));
        if (media.Recording?.Notice is { } problem) details.Add(Text(problem, "warning"));
        if (media.Recording is { Page: { } page } recording)
        {
            if (page.Server.Length > 0) details.Add(RecordingName(page.Server));
            details.Add(Row(Grow(Text(page.Facts, "muted")),
                Button("Save Statistics…", () => SaveStatisticsAsync(item.Name, recording), "quiet",
                    recording.Reading?.Facts is not null, "save")));
            details.Add(Separator());
            var chosen = libraryRound is { } selected
                ? page.Parts.SelectMany(part => part.Rounds).FirstOrDefault(round => round.Id == selected) : null;
            libraryRound = chosen?.Id;
            int first = page.HasRounds ? 0 : 1;
            libraryEventKind = Math.Clamp(libraryEventKind, first, 2);
            string[] sections = ["Rounds", page.KillsTitle(libraryRound), "Players"];
            var eventsMenu = Choices(sections[first..], libraryEventKind - first, index =>
            {
                libraryEventKind = index + first;
                libraryEventPage = 0;
                return Task.CompletedTask;
            });
            details.Add(Row(eventsMenu, Space(), Button("Map", () =>
            {
                OpenRecordingMap();
                return Task.CompletedTask;
            }, enabled: !page.Parts.IsEmpty && recording.Reading?.Facts is not null)));
            if (libraryEventKind == 0)
            {
                var rounds = page.Parts.SelectMany(part => part.Rounds.Select(round => (part.MapName, Round: round))).ToArray();
                if (rounds.Length > 10) details.Add(LibraryPages(rounds.Length, true));
                else libraryEventPage = 0;
                foreach (var (map, round) in rounds.Skip(libraryEventPage * 10).Take(10))
                {
                    string why = round.Why.Length > 0 ? $"  ·  {round.Why}" : "";
                    var roundText = Text($"{map}  ·  Round {round.Id.Number}  ·  {round.Score}{why}  ·  {round.Length}");
                    RecordingAccessible(roundText, round.Spoken);
                    details.Add(Row(roundText, Space(),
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
                else if (count > 10) details.Add(LibraryPages(count, true));
                else libraryEventPage = 0;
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
