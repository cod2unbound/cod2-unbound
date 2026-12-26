using System.Globalization;
using System.IO.Compression;

namespace CoD2Unbound.Core;

/// <summary>What the Steam download tool left in a game folder. It gives every file its full size before it fills it,
/// so names and sizes prove nothing. In its record (packed; one pair of numbers for each part of the game it was asked
/// for) it writes an impossible number before it starts on a part, and the number of that part's list of files once all
/// of it is there. The list lies beside it as "part_number.manifest". src/platform/cod2x_native_setup.h reads it the
/// same way.</summary>
public static class SteamToolNotes
{
    public const string Folder = ".DepotDownloader";
    private const string Record = "depot.config";
    private const int MaximumRecord = 16 * 1024;

    /// <summary>True only when the tool says that it finished and the game's archives, with those of a language, are there.</summary>
    public static bool Finished(string gameFolder)
    {
        try
        {
            string notes = Path.Combine(gameFolder, Folder);
            byte[] record;
            using (var input = new FileStream(Path.Combine(notes, Record), FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete))
            {
                if (input.Length is <= 0 or > MaximumRecord)
                    return false;
                record = new byte[input.Length];
                input.ReadExactly(record);
            }
            return RecordFinished(record, Directory.EnumerateFiles(notes).Select(Path.GetFileName).OfType<string>()) &&
                GameArchives.Required.All(archive => File.Exists(Path.Combine(gameFolder, archive))) &&
                Directory.EnumerateFiles(Path.Combine(gameFolder, "main"), "localized_*.iwd").Any();
        }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException or ArgumentException or NotSupportedException)
        {
            return false;
        }
    }

    public static bool RecordFinished(byte[] record, IEnumerable<string> names)
    {
        var lists = names.ToHashSet(StringComparer.Ordinal);
        byte[] text = new byte[MaximumRecord + 1];
        int length;
        try
        {
            using var packed = new MemoryStream(record);
            using var unpacked = new DeflateStream(packed, CompressionMode.Decompress);
            length = unpacked.ReadAtLeast(text, text.Length, throwOnEndOfStream: false);
        }
        catch (InvalidDataException)
        {
            return false;
        }
        if (length is 0 or > MaximumRecord)
            return false;

        for (var left = text.AsSpan(0, length); !left.IsEmpty;)
        {
            // A field of at most 17 bytes: the part's number, then the list's.
            if (left.Length < 2 || left[0] != 0x0a || left[1] > 17 || left.Length < 2 + left[1])
                return false;
            var field = left.Slice(2, left[1]);
            left = left[(2 + field.Length)..];
            if (!Number(ref field, 0x08, out ulong part) || !Number(ref field, 0x10, out ulong list) || !field.IsEmpty ||
                !lists.Contains(string.Create(CultureInfo.InvariantCulture, $"{part}_{list}.manifest")))
                return false;
        }
        return true;
    }

    private static bool Number(ref Span<byte> field, byte tag, out ulong value)
    {
        value = 0;
        if (field.IsEmpty || field[0] != tag)
            return false;
        for (int index = 1, shift = 0; index < field.Length && shift <= 63; index++, shift += 7)
        {
            value |= (ulong)(field[index] & 0x7f) << shift;
            if ((field[index] & 0x80) == 0)
            {
                field = field[(index + 1)..];
                return true;
            }
        }
        return false;
    }
}
