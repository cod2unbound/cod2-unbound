#!/usr/bin/env python3
"""Run a local campaign stage with its scripts in the native client."""
import argparse
from contextlib import ExitStack
import json
import math
import re
import os
from pathlib import Path
import stat
import shutil
import subprocess
import sys
import tempfile
import zipfile

# Installed launchers use isolated mode. Only this package supplies helpers.
if sys.flags.isolated:
    sys.path.insert(0, str(Path(__file__).resolve().parent))

import calls_data
import sweep
import vehicle_window
import progress
import window


def catalogue(game, stage, loadout=False):
    members = sweep.catalogue(sweep.require_archives(game/'main'))
    bsp = sweep.read_member(members[f'maps/{stage}.d3dbsp'], 192*sweep.MIB)
    if loadout:
        # Keep the stock mission check independent from the throw fixture.
        script = b"""
            main() {
                p = level.player;
                p giveweapon("mosin_nagant");
                p giveweapon("rgd-33russianfrag");
                p giveweapon("smoke_grenade_russian");
                p switchtoweapon("mosin_nagant");
                p waittill("grenade_fire");
                p waittill("grenade_fire");
                p waittill("grenade_exploded");
            }
        """
        return (sweep.entity_input(bsp) + calls_data.sight_profiles(members) + sweep.weapon_input(members) +
                sweep.script_input({'maps/moscow.gsc': script}))
    return sweep.entity_input(bsp) + sweep.load_scripts(members, combat=True)


def drive_seed(text):
    seed = int(text)
    if not 0 <= seed <= 0xffffffff:
        raise ValueError('expected an unsigned 32-bit seed')
    return seed


def training_input(lines):
    rows = []
    last = 1242
    frames = 0
    for number, line in enumerate(lines, 1):
        if not line.strip() or line.lstrip().startswith('#'):
            continue
        try:
            tick, dx, dy, keys = line.split()
            t, x, y = int(tick), int(dx), int(dy)
        except ValueError as exc:
            raise ValueError(f'expected tick dx dy keys on line {number}') from exc
        if not (last < t <= 30000 and abs(x) <= 3600 and abs(y) <= 1800 and
                1 <= len(keys) <= 16 and set(keys) <= set('.wasdxczefqrgh1234ynbvjlp')):
            raise ValueError(f'invalid training input on line {number}')
        rows.append(f'{t} {x} {y} {keys};')
        if len(rows) > 1024:
            raise ValueError('too many training inputs')
        frames += 'p' in keys
        last = t
    if not rows:
        raise ValueError('empty training trace')
    return ''.join(rows), frames


def drive_route(lines):
    """Bounded player waypoints and timed views. No script or console input."""
    result = []
    sight = 0
    trigger = ''
    for n, line in enumerate(lines, 1):
        words = line.partition('#')[0].split()
        if not words:
            continue
        slot = ticks = 0
        radius = 14
        x = y = z = 0
        view = ''
        try:
            if len(words) == {'via': 5, 'go': 8, 'path': 7, 'compass': 4}.get(words[0]):
                yaw, pitch = map(float, words[-2:])
                words = words[:-2]
                if not (abs(yaw) <= 360 and abs(pitch) <= 85):
                    raise ValueError
                if words[0] in ('go', 'via') and set(words[-1]) & set('wasd'):
                    raise ValueError
                view = f'^{yaw} {pitch} '
            if words[0] == 'fire':
                _, mode = words
                if mode not in ('auto', 'tap'):
                    raise ValueError
                trigger = '!' if mode == 'auto' else ''
                continue
            if words[0] == 'sight':
                _, height = words
                if height == 'face':
                    sight = height
                    continue
                sight = int(height)
                if not 0 <= sight <= 72:
                    raise ValueError
                continue
            if words[0] == 'via':
                _, number, keys = words
                slot = int(number)
                if not 1 <= slot <= 65535:
                    raise ValueError
            elif words[0] in ('go', 'path'):
                if words[0] == 'path':
                    _, a, b, c, r = words
                    keys = '.'
                else:
                    _, a, b, c, r, keys = words
                x, y, z, radius = map(float, (a, b, c, r))
                if not 1 <= radius <= 256:
                    raise ValueError
                if words[0] == 'path':
                    radius = -radius
            elif words[0] == 'compass':
                _, until = words
                ticks, radius, keys = 0 if until == 'plant' else int(until), 0, '.'
                if until != 'plant' and not 1 <= ticks <= 72000:
                    raise ValueError
            elif words[0] == 'move':
                _, length, yaw, keys = words
                ticks, x, z = int(length), float(yaw), -1
                if (not 1 <= ticks <= 72000 or abs(x) > 360 or
                        set(keys) - set('wasdxcz') or not set(keys).intersection('wasd')):
                    raise ValueError
            elif words[0] in ('look', 'watch'):
                if words[0] == 'watch':
                    _, length, pitch, keys = words
                    z = 1  # Use a compass bearing in place of fixed yaw.
                else:
                    _, length, yaw, pitch, keys = words
                    x = float(yaw)
                ticks, y = int(length), float(pitch)
                if not (1 <= ticks <= 72000 and abs(x) <= 360 and abs(y) <= 85):
                    raise ValueError
            elif words[0] == 'aim':
                _, length, a, b, c, keys = words
                ticks, radius = int(length), -1
                x, y, z = map(float, (a, b, c))
                if not 1 <= ticks <= 72000:
                    raise ValueError
            else:
                raise ValueError
            allowed = '.wasdxczegqrh12bvjl' + ('f' if words[0] in ('look', 'aim') else '')
            if (not all(math.isfinite(v) and abs(v) <= 1e6 for v in (x, y, z))
                    or not 1 <= len(keys) <= 8 or set(keys) - set(allowed) or keys.count('f') > 1
                    or len(result) >= 1024):
                raise ValueError
        except ValueError as exc:
            raise ValueError(f'invalid drive instruction on line {n}') from exc
        prefix = f'@{sight} ' if sight else ''
        result.append(f'{trigger}{prefix}{view}{slot} {ticks} {x} {y} {z} {radius} {keys};')
    return ''.join(result)


