namespace CoD2Unbound.Linux;

internal static class LinuxScreenshot
{
    // Use the same decoded pixel budget as Core's TGA reader. A full-size TGA
    // request must cover its entire 16-bit dimension range without downsampling.
    internal const int Original = ushort.MaxValue;
    internal const int MaxEncodedBytes = 32 * 1024 * 1024;

    // Select a specific raster codec. A renamed file must never reach GTK's
    // general-purpose format detection (which may include vector loaders).
    internal static string Codec(ReadOnlySpan<byte> header)
    {
        if (header.StartsWith((ReadOnlySpan<byte>)[0xff, 0xd8, 0xff])) return "jpeg";
        if (header.StartsWith((ReadOnlySpan<byte>)[137, 80, 78, 71, 13, 10, 26, 10, 0, 0, 0, 13, 73, 72, 68, 82]))
            return "png";
        throw new IOException("Unsupported screenshot format.");
    }

    // Called during the decoder's size-prepared signal, before pixel allocation.
    // Return an empty size on rejection rather than throwing across a native callback.
    internal static (int Width, int Height) Fit(int width, int height, int boxWidth, int boxHeight)
    {
        if (width is <= 0 or > Original || height is <= 0 or > Original ||
            (long)width * height > 8192 * 4096 || boxWidth < 1 || boxHeight < 1) return default;
        if (width <= boxWidth && height <= boxHeight) return (width, height);
        double scale = Math.Min((double)boxWidth / width, (double)boxHeight / height);
        return (Math.Max(1, (int)Math.Round(width * scale)), Math.Max(1, (int)Math.Round(height * scale)));
    }
}
