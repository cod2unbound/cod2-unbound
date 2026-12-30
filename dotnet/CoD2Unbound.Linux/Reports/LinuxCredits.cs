using System.Collections.Immutable;
using System.Reflection;
using System.Text;
using CoD2Unbound.Core;

namespace CoD2Unbound.Linux;

internal sealed record LinuxCredit(string Name, string Author, string Licence, string Role, ImmutableArray<string> Resources);
internal sealed record LinuxCreditDocument(LinuxCredit Entry, string Text, bool Complete);

/// <summary>Read notices from the launcher assembly only. A missing component notice
/// stays visible as missing, independently of any other texts that were included.</summary>
internal sealed class LinuxCredits(Func<string, Stream?> resource)
{
    private const int MaximumBytes = 512 * 1024;
    private static readonly UTF8Encoding Utf8 = new(false, true);

    internal LinuxCredits(Assembly assembly) : this(assembly.GetManifestResourceStream) { }

    internal static ImmutableArray<LinuxCredit> Entries { get; } =
    [
        new("CoD2 Unbound", "Neoptolemos Kyriakou and contributors", "MIT",
            "The launcher and the project’s own changes.", ["unbound"]),
        new("opencod2", "opencod2 authors", "No licence declared",
            "The base game engine.", ["opencod2"]),
        new("SDL 3", "Sam Lantinga and contributors", "Zlib",
            "The game window, input and sound.", ["SDL3-LICENSE"]),
        new("sdl2-compat", "Sam Lantinga and contributors", "Zlib",
            "The SDL 2 interface on top of SDL 3.", ["sdl2-compat-LICENSE"]),
        new("DXVK Native", "Philip Rebohle and contributors", "Zlib",
            "Draws Direct3D 9 frames through Vulkan.", ["dxvk"]),
        new("vkd3d", "The Wine project", "LGPL-2.1-or-later",
            "Compiles game shaders.", ["vkd3d-LICENSE", "vkd3d-COPYING", "vkd3d-AUTHORS"]),
        new("Speex", "Jean-Marc Valin, Xiph.Org and contributors", "BSD-3-Clause",
            "Voice codec.", ["speex"]),
        new("minimp3", "lieff and contributors", "CC0-1.0",
            "Decodes MP3 audio.", ["minimp3"]),
        new(".NET", "Microsoft and contributors", "MIT and third-party notices",
            "The launcher runtime.", ["dotnet", "dotnet-third-party"]),
        new("Bouncy Castle", "Legion of the Bouncy Castle", "MIT",
            "Verifies signed player setups.", ["bouncycastle"]),
        new("Big Shoulders Stencil Display", "The Big Shoulders Project authors", "OFL-1.1",
            "Display typeface.", ["big-shoulders"]),
        new("Courier Prime", "The Courier Prime Project Authors", "OFL-1.1",
            "Dates, file names and codes.", ["courier-prime"]),
        new("Lucide", "Lucide and Feather contributors", "ISC and MIT",
            "Launcher icons.", ["lucide"]),
        new("MinGW-w64 headers", "MinGW-w64 contributors", "Component notices",
            "Headers in the DXVK development package.", ["COPYING.MinGW-w64"])
    ];

    internal LinuxCreditDocument Read(int index)
    {
        var entry = Entries[index];
        var parts = new List<string>();
        foreach (var name in entry.Resources)
        {
            try
            {
                using var stream = resource($"Credits.{name}.txt");
                if (stream is null || stream.Length is <= 0 or > MaximumBytes) continue;
                var bytes = new byte[(int)stream.Length];
                stream.ReadExactly(bytes);
                string text = Utf8.GetString(bytes).TrimStart('\ufeff').ReplaceLineEndings("\n");
                if (!string.IsNullOrWhiteSpace(text) && !text.Contains('\0')) parts.Add(text);
            }
            catch (Exception error) when (error is IOException or DecoderFallbackException or NotSupportedException)
            {
                // Preserve readable sections when a multi-part notice is incomplete.
            }
        }
        return new(entry, string.Join("\n\n", parts), parts.Count == entry.Resources.Length);
    }

    // Keep the text for every version saved on this computer. The offline panel
    // never activates URLs or requests an update check to populate the list.
    internal static ImmutableArray<ReleaseDetails> Notes(LauncherUpdateState updates, LauncherLibrary library)
    {
        var saved = library.Releases;
        if (updates.AvailableVersion is { Length: > 0 } version && !updates.Notes.IsDefaultOrEmpty &&
            !saved.Any(item => item.Version == version && !item.Notes.IsDefaultOrEmpty))
            saved = saved.Insert(0, new(version, null, updates.Notes));
        return [.. saved.Where(item => !string.IsNullOrWhiteSpace(item.Version) && !item.Notes.IsDefaultOrEmpty)
            .DistinctBy(item => item.Version, StringComparer.Ordinal).Select(item => item with { Link = null })];
    }
}
