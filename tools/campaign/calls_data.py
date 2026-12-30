"""Read local sound metadata for the offline VM. Never unpack media."""
import csv
import io
import math
import re
import struct
import zipfile


def duration(stream, size):
    """Round PCM duration up to a simulation boundary, reading only the header."""
    header = stream.read(12)
    if header[:4] != b'RIFF' or header[8:] != b'WAVE':
        return 0
    rate = 0
    while stream.tell() < 65536:
        chunk = stream.read(8)
        if len(chunk) != 8:
            break
        kind, length = struct.unpack('<4sI', chunk)
        if length > size - stream.tell():
            break
        if kind == b'data':
            return (length*20 + rate-1)//rate if rate else 0
        if length > 65536:
            break
        data = stream.read(length + (length & 1))
        if kind == b'fmt ' and len(data) >= 16 and data[:2] == b'\x01\0':
            rate, = struct.unpack_from('<I', data, 8)
    return 0


def sound_bank(members):
    banks = {}
    paths = sorted({path for key, (path, _) in members.items() if key.startswith('soundaliases/')})
    if not paths:
        return b''
    for path in paths:
        with zipfile.ZipFile(path) as archive:
            for key, (owner, info) in members.items():
                if owner != path or not key.startswith('soundaliases/'):
                    continue
                if info.file_size > 16 << 20:
                    raise ValueError('oversized sound alias table')
                columns = None
                with archive.open(info) as raw:
                    for row in csv.reader(io.TextIOWrapper(raw, 'latin1', newline='')):
                        if not row or not row[0] or row[0].startswith('#'):
                            continue
                        if columns is None:
                            columns = [field.lower() for field in row]
                            continue
                        entry = dict(zip(columns, row))
                        name = entry.get('name', '').strip().lower()
                        if not re.fullmatch(r'[a-z0-9_./-]{1,127}', name):
                            continue
                        spec = ' '.join(entry.get('loadspec', '').lower().split())
                        if not re.fullmatch(r'[!a-z0-9_ -]{0,480}', spec):
                            raise ValueError('invalid sound loadspec')
                        wave = entry.get('file', '').lower().replace('\\', '/')
                        banks.setdefault(spec, {}).setdefault(name, 'sound/'+wave)
    wanted = {wave for bank in banks.values() for wave in bank.values() if wave.endswith('.wav')}
    lengths = {}
    # Use one installed language, preferring the native client's default.
    localized = {}
    for path in sorted(paths[0].parent.glob('localized_*.iwd')):
        match = re.fullmatch(r'localized_([a-z]+)_iw\d\d.iwd', path.name)
        if match:
            localized.setdefault(match[1], []).append(path)
    locale = 'english' if 'english' in localized else min(localized, default='')
    numbered = sorted(paths[0].parent.glob('iw_[0-9][0-9].iwd'))
    for path in numbered + localized.get(locale, []):
        with zipfile.ZipFile(path) as archive:
            for info in archive.infolist():
                key = info.filename.lower().replace('\\', '/')
                if key in wanted:
                    with archive.open(info) as stream:
                        lengths[key] = duration(stream, info.file_size)
    rows = []
    for spec, bank in banks.items():
        rows.append(f'bank {spec}\n')
        rows.extend(f'alias {name} {lengths.get(wave, 0)}\n' for name, wave in bank.items())
    return ''.join(rows).encode('ascii')


