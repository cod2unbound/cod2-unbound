using System.Collections.Immutable;
using System.IO.Compression;
using System.Text.RegularExpressions;

namespace CoD2Unbound.Core;

/// <summary>What the quick look found: which of the sixteen archives are missing, and which have no whole
/// table of contents. A localized one never stops Setup; the full check names it.</summary>
public sealed record GameFilesLook(ImmutableArray<string> Missing, ImmutableArray<string> Damaged, ImmutableArray<GameFile> Files)
{
    public long Bytes => Files.Sum(file => file.Bytes);
}

public sealed record GameFilesProgress(string File, long Done, long Total);

/// <summary>What the full check found in one folder.</summary>
public sealed record GameFilesResult(string Folder, ImmutableArray<GameFile> Files, ImmutableArray<string> Damaged, DateTimeOffset CheckedAt)
{
    /// <summary>Every file is still the one that was checked: the same names, sizes and dates.</summary>
    public bool StandsFor(string folder, ImmutableArray<GameFile> files) =>
        string.Equals(Folder, folder, StringComparison.OrdinalIgnoreCase) && !files.IsEmpty && Files.AsSpan().SequenceEqual(files.AsSpan());
}

public enum GameFilesStop { File, Folder, Changed }

/// <summary>Why a full check ended without an answer. None of these says that a file is damaged.</summary>
public sealed record GameFilesStopped(GameFilesStop Why, string? File = null);

/// <summary>A file or the folder can't be read, or changed under the check: that says nothing about the files.</summary>
public sealed class GameFilesUnreadableException(GameFilesStopped stopped, Exception? inner = null) : IOException("The game files couldn’t be read.", inner)
{
    public GameFilesStopped Stopped { get; } = stopped;
}

/// <summary>Cancel, and the wait while the game runs. Read by the check between two pieces of a file.</summary>
public sealed class GameFilesControl
{
    private readonly object gate = new();
    private bool cancelled, waiting;

    public void Cancel()
    {
        lock (gate)
        {
            cancelled = true;
            Monitor.PulseAll(gate);
        }
    }

    public void Wait(bool on)
    {
        lock (gate)
        {
            waiting = on;
            Monitor.PulseAll(gate);
        }
    }

    /// <summary>Returns when the check may go on, or throws once it was cancelled.</summary>
    internal void Proceed()
    {
        lock (gate)
        {
            while (waiting && !cancelled)
                Monitor.Wait(gate);
            if (cancelled)
                throw new OperationCanceledException();
        }
    }
}

/// <summary>The two checks of the player's game files: a quick look (names, sizes and each archive's table of contents)
/// and the full check, which unpacks every file inside in memory and compares it with the checksum stored beside it.
/// The game folder is only ever read, and nothing an archive says is believed before it is checked.</summary>
public static partial class GameFilesCheck
{
    // The most of one entry held in memory, packed and unpacked.
    private const int Piece = 256 * 1024;

    /// <summary>The game's archives in the folder: the sixteen, and every localised one that is there.</summary>
    public static ImmutableArray<GameFile> Files(IGameFileSource source, string folder)
    {
        try
        {
            return [.. source.List(folder).Where(file => GameArchive().IsMatch(file.Name)).OrderBy(file => file.Name, StringComparer.OrdinalIgnoreCase)];
        }
        catch (Exception error) when (Unreadable(error))
        {
            throw new GameFilesUnreadableException(new(GameFilesStop.Folder), error);
        }
    }

    public static GameFilesLook Look(IGameFileSource source, string folder)
    {
        var files = Files(source, folder);
        var there = files.Select(file => file.Name).ToHashSet(StringComparer.OrdinalIgnoreCase);
        var damaged = ImmutableArray.CreateBuilder<string>();
        foreach (var file in files.Where(file => file.Name.StartsWith("main/iw_", StringComparison.OrdinalIgnoreCase)))
        {
            try
            {
                using var stream = source.Open(folder, file.Name);
                if (Contents(stream) is null)
                    damaged.Add(file.Name);
            }
            // A file that can't be read isn't known to be damaged.
            catch (Exception error) when (Unreadable(error)) { }
        }
        return new([.. GameArchives.Required.Where(name => !there.Contains(name))], damaged.ToImmutable(), files);
    }

    /// <summary>The full check, one archive at a time, on the calling thread.</summary>
    public static GameFilesResult Full(IGameFileSource source, string folder, GameFilesControl control, TimeProvider clock,
        Action<GameFilesProgress>? progress = null)
    {
        var files = Files(source, folder);
        if (files.IsEmpty)
            throw new GameFilesUnreadableException(new(GameFilesStop.Folder));
        long total = files.Sum(file => file.Bytes), done = 0;
        var damaged = ImmutableArray.CreateBuilder<string>();
        byte[] packed = new byte[Piece], unpacked = new byte[Piece];
        foreach (var file in files)
        {
            control.Proceed();
            progress?.Invoke(new(file.Name, done, total));
            try
            {
                using var stream = source.Open(folder, file.Name);
                long before = done;
                if (!IsWhole(stream, control, packed, unpacked, read => progress?.Invoke(new(file.Name, before + Math.Min(read, file.Bytes), total))))
                    damaged.Add(file.Name);
            }
            catch (Exception error) when (Unreadable(error))
            {
                throw new GameFilesUnreadableException(Stopped(source, folder, files) ?? new(GameFilesStop.File, file.Name), error);
            }
            done += file.Bytes;
        }
        if (Stopped(source, folder, files) is { } stopped)
            throw new GameFilesUnreadableException(stopped);
        return new(folder, files, damaged.ToImmutable(), clock.GetUtcNow());
    }

