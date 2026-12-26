using System.Runtime.InteropServices;
using System.Text;
using CoD2Unbound.Core;
using Microsoft.Win32.SafeHandles;

namespace CoD2Unbound.Linux;

// Core remembers the path and language. Neither that note nor an existing downloader
// marker grants permission to change a folder. The private receipt also binds both
// directories to the device and inode created by this installation.
internal sealed class LinuxSteamFiles : ISteamDownloadFiles
{
    private const string Marker = ".DepotDownloader", Receipt = "steam-install-owner";
    private readonly string parent;
    private readonly ISettingsFolder state;
    private readonly LinuxGameFiles game = new();
    private string? owner;
    private GameFilesResult? verified;

    private LinuxSteamFiles(string parent, ISettingsFolder state, string? owner)
    {
        this.parent = parent;
        this.state = state;
        this.owner = owner;
    }

    internal static async Task<LinuxSteamFiles> LoadAsync(string parent, ISettingsFolder state, CancellationToken token)
    {
        var record = await state.ReadAsync(Receipt, token);
        return new(parent, state, record is { Length: <= 1024 } data ? Encoding.UTF8.GetString(data.AsSpan()) : null);
    }

    private bool Allowed(string folder) =>
        parent != "/" && Path.GetDirectoryName(folder) == parent && Path.GetFileName(folder) is { Length: > 0 } name &&
        name[0] != '.' && folder == LinuxGameFiles.NormalizeFolder(folder) &&
        !folder.Any(c => char.IsControl(c) || c is '"' or ';' or '+' or '\\') &&
        !folder.Split('/').Any(part => part.Equals("steamapps", StringComparison.OrdinalIgnoreCase) ||
            part.Equals(".steam", StringComparison.OrdinalIgnoreCase) ||
            part.Equals("Steam", StringComparison.OrdinalIgnoreCase) || part == Marker) &&
        // Run Core's path-length check before looking for archives in an unclaimed destination.
        SetupDiscovery.Inspect(game, folder, _ => true).State == SetupDataState.UnfinishedSteam;

    internal bool Inspect(string folder)
    {
        if (!Allowed(folder))
            throw new IOException("Choose a short, new folder directly inside the selected games directory.");
        if (HasUnfinishedMarker(folder)) return true;
        if (owner?.Split('\n') is [var pending, _, _, _] && HasUnfinishedMarker(pending))
            throw new IOException("Resume the existing download before starting another one.");
        try { using var existing = LinuxGameFiles.OpenDirectory(folder); }
        catch (FileNotFoundException) { return false; }
        throw new IOException("That folder already exists. Choose a new name to leave its contents untouched.");
    }

    internal async Task ReserveAsync(string folder, CancellationToken token)
    {
        token.ThrowIfCancellationRequested();
        if (!Allowed(folder)) throw Changed();
        using var games = LinuxGameFiles.CreatePrivateDirectory(parent);
        using var root = Create(games, Path.GetFileName(folder));
        using var marker = Create(root, Marker);
        string identifier = Guid.NewGuid().ToString("N");
        using (LinuxGameFiles.CreatePrivateFile(Path.Join(LinuxGameFiles.Descriptor(marker), ".owner-" + identifier),
            FileShare.None)) { }
        owner = $"{Identity(folder, root, marker)}\n{identifier}";
        await state.WriteAsync(Receipt, [.. Encoding.UTF8.GetBytes(owner)], token);
    }

    private static SafeFileHandle Create(SafeFileHandle parent, string leaf)
    {
        const uint ownerOnly = 0x1c0;
        if (MkdirAt(parent, leaf, ownerOnly) != 0)
            throw new IOException("Couldn’t create a new, private download folder.");
        return LinuxGameFiles.OpenChildDirectory(parent, leaf);
    }

    private static string Identity(string path, SafeFileHandle root, SafeFileHandle marker) =>
        $"{path}\n{DirectoryId(root)}\n{DirectoryId(marker)}";

    private bool Owns(string path, SafeFileHandle root, SafeFileHandle marker)
    {
        if (owner?.Split('\n') is not [_, _, _, var id] || !Guid.TryParseExact(id, "N", out _) ||
            owner != $"{Identity(path, root, marker)}\n{id}") return false;
        using var proof = LinuxGameFiles.Open(marker, ".owner-" + id);
        return proof.Length == 0;
    }

    private static string DirectoryId(SafeFileHandle directory)
    {
        const uint uidModeInode = 8 | 2 | 0x100;
        const int atEmptyPath = 0x1000;
        if (StatxAt(directory, "", atEmptyPath, uidModeInode, out var item) != 0 ||
            (item.Mask & uidModeInode) != uidModeInode || item.Uid != EffectiveUser() || (item.Mode & 0x3f) != 0)
            throw Changed();
        return $"{item.Major:x}:{item.Minor:x}:{item.Inode:x}";
    }