def camera_keys(data, pos, frames, simple, bones):
    """Expand the view and feet joints without retaining unrelated bone data."""
    def channel(fmt, zero):
        nonlocal pos
        count, = struct.unpack_from('<H', data, pos)
        pos += 2
        if not count:
            return [zero]*frames
        if count > frames:
            raise ValueError('bad camera key count')
        indices = list(range(count))
        if 1 < count < frames:
            width = 1 if frames <= 256 else 2
            indices = list(struct.unpack_from('<'+('B' if width == 1 else 'H')*count, data, pos))
            pos += width*count
            if indices[0] or indices[-1] != frames-1 or sorted(set(indices)) != indices:
                raise ValueError('bad camera key order')
        values = []
        for _ in indices:
            v = struct.unpack_from('<'+fmt, data, pos)
            pos += struct.calcsize('<'+fmt)
            if fmt != 'fff':
                x, y, z = (0, 0, *v) if fmt == 'h' else v
                v = (x, y, z, math.sqrt(max(0, 32767**2-x*x-y*y-z*z)))
                if values and sum(a*b for a, b in zip(values[-1], v)) < 0:
                    v = tuple(-a for a in v)
            values.append(v)
        if count == 1:
            return values*frames
        result = []
        for i, (a, b) in enumerate(zip(indices, indices[1:])):
            for t in range(a, b):
                result.append(tuple(x+(y-x)*(t-a)/(b-a) for x, y in zip(values[i], values[i+1])))
        return result+values[-1:]

    if not 1 <= frames <= 4096:
        raise ValueError('invalid camera length')
    tracks = []
    for i in range(bones):
        q = channel('h' if simple & (1 << i) else 'hhh', (0., 0., 0., 1.))
        t = channel('fff', (0., 0., 0.))
        tracks.append((q, t))
    rows = []
    for i in range(frames):
        q = tracks[-2][0][i]
        values = (*(v/math.hypot(*q) for v in q), *tracks[-2][1][i], *tracks[-1][1][i])
        rows.append(' '.join(f'{v:.9g}' for v in values))
    return ('camera '+str(frames)+'\n'+'\n'.join(rows)+'\n').encode('ascii')


