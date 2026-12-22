using System.Buffers.Binary;

namespace CoD2Unbound.Core;

/// <summary>The CRC-32 a ZIP file stores for each entry, eight bytes at a time.</summary>
public static class ZipCrc32
{
    private static readonly uint[] Table = MakeTable();

    public static uint Of(ReadOnlySpan<byte> data) => Append(0, data);

    /// <summary>The checksum of what gave <paramref name="crc"/> (0 at the start) followed by these bytes.</summary>
    public static uint Append(uint crc, ReadOnlySpan<byte> data)
    {
        crc = ~crc;
        uint[] table = Table;
        while (data.Length >= 8)
        {
            uint low = BinaryPrimitives.ReadUInt32LittleEndian(data) ^ crc, high = BinaryPrimitives.ReadUInt32LittleEndian(data[4..]);
            crc = table[0x700 + (low & 255)] ^ table[0x600 + (low >> 8 & 255)] ^ table[0x500 + (low >> 16 & 255)] ^ table[0x400 + (low >> 24)] ^
                table[0x300 + (high & 255)] ^ table[0x200 + (high >> 8 & 255)] ^ table[0x100 + (high >> 16 & 255)] ^ table[high >> 24];
            data = data[8..];
        }
        foreach (byte value in data)
            crc = table[(byte)(crc ^ value)] ^ (crc >> 8);
        return ~crc;
    }

    private static uint[] MakeTable()
    {
        var table = new uint[8 * 256];
        for (uint index = 0; index < 256; index++)
        {
            uint value = index;
            for (int bit = 0; bit < 8; bit++)
                value = (value & 1) == 0 ? value >> 1 : (value >> 1) ^ 0xedb88320u;
            table[index] = value;
        }
        for (int index = 256; index < table.Length; index++)
            table[index] = table[table[index - 256] & 255] ^ (table[index - 256] >> 8);
        return table;
    }
}