    public bool HasUnfinishedMarker(string folder)
    {
        try
        {
            if (owner is null || !Allowed(folder)) return false;
            using var root = LinuxGameFiles.OpenDirectory(folder);
            using var marker = LinuxGameFiles.OpenChildDirectory(root, Marker);
            return Owns(folder, root, marker);
        }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException or ArgumentException)
        {
            return false;
        }
    }

    public ValueTask<SteamFolderCheck> CheckAsync(string folder, SteamLanguage language, CancellationToken cancellationToken) =>
        new(Task.Run(() => Check(folder, language, cancellationToken), cancellationToken));

    private SteamFolderCheck Check(string folder, SteamLanguage language, CancellationToken token)
    {
        verified = null;
        if (!HasUnfinishedMarker(folder)) throw Changed();
        var survey = GameArchives.Survey(game, folder);
        if (!survey.IsComplete) return new(null, survey, false, 0);

        // A preallocated archive can have the final size while still containing no usable data.
        var control = new GameFilesControl();
        using var cancel = token.Register(control.Cancel);
        var result = GameFilesCheck.Full(game, folder, control, TimeProvider.System);
        token.ThrowIfCancellationRequested();
        if (!HasUnfinishedMarker(folder)) throw Changed();
        var check = Review(result, language);
        if (check.ValidatedRoot is not null) verified = result;
        return check;
    }

    // The initial survey is only an early exit. A stock archive can disappear before
    // Full takes its own snapshot, and Full verifies only the files in that snapshot.
    internal static SteamFolderCheck Review(GameFilesResult result, SteamLanguage language)
    {
        if (!result.Damaged.IsEmpty)
            throw new IOException("Some downloaded archives are damaged. Resume the download to check them again.");
        var names = result.Files.Select(file => file.Name).ToHashSet(StringComparer.OrdinalIgnoreCase);
        var missing = GameArchives.Required.Where(name => !names.Contains(name)).ToArray();
        var survey = new GameArchiveSurvey(GameArchives.Required.Length - missing.Length, [.. missing]);
        bool localized = names.Any(name => name.StartsWith($"main/localized_{language}_iw",
            StringComparison.OrdinalIgnoreCase));
        return new(survey.IsComplete && localized ? result.Folder : null, survey, localized, result.Files.Sum(file => file.Bytes));
    }

    public async ValueTask CompleteAsync(string folder, CancellationToken cancellationToken)
    {
        if (verified is not { } result || result.Folder != folder) throw Changed();
        verified = null;
        using var root = LinuxGameFiles.OpenDirectory(folder);
        using var marker = LinuxGameFiles.OpenChildDirectory(root, Marker);
        if (!Owns(folder, root, marker) || !result.StandsFor(folder, GameFilesCheck.Files(game, folder))
            || !HasUnfinishedMarker(folder)) throw Changed();
        cancellationToken.ThrowIfCancellationRequested();

        // Retire only the marker. Never recursively delete the downloader's files or replace a sibling.
        const uint noReplace = 1;
        string retired = $".cod2-completed-{Guid.NewGuid():N}";
        if (RenameAt(root, Marker, root, retired, noReplace) != 0) throw Changed();
        try
        {
            using var current = LinuxGameFiles.OpenDirectory(folder);
            using var moved = LinuxGameFiles.OpenChildDirectory(current, retired);
            if (!Owns(folder, current, moved) || !result.StandsFor(folder, GameFilesCheck.Files(game, folder)) ||
                SetupDiscovery.Inspect(game, folder, LinuxGameDiscovery.SteamDownloadUnfinished).State != SetupDataState.Found)
                throw Changed();
        }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException)
        {
            // Keep a changed install resumable without replacing a newly created marker.
            using var retained = LinuxGameFiles.OpenChildDirectory(root, retired);
            if (!Owns(folder, root, retained) || RenameAt(root, retired, root, Marker, noReplace) != 0)
                throw new IOException("The download changed and its unfinished marker couldn’t be restored.", error);
            throw;
        }
        owner = null;
        await state.DeleteAsync(Receipt, CancellationToken.None);
    }

    private static IOException Changed() => new("The download folder changed. Check its location before resuming.");

    [StructLayout(LayoutKind.Explicit, Size = 256)]
    private struct Statx
    {
        [FieldOffset(0)] internal uint Mask;
        [FieldOffset(20)] internal uint Uid;
        [FieldOffset(28)] internal ushort Mode;
        [FieldOffset(32)] internal ulong Inode;
        [FieldOffset(136)] internal uint Major;
        [FieldOffset(140)] internal uint Minor;
    }

    [DllImport("libc", EntryPoint = "statx", SetLastError = true)]
    private static extern int StatxAt(SafeFileHandle directory, string name, int flags, uint mask, out Statx item);
    [DllImport("libc", EntryPoint = "geteuid")]
    private static extern uint EffectiveUser();
    [DllImport("libc", EntryPoint = "mkdirat", SetLastError = true)]
    private static extern int MkdirAt(SafeFileHandle directory, string name, uint mode);
    [DllImport("libc", EntryPoint = "renameat2", SetLastError = true)]
    private static extern int RenameAt(SafeFileHandle source, string oldName, SafeFileHandle target, string name, uint flags);
}