def session_input(env, routes, stage, tick, limit):
    """Only choose controls after the profile has chosen the stage."""
    for key in ('COD2_CAMPAIGN_TRAINING', 'COD2_CAMPAIGN_ROUTE', 'COD2_CAMPAIGN_DRIVE'):
        env.pop(key, None)
    if stage.startswith(('movie_', 'slideshow_')):
        return
    env['COD2_CAMPAIGN_DRIVE'] = str(limit)
    if stage == 'credits':
        return
    suffix = f'-{tick}' if tick else ''
    with (routes/f'{stage}{suffix}.route').open(encoding='ascii') as lines:
        env['COD2_CAMPAIGN_ROUTE'] = drive_route(lines)
    if stage == 'moscow' and not tick:
        with (routes/'moscow.training').open(encoding='ascii') as lines:
            env['COD2_CAMPAIGN_TRAINING'], _ = training_input(lines)


def preferences(path):
    """Import a few scalar settings. Never execute commands from a profile."""
    settings = {}
    if path is None:
        return settings
    bounds = {'sensitivity': (.01, 100), 'm_pitch': (-1, 1),
              'm_yaw': (-1, 1), 'snd_volume': (0, 1)}
    with path.open('rb') as stream:
        data = stream.read(1024*1024+1)
    if len(data) > 1024*1024:
        raise ValueError('Choose a configuration file no larger than 1 MB.')
    for line in data.decode('latin1').splitlines():
        match = re.fullmatch(r'\s*seta?\s+(\w+)\s+(?:"([^"]*)"|([^\s"]+))\s*(?://.*)?', line, re.I)
        if not match:
            continue
        key = match[1].lower()
        value = match[2] if match[2] is not None else match[3]
        if key in bounds:
            if not re.fullmatch(r'[-+]?(?:[0-9]+(?:\.[0-9]*)?|\.[0-9]+)', value):
                continue
            lower, upper = bounds[key]
            if not lower <= float(value) <= upper:
                continue
            value = str(float(value))
        elif key in ('r_fullscreen', 'cg_subtitles'):
            if value not in ('0', '1'):
                continue
        elif key == 'r_mode':
            mode = re.fullmatch(r'([0-9]{3,4})[xX]([0-9]{3,4})', value)
            if not mode or not (640 <= int(mode[1]) <= 7680 and 480 <= int(mode[2]) <= 4320):
                continue
            value = value.lower()
        else:
            continue
        settings['COD2_CAMPAIGN_' + key.upper()] = value
    return settings


