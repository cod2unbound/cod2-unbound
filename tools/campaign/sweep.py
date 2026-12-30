"""Run the isolated map and script probes on local stock archives, without extraction."""
import argparse
from collections import Counter
from contextlib import ExitStack, contextmanager
import json
import math
from pathlib import Path
import re
import struct
import subprocess
import sys
import zipfile
import vehicle_data
import calls_data

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT))
from tools.game_data import require_archives

MAP = re.compile(r'maps/([a-z0-9_-]+)\.d3dbsp')
SCRIPT = re.compile(r'[a-z0-9_/-]+\.gsc')
NONCODE = re.compile(rb'//[^\n]*|/\*.*?\*/|"(?:[^"\\]|\\.)*"', re.S)
INCLUDE = re.compile(rb'#include\s+([\w/\\]+)', re.I)
FUNCTION = re.compile(rb'\b(\w+)\s*\([\w,\s]*\)\s*\{')
MIB = 1024 * 1024


def catalogue(archives):
    """Later numbered patches win. Never search mod folders or loose files."""
    members = {}
    for path in sorted(archives):
        if not re.fullmatch(r'iw_\d\d\.iwd', path.name.lower()):
            continue
        with zipfile.ZipFile(path) as archive:
            for info in archive.infolist():
                key = info.filename.lower().replace('\\', '/')
                if key.startswith('soundaliases/') and not key.endswith('.csv'):
                    continue
                if MAP.fullmatch(key) or SCRIPT.fullmatch(key) or vehicle_data.VEHICLE.fullmatch(key) or key == 'radiant/keys.txt' or key.startswith(('soundaliases/', 'rumble/', 'fx/', 'shock/', 'xmodel/', 'xmodelparts/', 'weapons/sp/', 'xanim/')):
                    members[key] = path, info
    return members


@contextmanager
def member_reader():
    """Keep each archive directory open only for this batch of small reads."""
    with ExitStack() as stack:
        archives = {}

        def read(item, limit):
            path, info = item
            if info.file_size > limit:
                raise ValueError('oversized member')
            if path not in archives:
                archives[path] = stack.enter_context(zipfile.ZipFile(path))
            return archives[path].read(info)

        yield read


def read_member(item, limit):
    with member_reader() as read:
        return read(item, limit)


def script_input(sources):
    # The compiler asks its native resolver before linking imported GSC
    # functions. Reserve those names so the real linker can resolve them.
    code = {name: NONCODE.sub(b' ', src).lower() for name, src in sources.items()}
    defined = {name: set(FUNCTION.findall(text)) for name, text in code.items()}
    symbols, external = set(), set()
    for name, text in code.items():
        local = defined[name].copy()
        for path in INCLUDE.findall(text):
            exported = defined.get(path.decode().replace('\\', '/') + '.gsc', set())
            symbols.update(exported)
            local.update(exported)
        # Native lookup is cached across files. A script-local helper can
        # share a name with a native used in a different source file.
        external.update(set(re.findall(rb'(?<![:\w])(\w+)\s*\(', text)) - local)
    symbols -= external
    parts = [b'symbol ' + name + b'\n' for name in sorted(symbols)]
    for name, source in sources.items():
        parts.extend([f'file {name} {len(source)}\n'.encode(), source])
    return b''.join(parts) + b'end\n'


def bind_pose(data, roots, index):
    """Compose the tag's parent chain, starting at an identity root."""
    result = [(1., 0., 0.), (0., 1., 0.), (0., 0., 1.), (0., 0., 0.)]
    while index >= roots:
        parent, tx, ty, tz, a, b, c = struct.unpack_from('<B3f3h', data, 6 + 19*(index-roots))
        if parent >= index:
            raise ValueError('invalid model hierarchy')
        w = round(math.sqrt(max(0, 32767**2-a*a-b*b-c*c)))
        x, y, z, w = (v / math.hypot(a, b, c, w) for v in (a, b, c, w))
        rows = ((1-2*(y*y+z*z), 2*(x*y-z*w), 2*(x*z+y*w)),
                (2*(x*y+z*w), 1-2*(x*x+z*z), 2*(y*z-x*w)),
                (2*(x*z-y*w), 2*(y*z+x*w), 1-2*(x*x+y*y)))
        result = [tuple(sum(r*s for r, s in zip(row, point)) + (t if i == 3 else 0)
                        for row, t in zip(rows, (tx, ty, tz))) for i, point in enumerate(result)]
        index = parent
    return ' '.join(f'{v:.9g}' for point in result for v in point).encode()


