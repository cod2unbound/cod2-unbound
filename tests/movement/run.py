#!/usr/bin/env python3
"""Test production movement with synthetic services and Mac 1.3 expectations."""
import argparse
import json
import os
from pathlib import Path
import re
import shlex
import subprocess
import sys
from policy_build import compile_policy

ROOT = Path(__file__).resolve().parents[2]
p = argparse.ArgumentParser(description=__doc__)
p.add_argument('--build', type=Path, default=ROOT / 'build-macos')
p.add_argument('--baseline')
p.add_argument('--test', action='append')
p.add_argument('--compile-db', type=Path)
p.add_argument('--output', type=Path)
p.add_argument('--revision-matrix', action='store_true')
a = p.parse_args()
os.environ.setdefault('UBSAN_OPTIONS', 'halt_on_error=1')
out = a.output.resolve() if a.output else a.build.resolve() / 'movement-tests'
out.mkdir(parents=True, exist_ok=True)
source = 'src/PC/bgame/bg_pmove.c'
data = subprocess.check_output(['git', 'show', f'{a.baseline}:{source}'], cwd=ROOT, text=True) if a.baseline else (ROOT / source).read_text()
(out / 'pmove_source.h').write_text(data)
for name in ['slidemove', 'mantle', 'jump']:
    path = 'src/PC/bgame/bg_' + name + '.c'
    content = subprocess.check_output(['git', 'show', f'{a.baseline}:{path}'], cwd=ROOT, text=True) if a.baseline else (ROOT / path).read_text()
    (out / (name + '_source.h')).write_text(content)
viewpath = 'src/PC/cgame_mp/cg_view_mp.c'
view = subprocess.check_output(['git', 'show', f'{a.baseline}:{viewpath}'], cwd=ROOT, text=True) if a.baseline else (ROOT / viewpath).read_text()
match = re.search(r'        (float bobMax = [^;]+;)', view)
(out / 'bob_max_source.h').write_text(match[1] + '\n')
transitionpath = 'src/PC/cgame_mp/cg_playerstate_mp.c'
transition = subprocess.check_output(['git', 'show', f'{a.baseline}:{transitionpath}'], cwd=ROOT, text=True) if a.baseline else (ROOT / transitionpath).read_text()
start = transition.index('void CG_TransitionPlayerState(playerState_t *ps, playerState_t *ops)\n{')
# This is the final definition in the production translation unit.
(out / 'transition_source.h').write_text(transition[start:])
weaponpath = 'src/PC/bgame/bg_weapons.c'
weapon = subprocess.check_output(['git', 'show', f'{a.baseline}:{weaponpath}'], cwd=ROOT, text=True) if a.baseline else (ROOT / weaponpath).read_text()
start = weapon.index('void BG_CalculateWeaponPosition_Sway(playerState_t *ps, vec_t *swayViewAngles, vec_t *swayOffset, vec_t *swayAngles, float ssSwayScale, int frametime)\n{')
end = weapon.index('\nint BG_GetFirstAvailableOffhand(', start)
(out / 'sway_source.h').write_text(weapon[start:end])
initpath = 'src/PC/game_mp/g_main_mp.c'
server = subprocess.check_output(['git', 'show', f'{a.baseline}:{initpath}'], cwd=ROOT, text=True) if a.baseline else (ROOT / initpath).read_text()
init = '    Mantle_CreateAnims(Hunk_AllocXAnimServer);'
if init in server:
    # The reconciled listen server initializes the animation tree before the script reload block.
    start = server.index(init)
    end = start + len(init)
else:
    end = server.index('    *(void **)imp_bgs = (void *)&level_bgs;')
    # Native script loading can occur earlier than the legacy-only load block.
    # Keep the initializer after the last load footer, including its native guard.
    footers = list(re.finditer(
        r'    Scr_EndLoadScripts\(\);\n    COD2_DEBUG_ONLY\(DBG_PrintFreeVars\(str_dbg_endload\);\)\n(?:#endif\n)?',
        server[:end]))
    start = footers[-1].end()
(out / 'server_anim_init_source.h').write_text(server[start:end])
# Keep the real placement traces and the code that applies their fractions.
# Older movement baselines predate this test and may not have either routine.
if a.baseline:
    (out / 'gun_helpers.h').write_text('')
