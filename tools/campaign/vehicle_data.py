"""Read local vehicle parameters without extracting files or loading mods."""
import math
import re
import zipfile


def definitions(members):
    latest = {}
    for path in sorted({path for path, _ in members.values()}):
        with zipfile.ZipFile(path) as archive:
            for info in archive.infolist():
                match = re.fullmatch(r'vehicles/([a-z0-9_-]{1,63})', info.filename.lower())
                if not match:
                    continue
                if info.file_size > 65536:
                    raise ValueError('oversized vehicle definition')
                fields = archive.read(info).decode('ascii').split('\\')
                if fields[0] != 'VEHICLEFILE' or len(fields) % 2 != 1:
                    raise ValueError('invalid vehicle format')
                data = dict(zip(fields[1::2], fields[2::2]))
                kind = data['type'].replace(' ', '_')
                if not re.fullmatch(r'[a-zA-Z0-9_]{1,31}', kind):
                    raise ValueError('invalid vehicle type')
                values = [float(data[key]) for key in ('maxSpeed', 'accel', 'rotRate')]
                if any(not math.isfinite(x) or not 0 <= x <= 10000 for x in values):
                    raise ValueError('invalid vehicle parameter')
                name = match[1]
                latest[name] = ' '.join(['vehicle', name, kind, *(f'{x:.9g}' for x in values)])
    return ''.join(line + '\n' for line in latest.values()).encode('ascii')
