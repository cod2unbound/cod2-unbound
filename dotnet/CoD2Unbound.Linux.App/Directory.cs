using CoD2Unbound.Core;
using System.Collections.Immutable;
using System.Globalization;
using static Gtk;

namespace CoD2Unbound.Linux;

internal sealed partial class Window
{
    private const int DirectoryTab = 8;
    private LinuxConfigDirectory? setupDirectory;
    private LinuxConfigDirectory PlayerDirectory => setupDirectory ??=
        new(app.Folders.State, configCatalog.Value, launcher.Hosting.LoopbackOnly ? null : new HttpConfigTextFetcher());
    private sealed record DirectoryImport(LinuxActivation.Setup? Owner, ConfigDirectoryEntry Entry, ConfigImportSession Session);
    private DirectoryImport? directoryImport;
    private CancellationTokenSource? directoryRequest;
    private LinuxActivation.Setup? directoryRequestOwner;
    private ConfigSetupFilter directoryFilter = ConfigSetupFilter.All;
    private ConfigSetupOrder directoryOrder;
    private string? directorySelection, directoryTeam, directoryEra;
    private string directorySearch = "";
    private bool directorySaved;

    private void CancelDirectory() => directoryRequest?.Cancel();

    private bool DirectoryVisible(LinuxActivation.Setup? link) =>
        !closed && !PlayerOpen && launcher.Desktop.Page == LinuxPage.Configs &&
        ReferenceEquals(link, launcher.Desktop.Review) && (link is not null || configTab == DirectoryTab);

    // Check once per navigation, including Jump and activation links. Returning to
    // the same page must not revive the request that was in flight when we left.
    private void SyncDirectoryNavigation()
    {
        if (directoryRequest is not null && !DirectoryVisible(directoryRequestOwner)) CancelDirectory();
        if (directoryImport is not { } pending) return;
        // A sidebar visit can return to the same local review. A new Configs tab
        // or a dismissed external link no longer has a way back to that review.
        if (pending.Owner is null ? configTab != DirectoryTab : !ReferenceEquals(pending.Owner, launcher.Desktop.Review))
            ClearDirectoryImport();
    }

    private void ClearDirectoryImport()
    {
        if (directoryImport is { } pending && ReferenceEquals(shownImport, pending.Session))
        {
            shownImport = null;
            newImportTarget = null;
            confirmImport = importDetails = false;
            configImportOffset = 0;
        }
        directoryImport = null;
    }

    private Task CloseDirectoryReview()
    {
        if (directoryImport?.Owner is not null) CloseReview();
        ClearDirectoryImport();
        return Task.CompletedTask;
    }

    private async Task OpenDirectoryAsync()
    {
        if (!await LeaveAdvancedBindsAsync()) return;
        configTab = DirectoryTab;
        configOffset = 0;
        directorySelection = null;
        ClearDirectoryImport();
    }

    private Task LeaveDirectory(LinuxActivation.Setup? link)
    {
        CancelDirectory();
        if (link is not null) CloseReview();
        else configTab = configOffset = 0;
        return Task.CompletedTask;
    }

    private async Task CompareDirectoryAsync(LinuxActivation.Setup? link, ConfigDirectoryEntry entry)
    {
        if (directoryRequest is not null || !ReferenceEquals(link, launcher.Desktop.Review)) return;
        var studio = OpenStudio();
        if (failedSetting != null || studio.State.Draft != null || studio.ReadActive() is not { } target)
        {
            Notice("Choose a loadout for your next game and finish any edits before comparing.");
            return;
        }
        if (await LeaveAdvancedBindsAsync()) await StartDirectoryRequest(link, entry, target);
    }

    // Only explicit actions fetch the index or a profile. No URL comes from the activating link.
    private Task StartDirectoryRequest(LinuxActivation.Setup? link, ConfigDirectoryEntry? entry = null,
        ConfigProfileRead? compareWith = null)
    {
        if (directoryRequest is null)
        {
            directoryRequestOwner = link;
            directoryRequest = new();
            _ = ReadDirectoryAsync(link, entry, directoryRequest, compareWith);
        }
        return Task.CompletedTask;
    }