else:
    misc = (ROOT / 'src/PC/game_mp/g_misc_mp.c').read_text()
    players = (ROOT / 'src/PC/cgame_mp/cg_players_mp.c').read_text()
    helpers = '#define TEST_GUN_PLACEMENT 1\n'
    for name in ('GMisc_VectorCopy', 'GMisc_Vec3Lerp'):
        start = misc.index('static inline void ' + name + '(')
        helpers += misc[start:misc.index('\n}', start) + 2] + '\n'
    for name in ('GMISC_TURRET_PLACEMENT_MASK', 'GMISC_DEFAULT_VIEWHEIGHT'):
        helpers += 'enum { ' + re.search(name + r' = \w+', misc)[0] + ' };\n'
    (out / 'gun_helpers.h').write_text(helpers)
    start = misc.index('    GMisc_VectorCopy(ent->client->ps.origin, start);')
    end = misc.index('    BG_PlayerStateToEntityState(', start)
    (out / 'gun_server.h').write_text(misc[start:end])
    start = players.index('            float start[3], end[3];', players.index('void CG_PlayerTurretPositionAndBlend('))
    end = players.index('\n        }\n    }\n}', start)
    (out / 'gun_observer.h').write_text(players[start:end] + '\n')
    # Turret clients receive a snapped position, then interpolate between snapshots.
    conversion = (ROOT / 'src/PC/bgame/bg_misc.c').read_text()
    start = conversion.index('    s->pos.trBase[0] = ps->origin[0];')
    end = conversion.index('    s->apos.trType', start)
    (out / 'gun_snapshot.h').write_text(conversion[start:end])
    entities = (ROOT / 'src/PC/cgame_mp/cg_ents_mp.c').read_text()
    start = entities.index('    cent->lerpOrigin[0] = current[0]', entities.index('static void CG_InterpolateEntityPosition('))
    end = entities.index('    BG_EvaluateTrajectory(&cent->currentState.apos', start)
    (out / 'gun_interpolate.h').write_text(entities[start:end])
snappath = 'src/PC/win32/win_shared.c'
snap = subprocess.check_output(['git', 'show', f'{a.baseline}:{snappath}'], cwd=ROOT, text=True) if a.baseline else (ROOT / snappath).read_text()
start = snap.index('void Sys_SnapVector(float *v)\n{')
# This pure function is the final definition in the production translation unit.
(out / 'snap_source.h').write_text(snap[start:])
defaults = {'friction': '5.5f', 'stopspeed': '100.0f', 'inertiaMax': '10000.0f',
            'player_footstepsThreshhold': '190.0f', 'player_moveThreshhold': '10.0f',
            'player_strafeSpeedScale': '0.8f', 'player_backSpeedScale': '0.7f',
            'player_spectateSpeedScale': '2.0f', 'player_dmgtimer_maxTime': '750.0f',
            'bg_fallDamageMinHeight': '128.0f', 'bg_fallDamageMaxHeight': '300.0f',
            'bg_foliagesnd_minspeed': '40.0f', 'bg_foliagesnd_maxspeed': '180.0f'}
ints = {'player_dmgtimer_stumbleTime': 500, 'player_dmgtimer_flinchTime': 500,
        'bg_foliagesnd_resetinterval': 500, 'bg_foliagesnd_fastinterval': 500,
        'bg_foliagesnd_slowinterval': 1500}
names = set(re.findall(r'extern const dvar_t \*(\w+);', data))
globals_ = []
for n in sorted(names):
    member, value = ('integer', str(ints[n])) if n in ints else ('value', defaults.get(n, '0.0f'))
    globals_.append(f'static dvar_t fixture_{n} = {{ .current.{member} = {value} }};\nconst dvar_t *{n} = &fixture_{n};\n')
(out / 'dvars.h').write_text(''.join(globals_))
rows = json.loads((a.compile_db or a.build / 'compile_commands.json').read_text())
entry = next(x for x in rows if x['file'].endswith('/' + source))
source_root = entry['file'][:-len('/' + source)]
flags = entry.get('arguments') or shlex.split(entry['command'])
cases = ['acceleration-zero', 'spectator-vertical', 'spectator-horizontal', 'bob', 'scale', 'snap',
         'walk', 'lean', 'timers', 'direction', 'stance', 'view', 'view-adjust-zero', 'view-adjust-offset',
         'trace-routes', 'linked-weapon', 'ladder', 'prone', 'dispatch']
