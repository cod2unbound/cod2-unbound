using System.Collections.Immutable;
using System.Text.Json;
using System.Text.Json.Serialization;

namespace CoD2Unbound.Core;

/// <summary>One snapshot at completion. The folder and key can change afterwards, so repair checks the live files.
/// Windows has no shader preparation step. No key text goes into this record.</summary>
public sealed record SetupProgress(string GameFolder, bool KeySaved)
{
    public ImmutableArray<byte> Encode() => [.. JsonSerializer.SerializeToUtf8Bytes(this, ProgressJson.Default.SetupProgress)];

    public static SetupProgress? Read(ImmutableArray<byte>? marker)
    {
        if (marker is not { } bytes)
            return null;
        if (bytes.IsEmpty || bytes.AsSpan().SequenceEqual("prepared\n"u8))
            return new("", false); // Older markers have no remembered folder of their own.
        try
        {
            var saved = JsonSerializer.Deserialize(bytes.AsSpan(), ProgressJson.Default.SetupProgress);
            return saved is { GameFolder.Length: > 0 } && GameSettings.SafeEngineText(saved.GameFolder) ? saved : null;
        }
        catch (JsonException) { return null; }
    }

    public static bool Completed(ImmutableArray<byte>? marker) => Read(marker) is not null;
}

[JsonSerializable(typeof(SetupProgress))]
internal partial class ProgressJson : JsonSerializerContext;

public sealed record SetupCheck(string? Problem, string? Language = null)
{
    public string Detail => Problem ?? "This PC is ready." + (Language is null ? "" : $" Game language: {Language}.");

    public static SetupCheck Inspect(bool supported, bool graphics, bool writable, long free, GameFilesLook? game, bool requireGame = true)
    {
        if (!supported)
            return new("This version needs Windows 10 version 2004 or later.");
        if (!graphics)
            return new("Windows couldn’t start Direct3D 9.");
        if (!writable)
            return new("Allow changes in the launcher’s data folder.");
        if (free < 1_048_576)
            return new("Make room on the drive that holds the launcher’s data.");
        if (!requireGame)
            return new(Problem: null);
        if (game is null || !game.Missing.IsEmpty || !game.Damaged.IsEmpty)
            return new("Choose a folder with all 16 readable game archives.");
        var languages = game.Files.Select(file => file.Name.ToLowerInvariant())
            .Where(name => name.StartsWith("main/localized_", StringComparison.Ordinal))
            .Select(name => name.Split('_')[1]).Where(name => name.Length > 0).Distinct().Take(2).ToArray();
        return new(null, languages.Length == 1 ? char.ToUpperInvariant(languages[0][0]) + languages[0][1..] : null);
    }
}
