using System.Buffers.Binary;
using System.IO.Compression;
using System.Text;

namespace CoD2Unbound.Core;

/// <summary>One regular file on media the player picked. The platform holds each parent while opening it.</summary>
public sealed record DiscFile(string Name, long Bytes, Func<Stream> Open);

/// <summary>Only game archives are eligible for copying. No cabinet path becomes an output path.
/// InstallShield 6 and later, narrow names, separate header and numbered volumes.</summary>
public sealed class DiscInstall
{
    private sealed record Part(DiscFile File, long Offset, long Bytes);
    private sealed record Archive(List<Part> Parts, long Size, bool Compressed);
    private readonly Dictionary<string, Archive> archives = new(StringComparer.OrdinalIgnoreCase);
    private const long Limit = 16L << 30;
    public const string FolderName = "Call of Duty 2";
    public long Bytes => archives.Values.Sum(item => item.Size);
    public string[] Missing => [.. GameArchives.Required.Select(path => path[5..]).Where(name => !archives.ContainsKey(name))];
    public int Count => archives.Count;
    public bool NeedsVolume { get; private set; }
    public string Size => GameFilesWords.About(Bytes);
    public static string? PathProblem(string path) => SetupDiscovery.DataPathProblem(path) ??
        (GameSettings.SafeEngineText(path) ? null : "Choose a simpler folder name.");

    private static IOException Invalid() => new("This disc is incomplete or uses an unsupported format.");

    private static int Cabinet(string name) =>
        name.StartsWith("data", StringComparison.OrdinalIgnoreCase) && name.EndsWith(".cab", StringComparison.OrdinalIgnoreCase)
        && name.Length is 9 or 10 && int.TryParse(name.AsSpan(4, name.Length - 8), out int number) && number is > 0 and <= 99
            ? number : 0;

    public static bool IsInput(string name) => GameFilesCheck.IsGameArchive(name) ||
        name.Equals("data1.hdr", StringComparison.OrdinalIgnoreCase) || Cabinet(name) != 0;

    public DiscInstall(IEnumerable<DiscFile> files)
    {
        DiscFile? header = null;
        var volumes = new Dictionary<int, DiscFile>();
        foreach (var file in files)
        {
            string name = file.Name.ToLowerInvariant();
            if (GameFilesCheck.IsGameArchive(name))
                Add(name, new([new(file, 0, file.Bytes)], file.Bytes, false));
            else if (name == "data1.hdr")
                header = header is null ? file : throw Invalid();
            else
            {
                int number = Cabinet(name);
                if (number != 0 && !volumes.TryAdd(number, file))
                    throw Invalid();
            }
        }
        if (header is not null)
            ReadHeader(header, volumes);
        if (archives.Count == 0 && volumes.Count == 0)
            throw Invalid();
    }

    private void Add(string name, Archive item)
    {
        if (name.Length > 96 || archives.Count >= 1024 || item.Size is <= 0 or > (4L << 30) ||
            Bytes + item.Size > Limit || !archives.TryAdd(name, item))
            throw Invalid();
    }

    private static long Number(byte[] data, long offset, int width = 4)
    {
        if (offset < 0 || offset > data.Length - width)
            throw Invalid();
        var field = data.AsSpan((int)offset, width);
        long value = width switch
        {
            2 => BinaryPrimitives.ReadUInt16LittleEndian(field),
            4 => BinaryPrimitives.ReadUInt32LittleEndian(field),
            _ => BinaryPrimitives.ReadInt64LittleEndian(field)
        };
        return value is >= 0 and <= Limit ? value : throw Invalid();
    }

