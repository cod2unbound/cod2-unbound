"""Embed the launcher's square RGBA mark without a runtime image library."""
from pathlib import Path
import struct
import sys
import zlib


def paeth(a, b, c):
    p = a + b - c
    return min((a, b, c), key=lambda x: abs(p - x))


def read_mark(path):
    with path.open("rb") as png:
        if png.read(8) != b"\x89PNG\r\n\x1a\n":
            raise ValueError("Expected a PNG mark")
        compressed = bytearray()
        while True:
            length, kind = struct.unpack(">I4s", png.read(8))
            data = png.read(length)
            if zlib.crc32(kind + data) != int.from_bytes(png.read(4), "big"):
                raise ValueError("Damaged PNG chunk")
            if kind == b"IHDR":
                size, height, *format_bytes = struct.unpack(">IIBBBBB", data)
                if size != height or format_bytes != [8, 6, 0, 0, 0]:
                    raise ValueError("Expected a square, non-interlaced RGBA8 mark")
            if kind == b"IDAT":
                compressed.extend(data)
            if kind == b"IEND":
                break

    stride = size * 4
    rows = zlib.decompress(compressed)
    if len(rows) != size * (stride + 1):
        raise ValueError("Wrong number of PNG pixels")
    pixels = bytearray()
    above = bytearray(stride)
    for start in range(0, len(rows), stride + 1):
        method = rows[start]
        row = bytearray(rows[start + 1:start + 1 + stride])
        for i, value in enumerate(row):
            left = row[i - 4] if i >= 4 else 0
            up = above[i]
            corner = above[i - 4] if i >= 4 else 0
            if method == 4:
                prediction = paeth(left, up, corner)
            else:
                prediction = (0, left, up, (left + up) // 2)[method]
            row[i] = (value + prediction) & 255
        pixels.extend(row)
        above = row
    return size, pixels


if __name__ == "__main__":
    size, pixels = read_mark(Path(sys.argv[1]))
    with Path(sys.argv[2]).open("w", encoding="ascii") as output:
        print(f"#define SP_ICON_SIZE {size}", file=output)
        print("static unsigned char spIconPixels[] = {", file=output)
        for start in range(0, len(pixels), 32):
            print(",".join(map(str, pixels[start:start + 32])) + ",", file=output)
        print("};", file=output)
