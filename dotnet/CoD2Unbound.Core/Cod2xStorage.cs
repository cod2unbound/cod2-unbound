using System.Collections.Immutable;

namespace CoD2Unbound.Core;

/// The adapters pin the parent directory and open regular files without following links.
/// Only the two launcher-owned slots can be changed. A selected DLL is always read-only.
public abstract class Cod2xStorage(string home, string game) : ICod2xFiles
{
    protected string Home { get; } = home;
    protected const string LockName = ".launcher-cod2x.lock";
    protected abstract IDisposable Lock();
    protected abstract FileStream Open(string root, string name);
    protected abstract IDisposable Pin(string directory, out string path, out Func<string, FileStream> open);
    protected abstract FileStream Create(string path);
    public abstract bool GameDataContains(string root, string name);
    public abstract bool SharesMainDirectory(string root);

    public IDisposable Acquire()
    {
        if (game.Length > 0 && SharesMainDirectory(game))
            throw new IOException("Choose a game folder separate from the launcher’s files.");
        return Lock();
    }

    public byte[] ReadDll(string folder)
    {
        using var file = Open(folder, "mss32.dll");
        return Read(file, Cod2xFiles.DllLimit);
    }

    private static byte[] Read(Stream file, int maximum)
    {
        long size = file.Length;
        if (size < 0 || size > maximum)
            throw new InvalidDataException("This file is too large.");
        byte[] bytes = new byte[(int)size];
        file.ReadExactly(bytes);
        if (file.ReadByte() != -1)
            throw new IOException("The file changed while it was being read.");
        return bytes;
    }

    private static void CheckSlot(string name)
    {
#if COD2_CODX_147
        if (!Cod2xMenuSet.Release.Owns(name))
#else
        if (name is not (Cod2xFiles.StoredPath or Cod2xFiles.PlacedPath))
#endif
            throw new IOException("Unexpected CoD2x file name.");
    }

    public ImmutableArray<byte>? ReadPrivate(string name, int maximumBytes)
    {
        CheckSlot(name);
        return ReadOptional(() => Open(Home, name), maximumBytes);
    }

    private static ImmutableArray<byte>? ReadOptional(Func<FileStream> open, int maximumBytes)
    {
        try
        {
            using var file = open();
            return ImmutableArray.Create(Read(file, Math.Min(maximumBytes, Cod2xFiles.ArchiveLimit)));
        }
        catch (Exception error) when (error is FileNotFoundException or DirectoryNotFoundException) { return null; }
    }

    public bool CompareAndReplace(string name, ImmutableArray<byte>? expected, ImmutableArray<byte>? updated)
    {
        CheckSlot(name);
        using var parent = Pin(Path.Join(Home, Path.GetDirectoryName(name)), out string path, out var open);
        string target = Path.Join(path, Path.GetFileName(name));
        string temporary = Path.Join(path, $".cod2x-{Guid.NewGuid():N}.tmp");
        bool owned = false;
        try
        {
            if (updated is { } bytes)
            {
                using var output = Create(temporary);
                owned = true;
                output.Write(bytes.AsSpan());
                output.Flush(flushToDisk: true);
            }
            var current = ReadOptional(() => open(Path.GetFileName(name)), Cod2xFiles.ArchiveLimit);
            if (expected.HasValue != current.HasValue ||
                (expected is { } before && current is { } after && !before.AsSpan().SequenceEqual(after.AsSpan())))
                return false;
            if (updated is not null)
            {
                File.Move(temporary, target, overwrite: expected.HasValue);
                owned = false;
            }
            else if (current is not null)
                File.Delete(target);
            return true;
        }
        finally
        {
            if (owned)
                File.Delete(temporary);
        }
    }
}
