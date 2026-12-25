"""Read the few parts of the game's own packets that the relay has to check."""
import hashlib
import math
import re

OOB = b'\xff' * 4
# The game packs its messages with one fixed code per byte. Each entry is the
# code's length times 4096 plus its bits, first bit lowest. The engine derives
# them from the weights in msg_mp.c; tests/browser/message_codes.c compares.
CODES = [int(code, 16) for code in """
02002 0501b 07048 0706c 080a1 08011 07010 0603f 05015 07034 07069 0700b 07013 0602d 08039 090ac
07025 09058 091f0 091f8 0a1dd 0a3f3 0a22b 0a323 090f4 0a18d 0a0ab 0a363 0a1eb 08043 0904f 080d4
06037 0a0d3 09044 0a2cd 0a3c5 0a3f9 0a30d 0a3cd 09094 0a1ac 0a033 0a014 0a271 0a2f0 091f4 08078
07027 080c3 080ef 09197 08053 080b1 0900d 09161 09007 090f1 09199 0a191 0a123 090bc 09144 0a1f3
080cf 07050 0707c 07004 08021 08051 09080 09070 0913d 0a063 0a2d7 0a371 0919d 0a2ab 0a1c7 0a333
0912c 0a09d 0a16b 0a36b 0a1d3 0a171 0a1e3 0a233 0a0d7 0a2cb 09170 090a8 090c7 09105 090eb 080d8
090f3 0803c 091ab 0918f 09097 07030 08041 0914f 0601c 08028 090bd 090c4 08098 0908f 0800c 080b3
08085 0808c 08047 08079 07059 07040 08017 08019 0804b 080e1 080a3 08073 0806f 07068 07008 07065
0601f 07029 0704c 0707d 0800f 08083 08001 08087 08067 080e7 08057 08074 091cb 091c4 09081 0904d
09131 0a163 09180 0a3d7 0a02b 0a145 0a06b 0a03d 0a32b 0a0f9 0a0e3 0a245 0a12b 0a031 0a3eb 0a1b9
09114 0a1f9 0a133 0a02c 0a2dd 0a1c1 0a31d 0a1d1 09138 0a061 0a2e3 0a345 0a26b 0a0cd 0a0cb 0a14d
09038 0a3c1 0a23d 0a3bc 0a0c5 0a3ac 0a3e3 0a299 0a3d3 0a214 0a203 0a1bc 0a29d 0a381 0a263 0a08d
08054 09103 0805d 06020 07009 0a3c7 0a307 080b8 091f1 0a22c 0a045 0a003 0a11d 0a1c5 0a34d 0a01d
09000 0a3b9 0a0dd 0a181 0a10d 0a0b9 0a1cd 0a394 0a1bd 0a194 0a38d 0a158 0a3bd 0a0c1 0a3dd 0a0f8
090d1 09091 0a099 0a2f8 0a023 0a071 0a2d3 0a391 07049 0a231 0a107 0a261 0a223 08018 0a205 0a2c1
0a1d7 0a0f0 0a2c5 0a300 0a3d1 0a3a8 0a21d 0b500 0a005 0a358 0a2f9 0a1a8 0a2b9 0a28d 0702f 06024
""".split()]
LONGEST = 11
LARGEST = 0x20000
# How the ID of a browser player starts.
MARK = b'c0d2eb'


def _by_first_bits():
    table = [None] * (1 << LONGEST)
    for byte, code in enumerate(CODES):
        length, bits = code >> 12, code & 0xfff
        for rest in range(1 << (LONGEST - length)):
            table[bits | rest << length] = byte, length
    return table


FIRST_BITS = _by_first_bits()


def unpack(data):
    """Undo the game's compression. Stops where the packet ends."""
    out = bytearray()
    bit, end = 0, len(data) * 8
    while bit < end and len(out) < LARGEST:
        at = bit >> 3
        entry = FIRST_BITS[int.from_bytes(data[at:at + 3], 'little') >> (bit & 7) & (1 << LONGEST) - 1]
        if entry is None or bit + entry[1] > end:
            break
        out.append(entry[0])
        bit += entry[1]
    return bytes(out)


