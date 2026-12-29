using System.Collections.Immutable;
using System.Text.Json;
using CoD2Unbound.Core;

namespace CoD2Unbound.Linux.Tests;

internal static class DirectoryCases
{
    private sealed class FixtureFetch : IConfigTextFetcher
    {
        internal readonly Dictionary<Uri, ImmutableArray<byte>> Responses = [];
        internal readonly List<Uri> Requests = [];

        public ValueTask<ConfigTextResponse> FetchAsync(ConfigFetchRequest request, CancellationToken cancellationToken)
        {
            cancellationToken.ThrowIfCancellationRequested();
            Requests.Add(request.Url);
            if (!Responses.TryGetValue(request.Url, out var bytes))
                throw new ConfigFetchUnavailableException("No offline fixture for this resource.");
            Check(request.Allows(request.Url) && bytes.Length <= request.MaximumBytes, "Bounded directory request");
            return ValueTask.FromResult(new ConfigTextResponse(bytes, request.Url, "text/plain"));
        }
    }

    internal static async Task RunAsync()
    {
        if (!OperatingSystem.IsLinux()) throw new PlatformNotSupportedException();
        var root = Directory.CreateTempSubdirectory("linux-directory-");
        try
        {
            var folders = LinuxFolders.Resolve(root.FullName);
            using var fixture = JsonDocument.Parse(await File.ReadAllBytesAsync(Path.Join(AppContext.BaseDirectory, "directory.json")));
            await CatalogueAsync(folders, fixture.RootElement);
            await StorageAsync(folders.State);
        }
        finally { root.Delete(recursive: true); }
        Console.WriteLine("PASS: Linux verified catalogue, saved setups, offline fallback, import review and private storage");
    }

    private static async Task CatalogueAsync(LinuxFolders folders, JsonElement fixture)
    {
        var index = new Uri(fixture.GetProperty("indexURL").GetString()!);
        var signature = new Uri(fixture.GetProperty("signatureURL").GetString()!);
        var trust = new ConfigDirectoryConfiguration(index, signature, [.. fixture.GetProperty("publicKey").GetBytesFromBase64()]);
        var source = new FixtureFetch();
        void Publication(string id)
        {
            var item = fixture.GetProperty("cases").EnumerateArray().Single(row => row.GetProperty("id").GetString() == id);
            source.Responses[index] = [.. item.GetProperty("index").GetBytesFromBase64()];
            source.Responses[signature] = [.. item.GetProperty("signature").GetBytesFromBase64()];
        }

        Publication("signed");
        var catalog = ConfigCatalog.LoadBundled();
        var directory = new LinuxConfigDirectory(folders.State, catalog, source, trust);
        Check((await directory.ReadSavedSetupsAsync()).IsEmpty && source.Requests.Count == 0, "Reading saved IDs is local");
        await directory.Discover.LoadAsync();
        if (directory.Discover.Popularity is { } popularity) await popularity;
        Check(directory.Discover.State is { Phase: ConfigDiscoverPhase.Loaded, Fetched: not null }, "Verified snapshot date");
        var entry = directory.Discover.Entries.Single();
        await directory.Discover.SetSavedAsync(entry.Id, true);
        Check((await directory.ReadSavedSetupsAsync()).Single().Id == entry.Id, "Bookmark");
        var offline = new LinuxConfigDirectory(folders.State, catalog, configuration: trust);
        Check((await offline.ReadSavedSetupsAsync()).Single().Entry?.Id == entry.Id, "Reopen saved setup without a fetcher");
        await offline.Discover.LoadAsync();
        if (offline.Discover.Popularity is { } pending) await pending;
        Check(offline.Discover.State.Snapshot?.Origin == ConfigDirectoryOrigin.Cache, "Offline cache verified again");

        var studio = new LinuxConfigStudio(folders.Data.Root, () => false).Open(GameEdition.Original);
        studio.Create("Main", "Main");
        studio.Select("Main");
        var request = LinuxActivation.Parse(["cod2unbound://setup/" + entry.Id]) as LinuxActivation.Setup
            ?? throw new InvalidDataException("Expected a valid setup link.");
        ImmutableArray<byte> bytes = [.. fixture.GetProperty("profile").GetBytesFromBase64()];
        source.Responses[entry.ConfigUrl] = bytes.SetItem(0, (byte)(bytes[0] ^ 1));
        try
        {
            await directory.ReviewAsync(request.Id, studio.Dialect);
            throw new InvalidDataException("Accepted a mismatched setup.");
        }
        catch (ConfigDirectoryException error) when (error.Failure == ConfigDirectoryFailure.ProfileMismatch) { }

        try
        {
            await directory.ReadSetupSettingsAsync(request.Id, studio.Dialect);
            throw new InvalidDataException("Compared a mismatched setup.");
        }
        catch (ConfigDirectoryException error) when (error.Failure == ConfigDirectoryFailure.ProfileMismatch) { }

        source.Responses[entry.ConfigUrl] = bytes;
        source.Requests.Clear();
        var review = await directory.ReviewAsync(request.Id, studio.Dialect);
        Check(source.Requests.SequenceEqual([entry.ConfigUrl]), "No unsigned dependencies fetched");
        Check(review.DestinationPlatform == ConfigImportPlatform.Linux && review.Origin.Credit == entry.Credit &&
            review.Target is ConfigImportTarget.NewLoadout && studio.State.Profiles.Length == 1, "Opening a setup only reviews it");
        var comparison = await directory.ReadSetupSettingsAsync(entry.Id, studio.Dialect);
        Check(comparison.Values.Count == 1 && comparison.Values.ContainsKey("sensitivity") &&
            comparison.Player == entry.Player && comparison.Credit == entry.Credit && comparison.Dialect == studio.Dialect,
            "Only reviewed settings for comparison, with the verified source");
        Check(studio.State.Profiles.Length == 1 && studio.ReadActive()?.Document.EffectiveSetting("sensitivity") is null,
            "Comparison makes no loadout changes");
        var existing = await directory.ReviewAsync(entry.Id, studio.Dialect, studio.State.Current);
        Check(existing.Target is ConfigImportTarget.Existing && studio.State.Profiles.Length == 1, "Review against current loadout");
        var sensitivity = review.Rows.Single(row => row.Title == "Set sensitivity");
        Check(sensitivity.CanSelect && review.SelectedIds.Contains(sensitivity.Id), "Reviewed sensitivity");
        review.ReplaceSelection([sensitivity.Id]);
        var receipt = await LinuxConfigImportFiles.ApplyAsync(review, studio);
        var imported = studio.ReadProfile(receipt.ProfileId);
        Check(imported.Metadata.Origin == review.Origin && imported.Document.EffectiveSetting("sensitivity") == comparison.Values["sensitivity"] &&
            studio.ReadActive()?.Profile.Id == "Main", "Approved import keeps credit and active loadout");

        Publication("tampered");
        await directory.Discover.LoadAsync(retry: true);
        Check(directory.Discover.State.Phase == ConfigDiscoverPhase.Failed &&
            (await offline.ReadSavedSetupsAsync()).Single().Id == entry.Id, "Rejected publication");
        Publication("newer");
        await directory.Discover.LoadAsync(retry: true);
        if (directory.Discover.Popularity is { } newer) await newer;
        Check(directory.Discover.State.Saved.Single().Entry is null, "Removed setup retained as missing");
        await directory.Discover.SetSavedAsync(entry.Id, false);
        Check((await directory.ReadSavedSetupsAsync()).IsEmpty, "Forget removed setup");
        Publication("signed");
        await directory.Discover.LoadAsync(retry: true);
        Check(directory.Discover.State.Phase == ConfigDiscoverPhase.Failed, "Older publication refused");
    }

