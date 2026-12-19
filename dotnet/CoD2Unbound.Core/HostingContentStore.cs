using System.Collections.Immutable;
using System.Globalization;
using System.Text;
using System.Text.Json;
using System.Text.Json.Serialization;

namespace CoD2Unbound.Core;

// The Windows adapter supplies handles that pin directories and open files without following reparse points.
public sealed class HostingContentStore
{
    private readonly Func<string, bool, IDisposable?> holdDirectory;
    private readonly Func<string, FileStream> open;
    private readonly Func<string, long?> freeSpace;

    public HostingContentStore(Func<string, bool, IDisposable?>? holdDirectory = null,
        Func<string, FileStream>? open = null, Func<string, long?>? freeSpace = null)
    {
        this.holdDirectory = holdDirectory ?? ((_, _) => null);
        this.open = open ?? (path => new FileStream(path, FileMode.Open, FileAccess.Read, FileShare.Read));
        this.freeSpace = freeSpace ?? FreeSpace;
    }

    public HostedFile Inspect(string source)
    {
        string path = Path.TrimEndingDirectorySeparator(Path.GetFullPath(source));
        string name = Path.GetFileName(path);
        using var parent = holdDirectory(Path.GetDirectoryName(path) ?? path, false);
        if (HostingCustom.HasIwdExtension(name.TrimEnd(' ', '.')) && !HostingCustom.ValidArchiveName(name) &&
            (name.EndsWith(' ') || name.EndsWith('.')))
            throw Problem(HostingFileProblemKind.BadName, name);
        var attributes = Attributes(path);
        bool directory = attributes is { } info && info.HasFlag(FileAttributes.Directory);
        if (attributes is null || attributes.Value.HasFlag(FileAttributes.ReparsePoint))
            throw Problem(HostingFileProblemKind.NotArchive, name);
        try
        {
            if (directory)
                return InspectMod(path, name);
            if (!HostingCustom.HasIwdExtension(name))
                throw Problem(HostingFileProblemKind.NotArchive, name);
            CheckArchiveName(name);
            var (size, maps, titles) = ReadArchive(path);
            return new(HostedFileKind.Map, name, [name], maps, [name], size, size) { Names = titles };
        }
        catch (IOException error) when (IsSharingViolation(error))
        {
            throw Problem(HostingFileProblemKind.InUse, name, error);
        }
    }

    private HostedFile InspectMod(string source, string name)
    {
        if (!HostingCustom.ValidModFolder(name))
            throw Problem(HostingFileProblemKind.BadFolder, name);
        var copied = new List<string>();
        var archivePaths = new List<string>();
        var seen = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
        var maps = new SortedSet<string>(StringComparer.Ordinal);
        var types = new SortedSet<string>(StringComparer.Ordinal);
        long bytes = 0, archiveBytes = 0;
        var pending = new Stack<string>();
        pending.Push(source);
        while (pending.TryPop(out string? folder))
        {
            using var directory = holdDirectory(folder, false);
            CheckPlainDirectory(folder);
            foreach (string item in Directory.EnumerateFileSystemEntries(folder))
            {
                string leaf = Path.GetFileName(item);
                var attributes = Attributes(item);
                if (leaf.StartsWith('.') || attributes is not { } info ||
                    (info & (FileAttributes.Hidden | FileAttributes.ReparsePoint)) != 0)
                    continue;
                string relative = Path.GetRelativePath(source, item).Replace(Path.DirectorySeparatorChar, '/');
                if (!HostingCustom.SafeRelative(relative))
                    throw Problem(HostingFileProblemKind.UnsafePath, leaf);
                if (!seen.Add(relative))
                    throw Problem(HostingFileProblemKind.NameClash, leaf);
                if (!HostingCustom.EnginePathFits(name, relative))
                    throw Problem(HostingFileProblemKind.LongPath, name);
                if (info.HasFlag(FileAttributes.Directory))
                {
                    pending.Push(item);
                    continue;
                }

                long size = new FileInfo(item).Length;
                copied.Add(relative);
                bytes += size;
                if (copied.Count > HostingCustom.ModFileLimit || bytes > HostingCustom.ModByteLimit)
                    throw Problem(HostingFileProblemKind.TooMuch, name);
                if (folder == source && HostingCustom.HasIwdExtension(leaf))
                {
                    CheckArchiveName(leaf, name);
                    using var file = open(item);
                    var archive = ReadDirectory(file, leaf);
                    maps.UnionWith(HostingCustom.MapNames(archive.Names));
                    types.UnionWith(HostingCustom.GameTypeNames(archive.Names));
                    archivePaths.Add(item);
                    archiveBytes += size;
                }
            }
        }
        if (archivePaths.Count == 0)
            throw Problem(HostingFileProblemKind.NoArchives, name);
        archivePaths.Sort(StringComparer.Ordinal);
        var titles = ImmutableDictionary.CreateBuilder<string, string>(StringComparer.Ordinal);
        foreach (string path in archivePaths)
        {
            using var file = open(path);
            HostingCustom.ReadNames(file, ReadDirectory(file, Path.GetFileName(path)), types, titles);
        }
        return new(HostedFileKind.Mod, name, [.. copied.Order(StringComparer.Ordinal)], [.. maps],
            [.. archivePaths.Select(Path.GetFileName).Select(leaf => leaf!)], bytes, archiveBytes)
        {
            GameTypes = [.. types],
            Names = titles.ToImmutable(),
            Title = Description(source)
        };
    }