    private async Task ReadDirectoryAsync(LinuxActivation.Setup? link, ConfigDirectoryEntry? entry,
        CancellationTokenSource request, ConfigProfileRead? compareWith)
    {
        bool Current() => !request.IsCancellationRequested && DirectoryVisible(link);

        try
        {
            await Task.Yield();
            var directory = PlayerDirectory;
            if (entry is null)
            {
                await directory.Discover.LoadAsync(retry: true, cancellationToken: request.Token);
                if (directory.Discover.Popularity is { } popularity)
                    _ = ReadDirectoryCountsAsync(popularity);
            }
            else if (compareWith is not null)
            {
                var player = await directory.ReadSetupSettingsAsync(entry.Id, compareWith.Document.Dialect, request.Token);
                if (!Current() || (link?.Id ?? directorySelection) != entry.Id || jumpOpen || showHelp) return;
                var studio = OpenStudio();
                if (failedSetting != null || studio.Dialect != player.Dialect || studio.State.Draft != null ||
                    studio.ReadActive() is not { } active || active.Profile.Id != compareWith.Profile.Id ||
                    !active.Version.Matches(compareWith.Version))
                {
                    Notice("The loadout changed. Choose Compare again to see the current values.");
                    return;
                }
                studio.Focus(active.Profile.Id);
                expertPlayer = player;
                expertComparison = null;
                expertDifferences = true;
                expertFilter = ConfigExpertFilter.Group;
                configSearch = configQuery = "";
                configTab = 1;
                configOffset = 0;
                installedProfiles = null;
                if (link is not null) CloseReview();
            }
            else
            {
                var dialect = app.Settings.Engine == GameEdition.Original ? ConfigDialect.Stock : ConfigDialect.Cod2x;
                var session = await directory.ReviewAsync(entry.Id, dialect, token: request.Token);
                if (Current() && (link?.Id ?? directorySelection) == entry.Id)
                {
                    directoryImport = new(link, entry, session);
                    configImportOffset = 0;
                }
            }
        }
        catch (OperationCanceledException) when (request.IsCancellationRequested) { }
        catch (ConfigDirectoryException error) { if (Current()) Notice(error.Message); }
        catch (Exception)
        {
            if (Current()) Notice("Couldn’t open this setup. Check your connection and try again.");
        }
        finally
        {
            directoryRequest = null;
            directoryRequestOwner = null;
            request.Dispose();
            if (!closed && launcher.Desktop.Page == LinuxPage.Configs) Invalidate();
        }
    }

    private async Task ReadDirectoryCountsAsync(Task<ConfigDirectoryPopularity?> loading)
    {
        try
        {
            if (await loading is not null && !closed && launcher.Desktop.Page == LinuxPage.Configs &&
                launcher.Desktop.Review is null && configTab == DirectoryTab && directorySelection is null &&
                !inputs.Contains(gtk_window_get_focus(win))) Invalidate();
        }
        catch (Exception) { /* Popularity figures are optional. */ }
    }

    private nint DirectoryPanel(LinuxActivation.Setup? link = null)
    {
        if (directoryImport is { } pending && ReferenceEquals(pending.Owner, link))
        {
            try
            {
                var studio = OpenStudio();
                if (pending.Session.Dialect == studio.Dialect)
                {
                    var credit = pending.Entry;
                    var header = new List<nint> { Text($"{credit.Player} · {credit.Credit}", "muted") };
                    if (studio.State.Current?.Metadata.Dpi is { } dpi &&
                        ConfigDiscover.SetupTurnDistance(pending.Session, dpi) is { } turn)
                        header.Add(Text($"At {dpi:g} DPI this setup uses {turn:F1} cm per turn.", "muted"));
                    return Stack(Card([.. header]), ConfigReview(studio, pending.Session));
                }
            }
            catch (Exception error) when (error is IOException or UnauthorizedAccessException or InvalidOperationException) { }
            return Card(Text("The loadout or game version changed. Check Configs and open the setup again.", "warning"),
                Button("Cancel", CloseDirectoryReview));
        }

        var discover = PlayerDirectory.Discover;
        var state = discover.State;
        bool busy = directoryRequest is not null;
        List<nint> body = [Row(Text("Player Setups", "title"), Space(),
            Button(link is not null ? "Cancel" : "My Loadouts", () => LeaveDirectory(link)))];
        if (link is not null) body.Add(Text($"Shared setup · {link.Id}", "code"));
        if (busy)
        {
            body.Add(Card(Text("Checking Player Setups…", "heading"),
                Button("Stop", () => { CancelDirectory(); return Task.CompletedTask; })));
            return Stack([.. body]);
        }
        if (state.Snapshot is not { } snapshot)
        {
            bool local = launcher.Hosting.LoopbackOnly;
            if (state.Phase is ConfigDiscoverPhase.Failed or ConfigDiscoverPhase.Unavailable)
                body.Add(Text("No verified directory is available. You can still import a local config.", "warning"));
            var load = Button(local ? "Check Saved Directory" : "Load Player Setups", () => StartDirectoryRequest(link), "primary");
            gtk_widget_set_halign(load, 3);
            body.Add(Empty("users", local ? "Saved setups" : "Find a player", local
                ? "Offline mode checks for a verified copy on this computer."
                : "Load the signed directory from GitHub or the CoD2 Unbound mirror. You’ll choose which settings to import."));
            body.Add(load);
            return Stack([.. body]);
        }
        string updated = state.Fetched is { } date ? $" · {date.ToLocalTime():g}" : "";
        body.Add(Row(Text((snapshot.Origin == ConfigDirectoryOrigin.Cache ? "Saved copy" : "Verified directory") +
            $" · revision {snapshot.Index.Revision}{updated}", "muted"), Space(),
            Button("Refresh", () => StartDirectoryRequest(link), "quiet")));
        if (snapshot.Origin == ConfigDirectoryOrigin.Cache)
            body.Add(Text("Showing a verified offline copy. You need a connection to download a config.", "warning"));

        if ((link?.Id ?? directorySelection) is { } id)
        {
            if (link is null) body.Add(Row(Button("Back to Setups", () => { directorySelection = null; return Task.CompletedTask; })));
            var entry = discover.Entries.FirstOrDefault(e => e.Id == id);
            body.Add(entry is null ? Text("This setup may have been renamed or removed.", "warning") : DirectoryDetails(entry, link));
        }
        else body.Add(DirectoryList(discover));
        return Stack([.. body]);
    }

