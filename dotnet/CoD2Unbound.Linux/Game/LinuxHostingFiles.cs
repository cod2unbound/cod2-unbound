using System.Collections.Immutable;
using System.Runtime.InteropServices;
using System.Text;
using System.Text.Json;
using System.Text.Json.Serialization;
using CoD2Unbound.Core;
using Microsoft.Win32.SafeHandles;

namespace CoD2Unbound.Linux;

/// <summary>Private homes under hosting/servers, installed packages under hosting/zpam.</summary>
internal sealed class LinuxHostingFiles(string root) : IHostingFiles, IZpamPackageStorage
{
    private const string Marker = "managed-zpam.json";
    private readonly string servers = Path.Join(LinuxGameFiles.NormalizeFolder(root), "servers");
    private readonly string packages = Path.Join(LinuxGameFiles.NormalizeFolder(root), "zpam");

    internal HostingContentStore ContentStore { get; } = new(
        (path, create) => create ? LinuxGameFiles.CreatePrivateDirectory(path) : LinuxGameFiles.OpenDirectory(path),
        path => ConfigImportLoader.IsCredentialFile(path)
            ? throw new IOException("Choose a mod folder without credential files.")
            : LinuxGameFiles.Open(Path.GetDirectoryName(path)!, Path.GetFileName(path)));

    private void CheckHome(string home, string id)
    {
        if (id.Length is < 1 or > 64 || !id.All(c => char.IsAsciiLetterOrDigit(c) || c is '-' or '_') ||
            LinuxGameFiles.NormalizeFolder(home) != Path.Join(servers, id))
            throw new IOException("The server home must be inside the hosting folder.");
    }

    public HostedContent ReadContent(string home)
    {
        home = LinuxGameFiles.NormalizeFolder(home);
        CheckHome(home, Path.GetFileName(home));
        if (!LinuxGameFiles.IsDirectory(home))
            return HostedContent.None;
        return ContentStore.Refresh(home);
    }

    private static bool IsArchive(string name) =>
        name.StartsWith("zpam", StringComparison.OrdinalIgnoreCase) && name.EndsWith(".iwd", StringComparison.Ordinal) &&
        name.All(c => char.IsAsciiLetterOrDigit(c) || c is '_' or '.');

    private static bool IsVersion(string version) => version.Length == 4 && version[0] is '3' or '4' &&
        version[1] == '.' && char.IsAsciiDigit(version[2]) && char.IsAsciiDigit(version[3]);

    private static string[] Archives(string folder)
    {
        using var parent = LinuxGameFiles.OpenDirectory(folder);
        var names = new List<string>();
        foreach (string entry in Directory.EnumerateFileSystemEntries(LinuxGameFiles.Descriptor(parent)))
        {
            string name = Path.GetFileName(entry);
            if (!IsArchive(name))
                continue;
            using var file = LinuxGameFiles.Open(parent, name);
            if (file.Length == 0)
                throw new IOException("An installed zPAM archive is empty.");
            names.Add(name);
        }
        return [.. names.Order(StringComparer.Ordinal)];
    }

    internal string? InstalledVersion(ZpamLine line)
    {
        if (!LinuxGameFiles.IsDirectory(packages))
            return null;
        char major = line == ZpamLine.Four ? '4' : '3';
        var files = new LinuxGameFiles();
        foreach (string folder in LinuxGameFiles.ChildFolders(packages, int.MaxValue).Reverse())
        {
            string version = Path.GetFileName(folder);
            if (!IsVersion(version) || version[0] != major || !files.IsRegularFile(folder, "server.cfg"))
                continue;
            if (Archives(folder).Length > 0)
                return version;
        }
        return null;
    }