    private static async Task StorageAsync(LinuxSettingsFolder state)
    {
        if (!OperatingSystem.IsLinux()) throw new PlatformNotSupportedException();
        var storage = new LinuxConfigDirectoryStorage(state);
        string root = Path.Join(state.Root, "catalogue");
        string saved = Path.Join(root, "saved-setups.json");
        Check(File.GetUnixFileMode(saved) == (UnixFileMode.UserRead | UnixFileMode.UserWrite), "Private bookmark permissions");
        await using var lease = await storage.AcquireAsync(default);
        using var cancel = new CancellationTokenSource();
        var waiting = new LinuxConfigDirectoryStorage(state).AcquireAsync(cancel.Token);
        cancel.Cancel();
        try
        {
            await using var second = await waiting;
            throw new InvalidDataException("Two simultaneous directory leases.");
        }
        catch (OperationCanceledException) when (cancel.IsCancellationRequested) { }

        const ConfigDirectoryFile file = ConfigDirectoryFile.Popularity;
        await storage.WriteAsync(file, [1, 2, 3, 4], default);
        Check((await storage.ReadAsync(file, 2, default))?.Length == 3, "One overflow byte for Core");
        await storage.DeleteAsync(file, default);
        Check(await storage.ModifiedAsync(file, default) is null && await storage.ReadAsync(file, 3, default) is null,
            "Missing metadata and bytes");
        string link = Path.Join(root, "directory-popularity.json");
        File.CreateSymbolicLink(link, saved);
        await UnsafeAsync(async () => { await storage.ReadAsync(file, 3, default); });
        await UnsafeAsync(async () => { await storage.ModifiedAsync(file, default); });
        await UnsafeAsync(async () => await storage.WriteAsync(file, [9], default));
        await UnsafeAsync(async () => await storage.DeleteAsync(file, default));
        Check(new FileInfo(link).LinkTarget == saved && File.Exists(saved), "Unsafe slots untouched");
    }

    private static async Task UnsafeAsync(Func<Task> work)
    {
        try { await work(); }
        catch (ConfigDirectoryException error) when (error.Failure == ConfigDirectoryFailure.UnsafeCache) { return; }
        throw new InvalidDataException("An unsafe catalogue path was accepted.");
    }

    private static void Check(bool success, string reason)
    {
        if (!success) throw new InvalidDataException("Linux directory: " + reason);
    }
}
