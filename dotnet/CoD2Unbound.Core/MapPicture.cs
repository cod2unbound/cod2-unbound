namespace CoD2Unbound.Core;

/// <summary>The edges of a map in the game's units.</summary>
public readonly record struct MapBounds(double West, double East, double South, double North)
{
    /// <summary>The drawing's edges, or without one those of all places that are known.</summary>
    public static MapBounds Of(RecordingPlaces places, MapPlan? plan)
    {
        if (plan is not null)
            return new(plan.Left, plan.Left + (plan.Width * plan.Unit), plan.Top - (plan.Height * plan.Unit), plan.Top);
        MapPoint[] points = [.. places.Players.Values.Concat(places.Flights).SelectMany(path => path.Points), .. places.Marks.Select(mark => mark.At)];
        const int edge = 256;
        return points.Length == 0 ? new(-1024, 1024, -1024, 1024)
            : new(points.Min(point => point.X) - edge, points.Max(point => point.X) + edge, points.Min(point => point.Y) - edge, points.Max(point => point.Y) + edge);
    }
}

/// <summary>What part of the map is shown: the place in the middle, and pixels of the screen for one unit of the game.</summary>
public readonly record struct MapViewport(double X, double Y, double Scale)
{
    private const double FollowZoom = 1.75, MostZoom = 16;

    /// <summary>All of the map, with a little room around it.</summary>
    public static MapViewport Whole(MapBounds bounds, double width, double height)
    {
        const double room = 24;
        return new((bounds.West + bounds.East) / 2, (bounds.South + bounds.North) / 2,
            Math.Min(Math.Max(1, width - room) / (bounds.East - bounds.West), Math.Max(1, height - room) / (bounds.North - bounds.South)));
    }

    /// <summary>Larger or smaller around a point of the screen, never smaller than the whole map.</summary>
    public MapViewport Zoomed(double factor, MapViewport whole, double width, double height, double atX, double atY)
    {
        double scale = Math.Clamp(Scale * factor, whole.Scale, whole.Scale * MostZoom);
        if (scale == whole.Scale)
            return whole;
        double right = atX - (width / 2), down = atY - (height / 2);
        return new(X + (right / Scale) - (right / scale), Y - (down / Scale) + (down / scale), scale);
    }

    /// <summary>Keeps the middle on the map.</summary>
    public MapViewport Moved(double right, double down, MapBounds bounds) =>
        this with { X = Math.Clamp(X - (right / Scale), bounds.West, bounds.East), Y = Math.Clamp(Y + (down / Scale), bounds.South, bounds.North) };

    /// <summary>The view that keeps a player in its middle. With <paramref name="calm"/> it stays until the player comes near its edge.</summary>
    public MapViewport Following(MapPoint at, MapViewport whole, double width, double height, bool calm)
    {
        double scale = Math.Max(Scale, whole.Scale * FollowZoom);
        return calm && scale == Scale && Math.Abs(at.X - X) * scale < width * 0.35 && Math.Abs(at.Y - Y) * scale < height * 0.35 ? this : new(at.X, at.Y, scale);
    }

    public (double X, double Y) Place(double x, double y, double width, double height) => (((x - X) * Scale) + (width / 2), ((Y - y) * Scale) + (height / 2));
}

/// <summary>The map's ground and its heat map as pictures: blue, green, red and cover, a byte each, the cover already in the colours.</summary>
public static class MapPicture
{
    /// <summary>One pixel a cell. With <paramref name="upper"/> its upper floors stand over a fainter ground.</summary>
    public static byte[] Ground(MapPlan plan, bool dark, bool upper)
    {
        var above = upper ? plan.Upstairs : null;
        int outside = (dark ? MapTones.Dark : MapTones.Light).Outside;
        int[] tones = [.. Enumerable.Range(0, 256).Select(value => MapTones.GroundTone((byte)value, dark))];
        int[] below = above is null ? tones : Array.ConvertAll(tones, tone => Mixed(tone, outside, 0.45));
        byte[] pixels = new byte[plan.Width * plan.Height * 4];
        for (int cell = 0; cell < plan.Ground.Length; cell++)
        {
            byte floor = above?[cell] ?? 0;
            Write(pixels, cell, floor > 0 ? tones[floor] : below[plan.Ground[cell]], 255);
        }
        return pixels;
    }

    /// <summary>How many pixels a cell of the heat map is wide: room for a dot, or one for a square.</summary>
    public static int HeatCell(bool dotted) => dotted ? 12 : 1;

    /// <summary>With <paramref name="dotted"/> every other cell is a dot, as large as it is strong: places may be missing.</summary>
    public static byte[] Heat(RecordingHeat heat, bool dark, bool dotted)
    {
        var tones = dark ? MapTones.Dark : MapTones.Light;
        int side = HeatCell(dotted), width = heat.Columns * side;
        byte[] pixels = new byte[width * heat.Rows * side * 4];
        for (int index = 0; index < heat.Strengths.Length; index++)
        {
            int column = index % heat.Columns, row = index / heat.Columns;
            byte strength = heat.Strengths[index];
            if (strength == 0 || (dotted && (column + row) % 2 == 1))
                continue;
            var (tone, cover) = tones.HeatTone(strength);
            double radius = side * (0.25 + (strength / 255.0 * 0.4));
            for (int y = 0; y < side; y++)
                for (int x = 0; x < side; x++)
                {
                    // The edge of a dot is smooth.
                    double inside = dotted ? Math.Clamp(radius + 0.5 - Math.Sqrt(Square(x + 0.5 - (side / 2.0)) + Square(y + 0.5 - (side / 2.0))), 0, 1) : 1;
                    if (inside > 0)
                        Write(pixels, (((row * side) + y) * width) + (column * side) + x, tone, (int)Math.Round(cover * inside));
                }
        }
        return pixels;
    }

    private static double Square(double value) => value * value;

    private static int Mixed(int tone, int other, double share)
    {
        int Channel(int shift) => (int)Math.Round(((tone >> shift & 255) * share) + ((other >> shift & 255) * (1 - share))) << shift;
        return Channel(16) | Channel(8) | Channel(0);
    }

    private static void Write(byte[] pixels, int pixel, int tone, int cover)
    {
        for (int channel = 0; channel < 3; channel++)
            pixels[(pixel * 4) + channel] = (byte)((tone >> (channel * 8) & 255) * cover / 255);
        pixels[(pixel * 4) + 3] = (byte)cover;
    }
}