if Path(flags[0]).stem == 'emcc':
    if a.baseline or a.revision_matrix:
        p.error('Use a build of the requested revision for wasm32')
    if set(a.test or []) - set(cases) - {'collision'}:
        p.error('The wasm32 runner supports the Pmove and collision cases')

    sys.path.insert(0, str(ROOT / 'tests/browser'))
    from entity_events import compile_object, link

    # Resolve relative includes from the original source directory.
    (out / 'pmove_source.h').write_text(f'#include "{ROOT / source}"\n')
    for unit in ['com_math', 'q_shared']:
        path = 'src/PC/universal/' + unit + '.c'
        compile_object(rows, path, ROOT / path, out / (unit + '.o'))
    def build_fixture(name):
        path = ROOT / 'tests/movement' / (name + '.c')
        cmd = compile_object(rows, source, path, out / (name + '.o'))
        link(cmd, out, name + '.js', name + '.o', 'com_math.o', 'q_shared.o')

    selected = [name for name in (a.test or cases) if name != 'collision']
    if selected:
        build_fixture('movement')
        for name in selected:
            subprocess.run(['node', 'movement.js', name], cwd=out, check=True)
    if not a.test or 'collision' in a.test:
        build_fixture('collision')
        subprocess.run(['node', 'collision.js'], cwd=out, check=True)
    sys.exit(0)

flags = flags[:flags.index('-o')]
flags = [x.replace(source_root, str(ROOT)) for x in flags if x != '-DNDEBUG']
flags += ['-UNDEBUG', '-I' + str(out), '-ffunction-sections', '-fdata-sections',
          '-fsanitize=address,undefined', '-fno-omit-frame-pointer']
if a.revision_matrix:
    flags += ['-DGAMEPLAY_MATRIX=1']
obj = out / 'movement.o'
subprocess.run([*flags, '-c', str(ROOT / 'tests/movement/movement.c'), '-o', str(obj)], check=True)
objects = [obj]
if a.revision_matrix:
    objects += compile_policy(ROOT, out, flags)
for source in ['src/PC/universal/com_math.c', 'src/PC/universal/q_shared.c',
               'src/PC/qcommon/port_debug.c']:
    extra = out / (Path(source).stem + '.o')
    subprocess.run([*flags, '-c', str(ROOT / source), '-o', str(extra)], check=True)
    objects.append(extra)
exe = out / 'movement'
subprocess.run(['clang', '-arch', 'arm64', '-fsanitize=address,undefined', '-Wl,-dead_strip', *map(str, objects), '-o', str(exe)], check=True)
for name in a.test or cases:
    if name in ('collision', 'events', 'sway'):
        continue
    for revision in ([0, 3, 4, 6, -1] if a.revision_matrix else [None]):
        subprocess.run([str(exe), name, *([] if revision is None else [str(revision)])], check=True)
if not a.test or 'collision' in a.test:
    subprocess.run([*flags, '-c', str(ROOT / 'tests/movement/collision.c'), '-o', str(obj)], check=True)
    collision = out / 'collision'
    subprocess.run(['clang', '-arch', 'arm64', '-fsanitize=address,undefined', '-Wl,-dead_strip', *map(str, objects), '-o', str(collision)], check=True)
    for revision in ([0, 3, 4, 6, -1] if a.revision_matrix else [None]):
        subprocess.run([str(collision), *([] if revision is None else ['all', str(revision)])], check=True)
if not a.test or 'events' in a.test:
    subprocess.run([*flags, '-c', str(ROOT / 'tests/movement/events.c'), '-o', str(obj)], check=True)
    events = out / 'events'
    subprocess.run(['clang', '-arch', 'arm64', '-fsanitize=address,undefined', '-Wl,-dead_strip', str(obj), '-o', str(events)], check=True)
    subprocess.run([str(events)], check=True)
if not a.test or 'sway' in a.test:
    subprocess.run([*flags, '-c', str(ROOT / 'tests/movement/sway.c'), '-o', str(obj)], check=True)
    sway = out / 'sway'
    subprocess.run(['clang', '-arch', 'arm64', '-fsanitize=address,undefined', '-Wl,-dead_strip', *map(str, objects), '-o', str(sway)], check=True)
    subprocess.run([str(sway)], check=True)
