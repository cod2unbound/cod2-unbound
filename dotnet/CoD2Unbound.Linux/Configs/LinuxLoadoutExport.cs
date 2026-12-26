using System.Collections.Immutable;
using System.Security.Cryptography;
using System.Text;
using CoD2Unbound.Core;

namespace CoD2Unbound.Linux;

/// <summary>A local copy of the cleaned text only. Keep neither the original commands nor the rejected rows.</summary>
internal sealed class LinuxLoadoutExport
{
    private readonly string profileId;
    private readonly ConfigDialect dialect;
    private readonly byte[] sourceDigest;
    internal string Text { get; }
    internal int Lines { get; }
    internal int Settings { get; }
    internal int Binds { get; }
    internal int Omitted { get; }
    internal int Shortened { get; }
    internal ImmutableArray<string> Reasons { get; }
    internal bool CanSave => Lines > 0;

    private LinuxLoadoutExport(ConfigProfileRead source, byte[] digest, ConfigSharePrepared clean)
    {
        profileId = source.Profile.Id;
        dialect = source.Document.Dialect;
        sourceDigest = digest;
        // The minimum line count is a listing requirement. A local file may contain just one setting.
        if (clean.Bytes.Length > ConfigShare.MaximumBytes || clean.Lines > ConfigShare.MaximumLines)
            throw new ConfigImportException(ConfigImportFailure.TooLarge);

        var text = new StringBuilder(clean.Bytes.Length);
        int privateLines = 0, lines = 0, settings = 0, binds = 0;
        foreach (string line in clean.Text.Split('\n', StringSplitOptions.RemoveEmptyEntries))
        {
            // Keep the accepted spelling byte-for-byte. Omit a whole line if a privacy check changes it.
            string normalized = line.Replace('\t', ' ').Trim();
            if (GameSessionLog.Filter(line, [], "") != line || PlayerReport.Clean(normalized) != normalized ||
                line.Contains("/home/", StringComparison.Ordinal))
            {
                privateLines++;
                continue;
            }
            text.Append(line).Append('\n');
            lines++;
            string command = normalized.Split(' ', 2)[0].ToLowerInvariant();
            if (command is "set" or "seta" or "sets" or "setu") settings++;
            if (command == "bind") binds++;
        }
        Text = text.ToString();
        Lines = lines;
        Settings = settings;
        Binds = binds;
        Shortened = clean.Shortened;
        Omitted = clean.LeftOut.Length - Shortened + privateLines;
        Reasons = [.. clean.LeftOut.Where(row => !row.Shortened).Select(row =>
            row.Reasons.Contains("fileWrite") ? "Writes files on this computer" : row.Because).Distinct(StringComparer.Ordinal)];
        if (privateLines > 0) Reasons = Reasons.Add("Private details");
    }

    internal static Task<LinuxLoadoutExport> PrepareAsync(ConfigProfileRead profile, ConfigCatalog catalog,
        CancellationToken token = default) => Task.Run(async () =>
    {
        token.ThrowIfCancellationRequested();
        var input = ConfigShare.LoadoutText(profile);
        var clean = await ConfigShare.PrepareAsync(input, new ConfigImportCatalogAdapter(catalog), token).ConfigureAwait(false);
        token.ThrowIfCancellationRequested();
        return new LinuxLoadoutExport(profile, SHA256.HashData(input.AsSpan()), clean);
    }, token);

    internal bool Matches(ConfigProfileRead current) => current.Profile.Id == profileId && current.Document.Dialect == dialect &&
        sourceDigest.AsSpan().SequenceEqual(SHA256.HashData(ConfigShare.LoadoutText(current).AsSpan()));

    internal async Task SaveAsync(ConfigStudioSession studio, string path, CancellationToken token = default)
    {
        token.ThrowIfCancellationRequested();
        if (!CanSave) throw new InvalidDataException("There are no settings or bindings to export.");
        if (!Path.IsPathFullyQualified(path) || path.Contains('\\') || path.Any(char.IsControl) ||
            path.Split('/').Skip(1).Any(part => part is "" or "." or "..") || ConfigImportLoader.IsCredentialFile(path) ||
            !Path.GetExtension(path).Equals(".cfg", StringComparison.OrdinalIgnoreCase) ||
            string.IsNullOrWhiteSpace(Path.GetFileNameWithoutExtension(path)))
            throw new IOException("Choose a new local .cfg file.");
        if (studio.State.Current is not { } current || !Matches(current) || !Matches(studio.ReadProfile(profileId)))
            throw new ConfigProfileException(ConfigProfileFailure.Conflict);

        // Stay in the selected directory even if its path is moved. Never replace an existing entry.
        using var parent = LinuxGameFiles.OpenDirectory(Path.GetDirectoryName(path)!);
        string folder = LinuxGameFiles.Descriptor(parent);
        string temporary = Path.Join(folder, $".loadout-{Guid.NewGuid():N}.partial");
        bool owned = false;
        try
        {
            using (var file = LinuxGameFiles.CreatePrivateFile(temporary, FileShare.None))
            {
                owned = true;
                await file.WriteAsync(Encoding.UTF8.GetBytes(Text), token).ConfigureAwait(false);
                file.Flush(flushToDisk: true);
            }
            token.ThrowIfCancellationRequested();
            File.Move(temporary, Path.Join(folder, Path.GetFileName(path)), overwrite: false);
            owned = false;
        }
        finally { if (owned) File.Delete(temporary); }
    }
}
