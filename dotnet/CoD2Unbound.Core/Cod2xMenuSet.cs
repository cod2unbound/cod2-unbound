#if COD2_CODX_147
using System.Collections.Immutable;
using System.Security.Cryptography;

[assembly: System.Runtime.CompilerServices.InternalsVisibleTo("CoD2Unbound.Core.Tests")]
[assembly: System.Runtime.CompilerServices.InternalsVisibleTo("CoD2Unbound.Linux.Tests")]

namespace CoD2Unbound.Core;

/// Menu, font and language archives must come from the same release. A path inside a DLL
/// never decides where a file is written. Both slots and the names below are fixed.
internal sealed class Cod2xMenuSet(params Cod2xMenuSet.Pin[] pins)
{
    internal sealed record Pin(string Name, int Size, string Digest)
    {
        public bool Matches(ReadOnlySpan<byte> bytes) =>
            bytes.Length == Size && Convert.ToHexStringLower(SHA256.HashData(bytes)) == Digest;
    }

    internal static readonly Cod2xMenuSet Release = new(
        new(Cod2xFiles.ArchiveName, 11907, Cod2xFiles.ArchiveSha256),
        new("iw_CoD2x_02.iwd", 576953, "6744682e5e2a03c9dc2c290c9650f4d03fe23966b6fc0c72acc39ba2ac19210c"),
        new("localized_CoD2x_01.iwd", 2118222, "df720c0d8c64cd0ecfd291703a8d332e3ef347c61b49c5b4bd5de387241400ff"));

    internal bool Owns(string path) => pins.Any(pin => path == Stored(pin) || path == Placed(pin));
    private static string Stored(Pin pin) => "cod2x/" + pin.Name;
    private static string Placed(Pin pin) => "main/" + pin.Name;

    internal ImmutableArray<byte>[] Extract(ReadOnlySpan<byte> dll, CancellationToken token)
    {
        if (dll.Length is < 64 or > Cod2xFiles.DllLimit || !dll.StartsWith("MZ"u8))
            throw new InvalidDataException();
        uint pe = Cod2xFiles.Dword(dll, 60);
        if (pe > dll.Length - 4 || !dll[(int)pe..].StartsWith("PE\0\0"u8))
            throw new InvalidDataException();
        var result = new ImmutableArray<byte>[pins.Length];
        int budget = Cod2xFiles.ArchiveLimit;
        for (int i = 0; i <= dll.Length - 22; i++)
        {
            if ((i & 65535) == 0) token.ThrowIfCancellationRequested();
            if (dll[i] != 0x50 || Cod2xFiles.Dword(dll, i) != 0x06054b50)
                continue;
            long offset = (long)i - Cod2xFiles.Dword(dll, i + 12) - Cod2xFiles.Dword(dll, i + 16);
            int end = i + 22 + Cod2xFiles.Word(dll, i + 20);
            if (offset < 0 || end > dll.Length || Cod2xFiles.Dword(dll, (int)offset) != 0x04034b50)
                continue;
            var bytes = dll[(int)offset..end];
            for (int j = 0; j < pins.Length; j++)
            {
                if (pins[j].Size != bytes.Length) continue;
                budget -= bytes.Length;
                if (budget < 0) throw new InvalidDataException();
                if (!pins[j].Matches(bytes)) continue;
                if (!result[j].IsDefault) throw new InvalidDataException();
                result[j] = ImmutableArray.Create<byte>(bytes);
                break;
            }
        }
        if (result.Any(bytes => bytes.IsDefault))
            throw new InvalidDataException();
        return result;
    }

    private ImmutableArray<byte>[]? Load(ICod2xFiles files)
    {
        var result = new ImmutableArray<byte>[pins.Length];
        for (int i = 0; i < pins.Length; i++)
        {
            if (files.ReadPrivate(Stored(pins[i]), Cod2xFiles.ArchiveLimit) is not { } entry ||
                !pins[i].Matches(entry.AsSpan())) return null;
            result[i] = entry;
        }
        return result;
    }

    internal bool Installed(ICod2xFiles files)
    {
        using var lease = files.Acquire();
        return Load(files) is not null;
    }

    internal void Install(ICod2xFiles files, ReadOnlySpan<byte> dll, CancellationToken token)
    {
        var archives = Extract(dll, token);
        using var lease = files.Acquire();
        Publish(files, archives, Stored, token);
    }

    private Cod2xPlacement Publish(ICod2xFiles files, ImmutableArray<byte>[] archives, Func<Pin, string> path, CancellationToken token)
    {
        List<int> missing = [];
        for (int i = 0; i < pins.Length; i++)
        {
            if (files.ReadPrivate(path(pins[i]), Cod2xFiles.ArchiveLimit) is not { } existing)
                missing.Add(i);
            else if (!pins[i].Matches(existing.AsSpan()))
                throw new IOException("An existing file has a different version.");
        }
        int written = 0;
        try
        {
            foreach (int i in missing)
            {
                token.ThrowIfCancellationRequested();
                if (!files.CompareAndReplace(path(pins[i]), null, archives[i]))
                    throw new IOException("Couldn’t save the files.");
                written++;
            }
        }
        catch
        {
            while (written > 0)
            {
                int i = missing[--written];
                files.CompareAndReplace(path(pins[i]), archives[i], null);
            }
            throw;
        }
        return written > 0 ? Cod2xPlacement.Placed : Cod2xPlacement.InPlace;
    }

    private Cod2xPlacement Clear(ICod2xFiles files, Func<Pin, string> path)
    {
        var placement = Cod2xPlacement.None;
        foreach (var pin in pins)
        {
            string target = path(pin);
            if (files.ReadPrivate(target, Cod2xFiles.ArchiveLimit) is { } bytes && pin.Matches(bytes.AsSpan()))
            {
                if (!files.CompareAndReplace(target, bytes, null))
                    throw new IOException("Couldn’t remove the files.");
                placement = Cod2xPlacement.Removed;
            }
        }
        return placement;
    }

    internal void Remove(ICod2xFiles files)
    {
        using var lease = files.Acquire();
        Clear(files, Placed);
        Clear(files, Stored);
    }

    internal Cod2xPlacement Prepare(ICod2xFiles files, GameEdition edition)
    {
        using var lease = files.Acquire();
        if (edition == GameEdition.Original || Load(files) is not { } archives)
            return Clear(files, Placed);
        return Publish(files, archives, Placed, default);
    }
}
#endif
