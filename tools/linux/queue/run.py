"""Run in a disconnected desktop session with the private client and base archives."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import signal
import socket
import subprocess
import tempfile
import time

from read_queue import read

ROOT = Path(__file__).resolve().parent
SAMPLE = '000000000000000086D3'  # The same synthetic fixture as tests/linux/client.py.


def offline():
    for path in Path('/sys/class/net').iterdir():
        if path.name != 'lo' and int((path / 'flags').read_text(), 0) & 1:
            raise RuntimeError('Disconnect all network interfaces before starting.')


def settings(path, data, port, sync, smoke):
    size = '640x480' if smoke else '1920x1080'
    player = path / 'main/players/Queue'
    player.mkdir(parents=True)
    (player.parent / 'active.txt').write_text('Queue')
    cvars = dict(name='Queue', com_introPlayed=1, r_mode=size, r_fullscreen=0,
                 r_swapInterval=sync, r_aaSamples=1, m_filter=0, cl_mouseAccel=0,
                 in_rawmouse=1, sensitivity=3, snd_volume=0)
    (player / 'config_mp.cfg').write_text(''.join(f'seta {k} "{v}"\n' for k, v in cvars.items()))
    # Original splits at most 32 command lines, including the empty first
    # one. Keep player preferences in the fresh profile so devmap survives.
    cvars = {key: cvars[key] for key in ('r_mode', 'r_fullscreen', 'r_swapInterval',
                                         'com_introPlayed', 'snd_volume')}
    cvars.update(fs_homepath=f'"{path}"', fs_basepath=f'"{data}"', net_ip='127.0.0.1',
                 net_port=port, net_noipx=1, net_lanauthorize=0, cl_punkbuster=0, sv_punkbuster=0,
                 cl_allowDownload=0, sv_allowDownload=0, developer=1, com_maxfps=250, sv_pure=0,
                 r_gpuSync=3, g_gametype='dm', sv_maxclients=1, logfile=0)
    cvars.update({f'sv_master{i}': '""' for i in range(1, 6)})
    return [arg for k, v in cvars.items() for arg in ('+set', k, str(v))] + ['+devmap', 'mp_toujane']


def run(folder, data, driver, sync, limit, physical, smoke):
    offline()
    folder.mkdir()
    with tempfile.TemporaryDirectory(prefix='private-', dir=folder) as temp:
        home = Path(temp)
        (home / '.cod2').mkdir()
        (home / '.cod2/preferences').write_text(f'codkey={SAMPLE}\n')
        # X11 can select IMMEDIATE for interval zero. Ask DXVK to avoid
        # tearing, then have the reader check what the surface actually used.
        conf = 'dxvk.numCompilerThreads = 2\ndxvk.tearFree = True\n'
        if limit:
            conf += 'd3d9.maxFrameLatency = 1\n'
        (home / 'dxvk.conf').write_text(conf)
        env = {k: os.environ[k] for k in ('DISPLAY', 'WAYLAND_DISPLAY', 'XDG_RUNTIME_DIR',
                                         'XAUTHORITY', 'XDG_SESSION_TYPE', 'LANG', 'LP_NUM_THREADS')
               if k in os.environ}
        env.update(PATH='/usr/bin:/bin', HOME=temp, CFFIXED_USER_HOME=temp, LD_LIBRARY_PATH=str(ROOT / 'lib'),
                   XDG_CONFIG_HOME=temp + '/config', XDG_DATA_HOME=temp + '/data', XDG_CACHE_HOME=temp + '/cache',
                   SDL_VIDEO_DRIVER=driver, SDL_VIDEODRIVER=driver, SDL_AUDIO_DRIVER='dummy', SDL_AUDIODRIVER='dummy',
                   DXVK_WSI_DRIVER='SDL3', DXVK_LOG_PATH=str(home), DXVK_LOG_LEVEL='info',
                   DXVK_CONFIG_FILE=str(home / 'dxvk.conf'), COD2_SETUP_NONINTERACTIVE='1',
                   COD2_SETUP_GAME_DIR=str(data), COD2_SETUP_CD_KEY=SAMPLE, NO_PROXY='*', no_proxy='*',
                   COD2X_TEST_SERVICE_URL='http://127.0.0.1:9', COD2X_TEST_UPDATER_ADDRESS='127.0.0.1:9',
                   COD2X_TEST_UPDATER_URL='http://127.0.0.1:9/api/updater/check')
        if smoke:
            env['COD2_QUEUE_SMOKE'] = '1'
        if physical:
            env['COD2_QUEUE_PHYSICAL'] = '1'
        with socket.socket(type=socket.SOCK_DGRAM) as sock:
            sock.bind(('127.0.0.1', 0))
            command = [str(ROOT / 'cod2_linux'), *settings(home / 'game', data, sock.getsockname()[1], sync, smoke)]
        counters = sorted(Path('/sys/class/drm').glob('card[0-9]*/device/gpu_busy_percent'))
        samples = []
        start = time.monotonic()
        with (home / 'client.log').open('x') as log:
            proc = subprocess.Popen(command, cwd=folder, stdin=subprocess.DEVNULL, env=env,
                                    stdout=log, stderr=subprocess.STDOUT, start_new_session=True)
            try:
                while proc.poll() is None:
                    elapsed = time.monotonic() - start
                    if elapsed > (150 if smoke else 90):
                        raise RuntimeError('client timed out')
                    for counter in counters:
                        try:
                            samples.append([round(elapsed, 3), counter.parents[1].name, int(counter.read_text())])
                        except (OSError, ValueError):
                            pass
                    time.sleep(.151)
            finally:
                if proc.poll() is None:
                    os.killpg(proc.pid, signal.SIGKILL)
                    proc.wait()
                evidence = []
                for file in sorted(home.glob('*.log')):
                    for line in file.read_text(errors='replace').splitlines():
                        if re.search(r'Linux mouse:|[Pp]resent mode|[Bb]uffer size|[Ii]mage count|'
                                     r'dxvk\.tearFree|d3d9\.maxFrameLatency|[Dd]evice name|[Dd]river name|'
                                     r'graphics chip|[Vv]ulkan [Ff]eatures|[Vv]ulkan [Dd]evice|'
                                     r'VK_ERROR_|DXVK: v|[Ff]ailed to create|^ERROR:', line):
                            evidence.append(line.strip())
                (folder / 'driver.txt').write_text('\n'.join(evidence) + '\n')
                (folder / 'busy.json').write_text(json.dumps(samples))
        if proc.returncode:
            raise RuntimeError(f'client exit {proc.returncode}, see driver.txt')
        return read(folder, driver, sync, limit, physical, smoke)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('data', type=Path)
    parser.add_argument('driver', choices=('wayland', 'x11'))
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument('--physical', action='store_true', help='move a real mouse during one run')
    mode.add_argument('--smoke', action='store_true', help='small, untimed functional check')
    args = parser.parse_args()
    os.umask(0o077)
    offline()
    data = args.data.resolve(strict=True)
    for digest, name in (line.split() for line in (ROOT / 'checksums.txt').read_text().splitlines()):
        if hashlib.sha256((ROOT / name).read_bytes()).hexdigest() != digest:
            parser.error('test kit hash mismatch')
    for i in range(16):
        if (data / f'main/iw_{i:02}.iwd').stat().st_size <= 0:
            parser.error('expected complete original game files')
    result = Path(tempfile.mkdtemp(prefix='queue-' + args.driver + '-', dir=ROOT))
    if any(re.search(r'[";+\r\n]', str(path)) for path in (data, result)):
        parser.error('use simple paths')
    print(result, flush=True)
    (result / 'session.txt').write_text(os.environ.get('XDG_SESSION_TYPE', 'unknown') + '\n')
    # Reverse the complete first pass, giving both limits the same mean run position.
    first = [(0, 0), (0, 1), (1, 1), (1, 0)]
    plan = first[:1] if args.physical or args.smoke else first + first[::-1]
    for i, (sync, limit) in enumerate(plan):
        folder = result / f'{i:02}-{"fifo" if sync else "mailbox"}-{"one" if limit else "default"}'
        print(folder.name, flush=True)
        summary = run(folder, data, args.driver, sync, limit, args.physical, args.smoke)
        (folder / 'summary.json').write_text(json.dumps(summary, indent=2) + '\n')
        print(summary, flush=True)


if __name__ == '__main__':
    main()