    private (long Bytes, ImmutableArray<string> Maps, ImmutableDictionary<string, string> Names)
        ReadArchive(string path)
    {
        using var file = open(path);
        var archive = ReadDirectory(file, Path.GetFileName(path));
        var names = ImmutableDictionary.CreateBuilder<string, string>(StringComparer.Ordinal);
        HostingCustom.ReadNames(file, archive, [], names);
        return (file.Length, HostingCustom.MapNames(archive.Names), names.ToImmutable());
    }

    private static IwdDirectory ReadDirectory(Stream file, string name)
    {
        try { return new(file); }
        catch (Exception error) when (error is InvalidDataException or EndOfStreamException)
        {
            throw Problem(HostingFileProblemKind.NotArchive, name, error);
        }
    }

    private string Description(string folder)
    {
        string path = Path.Combine(folder, "description.txt");
        if (!PlainFile(path))
            return "";
        using var file = open(path);
        Span<byte> buffer = stackalloc byte[48];
        int read = file.ReadAtLeast(buffer, buffer.Length, false);
        string first = Encoding.UTF8.GetString(buffer[..read]).Split(['\r', '\n', '\v', '\f', '\u0085', '\u2028', '\u2029'],
            StringSplitOptions.RemoveEmptyEntries).FirstOrDefault() ?? "";
        return HostingCustom.CleanText(HostedStatus.Plain(first));
    }

    public HostedContent Refresh(string home, IReadOnlySet<string>? managedZpam = null)
    {
        if (!Directory.Exists(home))
            return HostedContent.None;
        using var directory = holdDirectory(home, false);
        CheckPlainDirectory(home);
        var record = ReadRecord(home);
        var files = new List<HostedFile>();
        var tracked = new HashSet<string>(StringComparer.OrdinalIgnoreCase);

        foreach (var old in record.Files)
        {
            if (!IsUsable(old) || !tracked.Add(old.Id))
                continue;
            if (TryInspect(Destination(home, old)) is { } current && current.Kind == old.Kind)
                files.Add(current with { Copied = old.Copied });
            else
                tracked.Remove(old.Id);
        }

        string main = Path.Combine(home, "main");
        if (Directory.Exists(main) && Attributes(main)?.HasFlag(FileAttributes.ReparsePoint) == false)
        {
            using var mainDirectory = holdDirectory(main, false);
            var archives = Directory.EnumerateFiles(main).Where(path => HostingCustom.ValidArchiveName(Path.GetFileName(path)));
            foreach (string path in UniqueNames(archives))
            {
                string name = Path.GetFileName(path);
                if (!HostingCustom.ValidArchiveName(name) || IsZpamArchive(name, managedZpam) ||
                    tracked.Contains("map:" + name) || TryInspect(path) is not { Kind: HostedFileKind.Map } file)
                    continue;
                files.Add(file);
                tracked.Add(file.Id);
            }
        }
        var folders = Directory.EnumerateDirectories(home).Where(path => HostingCustom.ValidModFolder(Path.GetFileName(path)));
        foreach (string path in UniqueNames(folders))
        {
            string name = Path.GetFileName(path);
            if (!HostingCustom.ValidModFolder(name) || tracked.Contains("mod:" + name) ||
                TryInspect(path) is not { Kind: HostedFileKind.Mod } file)
                continue;
            files.Add(file with { Copied = file.Archives });
            tracked.Add(file.Id);
        }

        var currentFiles = files.ToImmutableArray();
        // Compare the saved values, including metadata, without relying on collection reference equality.
        if (record.Files.Any(file => !IsUsable(file)) ||
            !RecordBytes(record).AsSpan().SequenceEqual(RecordBytes(new(1, currentFiles))))
            WriteRecord(home, currentFiles);
        return new(currentFiles);
    }