    private nint DirectoryList(ConfigDiscover discover)
    {
        var entries = directorySaved
            ? discover.State.Saved.Select(s => s.Entry).OfType<ConfigDirectoryEntry>().ToImmutableArray()
            : discover.Entries;
        var culture = CultureInfo.CurrentCulture;
        var popularity = discover.Popularity is { IsCompletedSuccessfully: true } loaded ? loaded.Result : null;
        string[] teams = [.. ConfigDiscover.Teams(entries, culture).Select(team => team.Name)];
        string[] eras = [.. ConfigDiscover.EraShelves(entries).Select(shelf => shelf.Era)];
        var filters = ConfigDiscover.Filters(entries);
        var orders = ConfigDiscover.AvailableOrders(popularity);
        if (directoryTeam is not null && !teams.Contains(directoryTeam)) directoryTeam = null;
        if (directoryEra is not null && !eras.Contains(directoryEra)) directoryEra = null;
        if (!orders.Contains(directoryOrder)) directoryOrder = ConfigSetupOrder.FeaturedFirst;
        if (!filters.Contains(directoryFilter)) directoryFilter = ConfigSetupFilter.All;

        Task FirstPage() { configOffset = 0; return Task.CompletedTask; }
        Task Reset(bool saved)
        {
            directorySaved = saved;
            directorySearch = "";
            directoryFilter = ConfigSetupFilter.All;
            directoryTeam = directoryEra = null;
            return FirstPage();
        }
        var search = Entry(directorySearch, "Search players, teams, roles or styles", value => directorySearch = value);
        On(search, "activate", (Click)((_, _) => Queue(FirstPage)));
        var parts = new List<nint>
        {
            Row(Button("All", () => Reset(false), !directorySaved ? "selected" : "quiet"),
                Button("Saved", () => Reset(true), directorySaved ? "selected" : "quiet"),
                Space(), search, Button("Search", FirstPage), Button("Clear", () => Reset(directorySaved), "quiet"))
        };
        if (directorySaved)
            foreach (var missing in discover.State.Saved.Where(item => item.Entry is null))
                parts.Add(Row(Text($"No longer listed · {missing.Id}", "muted"), Space(), DirectoryStar(missing.Id)));

        if (entries.IsEmpty)
        {
            parts.Add(Text(directorySaved ? "No saved setups are available." : "No setups are listed yet.", "muted"));
            return Card([.. parts]);
        }
        parts.Add(Row(Select([.. filters.Select(filter => filter switch
            {
                ConfigSetupFilter.All => "All styles", ConfigSetupFilter.Cod2x => "CoD2x", _ => filter.ToString()
            })], filters.IndexOf(directoryFilter), i =>
            {
                directoryFilter = filters[i];
                directorySearch = "";
                return FirstPage();
            }),
            Select(["All teams", .. teams], Array.IndexOf(teams, directoryTeam ?? "") + 1,
                i => { directoryTeam = i == 0 ? null : teams[i - 1]; return FirstPage(); }),
            Select(["All eras", .. eras], Array.IndexOf(eras, directoryEra ?? "") + 1,
                i => { directoryEra = i == 0 ? null : eras[i - 1]; return FirstPage(); }),
            Select([.. orders.Select(order => order switch
            {
                ConfigSetupOrder.MostImported => "Most imported", ConfigSetupOrder.MostViewed => "Most viewed", _ => "Featured first"
            })], orders.IndexOf(directoryOrder), i => { directoryOrder = orders[i]; return FirstPage(); })));
        var matches = ConfigDiscover.Setups(entries, directoryFilter, directorySearch, culture);
        var rows = ConfigDiscover.OrderSetups([.. matches.Where(item =>
            (directoryTeam is null || item.Team == directoryTeam) && (directoryEra is null || item.Era == directoryEra))],
            directoryOrder, popularity, culture);
        if (rows.IsEmpty) parts.Add(Text("No setups match. Clear the search and filters to try again.", "muted"));
        else parts.Add(ConfigPages(rows.Length));
        foreach (var entry in rows.Skip(configOffset).Take(8))
        {
            var label = entry.Player + (entry.Featured == true ? " · Featured" : "");
            if (popularity?.Setups.GetValueOrDefault(entry.Id)?.Figure(directoryOrder) is { } count)
                label += $" · {count} {(directoryOrder == ConfigSetupOrder.MostViewed ? "views" : "imports")} over the last {popularity.Period}";
            parts.Add(Separator());
            parts.Add(Row(Stack(Text(label, "heading"), Text(DirectorySummary(entry), "muted")), Space(),
                DirectoryStar(entry.Id), Button("View setup", () => { directorySelection = entry.Id; return Task.CompletedTask; })));
        }
        return Card([.. parts]);
    }