def root_start(member, frames):
    """Read both endpoints of a version 14 root-motion track."""
    def endpoints(fmt):
        count, = struct.unpack('<H', member.read(2))
        if not count:
            return [(0.,) * len(fmt)] * 2
        if 1 < count < frames:
            member.read(count * (1 if frames <= 256 else 2))
        size = struct.calcsize('<'+fmt)
        values = member.read(count*size)
        return (struct.unpack_from('<'+fmt, values, i) for i in (0, (count-1)*size))
    rotations = tuple(endpoints('h'))
    points = endpoints('fff')
    result = []
    for (z,), point in zip(rotations, points):
        result.extend((*point, math.degrees(2*math.asin(max(-1., z/32767)))))
    return result


def model_tags(members):
    """Match the first model LOD to its named attachment points, without extraction."""
    parts, models, clips = {}, {}, []
    for path in sorted({path for path, _ in members.values()}):
        with zipfile.ZipFile(path) as archive:
            for name, (owner, info) in members.items():
                if path != owner or info.is_dir():
                    continue
                if re.fullmatch(r'xanim/[a-z0-9_-]{1,120}', name) and info.file_size >= 9:
                    with archive.open(info) as member:
                        version, count, bones, flags, rate = struct.unpack('<HHHBh', member.read(9))
                        delta = root_start(member, count+(flags & 1)) if version == 14 and (flags & 2) else (0,0,0,0)
                        if version == 14 and count and rate > 0:
                            cameras = []
                            notes = calls_data.animation_notes(member, bones, count+(flags & 1), cameras)
                    if version == 14 and count and rate > 0:
                        frames = count - 1 + (flags & 1)
                        start = ' '.join(f'{v:.9g}' for v in delta)
                        clips.append(f'clip {name[6:]} {frames} {rate} {flags & 1} {start}\n'.encode())
                        clips.extend(cameras)
                        clips.append(f'notes {len(notes)}\n'.encode() + notes)
                elif name.startswith('xmodel/'):
                    with archive.open(info) as member:
                        header = member.read(128)
                    if header[:2] == b'\x14\0' and b'\0' in header[31:]:
                        models[name] = header[31:].split(b'\0', 1)[0].lower()
                elif name.startswith('xmodelparts/') and 6 <= info.file_size < MIB:
                    buf = archive.read(info)
                    version, children, roots = struct.unpack_from('<HHH', buf)
                    if version != 20 or children + roots > 127:
                        continue
                    names = buf[6 + 19*children:].split(b'\0', children + roots)
                    if len(names) == children + roots + 1:
                        # Script attachments also name animated bones such as
                        # hatches and ramps. The VM accepts one token per name.
                        parts[name[12:].encode()] = [
                            tag.lower() + b' ' + bind_pose(buf, roots, i)
                            for i, tag in enumerate(names[:-1]) if re.fullmatch(rb'[a-zA-Z0-9_.-]{1,127}', tag)
                        ]
    return b''.join(clips) + b''.join(b'tag ' + name.encode() + b' ' + tag + b'\n'
                    for name, lod in models.items() for tag in parts.get(lod, []))


def weapon_input(members):
    """Pass only the inventory limits. The client loads the actual weapon definitions."""
    with member_reader() as read:
        return weapon_rows(members, read)


