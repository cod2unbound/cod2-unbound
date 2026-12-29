"""Headless real-VM checkpoint tests. No game installation required."""
import hashlib
from pathlib import Path
import struct
import sys
import tempfile
import unittest
import zlib

import save_sweep as replay
import sweep

BUILD = Path(sys.argv.pop(1)).resolve()
SOURCE = b'''
main() {
    if (getdifficulty() != "fu" || getcvarint("g_gameskill") != 3 || level.gameskill != 3)
        wrong_skill();
    setsavedcvar("local", "34");
    a = spawn("script_origin", (0,0,0));
    a delete();
    lift = spawn("script_origin", (0,0,0));
    lift moveto((40,10,20), .25, .05, .05);
    lift rotateto((0,90,0), .20);
    rider = spawn("script_origin", (2,1,0));
    rider linkto(lift);
    level.player giveweapon("fixture");
    level thread cancelled();
    level thread signal();
    hud = newhudelem();
    hud.alpha = 0;
    hud fadeovertime(.20);
    hud.alpha = 1;
    objective_add(1, "active", &"GOAL", (10,20,30));
    objective_current(1);
    level.values = [];
    level.values[0] = randomint(999);
    level.values[1] = "retained";
    wait .10;
    savegame("fixture");
    lift waittill("movedone");
    if (gettime() != 250 || getcvarint("local") != 34 || level.values[1] != "retained")
        wrong_time();
    if (hud.alpha != 1 || !level.player hasweapon("fixture") || level.value != 42)
        lost_state();
    objective_state(1, "done");
    wait .05;
    level.next = randomint(999);
    changelevel("next",false);
}
signal() { wait .15; level notify("done", 42); }
cancelled() {
    level thread watcher();
    level endon("done");
    wait .20;
    leaked();
}
watcher() { level waittill("done", n); level.value = n; }
'''


class ReplayTests(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory(dir=BUILD)
        self.addCleanup(tmp.cleanup)
        self.home = Path(tmp.name)
        self.file = self.home/'campaign-local/current.sp'
        self.payload = b'weapon fixture 1 5 30 25\n' + sweep.script_input({'maps/demo.gsc': SOURCE})

    def call(self, mode, route='........', **kw):
        return replay.worker(BUILD, self.home, 'demo', self.payload, mode, route,
                             skill=3 if mode != 'load' else 0, **kw)

    def test_continuation(self):
        control = replay.lines(self.call('run'))
        before = replay.lines(self.call('save'))
        self.assertIn('transition 6 next', before)
        self.assertFalse(any(s.startswith('stopped') for s in before))
        self.assertTrue(any(s.startswith('saved 2 ') and int(s.split()[2]) >= 4 for s in before))
        self.assertEqual(replay.frames(control), replay.frames(before))
        reload = replay.lines(self.call('load', '......'))
        self.assertIn('restored 2', reload)
        self.assertIn('transition 6 next', reload)
        self.assertEqual(replay.frames(control)[2:], replay.frames(reload))
        self.assertGreater(len({s.split()[-1] for s in replay.frames(reload)}), 1)
        replay.lines(self.call('continue', '...', at=4))
        self.assertIn('restored 4', replay.lines(self.call('load', '')))
        self.assertIn('restored 2', replay.lines(self.call('previous', '')))

    def test_pause_and_opening_save(self):
        self.payload = sweep.script_input({'maps/demo.gsc': b"""
            main() { savegame("start"); wait .15; changelevel("next", false); }
        """})
        before = replay.lines(self.call('save', '|..|.'))
        self.assertIn('saved 0 1', before)
        self.assertIn('transition 3 next', before)
        old = self.file.read_bytes()
        after = replay.lines(self.call('continue', '...'))
        self.assertIn('restored 0', after)
        self.assertEqual(replay.frames(before), replay.frames(after))
        self.assertEqual(old, self.file.read_bytes())
        self.assertFalse((self.file.parent/'previous.sp').exists())

    def test_reject_incompatible(self):
        replay.lines(self.call('save'))
        before = self.file.read_bytes()
        result = self.call('load', identity=hashlib.sha256(b'other').digest())
        self.assertNotEqual(result.returncode, 0)
        self.assertIn(b'game files have changed', result.stderr)
        self.assertNotIn(b'compiled', result.stdout)
        self.assertEqual(self.file.read_bytes(), before)

    def test_damaged_payload_with_valid_checksum(self):
        replay.lines(self.call('save'))
        good = self.file.read_bytes()
        progress, inputs, state = struct.unpack_from('<III', good, 92)
        start = 104 + progress + inputs
        for offset in (104, start-1, start, start+17, start+state//2, len(good)-5):
            with self.subTest(offset=offset):
                data = bytearray(good[:-4])
                data[offset] ^= 0xff
                self.file.write_bytes(data + struct.pack('<I', zlib.crc32(data)))
                result = self.call('load')
                self.assertEqual(result.returncode, 2, result.stderr)
                self.assertNotIn(b'restored ', result.stdout)
                self.assertNotIn(b'frame ', result.stdout)
        self.file.write_bytes(good)
        self.assertIn('restored 2', replay.lines(self.call('load')))


if __name__ == '__main__':
    unittest.main()
