namespace CoD2Unbound.Core;

/// <summary>Settings of one drive's Recycle Bin for this user. Null means that Windows didn't say.</summary>
public sealed record RecycleBinSettings(long? MaxMegabytes, bool DeletesAtOnce, bool OffByPolicy, long? PolicyPercent, long DriveBytes);

/// <summary>Whether something fits into the Recycle Bin, decided before Windows is asked to move it there: Windows
/// notices only on the way, and then offers to delete it for good.</summary>
public static class RecycleBinRoom
{
    private const long Megabyte = 1 << 20, Cluster = 4096;

    /// <param name="bytes">What <see cref="Size"/> gives, with whatever went there just before and must not be pushed out.</param>
    public static bool Holds(RecycleBinSettings bin, long bytes)
    {
        if (bin.DeletesAtOnce || bin.OffByPolicy || bin.MaxMegabytes is not (> 0 and < long.MaxValue / Megabyte) || bytes < 0)
            return false;
        long limit = bin.MaxMegabytes.Value * Megabyte;
        if (bin.PolicyPercent is { } percent)
            limit = Math.Min(limit, bin.DriveBytes / 100 * Math.Clamp(percent, 0, 100));
        // Not an exact comparison: Windows counts its own way.
        return bytes <= limit - limit / 20 - Megabyte;
    }

    /// <summary>The settings now, but never with more room than before.</summary>
    public static RecycleBinSettings Stricter(RecycleBinSettings kept, RecycleBinSettings now) => now with
    {
        MaxMegabytes = kept.MaxMegabytes < now.MaxMegabytes ? kept.MaxMegabytes : now.MaxMegabytes,
        DeletesAtOnce = kept.DeletesAtOnce || now.DeletesAtOnce
    };

    /// <summary>What a file or folder takes on the drive. A link counts for itself, not for where it leads. Throws when
    /// something in it can't be read.</summary>
    public static long Size(string path)
    {
        var attributes = File.GetAttributes(path);
        if (attributes.HasFlag(FileAttributes.ReparsePoint) && Link(path, attributes))
            return Cluster;
        if (!attributes.HasFlag(FileAttributes.Directory))
            return (new FileInfo(path).Length + Cluster - 1) / Cluster * Cluster;
        return Cluster + Directory.EnumerateFileSystemEntries(path).Sum(Size);
    }

    // A file that a cloud service keeps is a reparse point too, but no link.
    private static bool Link(string path, FileAttributes attributes) =>
        attributes.HasFlag(FileAttributes.Directory) || new FileInfo(path).LinkTarget is not null;
}
