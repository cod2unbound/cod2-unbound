"""The controller shares one profile lock with the developer tool."""
from contextlib import ExitStack
from pathlib import Path
import os
import subprocess as sp
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import play


def check(exe, base):
    game = base / 'game'
    game.mkdir()
    output = base / 'José'
    profile = output / 'window-profile'
    folder = profile / 'campaign-local'
    folder.mkdir(parents=True)
    save = folder / 'current.sp'
    save.write_bytes(b'unchanged')
    stamp = 1750000000123456700
    os.utime(save, ns=(stamp, stamp))

    def command(action, where=output):
        return [exe, game, where, action]

    def rejected(action, where=output, rc=2):
        assert sp.run(command(action, where)).returncode == rc

    with sp.Popen(command('hold'), stdin=sp.PIPE, stdout=sp.PIPE) as held:
        assert held.stdout.readline().strip() == b'locked'
        rejected('write', rc=28)
        with ExitStack() as stack:
            assert not play.lock_profile(stack, profile)
        held.communicate(b'x')
        assert held.returncode == 0
    with ExitStack() as stack:
        assert play.lock_profile(stack, profile)
        rejected('write', rc=28)
    assert int(sp.check_output(command('write'))) == save.stat().st_mtime_ns
    assert sp.check_output(command('read')) == b'value'
    opts = profile / 'options'
    opts.write_bytes(bytes(65))
    rejected('read')
    opts.unlink()
    opts.symlink_to(save)
    rejected('read')
    assert int(sp.check_output(command('write'))) == save.stat().st_mtime_ns
    assert save.read_bytes() == b'unchanged' and not opts.is_symlink()
    rejected('write', game / 'nested')
    alias = base / 'alias'
    alias.symlink_to(game, target_is_directory=True)
    rejected('write', alias / 'child')
    assert not (game / 'child').exists()
    run = Path(sp.check_output(command('run')).decode().strip())
    assert run.parent == output and run.name.startswith('campaign-')
    (run / 'sub').mkdir()
    (run / 'sub/link').symlink_to(profile, target_is_directory=True)
    (run / 'sub/file').write_bytes(b'test')
    sp.run(command('clean=' + run.name), check=True)
    assert not run.exists() and save.read_bytes() == b'unchanged'
    lock = profile / 'playing.lock'
    lock.unlink()
    lock.symlink_to(save)
    rejected('write')
    assert save.read_bytes() == b'unchanged'
    print('Private folders, timestamps, bounded reads, cleanup and concurrent locks passed.')


if __name__ == '__main__':
    with tempfile.TemporaryDirectory() as root:
        check(sys.argv[1], Path(root))