    // A drive that went away or a copy still being made is not damage. Null while the folder is as it was.
    private static GameFilesStopped? Stopped(IGameFileSource source, string folder, ImmutableArray<GameFile> files)
    {
        ImmutableArray<GameFile> now;
        try { now = Files(source, folder); }
        catch (GameFilesUnreadableException error) { return error.Stopped; }
        return now.IsEmpty ? new(GameFilesStop.Folder) : now.AsSpan().SequenceEqual(files.AsSpan()) ? null : new(GameFilesStop.Changed);
    }

    private static bool Unreadable(Exception error) => error is IOException or UnauthorizedAccessException;

    // The entries in the order they lie in the file, or null when the table of contents is missing or doesn't add up:
    // each entry must fit before the table and none may lie over another. Names that share the very same bytes, as some
    // packers write them, are listed once.
    private static (List<IwdDirectory.Entry> Entries, long End)? Contents(Stream file)
    {
        IwdDirectory directory;
        try { directory = new(file); }
        catch (InvalidDataException) { return null; }
        if (!directory.Exact || directory.Entries.Count == 0)
            return null;
        var entries = new List<IwdDirectory.Entry>();
        long end = 0;
        foreach (var entry in directory.Entries.OrderBy(entry => entry.Offset))
        {
            if (entries.Count > 0 && entries[^1] with { Flags = entry.Flags } == entry && (entry.Flags & 1) == 0)
                continue;
            if (entry.Offset < end || entry.Method is not (0 or 8) || (entry.Flags & 1) != 0)
                return null;
            end = entry.Offset + 30L + entry.Compressed;
            if (end > directory.Start)
                return null;
            entries.Add(entry);
        }
        return (entries, directory.Start);
    }

    private static bool IsWhole(Stream file, GameFilesControl control, byte[] packed, byte[] unpacked, Action<long> report)
    {
        if (Contents(file) is not var (entries, end))
            return false;
        byte[] header = new byte[30];
        for (int index = 0; index < entries.Count; index++)
        {
            var entry = entries[index];
            control.Proceed();
            file.Position = entry.Offset;
            file.ReadExactly(header);
            if (Cod2xFiles.Dword(header, 0) != 0x04034b50)
                return false;
            // The game opens a file only when the header before it agrees with the table; with bit 3 of the flags the
            // checksum and the sizes stand after the file instead.
            if (Cod2xFiles.Word(header, 8) != entry.Method || Cod2xFiles.Word(header, 26) != entry.NameBytes ||
                ((Cod2xFiles.Word(header, 6) & 8) == 0 && (Cod2xFiles.Dword(header, 14) != entry.Crc ||
                    Cod2xFiles.Dword(header, 18) != entry.Compressed || Cod2xFiles.Dword(header, 22) != entry.Expanded)))
                return false;
            long start = entry.Offset + 30L + Cod2xFiles.Word(header, 26) + Cod2xFiles.Word(header, 28);
            if (start + entry.Compressed > (index + 1 < entries.Count ? entries[index + 1].Offset : end))
                return false;
            using var body = new EntryStream(file, start, entry.Compressed, control, packed, report);
            uint crc = 0;
            long length = 0;
            try
            {
                using var inflater = entry.Method == 8 ? new DeflateStream(body, CompressionMode.Decompress, leaveOpen: true) : null;
                Stream contents = (Stream?)inflater ?? body;
                for (int read; (read = contents.Read(unpacked, 0, unpacked.Length)) > 0;)
                {
                    control.Proceed();
                    length += read;
                    if (length > entry.Expanded)
                        return false;
                    crc = ZipCrc32.Append(crc, unpacked.AsSpan(0, read));
                }
            }
            catch (InvalidDataException) { return false; }
            // Packed bytes left over after the end hurt nobody: the game stops where the file is complete.
            if (length != entry.Expanded || crc != entry.Crc)
                return false;
        }
        return true;
    }

    /// <summary>One entry's packed bytes, read from the archive a piece at a time.</summary>
    private sealed class EntryStream(Stream file, long start, long length, GameFilesControl control, byte[] piece, Action<long> report) : Stream
    {
        private long position = start, unread = length;
        private int at, have;

        /// <summary>Bytes not handed out yet.</summary>
        private long Left => unread + have - at;

        public override int Read(Span<byte> buffer)
        {
            if (buffer.IsEmpty || Left == 0)
                return 0;
            if (at == have)
            {
                control.Proceed();
                at = 0;
                have = (int)Math.Min(unread, piece.Length);
                // The sizes fit the file when it was opened: an early end is an IOException, the file changed.
                file.Position = position;
                file.ReadExactly(piece, 0, have);
                position += have;
                unread -= have;
                report(position);
            }
            int count = Math.Min(buffer.Length, have - at);
            piece.AsSpan(at, count).CopyTo(buffer);
            at += count;
            return count;
        }

        public override int Read(byte[] buffer, int offset, int count) => Read(buffer.AsSpan(offset, count));
        public override bool CanRead => true;
        public override bool CanSeek => false;
        public override bool CanWrite => false;
        public override long Length => throw new NotSupportedException();
        public override long Position { get => throw new NotSupportedException(); set => throw new NotSupportedException(); }
        public override void Flush() { }
        public override long Seek(long offset, SeekOrigin origin) => throw new NotSupportedException();
        public override void SetLength(long value) => throw new NotSupportedException();
        public override void Write(byte[] buffer, int offset, int count) => throw new NotSupportedException();
    }

    public static bool IsGameArchive(string name) => GameArchive().IsMatch("main/" + name);

    [GeneratedRegex(@"\Amain/(iw_(0[0-9]|1[0-5])|localized_[a-z]+_iw[0-9][0-9])\.iwd\z", RegexOptions.IgnoreCase | RegexOptions.CultureInvariant)]
    private static partial Regex GameArchive();
}