def animation_notes(member, bones, frames, cameras=None):
    """Read version 14 notes after the optional root tracks, without decoding poses."""
    if bones > 128:
        raise ValueError('too many animation bones')
    data = member.read((16 << 20)+1)
    if len(data) > 16 << 20:
        raise ValueError('oversized animation')
    width = (bones+7)//8
    pos = 2*width
    names = []
    for _ in range(bones):
        end = data.index(0, pos)
        names.append(data[pos:end].lower())
        pos = end+1
    # Some clips carry the origin separately in the root delta.
    # Rotation flags index the joints actually present in this stream.
    view = [b'tag_view_cam', b'tag_guy_feet']
    if cameras is not None and names in (view, [b'tag_origin']+view):
        cameras.append(camera_keys(data, pos, frames, data[width], bones))
    for bone in range(bones):
        simple = data[width+bone//8] & (1 << (bone % 8))
        for stride in (2 if simple else 6, 12):
            if pos+2 > len(data):
                raise ValueError('short animation channel')
            count, = struct.unpack_from('<H', data, pos)
            pos += 2+count*stride
            if 1 < count < frames:
                pos += count*(1 if frames <= 256 else 2)
    if pos >= len(data) or data[pos] == 255:
        raise ValueError('invalid animation event count')
    count = data[pos]
    pos += 1
    result = []
    for _ in range(count):
        end = data.index(0, pos)
        if end+3 > len(data) or end-pos > 255:
            raise ValueError('invalid animation event')
        tick, = struct.unpack_from('<H', data, end+1)
        if tick >= frames:
            raise ValueError('animation event beyond duration')
        result.append(data[pos:end+3])
        pos = end+3
    return bytes([count])+b''.join(result)


def rumble_bank(members, read):
    """Send only definitions used by the campaign script resolver."""
    rows = []
    for name in ('damage_light', 'damage_heavy', 'tank_rumble', 'artillery_quake'):
        key = 'rumble/'+name
        if key not in members:
            continue
        parts = read(members[key], 4096).decode('ascii').split('\\')
        if parts[0] != 'RUMBLE' or len(parts) % 2 != 1:
            raise ValueError('bad rumble definition')
        data = dict(zip(parts[1::2], parts[2::2]))
        ms = float(data['duration'])*1000
        distance = float(data['effectiveDistance'])
        local = int(data['noDistanceFallOff'])
        rows.append(f'rumble {name} {ms:g} {distance:g} {local}\n')
        for side in ('low', 'high'):
            path = data[side+'RumbleFile'].lower()
            if not re.fullmatch(r'[a-z0-9_]+\.rmb', path):
                raise ValueError('invalid rumble channel name')
            fields = read(members['rumble/'+path], 4096).decode('ascii').split()
            if len(fields) < 2 or fields[0] != 'RUMBLEGRAPHFILE' or len(fields) != 2+2*int(fields[1]):
                raise ValueError('invalid rumble curve')
            rows.append(f'{int(fields[1])}\n')
            for x, y in zip(fields[2::2], fields[3::2]):
                rows.append(f'{float(x):.9g} {float(y):.9g}\n')
    return ''.join(rows).encode('ascii')


def sight_profiles(members):
    """Sample the opacity and size curves of sight-blocking particle groups."""
    def scalar(block, key, default):
        line = re.search(r'(?im)^\s*'+key+r'[ \t]+([^\r\n]+)', block)
        if not line:
            return default
        values = list(map(float, line[1].split()))
        return sum(values)/len(values)

    def curve(block, key):
        data = re.search(r'(?i)\b'+key+r'\s*\{([^}]*)\}', block)
        raw = data and re.search(r'(?i)curve\s*\[([^]]*)\]', data[1])
        if not raw:
            raise ValueError('missing sight curve')
        scale = scalar(data[1], 'scale', 1)
        values = list(map(float, raw[1].split()))
        points = []
        for x, y in zip(values[::2], values[1::2]):
            if points and x <= points[-1][0]:
                continue
            points.append((x, y*scale))
            if x == 1:
                break
        if not points or points[0][0] != 0 or points[-1][0] != 1:
            raise ValueError('incomplete sight curve')
        for index in range(17):
            t = index/16
            for (a, v), (b, w) in zip(points, points[1:]):
                if t <= b:
                    yield v+(w-v)*(t-a)/(b-a)
                    break

    groups, runners = {}, []
    for path in sorted({p for k, (p, _) in members.items() if k.startswith('fx/')}):
        with zipfile.ZipFile(path) as archive:
            for name, (owner, info) in members.items():
                if owner != path or not re.fullmatch(r'fx/[a-z0-9_/-]{1,120}\.efx', name):
                    continue
                if info.file_size > 1 << 20:
                    raise ValueError('oversized effect')
                source = archive.read(info).decode('latin1')
                effect = name[3:-4]
                for runner in re.findall(r'(?ims)^fxrunner\s*\{(.*?)^\}', source):
                    for block in re.findall(r'(?i)\bplayfx\s*\[([^]]*)\]', runner):
                        for child in re.findall(r'(?im)^\s*/?fx/([a-z0-9_/-]+)(?:\.efx)?\s*$', block):
                            runners.append((effect, child.lower(), scalar(runner, 'delay', 0)))
                for group in re.findall(r'(?ims)^particle\s*\{(.*?)^\}', source):
                    if not re.search(r'(?i)\bblocksSight\b', group):
                        continue
                    life, delay = scalar(group, 'life', 0), scalar(group, 'delay', 0)
                    samples = ''.join(f'{radius:.8g} {alpha:.8g}\n'
                                      for radius, alpha in zip(curve(group, 'size'), curve(group, 'alpha')))
                    groups.setdefault(effect, []).append((delay, life, samples))
    # Projectile effects run the actual smoke as a child. Expand one
    # direct level only, so cycles and unrelated runners cannot recurse.
    rows = [f'sight {name} {delay:g} {life:g}\n{samples}'
            for name, particles in groups.items() for delay, life, samples in particles]
    for parent, child, start in runners:
        for delay, life, samples in groups.get(child, ()):
            rows.append(f'sight {parent} {start+delay:g} {life:g}\n{samples}')
    return ''.join(rows).encode('ascii')


def shock_bank(members, read):
    fields = ('screenBlendTime', 'screenBlendFadeTime', 'viewKickPeriod', 'viewKickRadius',
              'viewKickFadeTime', 'sound', 'soundFadeInTime', 'soundFadeOutTime',
              'soundDryLevel', 'soundWetLevel', 'mouse', 'mouse_sensitivityscale', 'mouse_fadeTime')
    rows = []
    for path in sorted(members):
        match = re.fullmatch(r'shock/([a-z0-9_]{1,63})\.shock', path)
        if not match:
            continue
        data = read(members[path], 65536).decode('latin1')
        profile = dict(re.findall(r'(?im)^\s*cg_shock_(\w+)\s+"([^"]*)"', data))
        profile = {k.lower(): v for k, v in profile.items()}
        room = profile.get('soundroomtype', 'generic')
        if not re.fullmatch(r'[a-zA-Z0-9_]{1,63}', room):
            raise ValueError('bad shock environment')
        values = [float(profile.get(key.lower(), 0)) for key in fields]
        rows.append(f'shock {match[1]} {room} ' + ' '.join(f'{v:.8g}' for v in values)+'\n')
    return ''.join(rows).encode('ascii')
