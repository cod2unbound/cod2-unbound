"""Read local sound metadata for the offline VM. Never unpack media."""
import csv
import io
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
