using System.Collections.Immutable;

namespace CoD2Unbound.Core;

/// <summary>The keys the game sets by itself, read from the player's own archives. At a start it runs default_localize_mp.cfg,
/// or default_mp.cfg when that is missing, then language.cfg, and the player's own file after them. So a file without
/// "unbindall" leaves the game's keys as they are, and only the ones it names itself are its own.</summary>
public static class GameKeys
{
    private static readonly string[] FileNames = ["default_localize_mp.cfg", "default_mp.cfg", "language.cfg"];
    public static ImmutableDictionary<int, string> None => ImmutableDictionary<int, string>.Empty;

    /// <summary>Each file from the archive the game takes it from: the last one by name first, and a language's after all
    /// others. Empty when an archive can't be read or more than one language is there: then nobody knows what the game
    /// takes.</summary>
    public static ImmutableDictionary<string, byte[]> Files(IGameFileSource source, string folder)
    {
        var none = ImmutableDictionary<string, byte[]>.Empty;
        try
        {
            var archives = GameFilesCheck.Files(source, folder).Select(file => file.Name).Reverse().ToLookup(name =>
                name.StartsWith("main/localized_", StringComparison.OrdinalIgnoreCase));
            if (archives[true].Select(name => name.Split('_')[1].ToLowerInvariant()).Distinct().Count() > 1)
                return none;
            var found = none;
            foreach (string name in archives[false].Concat(archives[true]))
            {
                using var stream = source.Open(folder, name);
                var directory = new IwdDirectory(stream);
                foreach (string file in FileNames.Where(file => !found.ContainsKey(file) &&
                    directory.Names.Contains(file, StringComparer.OrdinalIgnoreCase)))
                {
                    if (directory.Read(stream, file) is not { } text)
                        return none;
                    // The game counts an empty file as missing.
                    if (text.Length > 0)
                        found = found.Add(file, text);
                }
            }
            return found;
        }
        catch (Exception error) when (error is GameFilesUnreadableException or InvalidDataException or IOException or UnauthorizedAccessException)
        {
            return none;
        }
    }

    /// <summary>What each key runs before the player's own file, by the texts of the files that were found.</summary>
    public static ImmutableDictionary<int, string> Keys(ImmutableDictionary<string, byte[]> files, ConfigDialect dialect)
    {
        // The game counts an empty file as missing.
        byte[]? Text(string name) => files.GetValueOrDefault(name) is { Length: > 0 } text ? text : null;
        byte[]?[] texts = [Text("default_localize_mp.cfg") ?? Text("default_mp.cfg"), Text("language.cfg")];
        var document = new ConfigDocument(texts.OfType<byte[]>().SelectMany(text => text.Append((byte)'\n')).ToArray(), dialect);
        return Named(document).Distinct().Select(key => (Key: key, Binding: document.EffectiveBind(ConfigDocument.KeySpelling(key))))
            .Where(item => !string.IsNullOrEmpty(item.Binding)).ToImmutableDictionary(item => item.Key, item => item.Binding!);
    }

    /// <summary>The game's keys that stay as they are with this file.</summary>
    internal static ImmutableDictionary<int, string> Standing(ConfigDocument document, ImmutableDictionary<int, string> keys)
    {
        if (document.Commands.Any(command => command.Kind == ConfigCommandKind.Unbindall))
            return None;
        var unbound = document.Commands.Where(command => command.Kind == ConfigCommandKind.Unbind && command.Tokens.Length == 2)
            .Select(command => ConfigDocument.KeyNumber(command.Tokens[1].Text, folding: false)).OfType<int>();
        return keys.RemoveRange(Named(document).Concat(unbound));
    }

    private static IEnumerable<int> Named(ConfigDocument document) =>
        document.Commands.Where(command => command.Kind == ConfigCommandKind.Bind && command.Tokens.Length >= 3)
            .Select(command => ConfigDocument.KeyNumber(command.Tokens[1].Text)).OfType<int>();
}
