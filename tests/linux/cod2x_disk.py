#!/usr/bin/env python3
"""Check system disk discovery and identity stability on synthetic Linux mounts."""
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]


def put(path, data):
    path = Path(path)
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(data + '\n')


def block(number, name, model, serial, partition, field='model'):
    base = Path('sys/devices') / name
    put(base / 'device' / field, model)
    put(base / 'device/serial', serial)
    put(base / partition / 'partition', '2')
    put(f'sys/class/block/{partition}/dev', number)
    (Path('sys/dev/block') / number).symlink_to((base / partition).absolute())


def check(label, mounts, model='refuse', serial='', live=False):
    put('proc/self/mountinfo', mounts)
    print(label, flush=True)
    subprocess.run(['./disk', model, serial, str(int(live))], check=True)


def exercise():
    subprocess.run([os.environ.get('CC', 'gcc-14'), '-std=gnu11', '-O2', '-Wundef', '-Werror',
                    '-DCOD2_CODX=1', '-DCOD2_X64=1', '-DCOD2_RECONCILED=1',
                    '-DCOD2X_HWID_WMI=0', '-DCOD2X_HWID_IOKIT=0',
                    '-I' + str(ROOT / 'src'), str(ROOT / 'tests/linux/cod2x_disk.c'), '-o', 'disk'], check=True)
    put('sys/class/dmi/id/bios_vendor', 'Example BIOS')
    put('sys/class/dmi/id/board_vendor', 'Example Board')
    put('etc/machine-id', 'test-machine')
    put('proc/cpuinfo', 'model name : Test CPU')
    Path('sys/dev/block').mkdir(parents=True)
    block('8:2', 'sda', 'SATA', 'A123', 'sda2')
    block('259:5', 'nvme0n1', 'NVMe', 'B234', 'nvme0n1p5')
    block('179:2', 'mmcblk0', 'Flash', 'C345', 'mmcblk0p2', 'name')
    for index, slave in enumerate(['8:2', '253:0']):
        folder = Path(f'sys/devices/dm-{index}')
        (folder / 'slaves').mkdir(parents=True)
        (folder / 'slaves/device').symlink_to(Path('sys/dev/block', slave).absolute())
        Path('sys/dev/block', f'253:{index}').symlink_to(folder.absolute())

    root = '30 1 0:40 / / rw shared:1 - '
    sysroot = '34 30 259:5 / /sysroot ro - ext4 /dev/root ro'
    overlay = root + 'overlay overlay rw,lowerdir=/sysroot/ostree/deploy'
    put('proc/self/mounts', '/dev/sda2 / ext4 rw 0 0')
    check('existing physical identity wins over fallback', overlay + '\n' + sysroot, 'SATA', 'A123')
    put('proc/self/mounts', 'overlay / overlay rw 0 0')
    check('btrfs subvolume with space', root + r'btrfs /dev/mapper/root\040volume rw', 'SATA', 'A123')
    check('btrfs with hidden device nodes', root + 'btrfs /dev/nvme0n1p5 rw', 'NVMe', 'B234')
    check('LVM over LUKS', '22 1 253:1 / / rw - ext4 /dev/mapper/vg-root rw', 'SATA', 'A123')
    check('SteamOS read-only root', '22 1 259:5 / / ro - ext4 /dev/root ro', 'NVMe', 'B234')
    check('eMMC CID product name', '22 1 179:2 / / rw - ext4 /dev/root rw', 'Flash', 'C345')
    check('overlay over sysroot', sysroot + '\n' + overlay, 'NVMe', 'B234')
    check('composefs over btrfs', root + 'overlay composefs ro,lowerdir=/run/ostree\n'
          '34 30 0:42 /root /sysroot ro - btrfs /dev/nvme0n1p5 ro', 'NVMe', 'B234')
    check('long mount options', overlay + 'x' * 9000 + '\n' + sysroot, 'NVMe', 'B234')
    check('live media even with unrelated sysroot', root + 'overlay /cow rw\n' + sysroot, live=True)
    check('live upper directory', root + 'overlay overlay rw,upperdir=/cow/upper', live=True)
    check('ordinary overlay without sysroot', overlay + '\n34 30 8:2 / /home rw - ext4 /dev/sda2 rw')
    check('no guess for malformed input', 'junk\n' + sysroot)
    check('missing block device', root + 'btrfs /dev/unknown rw')
    pool = root + 'zfs rpool/ROOT/default rw'
    put('proc/spl/kstat/zfs/rpool/guid', '123456789')
    put('run/udev/data/b8:2', 'E:ID_FS_TYPE=zfs_member\nE:ID_FS_UUID=456\nE:ID_FS_UUID_SUB=2')
    check('unrelated pool', pool)
    put('run/udev/data/b259:5', 'E:ID_FS_UUID_SUB=20\nE:ID_FS_TYPE=zfs_member\nE:ID_FS_UUID=123456789')
    check('ZFS dataset', pool, 'NVMe', 'B234')
    put('run/udev/data/b8:2', 'E:ID_FS_TYPE=zfs_member\nE:ID_FS_UUID=123456789\nE:ID_FS_UUID_SUB=3')
    check('ZFS mirror stable member', pool, 'SATA', 'A123')
    Path('etc/machine-id').unlink()
    check('three other missing facts still refuse', pool)
    put('etc/machine-id', 'test-machine')
    put('sys/class/dmi/id/board_serial', 'synthetic')
    check('existing empty model and volume serial stay unchanged', pool, '', '314')
    check('live system with readable firmware', root + 'overlay /cow rw', live=True)
    print('PASS: Linux system disk and machine identity')


if __name__ == '__main__':
    with tempfile.TemporaryDirectory() as work:
        os.chdir(work)
        exercise()