    private static IEnumerable<string> UniqueNames(IEnumerable<string> paths)
    {
        var seen = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
        foreach (string path in paths.Order(StringComparer.Ordinal))
        {
            if (!seen.Add(Path.GetFileName(path)))
                throw Problem(HostingFileProblemKind.NameClash, Path.GetFileName(path));
            yield return path;
        }
    }

    private HostedFile? TryInspect(string path)
    {
        try { return Inspect(path); }
        catch (HostingFileException error) when (error.Problem.Kind != HostingFileProblemKind.InUse) { return null; }
    }

    public static bool IsZpamArchive(string name, IReadOnlySet<string>? known = null) =>
        name.StartsWith("zpam", StringComparison.OrdinalIgnoreCase) || known?.Contains(name) == true;

    public static string Destination(string home, HostedFile file) => Path.Combine(Base(home, file), file.Kind == HostedFileKind.Map ? file.Name : "");
    private static string Base(string home, HostedFile file) => Path.Combine(home, file.Kind == HostedFileKind.Map ? "main" : file.Name);

    public static string ReplaceMessage(HostedFile file, string source, HostedFile there, string home)
    {
        static string Day(string path) => Attributes(path) is null ? "an unknown day" :
            File.GetLastWriteTime(path).ToString("d MMM", CultureInfo.InvariantCulture);
        string kind = file.Kind == HostedFileKind.Mod ? "a mod folder" : "a file";
        return $"This server already has {kind} with that name. The one you chose is {HostingCustom.Size(file.Bytes)}, from {Day(source)}; " +
            $"the one there is {HostingCustom.Size(there.Bytes)}, from {Day(Destination(home, there))}.";
    }

    internal HostedContent Place(string home, HostedContent existing, HostedFile file, string source, HostedFile? replace)
    {
        // Keep the installed spelling, including on case-sensitive directories, when replacing.
        if (replace is not null && file.Name != replace.Name)
            file = file with { Name = replace.Name, Copied = file.Kind == HostedFileKind.Map ? [replace.Name] : file.Copied,
                Archives = file.Kind == HostedFileKind.Map ? [replace.Name] : file.Archives };
        long? free = freeSpace(home);
        if (free is null)
            throw Problem(HostingFileProblemKind.SpaceUnknown, file.Name);
        if (free < file.Bytes)
            throw new HostingFileException(new(HostingFileProblemKind.Room, file.Name, file.Bytes, free.Value));
        return Change(home, existing, file, source, replace);
    }

    internal HostedContent Remove(string home, HostedContent existing, HostedFile file)
    {
        Change(home, existing, null, null, file);
        return Refresh(home);
    }

    private HostedContent Change(string home, HostedContent existing, HostedFile? added, string? source, HostedFile? old)
    {
        var file = (added ?? old)!;
        EnsureDirectories(home);
        using var root = holdDirectory(home, false);
        CheckPlainDirectory(home);
        var next = existing.Files.Where(entry => entry.Id != file.Id).ToImmutableArray();
        if (added is not null)
            next = next.Add(added);
        string scratch = Path.Combine(home, $".incoming-{Guid.NewGuid():N}");
        string incoming = Path.Combine(scratch, "new", file.Kind == HostedFileKind.Mod ? file.Name : "main");
        string backup = Path.Combine(scratch, "old");
        string target = Base(home, file);
        var saved = new List<(string Original, string Backup)>();
        var published = new List<string>();
        bool cleanup = true;
        try
        {
            Directory.CreateDirectory(scratch);
            using var stage = holdDirectory(scratch, false);
            if (added is not null)
            {
                CheckTargets(target, added, old);
                long remaining = added.Bytes;
                foreach (string relative in added.Copied)
                {
                    string from = added.Kind == HostedFileKind.Map ? source! : Path.Combine(source!, relative);
                    string to = Path.Combine(incoming, relative);
                    Directory.CreateDirectory(Path.GetDirectoryName(to)!);
                    if (!PlainFile(from))
                        throw Problem(HostingFileProblemKind.UnsafePath, Path.GetFileName(from));
                    using var input = open(from);
                    if (input.Length > remaining)
                        throw Problem(HostingFileProblemKind.ChangedDuringCopy, added.Name);
                    remaining -= input.Length;
                    using var output = new FileStream(to, FileMode.CreateNew, FileAccess.Write, FileShare.None);
                    input.CopyTo(output);
                }

                // Reinspect the staged copy to keep the record and limits tied to the bytes the game will see.
                var staged = Inspect(added.Kind == HostedFileKind.Mod ? incoming : Path.Combine(incoming, added.Name));
                if (!staged.Copied.SequenceEqual(added.Copied) || staged.Bytes != added.Bytes)
                    throw Problem(HostingFileProblemKind.ChangedDuringCopy, added.Name);
                next = next.SetItem(next.Length - 1, staged);
            }

            foreach (string relative in old?.Copied ?? [])
            {
                string from = Path.Combine(target, relative);
                if (!PlainFile(from))
                    continue;
                using var checkedParent = holdDirectory(Path.GetDirectoryName(from)!, false);
                string to = Path.Combine(backup, relative);
                Directory.CreateDirectory(Path.GetDirectoryName(to)!);
                MoveFile(from, to);
                saved.Add((from, to));
            }
            foreach (string relative in added?.Copied ?? [])
            {
                string to = Path.Combine(target, relative);
                EnsureDirectories(Path.GetDirectoryName(to)!);
                MoveFile(Path.Combine(incoming, relative), to);
                published.Add(to);
            }
            WriteRecord(home, next);
        }
        catch (Exception error)
        {
            try
            {
                foreach (string path in published.AsEnumerable().Reverse())
                    File.Delete(path);
                foreach (var (original, copy) in saved.AsEnumerable().Reverse())
                    MoveFile(copy, original);
            }
            catch (Exception rollback) when (rollback is IOException or UnauthorizedAccessException)
            {
                cleanup = false;
                throw new AggregateException(error, rollback);
            }
            if (IsSharingViolation(error))
                throw Problem(HostingFileProblemKind.InUse, file.Name, error);
            throw;
        }
        finally
        {
            if (cleanup && Directory.Exists(scratch))
                Directory.Delete(scratch, recursive: true);
        }
        if (file.Kind == HostedFileKind.Mod && old is not null)
            RemoveEmptyDirectories(target, old.Copied);
        return new(next);
    }

