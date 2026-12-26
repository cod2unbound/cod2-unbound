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
    private ConfigSetupFilter directoryFilter = ConfigSetupFilter.All;
    private ConfigSetupOrder directoryOrder;
    private string? directorySelection, directoryTeam, directoryEra;
    private string directorySearch = "";
    private bool directorySaved;

    private void CancelDirectory() => directoryRequest?.Cancel();

    private Task CloseDirectoryReview()
    {
        if (directoryImport?.Owner is not null) CloseReview();
        configImportOffset = 0;
        directoryImport = null;
        return Task.CompletedTask;
    }

    private async Task OpenDirectoryAsync()
    {
        if (!await LeaveAdvancedBindsAsync()) return;
        configTab = DirectoryTab;
        configOffset = 0;
        directorySelection = null;
        directoryImport = null;
    }

    private Task LeaveDirectory(LinuxActivation.Setup? link)
    {
        CancelDirectory();
        if (link is not null) CloseReview();
        else configTab = configOffset = 0;
        return Task.CompletedTask;
    }

    // Only explicit actions fetch the index or a profile. No URL comes from the activating link.
    private Task StartDirectoryRequest(LinuxActivation.Setup? link, ConfigDirectoryEntry? entry = null)
    {
        if (directoryRequest is null)
        {
            directoryRequest = new();
            _ = ReadDirectoryAsync(link, entry, directoryRequest);
        }
        return Task.CompletedTask;
    }

    private async Task ReadDirectoryAsync(LinuxActivation.Setup? link, ConfigDirectoryEntry? entry, CancellationTokenSource request)
    {
        bool Current() => !closed && ReferenceEquals(link, launcher.Desktop.Review) &&
            launcher.Desktop.Page == LinuxPage.Configs && (link is not null || configTab == DirectoryTab);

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
            else
            {
                var dialect = app.Settings.Engine == GameEdition.Original ? ConfigDialect.Stock : ConfigDialect.Cod2x;
                var session = await directory.ReviewAsync(entry.Id, dialect, token: request.Token);
                if (Current() && !request.IsCancellationRequested && (link?.Id ?? directorySelection) == entry.Id)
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
            body.Add(Card(Text(local ? "Offline mode checks for a verified copy on this computer." :
                "Load the signed directory from GitHub or the CoD2 Unbound mirror. You’ll choose which settings to import."),
                Button(local ? "Check Saved Directory" : "Load Player Setups", () => StartDirectoryRequest(link), "primary")));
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
        body.Add(Text($"Review downloads {entry.ByteCount:N0} bytes from {entry.ConfigUrl.Host} and verifies them against this listing."));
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
        }, "quiet"), Space(), Button("Review Setup", () => StartDirectoryRequest(link, entry), "primary",
            !launcher.Hosting.LoopbackOnly || PlayerDirectory.Discover.State.Snapshot?.Origin == ConfigDirectoryOrigin.Network)));
        return Card([.. body]);
    }
}
