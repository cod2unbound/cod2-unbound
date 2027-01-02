"""Read local vehicle parameters without extracting files or loading mods."""
import math
import re
import zipfile

VEHICLE = re.compile(r'vehicles/([a-z0-9_-]{1,63})')
DAMAGE = ('bulletDamage', 'armorPiercingDamage', 'grenadeDamage',
          'projectileDamage', 'projectileSplashDamage')


def definitions(members):
    latest = {}
    for path in sorted({path for path, _ in members.values()}):
        with zipfile.ZipFile(path) as archive:
            for key, (owner, info) in members.items():
                match = VEHICLE.fullmatch(key)
                if owner != path or not match:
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
                values = [float(data[key]) for key in ('maxSpeed', 'accel', 'rotRate',
                        'turretHorizSpanLeft', 'turretHorizSpanRight', 'turretVertSpanUp',
                        'turretVertSpanDown', 'turretRotRate')]
                if any(not math.isfinite(x) or not 0 <= x <= 10000 for x in values):
                    raise ValueError('invalid vehicle parameter')
                name = match[1]
                weapon = data.get('turretWeapon') or '-'
                if not re.fullmatch(r'[a-zA-Z0-9_-]{1,63}', weapon):
                    raise ValueError('invalid vehicle weapon')
                audio = [data.get(key) or '-' for key in ('lowIdleSnd', 'highIdleSnd',
                         'lowEngineSnd', 'highEngineSnd', 'turretSpinSnd', 'turretStopSnd')]
                if any(not re.fullmatch(r'[a-zA-Z0-9_-]{1,63}', alias) for alias in audio):
                    raise ValueError('invalid vehicle sound')
                scale = float(data['texureScrollScale']) if data.get('texureScroll') == '1' else 0
                shift = float(data.get('engineSndSpeed') or 0)
                if not 0 <= scale <= 10000 or not 0 <= shift <= 10000:
                    raise ValueError('invalid vehicle motion')
                row = ' '.join(['vehicle', name, kind, *(f'{x:.9g}' for x in values), weapon])
                motor = ' '.join(['motor', name, f'{scale:.9g}', f'{shift:.9g}', *audio])
                allowed = [data.get(key, '1') for key in DAMAGE]
                if any(value not in ('0', '1') for value in allowed):
                    raise ValueError('invalid vehicle damage flag')
                protection = ' '.join(['protection', name, *allowed])
                damage = float(data.get('collisionDamage') or 0)
                speed = float(data.get('collisionSpeed') or 0)
                if not 0 <= damage <= 1000000 or not 0 <= speed <= 10000:
                    raise ValueError('invalid vehicle impact')
                impact = f'impact {name} {damage:.9g} {speed:.9g}'
                travel = float(data.get('suspensionTravel') or 0)
                if not 0 <= travel <= 10000:
                    raise ValueError('invalid vehicle suspension')
                suspension = f'suspension {name} {travel:.9g}'
                latest[name] = '\n'.join((row, motor, protection, impact, suspension))
    return ''.join(line + '\n' for line in latest.values()).encode('ascii') + mounts(members)


def mounts(members):
    rows = []
    for path in sorted({path for path, _ in members.values()}):
        with zipfile.ZipFile(path) as archive:
            for name, (owner, info) in members.items():
                if path != owner or not re.fullmatch(r'weapons/sp/[a-z0-9_-]{1,47}', name):
                    continue
                if info.file_size > 8201:
                    raise ValueError('oversized weapon')
                fields = archive.read(info).decode('latin1').split('\\')
                data = dict(zip(fields[1::2], fields[2::2]))
                if data.get('weaponClass') != 'turret' and '_turret' not in name:
                    continue
                alias = data.get('fireSound') or data.get('loopFireSound') or '-'
                if not re.fullmatch(r'[a-zA-Z0-9_-]{1,63}', alias):
                    raise ValueError('invalid mount sound')
                defaults = dict(leftArc=45, rightArc=45, topArc=40, bottomArc=40,
                                maxHorTurnSpeed=90, maxRange=0, fireTime=.1, damage=20,
                                playerDamage=data.get('damage') or 10)
                values = [float(data.get(k) or v) for k, v in defaults.items()]
                if not all(math.isfinite(x) and 0 <= x <= 1000000 for x in values):
                    raise ValueError('invalid mount parameter')
                if not values[5]:
                    values[5] = float(data.get('minDamageRange') or data.get('enemyCrosshairRange') or 4096)
                flash = (data.get('worldFlashEffect') or '-').lower()
                if flash != '-' and not re.fullmatch(r'fx/[a-z_0-9/]{1,55}\.efx', flash):
                    raise ValueError('invalid mount flash')
                rows.append(' '.join(['mount', name[11:], alias, *(f'{x:.9g}' for x in values), flash]))
    return ''.join(line + '\n' for line in rows).encode('ascii')
