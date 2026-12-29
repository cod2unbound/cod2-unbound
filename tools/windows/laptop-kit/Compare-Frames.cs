using System;
using System.Drawing;
using System.Drawing.Imaging;
using System.Globalization;
using System.IO;

public static class KitFrames
{
    private static long TgaSize(byte[] header, out int width, out int height, out int stride, out int offset)
    {
        if (header.Length < 18 || header[1] != 0 || header[2] != 2 || (header[16] != 24 && header[16] != 32))
            throw new InvalidDataException("Expected an uncompressed color TGA from the game.");
        height = header[14] + 256 * header[15];
        width = header[12] + 256 * header[13];
        stride = header[16] / 8;
        offset = 18 + header[0];
        if (width == 0 || height == 0)
            throw new InvalidDataException("The game's TGA has no pixels.");
        return offset + (long)stride * width * height;
    }

    public static bool IsComplete(string capture)
    {
        try
        {
            using (var file = File.OpenRead(capture))
            using (var reader = new BinaryReader(file))
            {
                byte[] header = reader.ReadBytes(18);
                int width, height, stride, offset;
                return header.Length == 18 && file.Length >= TgaSize(header, out width, out height, out stride, out offset);
            }
        }
        catch (IOException) { return false; } // Not created yet, or the game is still writing it.
    }

    private static byte[] ReadTga(string capture, out int width, out int height, out int stride, out int offset)
    {
        byte[] raw = File.ReadAllBytes(capture);
        if (TgaSize(raw, out width, out height, out stride, out offset) > raw.Length)
            throw new InvalidDataException("The game's TGA is incomplete.");
        return raw;
    }

    // Round shared edges once so adjacent samples neither overlap nor leave gaps.
    private static int Edge(int coordinate, int actual, int reference)
    {
        return (int)(((long)coordinate * actual + reference / 2) / reference);
    }

    public static double[] MeasureHarbor(string capture)
    {
        int width, height, stride, offset;
        byte[] raw = ReadTga(capture, out width, out height, out stride, out offset);
        if (width * 3 != height * 4 || width < 640)
            throw new NotSupportedException("The Harbor wall needs a 4:3 picture of at least 640 by 480. Got " + width + " by " + height + ".");

        // Near wall above the compass, measured in the original 640 by 480 view.
        int wallLeft = Edge(25, width, 640), wallTop = Edge(335, height, 480);
        int wallRight = Edge(145, width, 640), wallBottom = Edge(370, height, 480);
        long wall = 0, whole = 0;
        for (int y = 0; y < height; y++)
        {
            int row = (raw[17] & 32) != 0 ? y : height - 1 - y;
            for (int x = 0; x < width; x++)
            {
                int index = offset + (row * width + x) * stride;
                int sum = raw[index] + raw[index + 1] + raw[index + 2];
                whole += sum;
                if (x >= wallLeft && x < wallRight && y >= wallTop && y < wallBottom)
                    wall += sum;
            }
        }
        return new[] { wall / (3.0 * (wallRight - wallLeft) * (wallBottom - wallTop)), whole / (3.0 * width * height) };
    }

    public static string Compare(string capture, string reference, string output)
    {
        int width, height, stride, offset;
        byte[] raw = ReadTga(capture, out width, out height, out stride, out offset);

        using (var baseline = new Bitmap(reference))
        using (var pair = new Bitmap(baseline.Width * 2, baseline.Height))
        {
            if ((long)baseline.Width * height != (long)baseline.Height * width || width < baseline.Width)
                throw new NotSupportedException(string.Format("Cannot compare {0}x{1} to {2}x{3} without stretching or enlarging the capture.",
                    width, height, baseline.Width, baseline.Height));
            using (var graphics = Graphics.FromImage(pair))
                graphics.DrawImageUnscaled(baseline, baseline.Width, 0);

            long sum = 0, squares = 0, changed = 0;
            int peak = 0;
            for (int y = 0; y < baseline.Height; y++)
            {
                int top = Edge(y, height, baseline.Height), bottom = Edge(y + 1, height, baseline.Height);
                for (int x = 0; x < baseline.Width; x++)
                {
                    // Average each source block. At the reference size this reads exactly one pixel.
                    int left = Edge(x, width, baseline.Width), right = Edge(x + 1, width, baseline.Width);
                    int count = (right - left) * (bottom - top);
                    long r = 0, g = 0, b = 0;
                    for (int sy = top; sy < bottom; sy++)
                    {
                        int row = (raw[17] & 32) != 0 ? sy : height - 1 - sy;
                        for (int sx = left; sx < right; sx++)
                        {
                            int index = offset + (row * width + sx) * stride;
                            r += raw[index + 2];
                            g += raw[index + 1];
                            b += raw[index];
                        }
                    }
                    var current = Color.FromArgb((int)(r / count), (int)(g / count), (int)(b / count));
                    pair.SetPixel(x, y, current);
                    var prior = baseline.GetPixel(x, y);
                    int red = Math.Abs(current.R - prior.R), green = Math.Abs(current.G - prior.G), blue = Math.Abs(current.B - prior.B);
                    int maximum = Math.Max(red, Math.Max(green, blue));
                    if (maximum > 16) changed++;
                    peak = Math.Max(peak, maximum);
                    sum += red + green + blue;
                    squares += red * red + green * green + blue * blue;
                }
            }
            pair.Save(output, ImageFormat.Png);
            double pixels = (double)baseline.Width * baseline.Height;
            return string.Format(CultureInfo.InvariantCulture,
                "Capture {4}x{5}, comparison {6}x{7}. RGB mean absolute delta={0:F3}, RMS={1:F3}, pixels with channel delta >16={2:F2}%, maximum={3}",
                sum / (3 * pixels), Math.Sqrt(squares / (3 * pixels)), changed * 100 / pixels, peak,
                width, height, baseline.Width, baseline.Height);
        }
    }
}
