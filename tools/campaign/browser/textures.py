"""Small color tiles for the offline map view, using the installed mip chain."""
from contextlib import ExitStack
import re
import struct
import zipfile


def color_name(material):
    # Material32 and MaterialTextureDef32 in r_material_disk.h use file offsets.
    if len(material) < 68:
        return None
    count, start = struct.unpack_from('<H6xI', material, 52)
    if start + 12*count > len(material):
        return None
    for i in range(count):
        key, image = struct.unpack_from('<I4xI', material, start + 12*i)
        if material[key:key+9] == b'colorMap\0':
            end = material.find(b'\0', image)
            if end > image:
                return 'images/' + material[image:end].decode('latin1').lower() + '.iwi'
    return None


def rgb565(value):
    return ((value >> 11)*255//31, ((value >> 5) & 63)*255//63, (value & 31)*255//31)


def tile(stream):
    header = stream.read(28)
    if len(header) != 28 or header[:4] != b'IWi\x05' or header[4] not in (11, 12, 13):
        return None
    fmt, flags, w, h, depth = struct.unpack_from('<BBHHH', header, 4)
    if depth != 1 or not w or not h or max(w,h) > 8192 or flags & 4:
        return None
    stride = 8 if fmt == 11 else 16
    # Image_LoadDxtc stores the smallest level first. Read only through
    # the chosen mip. Keep cutout alpha, omit detail and specular maps.
    level = 0 if flags & 2 else (max(w,h)-1).bit_length()
    for shift in range(level, -1, -1):
        width, height = max(1,w >> shift), max(1,h >> shift)
        if max(width,height) > 64:
            return None
        size = ((width+3)//4)*((height+3)//4)*stride
        blocks = stream.read(size)
        if len(blocks) != size:
            return None
        if not shift or max(width,height) >= 64:
            break
    pixels = bytearray(width*height*4)
    for offset in range(0, size, stride):
        x0 = (offset//stride % ((width+3)//4))*4
        y0 = (offset//stride // ((width+3)//4))*4
        a, b, indices = struct.unpack_from('<HHI', blocks, offset+stride-8)
        x, y = rgb565(a), rgb565(b)
        if fmt == 11 and a <= b:
            colors = (x, y, tuple((s+t)//2 for s,t in zip(x,y)), (0,0,0))
        else:
            colors = (x, y, tuple((2*s+t)//3 for s,t in zip(x,y)), tuple((s+2*t)//3 for s,t in zip(x,y)))
        if fmt == 13:
            left, right = blocks[offset:offset+2]
            steps = 7 if left > right else 5
            alpha = [left,right] + [((steps-i)*left + i*right)//steps for i in range(1,steps)] + [0,255]
            bits = int.from_bytes(blocks[offset+2:offset+8],'little')
        for k in range(16):
            u,v = x0+k%4, y0+k//4
            if u >= width or v >= height:
                continue
            j = (indices >> (2*k)) & 3
            if fmt == 13:
                opacity = alpha[(bits >> (3*k)) & 7]
            elif fmt == 12:
                opacity = 17*((blocks[offset+k//2] >> (4*(k%2))) & 15)
            else:
                opacity = 0 if a <= b and j == 3 else 255
            pos = (v*width+u)*4
            pixels[pos:pos+4] = bytes((*colors[j],opacity))
    if width == height == 64:
        return pixels
    return b''.join(pixels[i:i+4] for y in range(64) for x in range(64)
                    for i in [4*((y*height//64)*width+x*width//64)])


def cutout(pixels, state):
    # The alpha channel may be a material parameter rather than opacity.
    # Respect the test mode selected by the original render state.
    if state & 0x800:
        mask = b'\xff'*4096
    else:
        mode = state & 0x3000
        mask = bytes(255 if (a > 0 if mode == 0x1000 else a < 128 if mode == 0x2000 else a >= 128)
                     else 0 for a in pixels[3::4])
    result = bytearray(pixels)
    result[3::4] = mask
    return result


def atlas(bsp, archives):
    length, offset = struct.unpack_from('<II',bsp,8)
    if length % 72 or not 0 < length <= 1024*72 or offset+length > len(bsp):
        raise ValueError('Invalid map materials.')
    names = [bsp[i:i+64].split(b'\0')[0].decode('latin1').lower()
             for i in range(offset,offset+length,72)]
    with ExitStack() as stack:
        index = {}
        for path in sorted(archives):
            if not re.fullmatch(r'iw_\d\d\.iwd',path.name.lower()):
                continue
            archive = stack.enter_context(zipfile.ZipFile(path))
            for info in archive.infolist():
                key = info.filename.lower().replace('\\','/')
                if key.startswith(('materials/', 'images/')):
                    index[key] = archive, info
        tiles = {}
        result = bytearray()
        for name in names:
            image, state = None, 0x800
            if 'materials/'+name in index:
                archive, info = index['materials/'+name]
                if info.file_size < 1024*1024:
                    material = archive.read(info)
                    image = color_name(material)
                    if image:
                        state = struct.unpack_from('<I',material,44)[0]
            if image and image not in tiles and image in index:
                archive, info = index[image]
                with archive.open(info) as stream:
                    tiles[image] = tile(stream)
            pixels = tiles.get(image)
            result += cutout(pixels,state) if pixels else bytes((164,161,152,255))*4096
    return result