    private void ReadHeader(DiscFile header, Dictionary<int, DiscFile> volumes)
    {
        if (header.Bytes is < 20 or > (32 << 20))
            throw Invalid();
        using var stream = header.Open();
        byte[] data = new byte[header.Bytes];
        stream.ReadExactly(data);
        if (Number(data, 0) != 0x28635349)
            throw Invalid();
        long descriptor = Number(data, 12), table = descriptor + Number(data, descriptor + 12);
        long count = Number(data, descriptor + 40), first = table + Number(data, descriptor + 44);
        if (count > 100_000 || first + count * 87 > data.Length)
            throw Invalid();
        for (int i = 0; i < count; i++)
        {
            long row = first + i * 87, flags = Number(data, row, 2);
            if ((flags & 8) != 0)
                continue;
            long start = table + Number(data, row + 58);
            if (start >= data.Length)
                throw Invalid();
            int end = Array.IndexOf(data, (byte)0, (int)start, Math.Min(97, data.Length - (int)start));
            if (end < 0)
                continue;
            string name = Encoding.ASCII.GetString(data, (int)start, end - (int)start).ToLowerInvariant();
            if (!GameFilesCheck.IsGameArchive(name))
                continue;
            if ((flags & ~5L) != 0 || data[row + 84] != 0)
                throw Invalid();
            long size = Number(data, row + 2, 8), left = Number(data, row + 10, 8);
            int number = (int)Number(data, row + 85, 2);
            bool compressed = (flags & 4) != 0;
            if (size is <= 0 or > (4L << 30) || left <= 0 || left > 2 * size + 65536 || (!compressed && left != size))
                throw Invalid();
            var parts = new List<Part>();
            while (left > 0 && volumes.TryGetValue(number++, out var volume))
            {
                using var input = volume.Open();
                byte[] info = new byte[84];
                input.ReadExactly(info);
                if (Number(info, 0) != 0x28635349)
                    throw Invalid();
                long offset = Number(data, row + 18, 8), amount = left;
                if ((flags & 1) != 0)
                {
                    bool last = Number(info, 32) == i && Number(info, 60, 8) != int.MaxValue;
                    if (!last && Number(info, 28) != i)
                        throw Invalid();
                    int field = last ? 60 : 36;
                    offset = Number(info, field, 8);
                    amount = Number(info, field + (compressed ? 16 : 8), 8);
                }
                if (amount <= 0 || amount > left || offset + amount > volume.Bytes)
                    throw Invalid();
                parts.Add(new(volume, offset, amount));
                left -= amount;
            }
            if (left == 0)
                Add(name, new(parts, size, compressed));
            else
                NeedsVolume = true;
        }
    }

    public void CheckSpace(long freeBytes)
    {
        if (Missing is [var first, ..])
            throw new IOException($"Add the disc or version 1.3 folder with {first}.");
        if (freeBytes < Bytes + 1_048_576)
            throw new IOException("Choose a drive with enough room for the game.");
    }

    /// <summary>The platform creates a new, private staging folder and validates its contents before publishing.</summary>
    public void Copy(Func<string, Stream> create, long freeBytes, CancellationToken token = default)
    {
        CheckSpace(freeBytes);
        byte[] buffer = new byte[256 * 1024], packed = new byte[65535], expanded = new byte[65537];
        foreach (var (name, archive) in archives)
        {
            token.ThrowIfCancellationRequested();
            using var output = create(name);
            long written = 0;
            int have = 0, needed = 2;
            bool length = true;
            foreach (var part in archive.Parts)
            {
                using var input = part.File.Open();
                input.Position = part.Offset;
                long left = part.Bytes;
                while (left > 0)
                {
                    token.ThrowIfCancellationRequested();
                    int count = (int)Math.Min(left, buffer.Length);
                    input.ReadExactly(buffer, 0, count);
                    left -= count;
                    if (!archive.Compressed)
                    {
                        output.Write(buffer, 0, count);
                        written += count;
                        continue;
                    }
                    // Either the length or its block may straddle a volume boundary.
                    for (int at = 0; at < count;)
                    {
                        int take = Math.Min(needed - have, count - at);
                        buffer.AsSpan(at, take).CopyTo(packed.AsSpan(have));
                        at += take;
                        have += take;
                        if (have < needed)
                            continue;
                        if (length)
                        {
                            needed = BinaryPrimitives.ReadUInt16LittleEndian(packed);
                            if (needed == 0)
                                throw Invalid();
                        }
                        else
                        {
                            using var deflate = new DeflateStream(new MemoryStream(packed, 0, needed, false), CompressionMode.Decompress);
                            int bytes = deflate.ReadAtLeast(expanded, expanded.Length, throwOnEndOfStream: false);
                            written += bytes;
                            if (bytes is 0 or > 65536 || written > archive.Size)
                                throw Invalid();
                            output.Write(expanded, 0, bytes);
                            needed = 2;
                        }
                        have = 0;
                        length = !length;
                    }
                }
            }
            if (written != archive.Size || have != 0 || !length)
                throw Invalid();
        }
    }
}
