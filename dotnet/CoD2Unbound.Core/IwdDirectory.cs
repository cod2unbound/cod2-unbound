using System.Buffers.Binary;
using System.IO.Compression;
using System.Text;

namespace CoD2Unbound.Core;

// Read only the ZIP directory and bounded metadata entries. Never extract the archive.
internal sealed class IwdDirectory
{
    private const int DirectoryLimit = 32 * 1024 * 1024;
    private readonly Dictionary<string, Entry> entries = new(StringComparer.OrdinalIgnoreCase);
    internal readonly record struct Entry(int Flags, int Method, uint Crc, uint Compressed, uint Expanded, long Offset, int NameBytes);

    internal IEnumerable<string> Names => entries.Keys;
    /// <summary>Every entry the directory lists, in its own order, also when two share a name.</summary>
    internal IReadOnlyList<Entry> Entries { get; }
    /// <summary>Where the directory begins: every entry's bytes come before it. Like the entries' offsets it counts from the
    /// start of the file, also when something stands in front of the archive.</summary>
    internal long Start { get; }
    /// <summary>The directory lists no more entries than it counts: the game would never see the ones after the last.</summary>
    internal bool Exact { get; }

    internal IwdDirectory(Stream file)
    {
        long length = file.Length;
        if (length is < 22 or >= uint.MaxValue)
            throw InvalidArchive();
        // As the game finds it: the last end record in the last 65,535 bytes, whatever stands after it.
        byte[] tail = new byte[(int)Math.Min(length, 65_535)];
        file.Position = length - tail.Length;
        file.ReadExactly(tail);
        int end = tail.Length - 4;
        while (end >= 0 && Dword(tail, end) != 0x06054b50)
            end--;
        if (end < 0 || end + 22 > tail.Length || Word(tail, end + 4) != 0 || Word(tail, end + 6) != 0)
            throw InvalidArchive();
        int count = Word(tail, end + 10);
        long size = Dword(tail, end + 12);
        // The directory ends at the end record. Bytes in front of the archive move every place in it by as much.
        long start = length - tail.Length + end - size, front = start - Dword(tail, end + 16);
        if (size > DirectoryLimit || start < 0 || front < 0)
            throw InvalidArchive();

        file.Position = start;
        byte[] directory = new byte[(int)size];
        file.ReadExactly(directory);
        int offset = 0;
        var listed = new List<Entry>();
        for (int index = 0; index < count; index++)
        {
            if (offset + 46 > directory.Length || Dword(directory, offset) != 0x02014b50)
                throw InvalidArchive();
            int nameSize = Word(directory, offset + 28);
            int next = offset + 46 + nameSize + Word(directory, offset + 30) + Word(directory, offset + 32);
            if (nameSize == 0 || next > directory.Length)
                throw InvalidArchive();
            string name = Encoding.UTF8.GetString(directory, offset + 46, nameSize);
            var entry = new Entry(Word(directory, offset + 8), Word(directory, offset + 10), Dword(directory, offset + 16),
                Dword(directory, offset + 20), Dword(directory, offset + 24), front + Dword(directory, offset + 42), nameSize);
            listed.Add(entry);
            entries.TryAdd(name, entry);
            offset = next;
        }
        Entries = listed;
        Start = start;
        Exact = Word(tail, end + 8) == count && !(offset + 4 <= directory.Length && Dword(directory, offset) == 0x02014b50);
    }

    internal string? ReadText(Stream file, string name, int limit = 65_536) =>
        Read(file, name, limit) is { } bytes ? Encoding.UTF8.GetString(bytes) : null;

    internal byte[]? Read(Stream file, string name, int limit = 65_536)
    {
        if (!entries.TryGetValue(name, out var entry) || entry.Method is not (0 or 8) ||
            entry.Expanded > limit || entry.Compressed > limit || entry.Offset + 30L > file.Length)
            return null;
        try
        {
            Span<byte> header = stackalloc byte[30];
            file.Position = entry.Offset;
            file.ReadExactly(header);
            if (Dword(header, 0) != 0x04034b50 || (Word(header, 6) & 1) != 0)
                return null;
            file.Position += Word(header, 26) + Word(header, 28);
            byte[] body = new byte[(int)entry.Compressed];
            file.ReadExactly(body);
            if (entry.Method == 0)
                return body;
            using var compressed = new MemoryStream(body);
            using var inflater = new DeflateStream(compressed, CompressionMode.Decompress);
            byte[] expanded = new byte[(int)entry.Expanded];
            inflater.ReadExactly(expanded);
            return inflater.ReadByte() == -1 ? expanded : null;
        }
        catch (Exception error) when (error is IOException or InvalidDataException)
        {
            return null;
        }
    }

    private static InvalidDataException InvalidArchive() => new("Invalid IWD directory.");
    private static ushort Word(ReadOnlySpan<byte> bytes, int offset) => BinaryPrimitives.ReadUInt16LittleEndian(bytes[offset..]);
    private static uint Dword(ReadOnlySpan<byte> bytes, int offset) => BinaryPrimitives.ReadUInt32LittleEndian(bytes[offset..]);
}