    private static string DirectorySummary(ConfigDirectoryEntry entry) =>
        string.Join(" · ", new[] { entry.Team, entry.Role, entry.Era, entry.Feel }.Where(s => !string.IsNullOrWhiteSpace(s)));

    private nint DirectoryStar(string id)
    {
        var discover = PlayerDirectory.Discover;
        bool saved = discover.State.Saved.Any(s => s.Id == id);
        return Button(saved ? "Remove from Saved" : "Save", async () =>
        {
            if (await discover.SetSavedAsync(id, !saved) is { } message) Notice(message);
        }, saved ? "selected" : "quiet");
    }

    private nint DirectoryDetails(ConfigDirectoryEntry entry, LinuxActivation.Setup? link)
    {
        var source = entry.Provenance;
        List<nint> body = [Text(entry.Player, "heading"), Text(DirectorySummary(entry)),
            Text(string.Join(" · ", entry.StyleTags), "muted"), Text(entry.Story)];
        if (entry.FavoriteMap is { } map) body.Add(Text($"Favorite map · {MapCatalog.DisplayName(map)}"));
        if (entry.Facts is { } facts)
        {
            if (facts.Sensitivity is { } sensitivity) body.Add(Text($"Sensitivity · {sensitivity}"));
            if (facts.FrameCap is { } cap) body.Add(Text($"Frame cap · {cap}"));
            if (facts.Resolution is { } resolution) body.Add(Text($"Resolution · {resolution}"));
        }
        body.Add(Separator());
        body.Add(Text(entry.Credit, "heading"));
        body.Add(Text($"Published by {source.PublishedBy} · {source.RetrievedAt} · {entry.Platform}", "muted"));
        body.Add(Text(source.Changes));
        body.Add(Text(entry.SourceUrl.AbsoluteUri, "code"));
        bool available = !launcher.Hosting.LoopbackOnly || PlayerDirectory.Discover.State.Snapshot?.Origin == ConfigDirectoryOrigin.Network;
        body.Add(Text($"Compare and Review Setup each download {entry.ByteCount:N0} bytes from {entry.ConfigUrl.Host} and verify them against this listing."));
        body.Add(Text("Compare shows differences from your next-game loadout in Expert. It won’t change any settings.", "muted"));
        body.Add(Row(DirectoryStar(entry.Id), Button("Copy Setup Link", () =>
        {
            nint clipboard = gtk_clipboard_get(gdk_atom_intern("CLIPBOARD", 0));
            string url = "cod2unbound://setup/" + entry.Id;
            if (clipboard != 0 && SetupLink.Parse(url) == entry.Id)
            {
                gtk_clipboard_set_text(clipboard, url, -1);
                Notice("Setup link copied.");
            }
            else Notice("Couldn’t copy the setup link.");
            return Task.CompletedTask;
        }, "quiet"), Space(), Button("Compare", () => CompareDirectoryAsync(link, entry), enabled: available),
            Button("Review Setup", () => StartDirectoryRequest(link, entry), "primary", available)));
        return Card([.. body]);
    }
}