    private void CheckTargets(string target, HostedFile added, HostedFile? old)
    {
        var owned = (old?.Copied ?? []).ToHashSet(StringComparer.OrdinalIgnoreCase);
        var directories = new Dictionary<string, ILookup<string, string>>(StringComparer.Ordinal);
        foreach (string relative in added.Copied)
        {
            string parent = Path.GetDirectoryName(target)!;
            var parts = (Path.GetFileName(target) + "/" + relative).Split('/');
            for (int index = 0; index < parts.Length; index++)
            {
                if (!directories.TryGetValue(parent, out var entries))
                {
                    if (Attributes(parent) is null)
                        break;
                    CheckPlainDirectory(parent);
                    using var directory = holdDirectory(parent, false);
                    entries = Directory.EnumerateFileSystemEntries(parent)
                        .ToLookup(path => Path.GetFileName(path), StringComparer.OrdinalIgnoreCase);
                    directories.Add(parent, entries);
                }

                string name = parts[index];
                string path = Path.Combine(parent, name);
                var matches = entries[name];
                if (index == parts.Length - 1)
                {
                    if (matches.Any() && (!owned.Contains(relative) || matches.Count() != 1 || !PlainFile(matches.Single())))
                        throw Problem(HostingFileProblemKind.NameClash, name);
                }
                else if (matches.Any() && (matches.Count() != 1 || !matches.Single().Equals(path, StringComparison.Ordinal)))
                    throw Problem(HostingFileProblemKind.NameClash, name);
                parent = path;
            }
        }
    }

    private void EnsureDirectories(string folder)
    {
        using var directory = holdDirectory(folder, true);
        Directory.CreateDirectory(folder);
    }

    private void MoveFile(string from, string to)
    {
        using var sourceParent = holdDirectory(Path.GetDirectoryName(from)!, false);
        using var targetParent = holdDirectory(Path.GetDirectoryName(to)!, false);
        if (!PlainFile(from))
            throw Problem(HostingFileProblemKind.UnsafePath, Path.GetFileName(from));
        File.Move(from, to);
    }

    private void RemoveEmptyDirectories(string target, ImmutableArray<string> copied)
    {
        var folders = new HashSet<string>(StringComparer.OrdinalIgnoreCase) { target };
        foreach (string relative in copied)
            for (string? parent = Path.GetDirectoryName(relative); !string.IsNullOrEmpty(parent); parent = Path.GetDirectoryName(parent))
                folders.Add(Path.Combine(target, parent));
        foreach (string folder in folders.OrderByDescending(path => path.Length))
        {
            // Non-recursive deletion leaves all files and folders that a host or the game added alone.
            try
            {
                using var parent = holdDirectory(Path.GetDirectoryName(folder)!, false);
                if (Attributes(folder)?.HasFlag(FileAttributes.ReparsePoint) == false)
                    Directory.Delete(folder);
            }
            catch (IOException) { }
            catch (UnauthorizedAccessException) { }
        }
    }

