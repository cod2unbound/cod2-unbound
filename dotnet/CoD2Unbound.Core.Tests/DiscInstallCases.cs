using System.Buffers.Binary;
using System.IO.Compression;
using CoD2Unbound.Core;

namespace CoD2Unbound.Core.Tests;

internal static partial class Program
{
    private static void DiscInstallCases(byte[] archive)
    {
        static void Number(byte[] data, int offset, int value) =>
            BinaryPrimitives.WriteInt32LittleEndian(data.AsSpan(offset), value);
        static DiscFile FileOnDisc(string name, byte[] bytes) => new(name, bytes.Length, () => new MemoryStream(bytes, false));
        static bool Refused(Action action)
        {
            try { action(); return false; }
            catch (IOException) { return true; }
        }
        var files = GameArchives.Required.Take(15).Select(path => FileOnDisc(path[5..], archive)).ToList();
        files.Add(FileOnDisc("setup.exe", archive));
        files.Add(FileOnDisc("../iw_15.iwd", archive));
        files.Add(FileOnDisc("custom.iwd", archive));
        files.Add(FileOnDisc("localized_french_iw00.iwd", archive));
        var compressed = new MemoryStream();
        compressed.Position = 2;
        using (var block = new DeflateStream(compressed, CompressionLevel.Fastest, true))
            block.Write(archive);
        byte[] payload = compressed.ToArray();
        BinaryPrimitives.WriteUInt16LittleEndian(payload, checked((ushort)(payload.Length - 2)));
        byte[] header = new byte[300];
        Number(header, 0, 0x28635349);
        Number(header, 12, 20);
        Number(header, 32, 80);
        Number(header, 60, 1);
        Number(header, 64, 20);
        header[120] = 5;
        Number(header, 122, archive.Length);
        Number(header, 130, payload.Length);
        Number(header, 178, 120);
        header[205] = 1;
        "iw_15.iwd"u8.CopyTo(header.AsSpan(220));
        files.Add(FileOnDisc("data1.hdr", header));
        for (int i = 0; i < 2; i++)
        {
            int field = i == 0 ? 60 : 36;
            byte[] part = i == 0 ? payload[..1] : payload[1..];
            byte[] volume = new byte[84 + part.Length];
            Number(volume, 0, 0x28635349);
            Number(volume, 32, i);
            Number(volume, field, 84);
            Number(volume, field + 16, part.Length);
            part.CopyTo(volume, 84);
            files.Add(FileOnDisc($"data{i + 1}.cab", volume));
        }
        Check("two discs, including a split block length, install only game archives", () =>
        {
            var plan = new DiscInstall(files);
            var results = new Dictionary<string, MemoryStream>();
            plan.Copy(name => results[name] = new MemoryStream(), long.MaxValue);
            Equal(17, results.Count);
            Sequence(archive, results["iw_15.iwd"].ToArray());
            Equal(true, results.ContainsKey("localized_french_iw00.iwd"));
        });
        Check("missing media and unavailable space stop before creating a file", () =>
        {
            Stream NoFile(string _) => throw new InvalidOperationException();
            var incomplete = new DiscInstall(files.SkipLast(1));
            Equal("iw_15.iwd", incomplete.Missing.Single());
            Equal(true, Refused(() => incomplete.Copy(NoFile, long.MaxValue)));
            Equal(true, Refused(() => new DiscInstall(files).Copy(NoFile, 0)));
        });
        Check("cabinet names, sizes and links are checked before copying", () =>
        {
            foreach (int at in new[] { 126, 130, 178, 204 })
            {
                byte[] bad = [.. header];
                Number(bad, at, -1);
                Equal(true, Refused(() => _ = new DiscInstall(files.Select(file =>
                    file.Name == "data1.hdr" ? FileOnDisc(file.Name, bad) : file))));
            }
        });
    }
}
