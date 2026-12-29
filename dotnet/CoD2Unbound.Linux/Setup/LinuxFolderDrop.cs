using System.Text;
using CoD2Unbound.Core;

namespace CoD2Unbound.Linux;

/// <summary>One local directory from a text/uri-list selection. A drop never activates a link or file.</summary>
internal static class LinuxFolderDrop
{
    internal const int MaximumBytes = 16 * 1024;
    private static readonly UTF8Encoding Utf8 = new(false, true);

    internal static string? Resolve(ReadOnlySpan<byte> selection)
    {
        if (selection.Length is 0 or > MaximumBytes || selection.Contains((byte)0)) return null;
        string text;
        try { text = Utf8.GetString(selection); }
        catch (DecoderFallbackException) { return null; }

        string? path = null;
        foreach (string item in text.Replace("\r\n", "\n").Split('\n'))
        {
            if (item.Any(char.IsControl)) return null;
            if (item.Length == 0 || item.StartsWith('#')) continue;
            if (path is not null || !item.StartsWith("file:", StringComparison.OrdinalIgnoreCase) ||
                LinuxActivation.FilePath(item[5..]) is not { } decoded) return null;
            path = Path.TrimEndingDirectorySeparator(decoded);
        }
        return path is null ? null : ResolveFolder(path);
    }

    internal static string? ResolveFolder(string path)
    {
        if (!ValidPath(path)) return null;
        try
        {
            // Only a Steam library alias may be resolved. Check the physical path independently.
            string resolved = LinuxGameDiscovery.ResolveSelection(path);
            return ValidPath(resolved) && LinuxGameFiles.IsDirectory(resolved) ? resolved : null;
        }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException or ArgumentException)
        {
            return null;
        }
    }

    private static bool ValidPath(string path) => Path.IsPathFullyQualified(path) &&
        !path.Any(c => char.IsControl(c) || c is '"' or '+' or ';' or '\\') &&
        !path.Split('/').Skip(1).Any(part => part is "" or "." or "..") &&
        !ConfigImportLoader.IsCredentialFile(path) && !ProblemReportBlanker.CarriesKey(path);
}