def window_options(profile, stage=None):
    """Import one complete window record, or publish a changed one between missions."""
    path = (stage or profile)/'options'
    try:
        # Options are data, never a path or a command from a config file.
        if not stat.S_ISREG(path.lstat().st_mode):
            raise ValueError('Choose a regular campaign options file.')
        with path.open('rb') as stream:
            data = stream.read(513)
        fields = data.decode('ascii').split()
        reduced = None
        if len(fields) == 26 and fields[0] == '2' and fields[-1] in ('0', '1'):
            reduced = fields.pop()
            fields[0] = '1'
        if (len(data) > 512 or len(fields) != 25 or fields[0] != '1' or
                fields[4] not in ('0', '1') or
                not all(re.fullmatch(r'-?[0-9]+(?:[.][0-9]+)?', v) for v in fields[1:4]) or
                not all(re.fullmatch(r'-?[0-9]{1,3}', v) for v in fields[5:])):
            raise ValueError('Invalid campaign options.')
        sensitivity, pitch, volume = map(float, fields[1:4])
        keys = [int(item) for item in fields[5:]]
        if (not .01 <= sensitivity <= 100 or not -1 <= pitch <= 1 or not 0 <= volume <= 1 or
                len(set(keys)) != len(keys) or
                any(not (-5 <= k <= -1 or 4 <= k < 512 and k != 41) for k in keys)):
            raise ValueError('Invalid campaign control or setting.')
    except FileNotFoundError:
        return {}
    except ValueError:
        if stage:
            raise
        print('Ignoring invalid campaign options.', file=sys.stderr)
        return {}
    if stage:
        out = tempfile.NamedTemporaryFile(dir=profile, delete=False)
        try:
            with out:
                out.write(data)
                out.flush()
                os.fsync(out.fileno())
            os.replace(out.name, profile/'options')
        finally:
            Path(out.name).unlink(missing_ok=True)
    options = dict(COD2_CAMPAIGN_SENSITIVITY=fields[1], COD2_CAMPAIGN_M_PITCH=fields[2],
                   COD2_CAMPAIGN_SND_VOLUME=fields[3], COD2_CAMPAIGN_CG_SUBTITLES=fields[4],
                   COD2_CAMPAIGN_KEYS=' '.join(map(str, keys)))
    if reduced is not None:
        options['COD2_CAMPAIGN_REDUCED'] = reduced
    return options


def run_client(cmd, home, payload, env, **options):
    (home/'.cod2').mkdir()
    (home/'.cod2/preferences').write_text('codkey=000000000000000086D3\n')
    print('Campaign output', home, file=sys.stderr, flush=True)
    return subprocess.run(cmd, input=payload, cwd=home, env=env, **options)


def client_paths_fit(game, output):
    # Account for the generated run name before a launcher choice can
    # replace the active save. Windows maps the two roots to short aliases.
    home = output/'campaign-XXXXXXXX'
    if sys.platform == 'win32':
        return (all(len(path.drive) == 2 and path.drive[1] == ':' for path in (game, home))
                and len(str(output/'window-profile/slot-4').encode('utf-16-le')) <= 2*980
                and len(str(game).encode('utf-16-le')) < 2*32767)
    return all(len(os.fsencode(path)) < 160 for path in (game, home))


def launcher_status(game, client, workers, profile):
    """Report one bounded object. Never send paths or diagnostics to the UI."""
    try:
        try:
            if not all(stat.S_ISREG((game/'main'/f'iw_{number:02}.iwd').stat().st_mode)
                       for number in range(16)):
                return dict(version=1, state='missing')
        except (FileNotFoundError, NotADirectoryError):
            return dict(version=1, state='missing')
        suffix = '.exe' if sys.platform == 'win32' else ''
        binaries = [client, workers/('campaign_menu'+suffix), workers/('campaign_progress'+suffix)]
        if not all(path.is_file() and os.access(path, os.X_OK) for path in binaries):
            return dict(version=1, state='unavailable')
        stock = progress.stock(game)
        words = window.menu_words(game)
        if profile.is_symlink():
            return dict(version=1, state='damaged')
        campaign = window.Campaign(workers, profile, stock)
    except (FileExistsError, NotADirectoryError):
        # A file may occupy the profile path or one of its parents.
        return dict(version=1, state='damaged')
    except (OSError, KeyError, ValueError, zipfile.BadZipFile, StopIteration, subprocess.TimeoutExpired):
        return dict(version=1, state='unavailable')
    try:
        return campaign.launcher_status(words)
    except (OSError, subprocess.TimeoutExpired):
        return dict(version=1, state='unavailable')
    except (KeyError, ValueError):
        return dict(version=1, state='damaged')


