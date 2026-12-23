namespace CoD2Unbound.Core;

/// <summary>
/// A recording whose name the game can't take (“harbor night”) is watched from a copy. The copy has one place of
/// its own under the demos folder, which Library doesn't list: whatever the player's recordings are called, the
/// launcher only ever writes and removes this one file. It stays while a game runs, since the game opens the
/// recording again to go back in it, and goes when the game ends, or at the next start.
/// </summary>
/// <param name="holdDirectory">Holds a folder and its parents in place, and refuses links, while a file in it changes.</param>
public sealed class DemoPlayback(string home, Func<string, IDisposable?>? holdDirectory = null)
{
    public const string Folder = ".unbound-watching";
    private const string FileName = "recording.dm_1";
    /// <summary>What the game is asked to play.</summary>
    public const string Name = Folder + "/recording";

    private string Demos => Path.Combine(home, "main", "demos");
    private string Place => Path.Combine(Demos, Folder);

    public static bool NeedsCopy(string demo) => !MediaName.Playable(demo);

    /// <summary>Copies the player's recording, named without its extension, to the launcher's place.</summary>
    public async Task PrepareAsync(string demo, CancellationToken cancellationToken = default)
    {
        if (!MediaLibrary.Accepts(demo + ".dm_1", MediaKind.Demo))
            throw new InvalidDataException(MediaName.PlaybackProblem);
        if (!Clear())
            throw new IOException("This recording couldn’t be prepared for the game. Close the game if it is still open, then try again.");
        using var demos = holdDirectory?.Invoke(Demos);
        string source = Path.Combine(Demos, demo + ".dm_1");
        if (!HostingContentStore.PlainFile(source))
            throw new FileNotFoundException("This recording is no longer in the folder.");
        Directory.CreateDirectory(Place);
        using var place = holdDirectory?.Invoke(Place);
        using var input = new FileStream(source, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete);
        using var output = new FileStream(Path.Combine(Place, FileName), FileMode.CreateNew, FileAccess.Write, FileShare.None);
        await input.CopyToAsync(output, cancellationToken).ConfigureAwait(false);
    }

    /// <summary>Removes the copy, only while no game runs. False when it is still there.</summary>
    public bool Clear()
    {
        try
        {
            if (HostingContentStore.Attributes(Place) is not { } attributes)
                return true;
            // A link in the folder's place isn't the launcher's, and nothing is removed through it.
            if ((attributes & FileAttributes.ReparsePoint) != 0 || !attributes.HasFlag(FileAttributes.Directory))
                return false;
            using (holdDirectory?.Invoke(Place))
                File.Delete(Path.Combine(Place, FileName));
            // Anything else in there isn't the launcher's either: then the folder stays.
            if (!Directory.EnumerateFileSystemEntries(Place).Any())
                Directory.Delete(Place);
            return true;
        }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException) { return false; }
    }
}
