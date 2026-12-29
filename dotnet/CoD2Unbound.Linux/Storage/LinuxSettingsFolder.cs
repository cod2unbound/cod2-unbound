using System.Collections.Immutable;
using CoD2Unbound.Core;
using Microsoft.Win32.SafeHandles;

namespace CoD2Unbound.Linux;

internal sealed record LinuxFolders(LinuxSettingsFolder Config, LinuxSettingsFolder Data, LinuxSettingsFolder State)
{
    internal static LinuxFolders FromEnvironment() => Resolve(
        Environment.GetFolderPath(Environment.SpecialFolder.UserProfile),
        Environment.GetEnvironmentVariable("XDG_CONFIG_HOME"),
        Environment.GetEnvironmentVariable("XDG_DATA_HOME"),
        Environment.GetEnvironmentVariable("XDG_STATE_HOME"));

    internal static LinuxFolders Resolve(string home, string? configHome = null, string? dataHome = null,
        string? stateHome = null)
    {
        // Relative XDG settings are ignored, never resolved under a launcher's working directory.
        string Folder(string? value, string fallback) => Path.Join(
            !string.IsNullOrEmpty(value) && Path.IsPathFullyQualified(value)
                ? value : Path.Join(LinuxGameFiles.NormalizeFolder(home), fallback), "cod2-unbound");

        return new(new(Folder(configHome, ".config")),
            new(Folder(dataHome, ".local/share"), allowNestedWrites: true),
            new(Folder(stateHome, ".local/state"), allowNestedWrites: true));
    }
}

internal sealed class LinuxSettingsFolder(string root, bool allowNestedWrites = false) : ISettingsFolder
{
    public string Root { get; } = LinuxGameFiles.NormalizeFolder(root);

    public async ValueTask<ImmutableArray<byte>?> ReadAsync(string name, CancellationToken cancellationToken)
    {
        cancellationToken.ThrowIfCancellationRequested();
        try
        {
            using var input = LinuxGameFiles.Open(Root, name);
            long length = input.Length;
            CheckSize(name, length);
            byte[] data = new byte[(int)length];
            await input.ReadExactlyAsync(data, cancellationToken).ConfigureAwait(false);
            if (input.ReadByte() != -1)
                throw new IOException("A launcher settings file changed while being read.");
            return [.. data];
        }
        catch (FileNotFoundException) { return null; }
    }

    public async ValueTask WriteAsync(string name, ImmutableArray<byte> data, CancellationToken cancellationToken)
    {
        cancellationToken.ThrowIfCancellationRequested();
        CheckSize(name, data.Length);
        var (directory, leaf) = Slot(name);
        using var parent = LinuxGameFiles.CreatePrivateDirectory(directory);
        CheckExisting(parent, leaf);

        // A single pinned directory keeps temporary creation, replacement and
        // cleanup together even if the directory's original path is renamed.
        string folder = LinuxGameFiles.Descriptor(parent);
        string temporary = Path.Join(folder, $".launcher-{Guid.NewGuid():N}.tmp");
        bool owned = false;
        try
        {
            using (var output = LinuxGameFiles.CreatePrivateFile(temporary, FileShare.None))
            {
                owned = true;
                await output.WriteAsync(data.AsMemory(), cancellationToken).ConfigureAwait(false);
                output.Flush(flushToDisk: true);
            }
            cancellationToken.ThrowIfCancellationRequested();
            File.Move(temporary, Path.Join(folder, leaf), overwrite: true);
            owned = false;
        }
        finally
        {
            if (owned)
                File.Delete(temporary);
        }
    }

    public ValueTask DeleteAsync(string name, CancellationToken cancellationToken)
    {
        cancellationToken.ThrowIfCancellationRequested();
        var (directory, leaf) = Slot(name);
        try
        {
            using var parent = LinuxGameFiles.OpenDirectory(directory);
            CheckExisting(parent, leaf);
            File.Delete(Path.Join(LinuxGameFiles.Descriptor(parent), leaf));
        }
        catch (FileNotFoundException) { }
        return ValueTask.CompletedTask;
    }

    private (string Directory, string Leaf) Slot(string name)
    {
        string[] names = LinuxGameFiles.RelativeNames(name);
        if (!allowNestedWrites && names.Length != 1)
            throw new IOException("Only top-level launcher settings can be written here.");
        return (Path.GetDirectoryName(Path.Join(Root, name))!, names[^1]);
    }

    private static void CheckExisting(SafeFileHandle parent, string leaf)
    {
        try { using var file = LinuxGameFiles.Open(parent, leaf); }
        catch (FileNotFoundException) { }
    }

    private static void CheckSize(string name, long length)
    {
        int limit = name is ConfigStudioSession.ArchivePath or LauncherLibrary.FileName ? 16 * 1024 * 1024 : 1024 * 1024;
        if (length > limit)
            throw new IOException("A launcher settings file is too large.");
    }
}
