using System.Net;
using System.Net.Sockets;

namespace CoD2Unbound.Core;

/// <summary>
/// A server's IPv4 address and port in a form short enough to say aloud, with a check at the end. It holds nothing
/// else and is made and read without asking anybody. 8 characters on the usual port (address and check), 12 on any
/// other (address, port and check), five bits each, written in fours: <c>SC07-266Z</c>. The letters I, L, O and U are
/// never in one; I and L are read as 1 and O as 0. The check catches every single wrong character and every two
/// neighbours that changed places. JoinCode in launcher/Core.swift and src/web/launcher/src/core/join-code.ts read
/// the same.
/// </summary>
public static class JoinCode
{
    private const string Digits = "0123456789ABCDEFGHJKMNPQRSTVWXYZ";

    /// <summary>The code for <c>a.b.c.d:port</c>, or null for a name or an address that can't be a server's.</summary>
    public static string? For(string address)
    {
        string[] parts = address.Split(':');
        if (parts.Length != 2 || Host(parts[0]) is not { } host || !CanServe(host) ||
            !ushort.TryParse(parts[1], System.Globalization.NumberStyles.None, System.Globalization.CultureInfo.InvariantCulture, out ushort port) || port == 0)
            return null;
        bool usual = port == HostedServer.DefaultPort;
        ulong held = usual ? host : (ulong)host << 16 | port;
        ulong value = usual ? held << 8 | Check(held, 32, 0x07, 8) : held << 12 | Check(held, 48, 0x80F, 12);
        int count = usual ? 8 : 12;
        var letters = Enumerable.Range(0, count).Select(place => Digits[(int)(value >> 5 * (count - 1 - place) & 31)]);
        return string.Join('-', letters.Chunk(4).Select(four => new string(four)));
    }

    /// <summary>Reads a typed or pasted text. Capitals, spaces and dashes don't matter. False when it isn't in the shape
    /// of a code; true with no address when it is, but no server can have it.</summary>
    public static bool TryRead(string text, out string? address)
    {
        address = null;
        ulong value = 0;
        int count = 0;
        foreach (char letter in text)
        {
            if (letter is '\t' or '\n' or '\r' or ' ' or '-' or '\u00a0' or (>= '\u2010' and <= '\u2015') or '\u2212')
                continue;
            int digit = Digits.IndexOf(letter switch
            {
                'I' or 'i' or 'L' or 'l' => '1',
                'O' or 'o' => '0',
                >= 'a' and <= 'z' => (char)(letter - 32),
                _ => letter
            });
            if (digit < 0 || count == 12)
                return false;
            value = value << 5 | (uint)digit;
            count++;
        }
        if (count is not (8 or 12))
            return false;
        ulong held = value >> count;
        bool usual = count == 8;
        uint host = (uint)(usual ? held : held >> 16);
        int port = usual ? HostedServer.DefaultPort : (int)(held & 0xffff);
        ulong check = usual ? Check(held, 32, 0x07, 8) : Check(held, 48, 0x80F, 12);
        // The usual port has the short code only, so that a server has one code.
        if ((value & (usual ? 0xffUL : 0xfffUL)) == check && port != 0 && (usual || port != HostedServer.DefaultPort) && CanServe(host))
            address = FormattableString.Invariant($"{host >> 24}.{host >> 16 & 255}.{host >> 8 & 255}.{host & 255}:{port}");
        return true;
    }

    /// <summary>Whether an address, with or without a port, is one that only people on the same network reach.</summary>
    public static bool IsPrivate(string address) => Host(address.Split(':')[0]) is { } host &&
        (host >> 24 == 10 || host >> 20 == 0xac1 || host >> 16 is 0xc0a8 or 0xa9fe || host >> 22 == 0x191);

    /// <summary>"This network", this computer, multicast and what lies above it are nobody's server.</summary>
    private static bool CanServe(uint host) => host >> 24 is not (0 or 127 or >= 224);

    private static uint? Host(string text)
    {
        // Four plain numbers only: IPAddress alone also takes short, octal and hexadecimal forms.
        string[] parts = text.Split('.');
        if (parts.Length != 4)
            return null;
        uint host = 0;
        foreach (string part in parts)
        {
            if (!byte.TryParse(part, System.Globalization.NumberStyles.None, System.Globalization.CultureInfo.InvariantCulture, out byte number))
                return null;
            host = host << 8 | number;
        }
        return host;
    }

    /// <summary>The remainder of a division without carries (a CRC), the highest bit first.</summary>
    private static ulong Check(ulong value, int bits, ulong divisor, int width)
    {
        ulong rest = 0;
        for (int bit = bits - 1; bit >= 0; bit--)
        {
            bool carry = ((rest >> width - 1 ^ value >> bit) & 1) == 1;
            rest = rest << 1 & (1UL << width) - 1;
            if (carry)
                rest ^= divisor;
        }
        return rest;
    }
}
