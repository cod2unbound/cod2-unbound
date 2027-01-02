"""Campaign state machine tests use synthetic map names and a private profile."""
from pathlib import Path
import os
import struct
import sys
import tempfile
import unittest
from unittest.mock import patch
import window
import zipfile
import zlib

import progress
import save_sweep
import sweep

BUILD = Path(sys.argv.pop(1)).resolve()
IDENTITY = bytes(range(32))


def synthetic():
    script = []
    maps = {'movie_victory', 'credits'}
    for chapter in range(10):
        script.append(f'createMission({chapter}, "intro{chapter}");')
        maps.add(f'intro{chapter}')
        if chapter:
            prior = 0 if chapter == 3 else chapter-1
            script.append(f'addPreReq({prior});')
            if chapter == 4:
                script.append('addPreReq(2);')
        for level in range(3 if chapter < 7 else 2):
            name = f'map{chapter}_{level}'
            maps.add(name)
            script.append(f'addLevel("{name}", false);')
    return progress.order('\n'.join(script).encode(), maps)


class ProgressTests(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory(dir=BUILD)
        self.addCleanup(tmp.cleanup)
        self.home = Path(tmp.name)
        self.stages = synthetic()
        self.marker = self.home/'multiplayer'
        self.marker.write_bytes(b'untouched')
        self.file = self.home/'campaign-local/current.sp'

    def call(self, *args, **kwargs):
        return progress.profile(BUILD, self.home, self.stages, IDENTITY, *args, **kwargs)

    def test_progress_worker_uses_the_selected_unicode_folder(self):
        home = self.home/'José 日本語'
        home.mkdir()
        progress.profile(BUILD, home, self.stages, IDENTITY, 'new', skill=2)
        self.assertTrue((home/'campaign-local/current.sp').is_file())
        status = progress.profile(BUILD, home, self.stages, IDENTITY)
        self.assertEqual(status[0], 'profile intro0 2 0 0')
        self.assertFalse(self.file.exists())

    def test_window_artwork_from_installed_materials(self):
        with patch.object(sweep, 'read_member', return_value=(
                b'#define MISSION_01_IMAGE "winter"\r\n'
                b'#define MISSION_01_BACKGROUND_BOTTOM missing\n'
                b'#define MISSION_01_LEVEL_01_IMAGE ../path\n'
                b'#define MISSION_01_LEVEL_02_IMAGE valid\n')):
            art = window.artwork({'materials/winter', 'materials/valid'},
                                 {'ui/mission_select/missiondefs.menu': object()})
        self.assertEqual(art, {'MISSION_01_IMAGE': 'winter', 'MISSION_01_LEVEL_02_IMAGE': 'valid'})

    def test_launcher_titles_with_quotes(self):
        main = self.home/'main'
        main.mkdir(exist_ok=True)
        for number in (1, 2):
            with zipfile.ZipFile(main/f'localized_english_iw{number:02}.iwd', 'w') as archive:
                archive.writestr('localizedstrings/menu.str',
                                 'REFERENCE TITLE\r\nLANG_ENGLISH ""Test""\r\n'
                                 f'REFERENCE LABEL\r\nLANG_ENGLISH "Part {number}"\r\n')
        self.assertEqual(window.menu_words(self.home), {'@MENU_TITLE': '"Test"', '@MENU_LABEL': 'Part 2'})

    def test_launcher_status_and_choices(self):
        buttons = {s.name: '@TITLE' for s in self.stages if s.page and s.level != 1}
        buttons['map9_0'] = buttons.pop('intro9')
        stock = (None, {}, {}, self.stages, IDENTITY)
        with patch.object(window, 'labels', return_value=(['@CHAPTER']*23, buttons)), \
             patch.object(progress, 'replies', return_value={}):
            menu = window.Campaign(BUILD, self.home, stock)
        words = {'@TITLE': 'Sample mission', '@CHAPTER': 'Sample chapter'}
        summary = menu.launcher_status(words)
        self.assertEqual((summary['resume'], summary['skill'], summary['saved']), (None, 1, 0))
        self.assertFalse(summary['checkpoint'])
        self.assertEqual(len(summary['missions']), 27)
        self.assertEqual(summary['missions'][0], dict(title='Sample mission', chapter='Sample chapter',
                                                      unlocked=True, rank=0))
        self.assertFalse(summary['missions'][1]['unlocked'])
        self.assertFalse(self.file.exists())
        for call in (('new', None, None), ('continue', 1, None), ('select', 1, -1),
                     ('select', 0, 1), ('select', 3, 27), ('new', 4, None), ('credits', None, None)):
            with self.assertRaises(ValueError):
                menu.launcher_choice(*call)
            self.assertFalse(self.file.exists())
        self.assertEqual(menu.launcher_choice('new', 3, None), ('intro0', '3'))
        self.assertEqual(menu.launcher_status(words)['resume'], 0)
        self.call('complete', 'intro0')
        self.call('complete', 'map0_0')
        before = self.file.read_bytes()
        summary = menu.launcher_status(words)
        self.assertEqual(summary['resume'], 1)
        self.assertEqual(summary['missions'][0]['rank'], 4)
        self.assertTrue(summary['missions'][1]['unlocked'])
        self.assertGreater(summary['saved'], 0)
        self.assertEqual(menu.launcher_choice('continue', None, None), ('map0_1', '3'))
        self.assertEqual(self.file.read_bytes(), before)
        self.assertEqual(menu.launcher_choice('select', 0, 1), ('map0_1', '0'))
        self.assertEqual(menu.launcher_status(words)['missions'][0]['rank'], 4)
        self.assertEqual(self.marker.read_bytes(), b'untouched')

    def test_unreadable_current_keeps_slots_and_new_game_available(self):
        buttons = {s.name: '@LABEL' for s in self.stages if s.page and s.level != 1}
        stock = (None, {}, {}, self.stages, IDENTITY)
        with patch.object(window, 'labels', return_value=(['@LABEL']*23, buttons)), \
             patch.object(progress, 'replies', return_value={}):
            menu = window.Campaign(BUILD, self.home, stock)
        menu.choose('new 1')
        menu.advance('intro0', 'map0_0', '1')
        script = sweep.script_input({'maps/map0_0.gsc': b'main() { wait .05; savegame("here"); wait .1; }'})
        payload = progress.settings(self.stages, self.call()) + script
        result = save_sweep.worker(BUILD, self.home, 'map0_0', payload, 'profile', '.', identity=IDENTITY)
        self.assertIn('saved 1 1', save_sweep.lines(result))
        valid = self.file.read_bytes()
        menu.manifest(slots=True)
        for i in range(1, 5):
            slot = self.home/f'slot-{i}'/'campaign-local'
            slot.mkdir()
            (slot/'current.sp').write_bytes(valid)
        foreign = bytearray(valid[:-4])
        foreign[60] ^= 1
        old = bytearray(valid)
        old[8] ^= 1
        for reason, data in [('damaged', valid[:-1]), ('version', bytes(old)),
                             ('content', foreign + struct.pack('<I', zlib.crc32(foreign)))]:
            with self.subTest(reason=reason):
                self.file.write_bytes(data)
                before = set(self.file.parent.iterdir())
                with self.assertRaises(ValueError):
                    menu.choose('continue')
                self.assertEqual(menu.launcher_status({}), dict(version=1, state=reason))
                rows = menu.manifest(slots=True).splitlines()
                self.assertEqual(rows[0], b'0 1 27')
                self.assertTrue(all(row.startswith(b'saved 0 1 ') for row in rows[-4:]))
                self.assertEqual(set(self.file.parent.iterdir()), before)
                self.assertEqual(menu.choose('load 4'), ('map0_0', '1'))
                self.assertEqual(self.file.read_bytes(), data)
                self.assertEqual(menu.launcher_choice('new', 2, None), ('intro0', '2'))
                copies = list(self.file.parent.glob('saved-*.sp'))
                self.assertIn(data, [f.read_bytes() for f in copies])
                self.assertEqual((self.home/'slot-4/campaign-local/current.sp').read_bytes(), valid)
        self.assertEqual(self.marker.read_bytes(), b'untouched')

    def test_window_save_list_preserves_continue(self):
        buttons = {s.name: '@LABEL' for s in self.stages if s.page and s.level != 1}
        stock = (None, {}, {}, self.stages, IDENTITY)
        with patch.object(window, 'labels', return_value=(['@LABEL']*23, buttons)), \
             patch.object(progress, 'replies', return_value={}):
            menu = window.Campaign(BUILD, self.home, stock)
        menu.choose('new 1')
        menu.advance('intro0', 'map0_0', '1')
        active = self.file.read_bytes()
        # The last chapter can link directly to the level instead of its film.
        buttons['map9_0'] = buttons.pop('intro9')
        self.assertEqual(menu.level_index('map9_0'), list(buttons).index('map9_0'))
        self.assertEqual(len(menu.manifest().splitlines()), 61)
        self.assertEqual(menu.manifest(slots=True).splitlines()[-4:], [b'empty']*4)
        one = self.home/'slot-1'
        progress.profile(BUILD, one, self.stages, IDENTITY, 'new', skill=3)
        progress.profile(BUILD, one, self.stages, IDENTITY, 'complete', 'intro0')
        with self.assertRaises(ValueError):
            menu.choose('load 1')  # No checkpoint yet.
        script = sweep.script_input({'maps/map0_0.gsc': b'main() { wait .05; savegame("here"); wait .1; }'})
        status = progress.profile(BUILD, one, self.stages, IDENTITY)
        payload = progress.settings(self.stages, status) + script
        result = save_sweep.worker(BUILD, one, 'map0_0', payload, 'profile', '.', identity=IDENTITY)
        self.assertIn('saved 1 1', save_sweep.lines(result))
        with patch.object(window, 'labels', return_value=(['@LABEL']*23, buttons)), \
             patch.object(progress, 'replies', return_value={}):
            saved = window.Campaign(BUILD, one, stock)
        slot = one/'campaign-local/current.sp'
        first = 1750000000123456000
        os.utime(slot, ns=(first, first))
        info = saved.launcher_status({})
        self.assertTrue(info['checkpoint'])
        for action, index in (('new', None), ('select', 0)):
            with self.assertRaises(ValueError):
                saved.launcher_choice(action, 0, index)
            with self.assertRaises(ValueError):
                saved.launcher_choice(action, 0, index, info['revision']-1)
            self.assertEqual(saved.launcher_status({}), info)
        self.assertRegex(menu.manifest(slots=True).splitlines()[-4], rb'^saved 0 3 [0-9]+$')
        self.assertEqual(menu.choose('load 1'), ('map0_0', '3'))
        self.assertEqual(menu.loading, one)
        self.assertEqual(self.file.read_bytes(), active)
        self.assertEqual(menu.choose('continue'), ('map0_0', '1'))
        self.assertIsNone(menu.loading)
        for choice in ('load 0', 'load 5', 'load ../1', 'load 2', 'load 1;quit'):
            with self.assertRaises(ValueError):
                menu.choose(choice)
        # Two different checkpoints can share the time displayed by the launcher.
        later = first + 500000000
        os.utime(slot, ns=(later, later))
        updated = saved.launcher_status({})
        self.assertEqual(updated['saved'], info['saved'])
        before = slot.read_bytes()
        with self.assertRaisesRegex(ValueError, 'checkpoint changed'):
            saved.launcher_choice('new', 0, None, info['revision'])
        self.assertEqual(slot.read_bytes(), before)
        self.assertEqual(saved.launcher_choice('new', 0, None, updated['revision']), ('intro0', '0'))
        self.assertFalse(saved.launcher_status({})['checkpoint'])
        slot.write_bytes(slot.read_bytes()[:-1])
        self.assertEqual(menu.manifest(slots=True).splitlines()[-4], b'damaged')
        with self.assertRaises(ValueError):
            menu.choose('load 1')
        self.assertIsNone(menu.loading)
        self.assertEqual(self.file.read_bytes(), active)
        linked = self.home/'slot-2'
        linked.rmdir()
        linked.symlink_to(one, target_is_directory=True)
        self.assertEqual(menu.manifest(slots=True).splitlines()[-3], b'damaged')
        with self.assertRaises(ValueError):
            menu.choose('load 2')
        self.assertEqual(self.file.read_bytes(), active)

    def test_window_difficulty_restarts_the_current_level(self):
        stock = (None, {}, {}, self.stages, IDENTITY)
        with patch.object(window, 'labels', return_value=([], {})), \
             patch.object(progress, 'replies', return_value={}):
            menu = window.Campaign(BUILD, self.home, stock)
        with self.assertRaises(ValueError):
            menu.choose('difficulty 1')
        self.assertFalse(self.file.exists())
        self.assertEqual(menu.choose('new 3'), ('intro0', '3'))
        before = self.file.read_bytes()
        with self.assertRaises(ValueError):
            menu.choose('difficulty 1')
        self.assertEqual(self.file.read_bytes(), before)
        self.call('complete', 'intro0')
        # The first level has no separate button. Do not replay its briefing.
        self.assertEqual(menu.choose('difficulty 2'), ('map0_0', '2'))
        self.call('complete', 'map0_0')
        for skill in (1, 0, 3, 2):
            self.assertEqual(menu.choose(f'difficulty {skill}'), ('map0_1', str(skill)))
            self.assertIn('stage map0_0 1 3', self.call())
        before = self.file.read_bytes()
        for bad in ('difficulty -1', 'difficulty 4', 'difficulty 1 map0_0', 'difficulty 2;quit'):
            with self.assertRaises(ValueError):
                menu.choose(bad)
            self.assertEqual(self.file.read_bytes(), before)
        self.assertEqual(self.marker.read_bytes(), b'untouched')

    def test_window_choices_and_checkpoint_ownership(self):
        # The first button of a chapter selects its introduction.
        buttons = {s.name: '@LABEL' for s in self.stages if s.page and s.level != 1}
        stock = (None, {}, {}, self.stages, IDENTITY)
        with patch.object(window, 'labels', return_value=(['@LABEL']*23, buttons)), \
             patch.object(progress, 'replies', return_value={}):
            menu = window.Campaign(BUILD, self.home, stock)
        self.assertEqual(menu.manifest().splitlines()[0], b'0 1 27')
        self.assertEqual(menu.choose('new 3'), ('intro0', '3'))
        self.assertEqual(menu.advance('intro0', 'map0_0', '3'), ('map0_0', '3'))
        self.assertEqual(menu.manifest().splitlines()[0], b'1 3 27')
        old = self.file.read_bytes()
        for choice in ('new 4', 'select 1 0', 'select 27 1', 'continue;quit'):
            with self.assertRaises(ValueError):
                menu.choose(choice)
            self.assertEqual(self.file.read_bytes(), old)
        self.assertEqual(menu.choose('credits'), ('credits', '1'))
        self.assertIsNone(menu.advance('credits', 'training', '1'))
        self.assertEqual(self.file.read_bytes(), old)
        self.assertEqual(menu.choose('continue'), ('map0_0', '3'))
        self.assertEqual(menu.advance('map0_0', 'map0_1', '2'), ('map0_1', '2'))
        self.assertEqual(menu.choose('select 1 0'), ('map0_1', '0'))
        script = sweep.script_input({'maps/map0_1.gsc': b'main() { wait .05; savegame("here"); wait .1; }'})
        payload = progress.settings(self.stages, self.call('continue')) + script
        result = save_sweep.worker(BUILD, self.home, 'map0_1', payload, 'profile', '.', identity=IDENTITY)
        self.assertIn('saved 1 1', save_sweep.lines(result))
        self.assertEqual(menu.choose('continue'), ('map0_1', '0'))
        self.assertIn('profile map0_1 0 0 1', self.call())
        self.assertEqual(menu.choose('restart'), ('map0_1', '0'))
        self.assertIn('profile map0_1 0 0 0', self.call())
        self.assertIn('stage map0_0 1 3', self.call())

    def test_whole_campaign(self):
        self.assertIn('profile - 1 0 0', self.call())
        with self.assertRaises(ValueError):
            self.call('continue')
        for skill in range(4):
            self.call('new', skill=skill)
            for i, stage in enumerate(self.stages):
                self.assertIn(f'profile {stage.name} {skill} 0 0', self.call('restart'))
                self.call('complete', stage.name)
                if i < 38:
                    self.assertIn(f'profile {self.stages[i+1].name} {skill} 0 0', self.call('continue'))
            self.assertIn(f'profile credits {skill} 1 0', self.call())
            with self.assertRaises(ValueError):
                self.call('continue')
            self.file.unlink()
        self.assertEqual(self.marker.read_bytes(), b'untouched')

    def test_replaying_finished_chapters(self):
        self.call('new', skill=3)
        for stage in self.stages:
            self.call('complete', stage.name)
        self.call('new', skill=0)
        for stage in self.stages:
            self.assertIn(f'profile {stage.name} 0 0 0', self.call('continue'))
            self.call('complete', stage.name)
        self.assertIn('stage map0_0 1 4', self.call())
        self.assertIn('profile credits 0 1 0', self.call())

    def test_branches_and_difficulty(self):
        self.call('new', skill=3)
        for stage in self.stages[:4]:
            self.call('complete', stage.name)
        status = self.call()
        self.assertIn('stage intro1 1 0', status)
        self.assertIn('stage intro3 1 0', status)
        self.assertIn('stage intro4 0 0', status)
        self.call('select', 'intro3', 2)
        for stage in self.stages[12:16]:
            self.call('complete', stage.name)
        self.assertIn('profile intro1 2 0 0', self.call())
        self.call('select', 'map0_0', 0)
        self.call('complete', 'map0_0')
        self.assertIn('stage map0_0 1 4', self.call())
        self.assertIn('stage map3_0 1 3', self.call())

    def test_wrong_map_locked_and_invalid_skill(self):
        self.call('new')
        old = self.file.read_bytes()
        for args in [('select', 'intro1'), ('select', 'map0_1'), ('select', 'credits'),
                     ('select', 'missing'), ('complete', 'map0_0'), ('new', '-', 4)]:
            with self.assertRaises(ValueError):
                self.call(*args)
            self.assertEqual(self.file.read_bytes(), old)
        # Recomputed CRC cannot legitimize an impossible completion history.
        b = bytearray(old[:-4])
        b[104+12+6] = 4
        self.file.write_bytes(b + struct.pack('<I', zlib.crc32(b)))
        with self.assertRaisesRegex(ValueError, 'damaged'):
            self.call('continue')

    def test_battle_detail_is_frozen_until_restart(self):
        self.call('select', 'map0_0', 2)
        script = sweep.script_input({'maps/map0_0.gsc': b"""
            main() {
                if (getcvarint("scr_moscow_fx") && !getcvarint("scr_rhine_fast")) {
                    wait .05;
                    savegame("reduced");
                }
                wait .1;
                missionsuccess("map0_1", false);
            }
        """})
        def run(route):
            payload = progress.settings(self.stages, self.call('continue')) + script
            return save_sweep.lines(save_sweep.worker(BUILD, self.home, 'map0_0', payload,
                                                      'profile', route, identity=IDENTITY))

        # A fresh Full journal has the same layout as earlier builds.
        original = self.file.read_bytes()
        self.assertEqual(struct.unpack_from('<I', original, 92), (52,))
        self.assertNotIn('saved 1 1', run('.'))
        settings = bytearray(original[:-4])
        settings.extend(b'BD10100001111001\0')
        struct.pack_into('<I', settings, 92, 69)
        for pos in (156, 159, 172):
            damaged = settings.copy()
            damaged[pos] = ord('x')
            self.file.write_bytes(damaged + struct.pack('<I', zlib.crc32(damaged)))
            with self.assertRaisesRegex(ValueError, 'damaged'):
                self.call('continue')
        self.file.write_bytes(settings + struct.pack('<I', zlib.crc32(settings)))
        self.assertIn('saved 1 1', run('.'))
        self.assertEqual(self.file.read_bytes()[156:173], settings[156:173])
        after = run('...')
        self.assertIn('restored 1', after)
        self.assertIn('outcome success map0_1', after)
        self.call('restart_level')
        self.assertEqual(self.file.read_bytes(), original)
        self.assertNotIn('saved 1 1', run('.'))

    def test_script_success_after_restart(self):
        self.call('select', 'map0_0', 2)
        script = sweep.script_input({'maps/map0_0.gsc': b"""
            main() {
                wait .05;
                savegame("before_end");
                wait .10;
                missionsuccess("map0_1", false);
            }
        """})
        def run(route):
            payload = progress.settings(self.stages, self.call('restart')) + script
            return save_sweep.lines(save_sweep.worker(BUILD, self.home, 'map0_0', payload,
                                                      'profile', route, identity=IDENTITY))
        self.assertIn('saved 1 1', run('.'))
        after = run('...')
        self.assertIn('restored 1', after)
        self.assertIn('outcome success map0_1', after)
        with self.assertRaises(ValueError):
            self.call('complete', 'map0_0', target='map0_2')
        self.assertIn('stage map0_1 0 0', self.call())
        target = after[-1].split()[-1]
        self.assertIn('selected map0_1 2 0', self.call('complete', 'map0_0', target=target))
        self.assertIn('stage map0_0 1 3', self.call())

    def test_training_choice_during_a_checkpoint(self):
        # Some missions branch on the name, others on the numeric setting.
        # Exercise each value on entry and as a change from a different one.
        for skill in range(4):
            with self.subTest(skill=skill):
                self.check_training_choice((skill + 1) % 4, skill)

    def check_training_choice(self, initial, skill):
        names = (b'easy', b'medium', b'hard', b'fu')
        self.call('select', 'map0_0', initial)
        script = sweep.script_input({'maps/map0_0.gsc': b"""
            check_skill(number, name) {
                if (getcvarint("g_gameskill") != number) wrong_dvar();
                if (getdifficulty() != name) wrong_skill();
            }
            main() {
                check_skill(%d, "%s");
                level.player openmenu("invert_axis1");
                level.player waittill("menuresponse", menu, reply);
                if (reply != "try_invert") bad_choice();
                level.player openmenu("moscow_difficulty");
                savegame("prompt");
                level.player waittill("menuresponse", menu, reply);
                if (reply != "choose_skill") bad_choice();
                check_skill(%d, "%s");
                savegame("new_skill");
                wait .1;
                check_skill(%d, "%s");
                missionsuccess("map0_1", false);
            }
        """ % (initial, names[initial], skill, names[skill], skill, names[skill])})
        def run(route):
            settings = progress.settings(self.stages, self.call('restart'))
            choices = bytes([1, 2, 2, 1, 3, 4, 5, 6, 7, 8])
            payload = settings[:-10] + choices + script
            return save_sweep.worker(BUILD, self.home, 'map0_0', payload, 'profile', route, identity=IDENTITY)
        self.assertIn(b'choice is not available', run('4').stderr)
        before = save_sweep.lines(run('y'))
        self.assertIn('prompt moscow_difficulty', before)
        self.assertIn('saved 1 1', before)
        self.assertIn(f'profile map0_0 {initial} 0 1', self.call('continue'))
        after = save_sweep.lines(run(f'{skill + 1}..'))
        self.assertIn('restored 1', after)
        self.assertIn('saved 2 1', after)
        self.assertIn(f'profile map0_0 {skill} 0 2', self.call('continue'))
        final = save_sweep.lines(run('..'))
        self.assertIn('restored 2', final)
        self.assertIn(f'difficulty {skill}', final)
        self.assertIn('outcome success map0_1', final)
        self.assertEqual(save_sweep.frames(after)[1:], save_sweep.frames(final))
        self.assertIn(f'selected map0_1 {skill} 0', self.call('complete', 'map0_0'))
        self.assertIn(f'stage map0_0 1 {skill + 1}', self.call())

    def test_direct_session_has_unplayed_levels(self):
        script = sweep.script_input({'maps/demo.gsc': b"""
            main() {
                slots = getcvar("mis_difficulty");
                if (slots[16] != "0" || slots[49] != "0" || slots.size != 50) bad_slots();
                wait .1;
            }
        """})
        result = save_sweep.worker(BUILD, self.home, 'demo', script, 'run', '..')
        lines = save_sweep.lines(result)
        self.assertNotIn('stopped function bad_slots', lines)
        self.assertEqual(len(save_sweep.frames(lines)), 2)
        self.assertTrue(all(' live ' in frame for frame in save_sweep.frames(lines)))

    def test_failure_retains_the_checkpoint(self):
        self.call('new', skill=2)
        script = sweep.script_input({'maps/intro0.gsc': b"""
            main() {
                if (getcvarint("mis_01") != 1 || getcvarint("mis_02") != 0) bad_unlock();
                if (getcvarint("g_gameskill") != 2) bad_skill();
                wait .05;
                savegame("auto");
                wait .10;
                missionfailed();
            }
        """})
        def run(route):
            payload = progress.settings(self.stages, self.call('restart')) + script
            return save_sweep.lines(save_sweep.worker(BUILD, self.home, 'intro0', payload,
                                                      'profile', route, identity=IDENTITY))
        before = run('....')
        self.assertIn('saved 1 1', before)
        self.assertIn('outcome failure -', before)
        stored = self.file.read_bytes()
        restored = run('..')
        self.assertIn('restored 1', restored)
        self.assertEqual(save_sweep.frames(before)[1:], save_sweep.frames(restored))
        self.assertIn('outcome failure -', restored)
        self.assertEqual(self.file.read_bytes(), stored)
        self.assertIn('stage intro1 0 0', self.call())

    def test_recover_verifies_before_replacing(self):
        self.call('new', skill=2)
        script = sweep.script_input({'maps/intro0.gsc': b'main() { wait 1; }'})
        def run(mode, route, at, source=script):
            status = self.call('recover' if mode == 'recover' else 'continue')
            payload = progress.settings(self.stages, status) + source
            return save_sweep.worker(BUILD, self.home, 'intro0', payload, mode, route,
                                     at=at, identity=IDENTITY)
        save_sweep.lines(run('profile', '..', 1))
        good = self.file.read_bytes()
        save_sweep.lines(run('profile', '..', 2))
        backup = self.file.parent/'previous.sp'
        self.assertEqual(backup.read_bytes(), good)
        self.file.write_bytes(b'broken')
        with self.assertRaisesRegex(ValueError, 'damaged'):
            self.call('continue')
        changed = sweep.script_input({'maps/intro0.gsc': b'main() { wait 2; }'})
        self.assertNotEqual(run('recover', '', 0, changed).returncode, 0)
        self.assertEqual(self.file.read_bytes(), b'broken')
        self.assertEqual(backup.read_bytes(), good)
        self.assertIn('restored 1', save_sweep.lines(run('recover', '', 0)))
        self.assertEqual(self.file.read_bytes(), good)
        self.assertEqual(backup.read_bytes(), good)
        self.assertIn('profile intro0 2 0 1', self.call('continue'))

    def test_archive_validation(self):
        for text in [b'', b'createMission(0,"intro");', b'addLevel("unused");']:
            with self.assertRaises(ValueError):
                progress.order(text, set())


if __name__ == '__main__':
    unittest.main()
