using System.Collections.Immutable;
using CoD2Unbound.Core;

namespace CoD2Unbound.Linux;

internal sealed class LinuxConfigDirectoryStorage(LinuxSettingsFolder state) : IConfigDirectoryStorage
{
    private readonly LinuxSettingsFolder files = new(Path.Join(state.Root, "catalogue"));

    private static string Name(ConfigDirectoryFile file) => file switch
    {
        ConfigDirectoryFile.Cache => "directory-cache.json",
        ConfigDirectoryFile.Saved => "saved-setups.json",
        ConfigDirectoryFile.Popularity => "directory-popularity.json",
        _ => throw new ArgumentOutOfRangeException(nameof(file))
    };

    private FileStream? Open(string name)
    {
        try { return LinuxGameFiles.Open(files.Root, name); }
        catch (FileNotFoundException) { return null; }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException)
        {
            throw new ConfigDirectoryException(ConfigDirectoryFailure.UnsafeCache, error);
        }
    }

    public async ValueTask<IAsyncDisposable> AcquireAsync(CancellationToken cancellationToken) =>
        await LinuxGameSession.OpenLeaseAsync(files.Root, ".directory.lock", cancellationToken).ConfigureAwait(false);

    public async ValueTask<ImmutableArray<byte>?> ReadAsync(ConfigDirectoryFile file, int limit, CancellationToken cancellationToken)
    {
        cancellationToken.ThrowIfCancellationRequested();
        ArgumentOutOfRangeException.ThrowIfNegative(limit);
        using var input = Open(Name(file));
        if (input is null) return null;
        // The serialized signed index can exceed the normal settings limit.
        // Core distinguishes an oversized cache (discard) from oversized bookmarks (preserve).
        byte[] bytes = new byte[checked((int)Math.Min(input.Length, (long)limit + 1))];
        await input.ReadExactlyAsync(bytes, cancellationToken).ConfigureAwait(false);
        if (bytes.Length <= limit && input.ReadByte() != -1)
            throw new IOException("The player directory file changed while being read.");
        return [.. bytes];
    }

    public ValueTask<DateTimeOffset?> ModifiedAsync(ConfigDirectoryFile file, CancellationToken cancellationToken)
    {
        cancellationToken.ThrowIfCancellationRequested();
        using var input = Open(Name(file));
        return ValueTask.FromResult<DateTimeOffset?>(input is null ? null : File.GetLastWriteTimeUtc(input.SafeFileHandle));
    }

    public ValueTask WriteAsync(ConfigDirectoryFile file, ImmutableArray<byte> data, CancellationToken cancellationToken)
    {
        cancellationToken.ThrowIfCancellationRequested();
        string name = Name(file);
        Open(name)?.Dispose();
        return files.WriteAsync(name, data, cancellationToken);
    }

    public ValueTask DeleteAsync(ConfigDirectoryFile file, CancellationToken cancellationToken)
    {
        cancellationToken.ThrowIfCancellationRequested();
        string name = Name(file);
        Open(name)?.Dispose();
        return files.DeleteAsync(name, cancellationToken);
    }
}

// A comparison holds the reviewed values and credit from the same signed
// directory snapshot. Returning to Expert never triggers another fetch.
internal sealed record LinuxSetupComparison(ConfigDialect Dialect, string Player, string Credit,
    ImmutableDictionary<string, string> Values);

// Use the pinned catalogue and its verified cache when offline. Tests supply a
// separate fixture configuration and fetcher. A link can only open a review.
internal sealed class LinuxConfigDirectory
{
    private sealed class Offline : IConfigTextFetcher
    {
        public ValueTask<ConfigTextResponse> FetchAsync(ConfigFetchRequest request, CancellationToken cancellationToken)
        {
            cancellationToken.ThrowIfCancellationRequested();
            throw new ConfigFetchUnavailableException("Player setups are offline.");
        }
    }

    private readonly ConfigDirectory directory;
    private readonly ConfigImportCatalogAdapter imports;
    internal ConfigDiscover Discover { get; }

    internal LinuxConfigDirectory(LinuxSettingsFolder state, ConfigCatalog catalog,
        IConfigTextFetcher? fetcher = null, ConfigDirectoryConfiguration? configuration = null)
    {
        directory = new(configuration ?? ConfigDirectory.Production, new LinuxConfigDirectoryStorage(state), fetcher ?? new Offline());
        Discover = new(directory, catalog);
        imports = new(catalog);
    }

    private async ValueTask<ConfigDirectorySnapshot?> SnapshotAsync(CancellationToken token) =>
        Discover.State.Snapshot ?? await directory.ReadCachedSnapshotAsync(token).ConfigureAwait(false);

    internal async Task<ImmutableArray<ConfigDirectorySavedEntry>> ReadSavedSetupsAsync(CancellationToken token = default)
    {
        var snapshot = await SnapshotAsync(token).ConfigureAwait(false);
        return snapshot is null ? [] : await directory.SavedAsync(snapshot, token).ConfigureAwait(false);
    }

    internal async Task<LinuxSetupComparison> ReadSetupSettingsAsync(string id, ConfigDialect dialect,
        CancellationToken token = default)
    {
        var snapshot = await SnapshotAsync(token).ConfigureAwait(false)
            ?? throw new InvalidOperationException("The player directory isn’t available.");
        var entry = snapshot.Index.Entries.FirstOrDefault(candidate => candidate.Id == id)
            ?? throw new InvalidOperationException("This player is no longer in the directory.");
        var bundle = await directory.LoadProfileAsync(id, snapshot, dialect, imports, token).ConfigureAwait(false);
        return new(dialect, entry.Player, entry.Credit,
            ConfigExpertEdits.ReviewedSettings(bundle, imports).ToImmutableDictionary(StringComparer.OrdinalIgnoreCase));
    }

    internal async Task<ConfigImportSession> ReviewAsync(string id, ConfigDialect dialect, ConfigProfileRead? active = null,
        CancellationToken token = default)
    {
        await Discover.LoadAsync(cancellationToken: token).ConfigureAwait(false);
        return await Discover.ReviewAsync(id, dialect, active, ConfigImportPlatform.Linux, token).ConfigureAwait(false);
    }
}
