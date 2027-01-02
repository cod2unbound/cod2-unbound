"""Verify native controller records in memory against the developer tools."""
import hashlib
from pathlib import Path
import subprocess
import sys
import tempfile
import zipfile

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import calls_data
import sweep
import vehicle_data


def compare(exe, game):
    files = sweep.catalogue(sweep.require_archives(game / 'main'))
    expected = {
        'sight': calls_data.sight_profiles(files),
        'events': calls_data.shock_bank(files, sweep.read_member) + calls_data.rumble_bank(files, sweep.read_member),
        'sounds': calls_data.sound_bank(files),
        'equipment': vehicle_data.definitions(files) + sweep.weapon_input(files),
    }
    for key, data in expected.items():
        actual = subprocess.check_output([exe, game / 'main', key])
        if actual != data:
            pos = next((i for i, (a, b) in enumerate(zip(data, actual)) if a != b),
                       min(len(data), len(actual)))
            raise AssertionError(f'{key} differs at byte {pos}, expected {len(data)}, got {len(actual)}')
        print(key, len(data), hashlib.sha256(actual).hexdigest())


if __name__ == '__main__':
    with tempfile.TemporaryDirectory() as root:
        game = Path(root)
        main = game / 'main'
        main.mkdir()
        with zipfile.ZipFile(main / 'iw_00.iwd', 'w') as archive:
            archive.writestr('weapons/sp/field', rb'WEAPONFILE\damage\27\damage\22\weaponSlot\primary'
                             rb'\fireSound\tap\fightDist\1.5\maxDist\1000\worldModel\xmodel/test')
            archive.writestr('weapons/sp/ab_turret', rb'WEAPONFILE\fireTime\0.1\damage\8')
            archive.writestr('vehicles/buggy', rb'VEHICLEFILE\type\four wheels\maxSpeed\43\accel\2'
                             rb'\rotRate\50\turretHorizSpanLeft\0\turretHorizSpanRight\0'
                             rb'\turretVertSpanUp\0\turretVertSpanDown\0\turretRotRate\1'
                             rb'\collisionDamage\80\collisionSpeed\20\suspensionTravel\7.5')
            archive.writestr('soundaliases/test.csv', 'name,file,loadspec,other\r\n'
                             'tap,test.wav, one  two ,"ignored,cell"\r\n'
                             'tap,other.wav,one two\r\nsecond,missing.wav,\r\n')
            archive.writestr('sound/test.wav', b'unknown')
            archive.writestr('shock/test.shock', b'cg_shock_soundRoomType "Room"\ncg_shock_mouse "1"')
            archive.writestr('rumble/damage_light', rb'RUMBLE\duration\1.5\effectiveDistance\12'
                             rb'\noDistanceFallOff\1\lowRumbleFile\wave.rmb\highRumbleFile\WAVE.RMB')
            archive.writestr('rumble/wave.rmb', b'RUMBLEGRAPHFILE 2\n0 0\n1 0.125\n')
            archive.writestr('fx/mist.efx', b'particle\n{\nblocksSight\nlife 20 24\ndelay 1\n'
                             b'size {\n scale 5\n curve [0 0 0.5 0.25 1 1]\n }\n'
                             b'alpha {\n curve [0 0.6 1 0]\n }\n}\n')
            archive.writestr('fx/land.efx', b'fxrunner\n{\ndelay 5\nplayfx [\nfx/mist.efx\n]\n}\n')
        with zipfile.ZipFile(main / 'localized_english_iw00.iwd', 'w') as archive:
            archive.writestr('sound/test.wav', b'RIFF\x28\0\0\0WAVEfmt \x10\0\0\0'
                             b'\x01\0\x01\0\x10\0\0\0\x10\0\0\0\x01\0\x08\0data\x04\0\0\0test')
        assert b'impact buggy 80 20\nsuspension buggy 7.5\n' in subprocess.check_output([sys.argv[1], main, 'equipment'])
        compare(sys.argv[1], game)
        with zipfile.ZipFile(main / 'iw_01.iwd', 'w') as archive:
            archive.writestr('weapons/sp/field', rb'WEAPONFILE\clipSize\70000')
        assert subprocess.run([sys.argv[1], main, 'equipment'], stdout=subprocess.DEVNULL).returncode == 2
    if len(sys.argv) > 2:
        compare(sys.argv[1], Path(sys.argv[2]))