def lock_profile(stack, profile):
    """Keep the same lock across the gaps between native clients."""
    profile.mkdir(mode=0o700, parents=True, exist_ok=True)
    file = profile/'playing.lock'
    if file.is_symlink():
        raise ValueError('Choose a private campaign profile.')
    handle = stack.enter_context(file.open('a+b'))
    handle.seek(0)
    try:
        if sys.platform == 'win32':
            import msvcrt
            msvcrt.locking(handle.fileno(), msvcrt.LK_NBLCK, 1)
        else:
            import fcntl
            fcntl.flock(handle, fcntl.LOCK_EX | fcntl.LOCK_NB)
    except (BlockingIOError, PermissionError):
        return False
    return True


def main():
    with ExitStack() as stack:
        return play(stack)


def play(stack):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--config', type=Path, help='Read display, mouse, volume and subtitle settings from a local cfg')
    parser.add_argument('--skill', type=int, choices=range(4), help='Starting difficulty, 0 to 3')
    parser.add_argument('--map', help='Start a stage directly, outside menu progress')
    parser.add_argument('--check-profile', action='store_true', help='Check a new private campaign and its checkpoint silently')
    parser.add_argument('--session', type=Path, help='Check menu handoffs with a directory of private routes')
    parser.add_argument('--campaign', choices=('status', 'continue', 'new', 'select'),
                        help='Read launcher progress or start a campaign choice')
    parser.add_argument('--replace', type=int, help='Confirmed checkpoint revision when starting over')
    parser.add_argument('--mission', type=int, choices=range(27), help='Installed mission button, starting at zero')
    parser.add_argument('--menu', action='store_true', help='Start at the campaign menu')
    parser.add_argument('--workers', type=Path, help='Headless build with the menu and progress workers')
    parser.add_argument('--client', type=Path, required=True, help='Native campaign executable')
    parser.add_argument('--data', type=Path, required=True, help='Local game folder')
    parser.add_argument('--check', action='store_true', help='Walk a fixed route silently and save two pictures')
    parser.add_argument('--skip', action='store_true', help='Exercise skipping a briefing in check mode')
    parser.add_argument('--output', type=Path, required=True, help='Private output directory')
    parser.add_argument('--drive', type=int, metavar='TICKS', help='React to live combat until this tick')
    parser.add_argument('--drive-seed', type=drive_seed, help='Repeat client randomness during a drive')
    parser.add_argument('--play-errors', action='store_true', help='Use normal script error handling in a check')
    parser.add_argument('--protect-squad', action='store_true', help='Keep allies safe from combat during a drive')
    drawing = parser.add_mutually_exclusive_group()
    drawing.add_argument('--sparse', action='store_true', help='Draw only capture frames during a drive')
    drawing.add_argument('--headless', action='store_true', help='Drive without a window or screenshots')
    parser.add_argument('--route', type=Path, help='Optional waypoints for --drive')
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument('--record', action='store_true', help='Save the Moscow check as a sequence of game frames')
    mode.add_argument('--loadout', action='store_true', help='Use a separate grenade test script on the Moscow map')
    mode.add_argument('--training', type=Path, help='Continue the Moscow check with a local input trace')
    parser.add_argument('--resume', metavar='RUN', help='Resume a verified checkpoint from a prior run directory under --output')
    mode.add_argument('--vehicle', action='store_true', help='Drive the tank in a separate silent test mission')
    args = parser.parse_args()
    # resolve() turns a mapped Windows drive into a network path. Keep the
    # drive for the client and resolve separately for the containment check.
    game = Path(os.path.abspath(args.data)) if sys.platform == 'win32' else args.data.resolve()
    output = Path(os.path.abspath(args.output)) if sys.platform == 'win32' else args.output.resolve()
    workers = (args.workers or args.client.resolve().parent / 'campaign').resolve()
    if output.resolve().is_relative_to(game.resolve()):
        parser.error('choose a private output folder outside the game')
    if args.campaign:
        if (args.check or args.map or args.menu or args.check_profile or args.session or args.resume or
                args.training or args.skip or args.record or args.loadout or args.vehicle or args.play_errors or
                args.drive is not None or args.drive_seed is not None or args.protect_squad or args.route or
                args.headless or args.sparse or (args.campaign == 'select') != (args.mission is not None) or
                (args.campaign in ('select', 'new')) != (args.skill is not None) or
                (args.replace is not None and args.campaign not in ('select', 'new'))):
            parser.error('use a single launcher action with its mission and difficulty')
        if args.campaign == 'status':
            if not client_paths_fit(game, output):
                print(json.dumps(dict(version=1, state='unavailable')))
                return 0
            profile = output/'window-profile'
            print(json.dumps(launcher_status(game, args.client, workers, profile)))
            return 0
    elif args.mission is not None or args.replace is not None:
        parser.error('--mission and --replace require a campaign action')
    if not client_paths_fit(game, output):
        parser.error('Choose shorter local paths for the game and campaign folders.')
    if args.drive_seed is not None and (not args.check or not args.drive or args.check_profile):
        parser.error('--drive-seed requires --check --drive')
    if args.protect_squad and (not args.check or not args.drive or args.session or args.check_profile):
        parser.error('--protect-squad requires a direct --check --drive run')
    if args.session:
        if (not args.check or args.check_profile or args.resume or args.training or args.route or
                args.loadout or args.skip or args.vehicle or args.record or args.headless or
                (args.map and args.skill is None) or not args.session.is_dir()):
            parser.error('--session needs --check, a route directory and a window. Supply --skill to start anew.')
        args.drive = 72000 if args.drive is None else args.drive
    if args.check_profile:
        args.menu = args.check = True
    if args.menu and (args.map or args.skill is not None or args.resume or args.training or
                      args.loadout or args.skip or args.vehicle or args.record or args.drive is not None):
        parser.error('choose either the campaign menu or a direct stage')
    use_menu = args.campaign or args.session or args.menu or not (
        args.check or args.map or args.resume or args.skill is not None or args.vehicle)
    selected = args.map
    args.map = args.map or 'moscow'
    if (args.route or args.sparse or args.headless) and args.drive is None:
        parser.error('--route, --sparse and --headless require --drive')
    if args.drive is not None and (not args.check or not 1 <= args.drive <= 72000 or args.vehicle
                                   or args.loadout or args.record or
                                   (not args.session and args.map.startswith(('movie_', 'slideshow_')))):
        parser.error('--drive requires --check, a gameplay stage and 1 to 72000 ticks')
    if (args.record or args.loadout or args.training) and not (args.check and args.map == 'moscow'):
        parser.error('recording, loadout and training require --check on moscow')
    if sys.platform == 'darwin' and (not os.environ.get('COD2_MAC_SHADER_CACHE') or
                                     os.environ.get('COD2_MAC_APPROXIMATE_SHADERS')):
        parser.error('prepare the native shader cache first')
    if args.resume and (args.record or args.loadout or args.vehicle):
        parser.error('checkpoint replay needs a gameplay stage')
    if args.resume and args.skill is not None:
        parser.error('the checkpoint already contains the difficulty')
    campaign = None
    extra_frames = 0
    try:
        if args.route:
            with args.route.open(encoding='ascii') as lines:
                route = drive_route(lines)
        if args.training:
            with args.training.open(encoding='ascii') as lines:
                training, extra_frames = training_input(lines)
        if not sweep.MAP.fullmatch(f'maps/{args.map}.d3dbsp'):
            parser.error('invalid map name')
        settings = preferences(args.config)
        stock = None
        if not args.loadout and not args.vehicle:
            stock = progress.stock(game)
        slots = not args.check or bool(args.session and os.getenv('COD2_CAMPAIGN_FAILURE_CHOICE') == 'load')
        if use_menu:
            if args.check_profile:
                args.output.mkdir(parents=True, exist_ok=True)
                profile = Path(tempfile.mkdtemp(prefix='check-', dir=output))
            else:
                profile = output / ('session-profile' if args.session else 'window-profile')
            if profile.is_symlink():
                parser.error('choose a private campaign profile')
            if not args.check and not lock_profile(stack, profile):
                return 28
            campaign = window.Campaign(workers, profile, stock)
            if not args.check:
                settings = {**window_options(profile), **settings}
            if args.campaign:
                args.map, skill = campaign.launcher_choice(args.campaign, args.skill, args.mission, args.replace)
                args.skill = int(skill)
                payload = campaign.manifest(slots=True) + campaign.payload(args.map)
            else:
                payload = campaign.manifest(slots=slots)
        else:
            payload = vehicle_window.fixture(game, args) if args.vehicle else catalogue(game, args.map, args.loadout)
            if stock and not args.map.startswith(('slideshow_', 'movie_')):
                payload = stock[4] + payload
            elif args.resume:
                parser.error('only gameplay stages have a local checkpoint')
    except window.CheckpointChanged:
        return 27
    except (OSError, KeyError, ValueError, subprocess.TimeoutExpired) as exc:
        parser.error(str(exc))
    args.output.mkdir(parents=True, exist_ok=True)
    home = Path(tempfile.mkdtemp(prefix='campaign-', dir=output))
    env = dict(os.environ, HOME=str(home), CFFIXED_USER_HOME=str(home),
               COD2_CAMPAIGN_HOME=str(home), COD2_CAMPAIGN_MAP=args.map,
               COD2X_TEST_SERVICE_URL='http://127.0.0.1:9',
               COD2X_TEST_UPDATER_ADDRESS='127.0.0.1:9',
               COD2X_TEST_UPDATER_URL='http://127.0.0.1:9/api/updater/check')
    for key in ('COD2_CAMPAIGN_KEYS', 'COD2_CAMPAIGN_REDUCED', 'COD2_CAMPAIGN_SLOTS', 'COD2_CAMPAIGN_READ_SLOT',
                'COD2_CAMPAIGN_LOAD_ERROR'):
        env.pop(key, None)
    if campaign and slots:
        env['COD2_CAMPAIGN_SLOTS'] = '1'
    env.update(settings)
    env['COD2_CAMPAIGN_SKILL'] = str(1 if args.skill is None else args.skill)
    cmd = [str(args.client.resolve()), str(game)]
    if args.skip and not (args.check and args.map.startswith(('movie_', 'slideshow_'))):
        parser.error('--skip requires --check and a presentation stage')
    for name in ('COD2_CAMPAIGN_RECORD', 'COD2_CAMPAIGN_LOADOUT', 'COD2_CAMPAIGN_SKIP', 'COD2_CAMPAIGN_TRAINING'):
        env.pop(name, None)
    for key in ('COD2_CAMPAIGN_RESUME', 'COD2_CAMPAIGN_MENU', 'COD2_CAMPAIGN_PROFILE', 'COD2_CAMPAIGN_CREDITS',
                'COD2_CAMPAIGN_SESSION'):
        env.pop(key, None)
    if args.campaign:
        env['COD2_CAMPAIGN_PROFILE'] = str(campaign.home)
    elif campaign:
        env['COD2_CAMPAIGN_MENU'] = '1'
    if args.session:
        choice = 'continue' if args.skill is None else f'new {args.skill}'
        if selected:
            if selected not in campaign.choices:
                parser.error('Choose a mission from the list.')
            choice = f'select {list(campaign.choices).index(selected)} {args.skill}'
        env['COD2_CAMPAIGN_SESSION'] = choice
    if args.resume:
        prior = output / args.resume
        if not re.fullmatch(r'campaign-[a-zA-Z0-9_-]+', args.resume) or prior.is_symlink() or not prior.is_dir():
            parser.error('expected a prior campaign run directory under --output')
        env['COD2_CAMPAIGN_RESUME'] = str(prior)
    vehicle_window.configure(env, args)
    for key in ('COD2_CAMPAIGN_DRIVE', 'COD2_CAMPAIGN_ROUTE', 'COD2_CAMPAIGN_SPARSE', 'COD2_CAMPAIGN_HEADLESS'):
        env.pop(key, None)
    env.pop('COD2_CAMPAIGN_PLAY_ERRORS', None)
    if args.play_errors:
        env['COD2_CAMPAIGN_PLAY_ERRORS'] = '1'
    env.pop('COD2_CAMPAIGN_PROTECT_SQUAD', None)
    env.pop('COD2_CAMPAIGN_DRIVE_SEED', None)
    if args.drive_seed is not None:
        env['COD2_CAMPAIGN_DRIVE_SEED'] = str(args.drive_seed)
    if args.protect_squad:
        env['COD2_CAMPAIGN_PROTECT_SQUAD'] = '1'
    if args.drive:
        env['COD2_CAMPAIGN_DRIVE'] = str(args.drive)
        if args.sparse:
            env['COD2_CAMPAIGN_SPARSE'] = '1'
        if args.headless:
            env.update(COD2_CAMPAIGN_HEADLESS='1', SDL_VIDEODRIVER='dummy')
        if args.route:
            env['COD2_CAMPAIGN_ROUTE'] = route
    if args.training:
        env['COD2_CAMPAIGN_TRAINING'] = training
    if args.record:
        env['COD2_CAMPAIGN_RECORD'] = '1'
    if args.loadout:
        env['COD2_CAMPAIGN_LOADOUT'] = '1'
    if args.skip:
        env['COD2_CAMPAIGN_SKIP'] = '1'
    if args.check:
        env.update(SDL_AUDIODRIVER='dummy', COD2_SETUP_NONINTERACTIVE='1', COD2_CRASH_NOPOPUP='1')
        cmd.append('--check')
    if args.check_profile:
        env.pop('COD2_CAMPAIGN_MENU')

        def launch(stage, skill):
            folder = Path(tempfile.mkdtemp(prefix='stage-', dir=home))
            local = dict(env, HOME=str(folder), CFFIXED_USER_HOME=str(folder), COD2_CAMPAIGN_HOME=str(folder),
                         COD2_CAMPAIGN_MAP=stage, COD2_CAMPAIGN_SKILL=skill)
            if campaign.credits:
                local.update(COD2_CAMPAIGN_CREDITS='1', COD2_CAMPAIGN_DRIVE='150')
            else:
                local['COD2_CAMPAIGN_PROFILE'] = str(campaign.home)
            # Only the disposable profile check exercises the real slot
            # writer and carries changed controls between client processes.
            local['COD2_CAMPAIGN_SLOTS'] = '1'
            if campaign.loading:
                local['COD2_CAMPAIGN_READ_SLOT'] = str(campaign.loading)
                local.update(window_options(campaign.home))
            data = campaign.manifest(slots=True) + campaign.payload(stage)
            result = run_client(cmd, folder, data, local, stdout=subprocess.PIPE,
                                stderr=subprocess.STDOUT, timeout=180)
            text = result.stdout.decode('utf8', 'replace')
            print(text, file=sys.stderr, flush=True)
            if result.returncode:
                raise ValueError(f'{stage} stopped with exit code {result.returncode}.')
            changed = window_options(campaign.home, folder)
            subtitle = 'COD2_CAMPAIGN_CG_SUBTITLES'
            if changed and changed[subtitle] == local.get(subtitle, '1'):
                raise ValueError('The subtitle change did not reach the profile.')
            if campaign.loading and f'Campaign saved controls checked, subtitles {local.get(subtitle)}' not in text:
                raise ValueError('The new client did not restore the subtitle setting.')
            return text

        try:
            window.check_profile(campaign, launch)
        except (OSError, KeyError, ValueError, subprocess.TimeoutExpired) as exc:
            parser.error(str(exc))
        return 0
    deaths = 0
    while True:
        rc = run_client(cmd, home, payload, env).returncode
        clean_handoff = campaign and not args.check and rc in (20, 21, 22, 23, 24)
        if campaign and not args.check and rc in (0, 20, 21, 22, 23, 24):
            try:
                env.update(window_options(campaign.home, home))
            except (OSError, ValueError) as exc:
                clean_handoff = False
                print(f'Could not save campaign options. {exc}', file=sys.stderr)
        if args.session and env.get('COD2_CAMPAIGN_SESSION') == 'finished':
            if rc != 25:
                parser.error('Could not verify the menu after credits.')
            print('PASS campaign through credits')
            return 0
        # A failed managed replay leaves Continue intact. Offer the other saves.
        env.pop('COD2_CAMPAIGN_LOAD_ERROR', None)
        if campaign:
            if rc == 26 and not args.check and 'COD2_CAMPAIGN_PROFILE' in env:
                env['COD2_CAMPAIGN_LOAD_ERROR'] = '1'
                rc = 22
            campaign.loading = None
            env.pop('COD2_CAMPAIGN_READ_SLOT', None)
        if (args.check and not args.session) or rc not in (20, 21, 22, 23, 24):
            if args.session and not rc:
                parser.error('Campaign check stopped without a transition.')
            break
        if campaign:
            try:
                # A selection from the opening menu is not a failed attempt.
                if args.session and 'COD2_CAMPAIGN_PROFILE' in env and rc in (20, 23, 24):
                    deaths += 1
                    if deaths > 3:
                        parser.error('Three retries exhausted.')
                if rc == 24:
                    launch = campaign.choose((home/'selection').read_text(encoding='ascii').strip())
                elif rc == 22:
                    launch = None
                elif rc == 21:
                    target, skill = (home/'next-stage').read_text(encoding='ascii').split()
                    launch = campaign.advance(env['COD2_CAMPAIGN_MAP'], target, skill)
                    deaths = 0
                elif campaign.credits:
                    launch = ('credits', '1')
                else:
                    launch = campaign.choose('restart' if rc == 23 else 'continue')
                for key in ('COD2_CAMPAIGN_MENU', 'COD2_CAMPAIGN_PROFILE', 'COD2_CAMPAIGN_CREDITS'):
                    env.pop(key, None)
                if launch:
                    stage, skill = launch
                    if args.session:
                        status = campaign.profile()
                        tick = int(status[0].split()[-1])
                        unlocked = [s.split()[1] for s in status[1:] if s.split()[2] == '1']
                        print('Session', status[0], 'unlocked', *unlocked, file=sys.stderr, flush=True)
                        if rc == 21 and tick:
                            parser.error('A checkpoint survived the stage change.')
                        session_input(env, args.session, stage, tick, args.drive)
                    env.update(COD2_CAMPAIGN_MAP=stage, COD2_CAMPAIGN_SKILL=skill)
                    if campaign.credits:
                        env['COD2_CAMPAIGN_CREDITS'] = '1'
                    else:
                        env['COD2_CAMPAIGN_PROFILE'] = str(campaign.home)
                    if campaign.loading:
                        env['COD2_CAMPAIGN_READ_SLOT'] = str(campaign.loading)
                    payload = campaign.manifest(slots=slots) + campaign.payload(stage)
                else:
                    if args.session:
                        if rc != 21 or campaign.profile()[0].split()[1::2] != ['credits', '1']:
                            parser.error('Campaign returned before credits ended.')
                        env['COD2_CAMPAIGN_SESSION'] = 'finished'
                        env.pop('COD2_CAMPAIGN_DRIVE', None)
                    env['COD2_CAMPAIGN_MENU'] = '1'
                    payload = campaign.manifest(slots=slots)
            except (OSError, KeyError, ValueError, subprocess.TimeoutExpired) as exc:
                parser.error(str(exc))
        elif rc == 23:
            env.pop('COD2_CAMPAIGN_RESUME', None)
        elif rc == 20:
            # A second death before another save must still use the
            # checkpoint we started from. With no save, replay the opening.
            if (home/'campaign-local/current.sp').is_file():
                env['COD2_CAMPAIGN_RESUME'] = str(home)
        elif rc != 21:
            return 0 if rc == 22 else 1
        else:
            stage, skill = (home/'next-stage').read_text(encoding='ascii').split()
            if stage not in {s.name for s in stock[3]} or skill not in ('0', '1', '2', '3'):
                parser.error('invalid campaign transition')
            env.pop('COD2_CAMPAIGN_RESUME', None)
            env.update(COD2_CAMPAIGN_MAP=stage, COD2_CAMPAIGN_SKILL=skill)
            payload = catalogue(game, stage)
            if not stage.startswith(('movie_', 'slideshow_')):
                payload = stock[4] + payload
        previous = home
        home = Path(tempfile.mkdtemp(prefix='campaign-', dir=output))
        # Only retire a folder we just created and consumed. Checks and
        # direct runs keep their captures and replay inputs. A failure keeps
        # its diagnostics, as does the last run before exiting.
        if clean_handoff:
            try:
                shutil.rmtree(previous)
            except OSError as exc:
                print(f'Could not remove the last campaign run. {exc}', file=sys.stderr)
        env.update(HOME=str(home), CFFIXED_USER_HOME=str(home), COD2_CAMPAIGN_HOME=str(home))
    if args.check and not rc and not args.drive and not args.map.startswith(('movie_', 'slideshow_')):
        shots = sorted((home/'main/screenshots').glob('shot*.jpg'))
        count = 6 if campaign else 289 if args.record else (0 if args.resume and args.training else 2) + extra_frames
        if (count < 2 or len(shots) != count or any(p.stat().st_size < 1024 for p in shots)
                or shots[0].read_bytes() == shots[-1].read_bytes()):
            parser.error(f'expected {count} game captures with distinct first and last frames')
    return rc


if __name__ == '__main__':
    sys.exit(main())
