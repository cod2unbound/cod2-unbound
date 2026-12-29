using CoD2Unbound.Core;

namespace CoD2Unbound.Linux;

internal sealed partial class LinuxLibrarySession
{
    private readonly Func<string>? dataPath;
    private readonly string? home;
    private readonly IMapDrawer drawer;
    private CancellationTokenSource? mapReading;

    // Both helper answers must belong to the same selection and file version.
    private bool Matches(MediaFile file)
    {
        using var input = files.OpenDemo(file.Name);
        return input.Length == file.Bytes && File.GetLastWriteTimeUtc(input.SafeFileHandle) == file.Modified;
    }

    internal Task<RecordingAnswer?> ReadPlacesAsync(CancellationToken token = default) =>
        ReadForMapAsync((file, stop) => reader.Available
            ? reader.ReadPlacesAsync(files.Existing(MediaKind.Demo, file.Name), stop)
            : Task.FromResult<RecordingAnswer?>(null), token);

    internal Task<MapPlan?> ReadMapPlanAsync(string map, CancellationToken token = default)
    {
        string? data = dataPath?.Invoke();
        if (string.IsNullOrEmpty(data) || string.IsNullOrEmpty(map) ||
            Recording?.Reading?.Facts?.Parts.Any(part => string.Equals(part.Map, map, StringComparison.OrdinalIgnoreCase)) != true)
            return Task.FromResult<MapPlan?>(null);
        return ReadForMapAsync(async (_, stop) =>
        {
            var plan = await Task.Run(() => PlanAsync(map, data, stop), stop);
            return dataPath?.Invoke() == data ? plan : null;
        }, token);
    }

    private async Task<T?> ReadForMapAsync<T>(Func<MediaFile, CancellationToken, Task<T?>> read, CancellationToken token)
        where T : class
    {
        token.ThrowIfCancellationRequested();
        if (lifetime.IsCancellationRequested || Selected is not { File: var file } || Recording?.Reading?.Facts is null)
            return null;
        mapReading ??= new CancellationTokenSource();
        using var stop = CancellationTokenSource.CreateLinkedTokenSource(token, mapReading.Token);
        try
        {
            if (!Matches(file)) return null;
            var result = await read(file, stop.Token);
            token.ThrowIfCancellationRequested();
            return !stop.IsCancellationRequested && Selected?.File == file && Matches(file) ? result : null;
        }
        catch (OperationCanceledException) when (!token.IsCancellationRequested && stop.IsCancellationRequested) { return null; }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException or ArgumentException) { return null; }
    }

    private Task<MapPlan?> PlanAsync(string map, string data, CancellationToken token)
    {
        IEnumerable<string> Downloads()
        {
            if (string.IsNullOrEmpty(home)) return [];
            try
            {
                // In particular, never ask the text reader to read a pipe.
                using var record = LinuxGameFiles.Open(home, "server-downloads.txt");
                var downloads = new ServerDownloads(path => LinuxGameFiles.OpenDirectory(path));
                return downloads.List(home, data).OrderByDescending(item => item.Date).Select(item => item.Path);
            }
            catch (Exception error) when (error is IOException or UnauthorizedAccessException) { return []; }
        }

        // The helper pins each archive before starting. Core owns the search order,
        // resource limits, format checks and invalidation when the archives change.
        var plans = new MapPlans(drawer, PlanCache(), Downloads, LinuxGameFiles.InstalledMain);
        return plans.PlanAsync(map, data, token);
    }

    private string? PlanCache()
    {
        if (string.IsNullOrEmpty(home) || !OperatingSystem.IsLinux()) return null;
        try
        {
            string path = Path.Join(home, MapPlans.Folder);
            using var folder = LinuxGameFiles.CreatePrivateDirectory(path);
            // Core prunes old drawings and uses a .part file during replacement.
            // If the directory is shared, linked or contains anything else, draw
            // without a cache instead of touching an unknown entry.
            if (((int)File.GetUnixFileMode(folder) & 0x3f) != 0) return null;
            foreach (string entry in Directory.EnumerateFileSystemEntries(LinuxGameFiles.Descriptor(folder)))
            {
                string name = Path.GetFileName(entry);
                if (name.Length != 69 || !name.EndsWith(".json", StringComparison.Ordinal) ||
                    !name[..64].All(char.IsAsciiHexDigitLower)) return null;
                using var file = LinuxGameFiles.Open(folder, name);
            }
            return path;
        }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException) { return null; }
    }
}