def weapon_rows(members, read):
    rows = []
    for key in sorted(members):
        if not re.fullmatch(r'weapons/sp/[a-z0-9_-]{1,47}', key):
            continue
        data = read(members[key], 8201).split(b'\\')
        if data[0] != b'WEAPONFILE':
            raise ValueError('bad weapon header')
        fields = dict(zip(data[1::2], data[2::2]))
        kind = {b'Frag Grenade': 2, b'Smoke Grenade': 3}.get(fields.get(b'offhandClass'),
                1 if fields.get(b'weaponSlot') == b'primary' else 4)
        counts = [int(fields.get(k) or 0) for k in (b'clipSize', b'maxAmmo', b'startAmmo')]
        if any(n < 0 or n > 65535 for n in counts):
            raise ValueError('invalid weapon limits')
        name = key.split('/')[-1]
        rows.append(f'weapon {name} {kind} {counts[0]} {counts[1]} {counts[2]}\n'.encode())
        keys = (b'damage', b'minDamage', b'maxDamageRange', b'minDamageRange', b'hipSpreadStandMin')
        values = ' '.join(f'{float(fields.get(k) or 0):.9g}' for k in keys)
        rows.append(f'ballistics {name} {values}\n'.encode())
        model = fields.get(b'worldModel', b'')
        if re.fullmatch(rb'xmodel/[a-zA-Z0-9_-]{1,96}', model):
            rows.append(b'gun ' + name.encode() + b' ' + model + b'\n')
        projectile = fields.get(b'projectileModel', b'')
        if re.fullmatch(rb'xmodel/[a-zA-Z0-9_-]{1,96}', projectile):
            rows.append(b'projectile ' + name.encode() + b' ' + projectile + b'\n')
        sound = fields.get(b'fireSound', b'')
        if re.fullmatch(rb'[a-zA-Z0-9_-]{1,63}', sound):
            rows.append(b'shot ' + name.encode() + b' ' + sound + b'\n')
        fight, maximum = (float(fields.get(k) or 0) for k in (b'fightDist', b'maxDist'))
        rows.append(f'range {name} {fight} {maximum}\n'.encode())
    return b''.join(rows)


def load_scripts(members, combat=False):
    sources = {}
    total = 0
    paths = sorted({path for name, (path, _) in members.items() if SCRIPT.fullmatch(name)})
    for path in paths:
        with zipfile.ZipFile(path) as archive:
            for name, (owner, info) in members.items():
                if path != owner or not SCRIPT.fullmatch(name) or '/mp/' in name:
                    continue
                total += info.file_size
                if total > 32*MIB or info.file_size > 4*MIB:
                    raise ValueError('script catalogue too large')
                sources[name] = archive.read(info)
    if combat:
        sources["campaign/fight.gsc"] = Path(__file__).with_name("fight.gsc").read_bytes()
    fields = []
    if 'radiant/keys.txt' in members:
        raw = read_member(members['radiant/keys.txt'], MIB)
        for kind, field in re.findall(rb'(?mi)^\s*(string|float|int|vector)\s+(\w+)', NONCODE.sub(b' ', raw)):
            fields.append(b'field ' + kind.lower() + b' ' + field.lower() + b'\n')
    with member_reader() as read:
        shock = calls_data.shock_bank(members, read)
        rumble = calls_data.rumble_bank(members, read)
        weapons = weapon_rows(members, read)
    return b''.join((shock, calls_data.sight_profiles(members), rumble, calls_data.sound_bank(members),
                     vehicle_data.definitions(members), weapons, model_tags(members),
                     b''.join(fields), script_input(sources)))


def entity_text(data):
    if len(data) < 320 or data[:8] != b'IBSP\x04\0\0\0':
        raise ValueError('invalid BSP header')
    size, offset = struct.unpack_from('<ii', data, 8 + 37*8)
    if size < 0 or offset < 320 or offset + size > len(data):
        raise ValueError('invalid entity lump')
    return data[offset:offset+size]


def entity_input(data):
    parts = []
    for body in re.findall(rb'\{([^{}]*)\}', entity_text(data)):
        for key, value in re.findall(rb'"([^"]+)"\s*"([^"]*)"', body):
            if b'\0' in key + value:
                raise ValueError('NUL in entity field')
            parts.extend((key, b'\0', value, b'\0'))
        parts.append(b'\0')
    blob = b''.join(parts)
    return f'entities {len(blob)}\n'.encode() + blob


def map_info(data):
    classes = Counter()
    starts = []
    for body in re.findall(rb'\{([^{}]*)\}', entity_text(data)):
        fields = dict(re.findall(rb'"([^"]+)"\s*"([^"]*)"', body))
        kind = fields.get(b'classname', b'').lower()
        classes[kind] += 1
        if kind == b'info_player_start':
            xyz = fields.get(b'origin', b'').split()
            angles = fields.get(b'angles', b'').split()
            yaw = angles[1] if len(angles) == 3 else fields.get(b'angle', b'0')
            if len(xyz) == 3:
                starts.append([float(v) for v in [*xyz, yaw]])
    counts = {prefix: sum(n for k, n in classes.items() if k.startswith(prefix.encode()))
              for prefix in ('actor_', 'node_', 'script_vehicle', 'misc_turret', 'trigger_')}
    counts['starts'] = len(starts)
    return counts, starts