def pack(data):
    bits = size = 0
    for byte in data:
        bits |= (CODES[byte] & 0xfff) << size
        size += CODES[byte] >> 12
    return bits.to_bytes((size + 7) // 8, 'little')


def disguise(data, challenge, sequence, command):
    """The game's exclusive-or over a server message. Applied twice it is undone."""
    key = (challenge ^ sequence) & 255
    out = bytearray(data)
    for i in range(len(out)):
        key ^= command[i % len(command)] << (i & 1) & 255
        out[i] ^= key
    return bytes(out)


def connect_info(packet):
    """The settings in a player's connection request, in order, or None when it is not a proper one."""
    request = re.fullmatch(OOB + br'connect "((?:\\[^\\"\x00-\x1f]+\\[^\\"\x00-\x1f]*)+)"[\x00\r\n]*', packet)
    if not request:
        return None
    parts = request[1].split(b'\\')[1:]
    return [(key.lower(), value) for key, value in zip(parts[::2], parts[1::2])]


def one_value(info, name):
    """A setting that is in the request exactly once, or None."""
    values = [value for key, value in info or () if key == name]
    return values[0] if len(values) == 1 else None


def names_player(packet):
    """Whether a connection request is one that a CoD2x server would accept.

    Those servers refuse a request without a CoD2x version. An Original client
    sends neither that nor an ID, and nothing of its request is looked at.
    """
    text = packet.lower()
    return b'protocol_cod2x' in text or b'cl_hwid2' in text


def _md5(data, state):
    """MD5 with a start of its own, which Python's cannot take."""
    size = (len(data) * 8).to_bytes(8, 'little')
    data += b'\x80' + bytes(-(len(data) + 9) % 64) + size
    for at in range(0, len(data), 64):
        words = [int.from_bytes(data[at + i:at + i + 4], 'little') for i in range(0, 64, 4)]
        a, b, c, d = state
        for i in range(64):
            mix, word = ((b & c | ~b & d, i), (d & b | ~d & c, 5 * i + 1), (b ^ c ^ d, 3 * i + 5), (c ^ (b | ~d), 7 * i))[i // 16]
            mix = (mix + a + int(abs(math.sin(i + 1)) * 2 ** 32) + words[word % 16]) & 0xffffffff
            turn = ((7, 12, 17, 22), (5, 9, 14, 20), (4, 11, 16, 23), (6, 10, 15, 21))[i // 16][i % 4]
            a, b, c, d = d, b + (mix << turn | mix >> 32 - turn) & 0xffffffff, b, c
        state = [old + new & 0xffffffff for old, new in zip(state, (a, b, c, d))]
    return b''.join(part.to_bytes(4, 'little') for part in state)


def key_hash(key):
    """What the game sends to a server for its CD key (Com_CDKeyHashBytes in cdkey_hash.h)."""
    start = [first + 0xb684a3 * times & 0xffffffff for first, times in
             zip((0x67452301, 0xefcdab89, 0x98badcfe, 0x10325476), (11, 71, 37, 97))]
    return _md5(key.upper(), start).hex().encode('ascii')


def asks_to_join(packet):
    """The key's hash in a player's request for a challenge, empty without a proper one. None for any other packet."""
    if not packet.startswith(OOB) or re.split(br'[\x00-\x20]', packet[4:32], maxsplit=1)[0].lower() != b'getchallenge':
        return None
    request = re.fullmatch(OOB + br'getchallenge 0 "([0-9a-f]{32})"[\x00\r\n]*', packet)
    return request[1] if request else b''


def ban_number(player):
    """The number by which a match of the original game bans a browser player, never 0. It belongs to the key, as the ID does."""
    return int(player[6:14], 16) & 0x7fffffff or 1


def answer_with(answer, number):
    """The key server's yes with this number in place of its own. Anything else stays as it is."""
    allowed = re.fullmatch(br'(\xff{4}ipAuthorize -?[0-9]{1,10} accept)(?:\s+("[^"]*"|[^\s"]+)(?:\s+("[^"]*"|[^\s"]+)(.*))?)?[\s\x00]*',
                           answer, re.S | re.I)
    if not allowed:
        return answer
    return b'%s %s %d%s' % (allowed[1], allowed[2] or b'KEY_IS_GOOD', number, allowed[4] or b'')


def shown_key(authorization):
    """The CD key in a player's authorization packet, or None.

    The packet names the key by its hash as well. With the hash of somebody else's key it is none of the game's own:
    the key server would mix up the two players.
    """
    request = re.fullmatch(OOB + br'getKeyAuthorize [01] ([0-9A-Za-z]{16}) PB ([0-9a-f]{32})[\x00\r\n]*', authorization)
    return request[1].upper() if request and request[2] == key_hash(request[1]) else None


def player_id(authorization):
    """The ID that belongs to the CD key in a player's authorization packet, or None.

    It starts with a mark, so a server can tell a browser player from a
    computer's own ID. The game computes the same (src/web/cod2x_player_identity.c).
    """
    key = shown_key(authorization)
    if not key:
        return None
    # Never change this text after the first release: every player would get another ID, and every
    # ban made by it would be void. src/web/cod2x_player_identity.c has the same.
    digest = hashlib.sha256(b'browser player identity 1\n' + key).hexdigest()
    return MARK + digest[:26].encode('ascii')


def web_download(packet, challenge, file):
    """The web address and size a server names for `file`, or None.

    A server that sends players to a web address says so in a message to that
    player. It is disguised with the player's challenge and their last request,
    which was `download <file>`.
    """
    if len(packet) < 9 or packet.startswith(OOB) or packet[3] & 0x80:
        return None
    sequence = int.from_bytes(packet[:4], 'little')
    message = unpack(disguise(packet[8:], challenge, sequence, b'download ' + file))
    named = re.search(br'\x05\xff\xff([Hh][Tt][Tt][Pp][Ss]?://[!-~]{1,1000})\x00(.{4})[\x00\x01]\x00\x00\x00', message, re.S)
    if not named:
        return None
    size = int.from_bytes(named[2], 'little', signed=True)
    return (named[1].decode('ascii'), size) if size > 0 else None