    private static bool IsUsable(HostedFile? file) => file is not null && file.Name is { } name &&
        !file.Copied.IsDefault && !file.Archives.IsDefault &&
        (file.Kind == HostedFileKind.Map
            ? HostingCustom.ValidArchiveName(name) && !HostingCustom.IsStockArchive(name) && file.Copied.SequenceEqual([name])
            : file.Kind == HostedFileKind.Mod && HostingCustom.ValidModFolder(name) && file.Copied.Length <= HostingCustom.ModFileLimit &&
              file.Copied.All(relative => relative is not null && HostingCustom.SafeRelative(relative))) &&
        file.Copied.Distinct(StringComparer.OrdinalIgnoreCase).Count() == file.Copied.Length;

    private HostedFilesRecord ReadRecord(string home)
    {
        string path = Path.Combine(home, HostingCustom.RecordName);
        if (!PlainFile(path))
            return HostedFilesRecord.Empty;
        try
        {
            using var input = open(path);
            if (input.Length <= 32 * 1024 * 1024 &&
                JsonSerializer.Deserialize(input, HostedFilesJson.Default.HostedFilesRecord) is { Version: 1 } record &&
                !record.Files.IsDefault)
                return record;
        }
        catch (JsonException) { }
        return HostedFilesRecord.Empty;
    }

    private static byte[] RecordBytes(HostedFilesRecord record) =>
        JsonSerializer.SerializeToUtf8Bytes(record, HostedFilesJson.Default.HostedFilesRecord);

    private static void WriteRecord(string home, ImmutableArray<HostedFile> files)
    {
        string path = Path.Combine(home, HostingCustom.RecordName);
        bool exists = Attributes(path) is not null;
        if (exists && !PlainFile(path))
            throw Problem(HostingFileProblemKind.UnsafePath, HostingCustom.RecordName);
        string temp = Path.Combine(home, $".custom-files-{Guid.NewGuid():N}.tmp");
        try
        {
            using (var output = new FileStream(temp, FileMode.CreateNew, FileAccess.Write, FileShare.None))
            {
                output.Write(RecordBytes(new(1, files)));
                output.Flush(flushToDisk: true);
            }
            // Windows reports a held record as a sharing violation when replacing it in place.
            if (exists && OperatingSystem.IsWindows())
                File.Replace(temp, path, destinationBackupFileName: null);
            else
                File.Move(temp, path, overwrite: exists);
        }
        finally { File.Delete(temp); }
    }

    private static void CheckArchiveName(string name, string folder = "main")
    {
        if (HostingCustom.IsStockArchive(name))
            throw Problem(HostingFileProblemKind.Stock, name);
        if (!HostingCustom.ValidArchiveName(name, folder))
            throw Problem(HostingFileProblemKind.BadName, name);
    }

    internal static FileAttributes? Attributes(string path)
    {
        try { return File.GetAttributes(path); }
        catch (FileNotFoundException) { return null; }
        catch (DirectoryNotFoundException) { return null; }
    }

    internal static bool PlainFile(string path) => Attributes(path) is { } value &&
        (value & (FileAttributes.Directory | FileAttributes.ReparsePoint | FileAttributes.Device)) == 0;

    private static void CheckPlainDirectory(string path)
    {
        if (Attributes(path) is not { } value || (value & (FileAttributes.Directory | FileAttributes.ReparsePoint)) != FileAttributes.Directory)
            throw Problem(HostingFileProblemKind.UnsafePath, Path.GetFileName(path));
    }

    private static long? FreeSpace(string path)
    {
        try { return new DriveInfo(Path.GetPathRoot(Path.GetFullPath(path))!).AvailableFreeSpace; }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException or ArgumentException) { return null; }
    }

    private static bool IsSharingViolation(Exception error) => OperatingSystem.IsWindows() && (error.HResult & 0xFFFF) is 32 or 33;
    internal static HostingFileException Problem(HostingFileProblemKind kind, string name, Exception? inner = null) =>
        new(new(kind, name), inner);
}

internal sealed record HostedFilesRecord(int Version, ImmutableArray<HostedFile> Files)
{
    internal static HostedFilesRecord Empty { get; } = new(1, []);
}

[JsonSourceGenerationOptions(PropertyNamingPolicy = JsonKnownNamingPolicy.CamelCase, UseStringEnumConverter = true, WriteIndented = true)]
[JsonSerializable(typeof(HostedFilesRecord))]
internal sealed partial class HostedFilesJson : JsonSerializerContext;
