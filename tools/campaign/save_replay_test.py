"""Headless real-VM checkpoint tests. No game installation required."""
import hashlib
from pathlib import Path
import struct
import sys
import tempfile
import unittest
import zlib

import save_fixture
import save_sweep as replay
import sweep

BUILD = Path(sys.argv.pop(1)).resolve()


class ReplayTests(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory(dir=BUILD)
        self.addCleanup(tmp.cleanup)
        self.home = Path(tmp.name)
        self.file = self.home/'campaign-local/current.sp'
        self.payload = save_fixture.scenario('demo')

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

    def test_resume_between_aim_selection_and_turn(self):
        clips = b"".join(b"clip "+name+b" 4 20 0\n" for name in
                         (b"low",b"flat",b"high",b"low_fire",b"flat_fire",b"high_fire"))
        self.payload = clips + sweep.script_input({'maps/demo.gsc': b'''
            #using_animtree("fixture");
            main() {
                e = spawn("script_model",(0,0,0));
                e setmodel("xmodel/test");
                e setanimknob(%shoot, 1, .1, 1);
                e setaimanims(%low,%flat,%high,%low_fire,%flat_fire,%high_fire);
                wait .1;
                savegame("aim");
                wait .05;
                e aimatpos((0,100,100));
                wait .15;
                changelevel("next", false);
            }
        '''})
        before = replay.lines(self.call('save'))
        self.assertIn('transition 6 next', before)
        after = replay.lines(self.call('load', '......'))
        self.assertIn('restored 2', after)
        self.assertEqual(replay.frames(before)[2:], replay.frames(after))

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

    def test_first_autosave_can_start_without_an_opening_save(self):
        self.payload = sweep.script_input({'maps/demo.gsc': b"""
            main() {
                if (!issavesuccessful()) return;
                id = savegamenocommit("first");
                if (issavesuccessful()) premature_stage();
                wait .05;
                if (!issaverecentlyloaded()) {
                    if (!issavesuccessful()) missing_stage();
                    commitsave(id);
                    if (issavesuccessful()) premature_commit();
                }
                wait .05;
                if (!issavesuccessful()) missing_commit();
                changelevel("next", false);
            }
        """})
        before = replay.lines(self.call('save', '..'))
        self.assertIn('transition 2 next', before)
        after = replay.lines(self.call('load', '..'))
        self.assertIn('restored 0', after)
        self.assertIn('transition 2 next', after)
        self.assertFalse((self.file.parent/'previous.sp').exists())

    def test_failed_autosave_allows_a_later_attempt(self):
        for command in ('savegame', 'savegamenocommit'):
            with self.subTest(command=command):
                self.payload = sweep.script_input({'maps/demo.gsc': b"""
                    main() {
                        REQUEST("failed");
                        if (issavesuccessful()) premature();
                        wait .05;
                        if (issavesuccessful() || issavesuccessful()) missed_failure();
                        wait .15;
                        if (!issavesuccessful()) return;
                        savegame("second");
                        wait .05;
                        if (!issavesuccessful()) missing_commit();
                        changelevel("next", false);
                    }
                """.replace(b'REQUEST', command.encode())})
                # Suppress the opening write. The later request must still be
                # made by the script, and replay must see the same failure.
                before = replay.lines(self.call('save', '.....', at=4))
                self.assertIn('checkpoint requested 4 second', before)
                self.assertIn('transition 5 next', before)
                after = replay.lines(self.call('load', '.'))
                self.assertIn('restored 4', after)
                self.assertIn('transition 5 next', after)

    def test_confirmation_is_post_commit_and_replayed(self):
        self.payload = sweep.script_input({'maps/demo.gsc': b"""
            main() {
                savegame("start");
                if (issavesuccessful()) premature();
                wait .05;
                if (!issavesuccessful()) missing_first_commit();
                wait .05;
                savegame("second");
                if (issavesuccessful()) stale_commit();
                wait .05;
                if (!issavesuccessful()) missing_second_commit();
                changelevel("next", false);
            }
        """})
        before = replay.lines(self.call('save', '...'))
        self.assertIn('saved 0 1', before)
        self.assertIn('saved 2 1', before)
        self.assertIn('transition 3 next', before)
        after = replay.lines(self.call('load', '.'))
        self.assertIn('restored 2', after)
        self.assertIn('transition 3 next', after)
        self.assertEqual(replay.frames(before)[2:], replay.frames(after))

    def test_deferred_save_keeps_capture_tick_and_rejects_stale_handles(self):
        self.payload = sweep.script_input({'maps/demo.gsc': b"""
            main() {
                savegame("opening");
                wait .05;
                first = savegamenocommit("expired");
                wait .05;
                second = savegamenocommit("table");
                commitsave(first);
                if (issavesuccessful()) stale_commit();
                wait .1;
                if (!issaverecentlyloaded()) {
                    if (!issavesuccessful()) missing_snapshot();
                    commitsave(second);
                    if (issavesuccessful()) premature_commit();
                }
                wait .05;
                if (!issavesuccessful()) missing_commit();
                changelevel("next", false);
            }
        """})
        before = replay.lines(self.call('save', '...'))
        self.assertIn('saved 0 1', before)
        self.assertIn('restored 0', replay.lines(self.call('load', '')))
        before = replay.lines(self.call('save', '.....'))
        self.assertIn('transition 5 next', before)
        self.assertIn('restored 0', replay.lines(self.call('previous', '')))
        original = self.file.read_bytes()
        after = replay.lines(self.call('continue', '...'))
        self.assertIn('restored 2', after)
        self.assertIn('transition 5 next', after)
        self.assertEqual(original, self.file.read_bytes())

    def test_reject_incompatible(self):
        replay.lines(self.call('save'))
        before = self.file.read_bytes()
        result = self.call('load', identity=hashlib.sha256(b'other').digest())
        self.assertNotEqual(result.returncode, 0)
        self.assertIn(b'game files have changed', result.stderr)
        self.assertNotIn(b'compiled', result.stdout)
        self.assertEqual(self.file.read_bytes(), before)

    def test_wrong_schema_and_missing_snapshot(self):
        replay.lines(self.call('save'))
        good = self.file.read_bytes()
        # A standalone save needs a snapshot even at tick zero. Only a
        # campaign profile can name the start of an unplayed stage.
        missing = bytearray(good[:108])
        struct.pack_into('<II', missing, 96, 0, 0)
        extra = bytearray(good[:-4])
        extra.insert(108, 0)
        struct.pack_into('<I', extra, 92, 5)
        older = bytearray(good[:-4])
        struct.pack_into('<I', older, 8, 0)
        for data, reason in [(missing, b'damaged'), (extra, b'damaged'), (older, b'version')]:
            with self.subTest(reason=reason, size=len(data)):
                self.file.write_bytes(data + struct.pack('<I', zlib.crc32(data)))
                result = self.call('load', '')
                self.assertEqual(result.returncode, 2)
                self.assertIn(reason, result.stderr)
                self.assertNotIn(b'compiled', result.stdout)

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