def mp_bindings():
    """Name overlap only. Even a matching MP callback may need a new contract."""
    result = set()
    for unit in ('g_scr_main_mp', 'g_client_script_cmd_mp', 'g_hudelem_mp', 'g_scr_mover_mp'):
        text = (ROOT / 'src/PC/game_mp' / (unit + '.c')).read_text()
        for name, kind in re.findall(r'\{\s*"([\w]+)",\s*\(Builtin(Function|Method)\)', text):
            result.add(f'{kind} {name}'.lower())
    return result


def run_script(exe, name, payload, bsp=None, ticks=None, timeline=False):
    if timeline:
        payload = b'timeline\n' + payload
    if ticks is not None:
        payload = f'sweep {ticks}\n'.encode() + payload
    command = [exe, 'maps/' + name]
    if bsp is not None:
        command = [exe, str(len(bsp)), '0', '0', '0', '0', 'script:maps/' + name]
        payload = bsp + payload
    result = subprocess.run(command, input=payload, capture_output=True, timeout=30)
    lines = result.stdout.decode('ascii', 'replace').splitlines()
    needs = sorted({line[6:] for line in lines if line.startswith('needs ')})
    stops = [line for line in lines if line.startswith(('failed ', 'stopped ', 'waiting', 'returned'))]
    def metric(prefix, default=None):
        return next((s[len(prefix):] for s in lines if s.startswith(prefix)), default)
    spawn = metric('spawn ', 'unknown 0 0 0').split()
    report = dict(movie=metric('movie '), transition=metric('transition '), objective=metric('objective '),
                sounds=sum(s.startswith('sound ') for s in lines),
                shaders=sum(s.startswith('shader ') for s in lines), opening=metric('opening ', ''), spawn=spawn[0], starts=int(spawn[1]), target_links=int(spawn[2]),
                triggers=int(spawn[3]), first_wait=metric('wait '), tick=int(metric('tick ', 0)),
                resources=int(metric('resources ', 0)), compiled='compiled' in lines, files=sum(s.startswith('loaded ') for s in lines),
                requests=needs, blocked=[s[8:] for s in lines if s.startswith('blocked ')],
                missing=[s[8:] for s in lines if s.startswith('missing ')],
                result=stops[-1] if stops else f'process exit {result.returncode}', exit=result.returncode)

    if timeline:
        report['timeline'] = [s[9:] for s in lines if s.startswith('timeline ')]
    return report


def run_map(exe, data, start, route):
    args = [exe, str(len(data)), *map(str, start), route]
    if route == 'interactive':
        print('Move with W A S D, turn with J L, quit with Q. Press Return after a command.', flush=True)
        with subprocess.Popen(args, stdin=subprocess.PIPE) as child:
            try:
                child.stdin.write(data)
                child.stdin.flush()
                for line in sys.stdin:
                    keys = re.sub('[^wasdjlq]', '', line.lower())
                    child.stdin.write(keys.encode())
                    child.stdin.flush()
                    if 'q' in keys:
                        break
            finally:
                child.stdin.close()
            return {'exit': child.wait(timeout=30)}
    result = subprocess.run(args, input=data, capture_output=True, timeout=30)
    if result.returncode:
        return {'exit': result.returncode, 'error': result.stderr.decode('ascii', 'replace')[:200]}
    return dict(json.loads(result.stdout), exit=0)


def inspect(build, name, member, payload, route, ticks=None, timeline=False):
    row = {'name': name, 'presentation': name.startswith(('movie_', 'slideshow_'))}
    try:
        data = read_member(member, 192*MIB)
        row['script'] = run_script(build/'campaign_map', name, entity_input(data) + payload, data, ticks, timeline)
    except (ValueError, zipfile.BadZipFile, OSError) as exc:
        row['script'] = {'exit': 2, 'result': str(exc)}
        row['map'] = {'exit': 2, 'error': str(exc)}
        return row
    except subprocess.TimeoutExpired:
        row['script'] = {'exit': 124, 'result': 'timeout'}
    stop = row['script']['result']
    if stop.startswith('stopped '):
        stop = 'VM stopped at unavailable ' + stop[8:]
    print(f'{name}: {stop}', file=sys.stderr, flush=True)
    try:
        row['entities'], starts = map_info(data)
        if not starts:
            raise ValueError('no player start')
        row['map'] = run_map(build/'campaign_map', data, starts[0], route)
    except subprocess.TimeoutExpired:
        row['map'] = {'exit': 124, 'error': 'timeout'}
    except (ValueError, zipfile.BadZipFile, OSError) as exc:
        row['map'] = {'exit': 2, 'error': str(exc)}
    return row