    public bool HasPackage(ZpamLine line)
    {
        try { return InstalledVersion(line) is not null; }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException) { return false; }
    }

    internal async ValueTask<string?> ReadTemplateAsync(string? version, CancellationToken cancellationToken)
    {
        if (version is null)
            return null;
        if (!IsVersion(version))
            throw new IOException("Invalid zPAM version.");
        using var input = LinuxGameFiles.Open(Path.Join(packages, version), "server.cfg");
        if (input.Length is 0 or > 1_048_576)
            throw new IOException("Invalid zPAM configuration size.");
        using var reader = new StreamReader(input, Encoding.Latin1);
        return await reader.ReadToEndAsync(cancellationToken).ConfigureAwait(false);
    }

    public ValueTask<string?> PrepareAsync(string serverId, string home, ZpamLine? package, CancellationToken cancellationToken)
    {
        cancellationToken.ThrowIfCancellationRequested();
        CheckHome(home, serverId);
        return PrepareAsync(serverId, home, package, ReadContent(home), cancellationToken);
    }

    public async ValueTask<string?> PrepareAsync(string serverId, string home, ZpamLine? package, HostedContent content,
        CancellationToken cancellationToken)
    {
        cancellationToken.ThrowIfCancellationRequested();
        CheckHome(home, serverId);
        string? version = package is { } line ? InstalledVersion(line) ??
            throw new IOException("The installed zPAM package is missing.") : null;
        string? template = await ReadTemplateAsync(version, cancellationToken).ConfigureAwait(false);
        var settings = new LinuxSettingsFolder(home);
        string main = Path.Join(home, "main");
        var state = new LinuxSettingsFolder(main);
        using var directory = LinuxGameFiles.CreatePrivateDirectory(main);
        var custom = content.MapArchives.Select(file => file.Name).ToHashSet(StringComparer.OrdinalIgnoreCase);
        var previous = await ManagedAsync(settings, cancellationToken).ConfigureAwait(false);
        var updated = await UpdatedAsync(state, cancellationToken).ConfigureAwait(false);
        previous.UnionWith(updated);
        previous.RemoveWhere(custom.Contains);

        string[] archives = version is null ? [] : Archives(Path.Join(packages, version));
        if (version is not null && archives.Length == 0)
            throw new IOException("The installed zPAM archives are missing.");
        var next = archives.ToHashSet(StringComparer.Ordinal);
        if (package == ZpamLine.Four)
            next.UnionWith(updated);
        next.RemoveWhere(custom.Contains);

        // Only a recorded package or the server's own update can own an existing
        // archive. Never take over a player's file just because its name starts with zpam.
        var existing = Directory.EnumerateFileSystemEntries(LinuxGameFiles.Descriptor(directory))
            .Select(path => Path.GetFileName(path)).ToHashSet(StringComparer.Ordinal);
        foreach (string name in archives)
            if (custom.Contains(name) || existing.Contains(name) && !previous.Contains(name))
                throw new IOException("A custom file has the same name as a zPAM archive.");

        if (previous.Count > 0 || next.Count > 0)
        {
            // Track both generations before copying, so a failed copy can be retried.
            await TrackAsync(previous.Union(next)).ConfigureAwait(false);
            var files = new LinuxGameFiles();
            foreach (string name in archives)
            {
                if (package == ZpamLine.Four && updated.Contains(name) && files.IsRegularFile(main, name))
                    continue;
                using var source = LinuxGameFiles.Open(Path.Join(packages, version!), name);
                await CopyAsync(source, directory, name, previous.Contains(name), cancellationToken).ConfigureAwait(false);
            }
            foreach (string old in previous.Except(next))
                await state.DeleteAsync(old, cancellationToken).ConfigureAwait(false);
            await TrackAsync(next).ConfigureAwait(false);
        }
        if (package != ZpamLine.Four)
            await state.DeleteAsync("zpam.json", cancellationToken).ConfigureAwait(false);
        return template;

        ValueTask TrackAsync(IEnumerable<string> names) => settings.WriteAsync(Marker,
            [.. JsonSerializer.SerializeToUtf8Bytes(names.Order(StringComparer.Ordinal).ToArray(),
                LinuxHostingJson.Default.StringArray)], cancellationToken);
    }

    private static async ValueTask<HashSet<string>> ManagedAsync(LinuxSettingsFolder folder, CancellationToken token)
    {
        if (await folder.ReadAsync(Marker, token).ConfigureAwait(false) is not { } data)
            return [];
        try
        {
            var names = JsonSerializer.Deserialize(data.AsSpan(), LinuxHostingJson.Default.StringArray);
            if (names is null || names.Any(name => name is null || !IsArchive(name)))
                throw new IOException("Invalid managed zPAM archive list.");
            return names.ToHashSet(StringComparer.Ordinal);
        }
        catch (JsonException error) { throw new IOException("Invalid managed zPAM archive list.", error); }
    }

    private static async ValueTask<HashSet<string>> UpdatedAsync(LinuxSettingsFolder folder, CancellationToken token)
    {
        var names = new HashSet<string>(StringComparer.Ordinal);
        if (await folder.ReadAsync("zpam.json", token).ConfigureAwait(false) is not { } data)
            return names;
        try
        {
            using var json = JsonDocument.Parse(data.AsMemory());
            if (json.RootElement.ValueKind == JsonValueKind.Object)
                foreach (string field in new[] { "zpam", "maps" })
                    if (json.RootElement.TryGetProperty(field, out var item) && item.ValueKind == JsonValueKind.String &&
                        item.GetString() is { } name && IsArchive(name))
                        names.Add(name);
        }
        catch (JsonException) { }
        return names;
    }

    private static async Task CopyAsync(Stream source, SafeFileHandle directory, string name, bool replace, CancellationToken token)
    {
        if (replace)
        {
            try { using var file = LinuxGameFiles.Open(directory, name); }
            catch (FileNotFoundException) { }
        }
        string folder = LinuxGameFiles.Descriptor(directory);
        string temporary = Path.Join(folder, $".zpam-{Guid.NewGuid():N}.tmp");
        bool owned = false;
        try
        {
            using (var output = LinuxGameFiles.CreatePrivateFile(temporary, FileShare.None))
            {
                owned = true;
                await source.CopyToAsync(output, token).ConfigureAwait(false);
                output.Flush(flushToDisk: true);
            }
            token.ThrowIfCancellationRequested();
            File.Move(temporary, Path.Join(folder, name), overwrite: replace);
            owned = false;
        }
        finally { if (owned) File.Delete(temporary); }
    }

    public ValueTask<IZpamPackageStage> BeginAsync(ZpamRelease release, CancellationToken cancellationToken)
    {
        cancellationToken.ThrowIfCancellationRequested();
        if (!IsVersion(release.Version))
            throw new IOException("Invalid zPAM version.");
        return ValueTask.FromResult<IZpamPackageStage>(new Stage(packages, release.Version));
    }

    public async ValueTask<string> PublishExportAsync(string parent, string baseName, ImmutableDictionary<string, string> files,
        CancellationToken cancellationToken)
    {
        cancellationToken.ThrowIfCancellationRequested();
        await using var stage = new Stage(parent, baseName);
        foreach (var (name, text) in files)
        {
            await using var output = await stage.CreateAsync(name, cancellationToken).ConfigureAwait(false);
            await output.WriteAsync(Encoding.UTF8.GetBytes(text), cancellationToken).ConfigureAwait(false);
            if (name == "start-linux.sh" && OperatingSystem.IsLinux())
                File.SetUnixFileMode(((FileStream)output).SafeFileHandle,
                    UnixFileMode.UserRead | UnixFileMode.UserWrite | UnixFileMode.UserExecute);
        }
        return stage.Publish(unique: true, cancellationToken);
    }

    // Package and export publication both require an exclusive directory rename.
    // Plain rename on Linux can silently replace an existing empty directory.
    private sealed class Stage : IZpamPackageStage
    {
        private readonly string root, name;
        private readonly string temp = $".hosting-{Guid.NewGuid():N}";
        private readonly SafeFileHandle parent, directory;
        private readonly List<string> created = [];
        private bool published;

        internal Stage(string root, string name)
        {
            this.root = LinuxGameFiles.NormalizeFolder(root);
            this.name = Leaf(name);
            parent = LinuxGameFiles.CreatePrivateDirectory(this.root);
            if (MakeDirectory(parent, temp, 0x1c0) != 0) // 0700
            {
                parent.Dispose();
                throw new IOException("Could not create a private staging folder.");
            }
            try
            {
                directory = LinuxGameFiles.OpenChildDirectory(parent, temp);
            }
            catch
            {
                try { Directory.Delete(Path.Join(LinuxGameFiles.Descriptor(parent), temp)); }
                finally { parent.Dispose(); }
                throw;
            }
        }

        private static string Leaf(string name) => LinuxGameFiles.RelativeNames(name).Length == 1
            ? name : throw new IOException("A single file name is required.");

        public ValueTask<Stream> CreateAsync(string file, CancellationToken cancellationToken)
        {
            cancellationToken.ThrowIfCancellationRequested();
            ObjectDisposedException.ThrowIf(published || directory.IsClosed, this);
            string path = Path.Join(LinuxGameFiles.Descriptor(directory), Leaf(file));
            var output = LinuxGameFiles.CreatePrivateFile(path, FileShare.None);
            created.Add(path);
            return ValueTask.FromResult<Stream>(output);
        }

        public ValueTask PublishAsync(CancellationToken cancellationToken)
        {
            Publish(unique: false, cancellationToken);
            return ValueTask.CompletedTask;
        }

        internal string Publish(bool unique, CancellationToken token)
        {
            ObjectDisposedException.ThrowIf(published || directory.IsClosed, this);
            const uint noReplace = 1;
            const int alreadyExists = 17;
            for (int suffix = 1; ; suffix++)
            {
                token.ThrowIfCancellationRequested();
                string target = suffix == 1 ? name : $"{name}-{suffix}";
                if (Rename(parent, temp, parent, target, noReplace) == 0)
                {
                    published = true;
                    return Path.Join(root, target);
                }
                int error = Marshal.GetLastPInvokeError();
                if (!unique || error != alreadyExists)
                    throw new IOException($"Could not publish the staging folder (Linux error {error}).");
            }
        }

        public ValueTask DisposeAsync()
        {
            if (parent.IsClosed)
                return ValueTask.CompletedTask;
            try
            {
                if (!published)
                {
                    foreach (string path in created)
                        File.Delete(path);
                    Directory.Delete(Path.Join(LinuxGameFiles.Descriptor(parent), temp));
                }
            }
            finally
            {
                directory.Dispose();
                parent.Dispose();
            }
            return ValueTask.CompletedTask;
        }
    }

    [DllImport("libc", EntryPoint = "mkdirat", SetLastError = true)]
    private static extern int MakeDirectory(SafeFileHandle parent, [MarshalAs(UnmanagedType.LPUTF8Str)] string name, uint mode);


    [DllImport("libc", EntryPoint = "renameat2", SetLastError = true)]
    private static extern int Rename(SafeFileHandle from, [MarshalAs(UnmanagedType.LPUTF8Str)] string source,
        SafeFileHandle to, [MarshalAs(UnmanagedType.LPUTF8Str)] string destination, uint flags);
}

[JsonSerializable(typeof(string[]))]
internal sealed partial class LinuxHostingJson : JsonSerializerContext;
