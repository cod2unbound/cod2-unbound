"""Drive the installed controller with a harmless child. Compare every input byte."""
from contextlib import ExitStack
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import time
import zipfile

import choices_test
import play
import progress
import save_sweep
import sweep
import window


def exercise(client, root):
    build = client.parent
    exe = build / ('campaign' + client.suffix)
    game, output = root / 'game é', root / 'private'
    game.mkdir()
    output.mkdir()
    main = game / 'main'
    choices_test.fixture(main)
    profile = output / 'window-profile'
    env = dict(os.environ, COD2_CAMPAIGN_DRIVE='7000', COD2_CAMPAIGN_SESSION='new 1',
               COD2_CAMPAIGN_PROTECT_SQUAD='1', COD2_MAC_SHADER_CACHE=str(root))
    args = [exe, '--client', client, '--data', game, '--output', output]

    def run(*action, steps='0', code=0, settings=None):
        (output / 'actions').write_text(steps + '\n', encoding='ascii')
        (output / 'step').unlink(missing_ok=True)
        child = subprocess.run([*args, *map(str, action)], stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                               timeout=15, env=env if settings is None else dict(env, SP_FIRST_OPTIONS=settings))
        assert child.returncode == code, (action, steps, child.returncode, child.stderr[-512:])
        if code:
            failures = [line for line in child.stderr.splitlines() if not line.startswith(b'Campaign output ')]
            assert len(failures) == 1, (action, code, failures)
        return child.stdout

    def status():
        reply = run('--campaign', 'status')
        expected = play.launcher_status(game, client, build, profile)
        assert reply == (json.dumps(expected) + '\n').encode(), (reply[:100], str(expected)[:100])
        return expected

    run('--campaign', 'invalid', code=2)
    assert status()['state'] == 'missing'
    other = game / 'held'
    main.rename(other)
    assert status()['state'] == 'missing'
    main.mkdir()
    assert status()['state'] == 'missing'
    main.rmdir()
    other.rename(main)
    for i in range(2, 16):
        with zipfile.ZipFile(main / f'iw_{i:02}.iwd', 'w') as archive:
            archive.writestr('empty', b'')
    assert status()['state'] == 'ready'
    if os.name == 'posix' and os.geteuid():
        mode = main.stat().st_mode & 0o777
        try:
            # Search without reading, then read without searching.
            for access in (0o100, 0o400):
                main.chmod(access)
                state = json.loads(run('--campaign', 'status'))['state']
                assert state == 'unavailable', (oct(access), state)
        finally:
            main.chmod(mode)
        assert status()['state'] == 'ready'
    (main / 'iw_00.iwd').rename(main / 'IW_00.IWD')
    assert json.loads(run('--campaign', 'status'))['state'] == 'ready'
    (main / 'IW_00.IWD').rename(main / 'iw_00.iwd')
    duplicate = main / 'IW_00.IWD'
    if not duplicate.exists():
        shutil.copyfile(main / 'iw_00.iwd', duplicate)
        trial = subprocess.run([*args, '--campaign', 'status'], check=True, env=env,
                               capture_output=True, timeout=15)
        assert json.loads(trial.stdout)['state'] == 'unavailable'
        assert b'capitalization' in trial.stderr
        duplicate.unlink()
    # A blocked profile and a profile we cannot create are different.
    blocked = root / 'blocked'
    blocked.mkdir()
    conflict = blocked / 'window-profile'
    conflict.write_bytes(b'leave alone')
    def inspect_output(path):
        trial = subprocess.run([*args[:-1], path, '--campaign', 'status'], check=True, env=env,
                               capture_output=True, timeout=15)
        return json.loads(trial.stdout)['state'], trial.stderr

    assert inspect_output(blocked)[0] == 'damaged'
    assert conflict.read_bytes() == b'leave alone'
    if os.name == 'posix' and os.geteuid():
        denied = root / 'read only'
        denied.mkdir(mode=0o500)
        try:
            state, message = inspect_output(denied)
            assert state == 'unavailable' and b'profile folder' in message, (state, message)
        finally:
            denied.chmod(0o700)
    stock = progress.stock(game)
    ref = window.Campaign(build, root / 'reference', stock)

    def packet(name=None, skill=1, credits=0, setup='- -', slot=0, error=0):
        header = f'{name or "menu"} {skill} {int(bool(name) and not credits)} {credits} {slot} {error} {setup}|'
        return header.encode() + ref.manifest(slots=True) + (ref.payload(name) if name else b'')

    assert run('--menu') == packet()
    previous, = output.glob('campaign-*')
    unrelated = output / 'campaign-keepme'
    unrelated.mkdir()
    (unrelated / 'notes').write_bytes(b'keep')
    status()
    assert previous.is_dir()
    assert run('--menu') == packet()
    assert not previous.exists() and (unrelated / 'notes').read_bytes() == b'keep'
    if os.name == 'nt':
        # Include the private client directory and its relative files.
        deep = root.joinpath(*(['campaign-' + 'd'*39] * 6))
        assert 260 < len(str(deep)) < 400
        assert inspect_output(deep)[0] == 'ready'
        (deep / 'actions').write_text('0\n', encoding='ascii')
        trial = subprocess.run([*args[:-1], deep, '--menu'], check=True, env=env,
                               capture_output=True, timeout=15)
        assert trial.stdout == packet() and (deep / 'step').read_text() == '1'
    if os.name == 'posix':
        # A launcher can stop reading diagnostics while the game continues.
        (output / 'actions').write_text('22\n0\n', encoding='ascii')
        (output / 'step').unlink()
        with subprocess.Popen([*args, '--menu'], env=dict(env, SP_WAIT_FOR_RELEASE='1'),
                              stdout=subprocess.DEVNULL, stderr=subprocess.PIPE) as trial:
            assert trial.stderr.readline().startswith(b'Campaign output ')
            trial.stderr.close()
            (output / 'release').touch()
            assert trial.wait(timeout=15) == 0, trial.returncode
        assert (output / 'step').read_text() == '2'
        (output / 'release').unlink()
        (output / 'alive').unlink()
        (output / 'actions').write_text('0\n', encoding='ascii')
        # A browser or crash reporter can stay open after the game quits.
        (output / 'step').unlink()
        try:
            subprocess.run([*args, '--menu'], check=True, env=dict(env, SP_LAUNCH_OBSERVER='1'),
                           capture_output=True, timeout=15)
            for _ in range(250):
                if (output / 'observing').exists():
                    break
                time.sleep(.02)
            assert (output / 'observing').exists()
            assert run('--menu') == packet()
        finally:
            (output / 'done').touch()
            for _ in range(250):
                if (output / 'stopped').exists():
                    break
                time.sleep(.02)
            assert (output / 'stopped').exists()
    # Losing the launcher helper must leave the live client's profile busy.
    (output / 'step').unlink()
    with subprocess.Popen([*args, '--menu'], env=dict(env, SP_WAIT_FOR_RELEASE='1'),
                          stdout=subprocess.DEVNULL, stderr=subprocess.PIPE) as parent:
        try:
            for _ in range(250):
                if (output / 'alive').exists():
                    break
                assert parent.poll() is None
                time.sleep(.02)
            assert (output / 'alive').exists()
            parent.kill()
            parent.wait(timeout=5)
            active, = [p for p in output.glob('campaign-*') if p != unrelated]
            run('--menu', code=28)
            assert active.is_dir()
        finally:
            (output / 'release').touch()
            parent.communicate(timeout=12)
    assert run('--menu') == packet()
    assert not active.exists()
    for bad in (['select', '--skill', 1], ['new'], ['continue', '--replace', 1],
                ['new', '--skill', 4], ['status', '--mission', 1]):
        run('--campaign', *bad, code=2)
    run('--campaign', 'continue', code=2)
    run('--campaign', 'select', '--mission', 25, '--skill', 2, code=2)
    run('--campaign', 'new', '--skill', 1, '--replace', 0, code=27)
    with ExitStack() as stack:
        assert play.lock_profile(stack, profile)
        run('--campaign', 'new', '--skill', 1, code=28)
        status()
    first = ref.choose('new 1')[0]
    expected = packet(first)
    for i, stage in enumerate(stock[3]):
        ref.profile('complete', stage.name, 1)
        expected += packet(stock[3][i+1].name if i < 38 else None)
    assert run('--campaign', 'new', '--skill', 1, steps='21 - 1\n'*39 + '0') == expected
    assert status()['resume'] is None
    for i in range(27):
        for skill in range(4):
            name, _ = ref.launcher_choice('select', skill, i)
            assert run('--campaign', 'select', '--mission', i, '--skill', skill) == packet(name, skill)
    assert run('--campaign', 'continue') == packet(name, skill)
    expected = packet()
    ref.choose('credits')
    assert run(steps='24 credits\n21 - 1\n0') == expected + packet('credits', credits=1) + expected
    ref.choose('new 2')
    expected += packet(first, 2)
    stage, _ = ref.advance(first, '-', '2')
    expected += packet(stage, 2) * 3
    ref.choose('difficulty 3')
    expected += packet(stage, 3) + packet()
    assert run(steps='24 new 2\n21 - 2\n20\n23\n24 difficulty 3\n22\n0') == expected
    assert run('--campaign', 'continue', steps='26\n0') == packet(stage, 3) + packet(error=1)
    for invalid in ('24 load 5', '24 select -1 0', '21 unknown 3', '24 new 0extra'):
        run('--menu', steps=invalid, code=2)
    run('--menu', steps='42', code=42)
    keys = ' '.join(map(str, range(4, 24)))
    record = '1 3.25 -0.02 0.9 1 ' + keys
    assert run(steps='24 continue\n0', settings=record) == packet() + packet(stage, 3, setup='3.25 ' + keys)
    for invalid in ('', '1e3', record + ' 4', record[:-2] + '41', record[:-2] + '22', '0'*513):
        run(settings=invalid)
        assert (profile / 'options').read_text() == record
    options = '2' + record[1:] + ' 1'
    configured = packet(stage, 3, setup='3.25 ' + keys)
    assert run(steps='24 continue\n0', settings=options) == (
        packet(setup='3.25 ' + keys) + b'reduced ' + configured)
    assert run('--campaign', 'continue') == b'reduced ' + configured
    for invalid in (options[:-1], options[:-1] + '01', options[:-1] + '2', options + ' 0'):
        run(settings=invalid)
        assert (profile / 'options').read_text() == options
    (profile / 'options').unlink()
    save = Path('campaign-local/current.sp')
    script = sweep.script_input({f'maps/{stage}.gsc': b'main() { wait .05; savegame("here"); wait .1; }'})
    data = progress.settings(stock[3], ref.profile()) + script
    result = save_sweep.worker(build, profile, stage, data, 'profile', '.', identity=stock[4])
    assert 'saved 1 1' in save_sweep.lines(result)
    for dest in (profile / 'slot-1', ref.home / 'slot-1', ref.home):
        (dest / save).parent.mkdir(exist_ok=True, parents=True)
        shutil.copy2(profile / save, dest / save)
    rev = status()['revision']
    assert rev and run('--campaign', 'continue') == packet(stage, 3)
    before = (profile / save).read_bytes()
    expected = packet()
    ref.choose('load 1')
    assert run(steps='24 load 1\n0') == expected + packet(stage, 3, slot=1)
    run('--campaign', 'new', '--skill', 0, code=27)
    run('--campaign', 'select', '--skill', 1, '--mission', 0, '--replace', rev-1, code=27)
    assert (profile / save).read_bytes() == before
    ref.choose('new 0')
    assert run('--campaign', 'new', '--skill', 0, '--replace', rev) == packet(first, 0)
    assert not status()['checkpoint']
    (profile / save).write_bytes(b'broken')
    assert status()['state'] == 'damaged'
    run('--campaign', 'new', '--skill', 0)
    assert status()['state'] == 'ready'
    print('All 39 handoffs, 108 selections, lock, replay, slots, options and revisions passed.')


if __name__ == '__main__':
    with tempfile.TemporaryDirectory() as folder:
        exercise(Path(sys.argv[1]).resolve(), Path(folder))