def passed(row):
    """Movement requires a grounded before/after pair, not just a successful load."""
    scene, script = row['map'], row['script']
    return (not scene['exit'] and not script['exit'] and script['compiled'] and
            script['result'].startswith(('stopped ', 'waiting', 'returned')) and
            scene['grounded'] and scene['steps'] > 0 and scene['distance'] > 0 and
            min(scene['pixels']) > 0 and scene['frames'][0] != scene['frames'][1])


def live_through(script, ticks):
    return (not script['exit'] and script['compiled'] and script['tick'] == ticks and
            script['result'] in ('waiting', 'returned') and not script['blocked'])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--build', type=Path, required=True)
    parser.add_argument('--data', type=Path, required=True, help='Game folder containing main/')
    parser.add_argument('--map', help='One map basename. Default: every single-player BSP')
    control = parser.add_mutually_exclusive_group()
    control.add_argument('--check', action='store_true', help='Require stand, walk, draw and VM entry')
    parser.add_argument('--ticks', type=int, help='Observe exactly this many ticks, including idle waits')
    parser.add_argument('--timeline', action='store_true', help='Record the ordered events and script clock at each tick')
    parser.add_argument('--require-live', action='store_true', help='Reject any stopped thread through --ticks')
    parser.add_argument('--require-wait', action='store_true', help='Fail if any script has no observed suspension')
    parser.add_argument('--expect', type=int, help='Fail if the installed map count differs')
    control.add_argument('--route', help='Sequence of wasd (walk) and jl (turn)')
    control.add_argument('--walk', action='store_true', help='Interactive terminal view of one map')
    args = parser.parse_args()
    if args.ticks is not None and not 1 <= args.ticks <= 72000:
        parser.error('use 1 to 72000 ticks')
    if args.timeline and args.ticks is None:
        parser.error('--timeline needs --ticks')
    if args.require_live and args.ticks is None:
        parser.error('--require-live needs --ticks')
    if args.walk and not args.map:
        parser.error('--walk needs --map')
    if args.route is not None and not re.fullmatch('[wasdjl]{0,1024}', args.route):
        parser.error('use up to 1024 movement commands')
    route = 'interactive' if args.walk else 'auto' if args.route is None else args.route
    members = catalogue(require_archives(args.data/'main'))
    maps = {m[1]: item for path, item in members.items() if (m := MAP.fullmatch(path))}
    if not maps or (args.map and args.map not in maps):
        parser.error('campaign map not found in stock archives')
    payload = load_scripts(members)
    mp = mp_bindings()
    bad = args.expect is not None and len(maps) != args.expect
    if bad:
        print(f'Found {len(maps)} campaign maps, expected {args.expect}', file=sys.stderr)
    for name in sorted(maps) if not args.map else [args.map]:
        row = inspect(args.build.resolve(), name, maps[name], payload, route, args.ticks, args.timeline)
        script = row['script']
        if args.timeline and len(script.get('timeline', [])) != args.ticks:
            print(f'{name}: incomplete timeline', file=sys.stderr)
            bad = True
        requests = set(script.pop('requests', []))
        script['mp_name_matches'] = sorted(requests & mp)
        script['unmatched'] = sorted(requests - mp)
        if args.check and row.get('entities') and not row['map']['exit']:
            if not row['map']['starts_checked'] == row['entities']['starts'] == script.get('starts'):
                print(f'{name}: player start count mismatch', file=sys.stderr)
                bad = True
        if args.require_live and not live_through(script, args.ticks):
            print(f"{name}: live check failed at tick {script.get('tick')}, "
                  f"{len(script.get('blocked', []))} stopped children", file=sys.stderr)
            bad = True
        if args.require_wait and not script.get('first_wait'):
            print(f'{name}: no VM wait observed', file=sys.stderr)
            bad = True
        if args.check and not passed(row):
            print(f'{name}: check failed', file=sys.stderr)
            bad = True
        print(json.dumps(row, sort_keys=True), flush=True)
        bad |= bool(row['map']['exit'] or row['script']['exit'])
    return int(bad)


if __name__ == '__main__':
    sys.exit(main())
