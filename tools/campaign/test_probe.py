"""Small synthetic cases. The licensed sweep is a separate, explicit check."""
from io import StringIO
import json
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch
import zipfile

import sweep
import play

BUILD = Path(sys.argv.pop(1))


class ScriptTests(unittest.TestCase):
    # export-begin: app
    def test_campaign_setup_only_accepts_a_fixture(self):
        package = Path(__file__).resolve().parents[1]/'windows/package'
        with patch.object(sys, 'path', [str(package), *sys.path]):
            import stage_campaign
        with patch.dict(stage_campaign.os.environ, {'COD2_UNBOUND_CAMPAIGN': '0'}), \
             patch.object(stage_campaign.release, 'has_fixture_identity', return_value=False) as fixture, \
             patch.object(stage_campaign.release, 'stage') as stage:
            with self.assertRaisesRegex(ValueError, 'Enable the local campaign'):
                stage_campaign.main()
            fixture.assert_not_called()
            stage_campaign.os.environ['COD2_UNBOUND_CAMPAIGN'] = '1'
            with self.assertRaisesRegex(ValueError, 'fixture launcher'):
                stage_campaign.main()
            stage.assert_not_called()
    # export-end

    def test_stage_campaign_program(self):
        import stage
        for system in ('macos', 'windows', 'linux'):
            with self.subTest(system=system), tempfile.TemporaryDirectory() as folder:
                root = Path(folder)
                build = root/'build'
                (build/'campaign').mkdir(parents=True)
                output = root/'test install/Campaign'
                suffix = '.exe' if system == 'windows' else ''
                for name in ('campaign_client', 'campaign/campaign'):
                    (build/(name+suffix)).write_bytes(b'local stub')
                (build/'campaign/private.sp').write_bytes(b'do not ship')
                (build/'campaign/campaign_map').write_bytes(b'probe')
                (build/'iw_00.iwd').write_bytes(b'not game data')
                with self.assertRaises(FileNotFoundError):
                    stage.install(build, output, system)
                self.assertFalse(output.exists())
                library = {'macos': 'campaign/libcampaign_vm.dylib', 'windows': 'libcampaign_vm.dll',
                           'linux': 'campaign/libcampaign_vm.so'}[system]
                (build/library).write_bytes(b'local library')
                manifest = stage.install(build, output, system)
                self.assertEqual(sorted(manifest), sorted(p.relative_to(output).as_posix()
                                                         for p in output.rglob('*') if p.is_file()))
                self.assertTrue((output/library).is_file())
                self.assertTrue((output/('campaign_client'+suffix)).stat().st_mode & 0o100)
                self.assertFalse((output/'campaign/campaign_map').exists())
                self.assertFalse(list(output.rglob('*.sp')))
                self.assertFalse(list(output.rglob('*.iwd')))
                self.assertEqual(set(manifest), {'campaign_client'+suffix, 'campaign/campaign'+suffix,
                                                 'campaign/fight.gsc', library})
                self.assertTrue((output/('campaign/campaign'+suffix)).stat().st_mode & 0o100)
                self.assertEqual((output/'campaign/fight.gsc').read_bytes(),
                                 Path(__file__).with_name('fight.gsc').read_bytes())
                marker = output/'keep'
                marker.write_bytes(b'other installation')
                with self.assertRaises(FileExistsError):
                    stage.install(build, output, system)
                self.assertEqual(marker.read_bytes(), b'other installation')

    def launcher(self, root, *args):
        return ['play.py', '--data', str(root/'game'), '--output', str(root/'local'),
                '--client', str(root/'client'), '--workers', str(root/'workers'), *args]

    def test_campaign_launcher_status(self):
        with tempfile.TemporaryDirectory() as folder, patch.object(play, 'run_client') as run:
            root = Path(folder)
            args = self.launcher(root, '--campaign', 'status')
            def read():
                with patch.object(sys, 'argv', args), patch.object(sys, 'stdout', StringIO()) as out:
                    self.assertEqual(play.main(), 0)
                    return json.loads(out.getvalue())
            self.assertEqual(read(), dict(version=1, state='missing'))
            main = root/'game/main'
            main.mkdir(parents=True)
            for number in range(16):
                (main/f'iw_{number:02}.iwd').touch()
            self.assertEqual(read()['state'], 'unavailable')
            for path in ('client', 'workers/campaign_progress', 'workers/campaign_menu'):
                binary = root/(path + ('.exe' if sys.platform == 'win32' else ''))
                binary.parent.mkdir(exist_ok=True)
                binary.touch(mode=0o700)
            if sys.platform == 'win32':
                args[args.index('--client')+1] += '.exe'
            # All archives are present. An invalid archive, a failed worker
            # or a read-only profile cannot be fixed by browsing for them.
            self.assertEqual(read()['state'], 'unavailable')
            with patch.object(play.progress, 'stock'), patch.object(play.window, 'Campaign') as factory:
                for error in (PermissionError('read only'), FileNotFoundError('worker')):
                    factory.side_effect = error
                    self.assertEqual(read()['state'], 'unavailable')
                factory.side_effect = None
                menu = factory.return_value
                menu.launcher_status.side_effect = PermissionError('worker')
                self.assertEqual(read()['state'], 'unavailable')
                menu.launcher_status.side_effect = ValueError('invalid version')
                self.assertEqual(read()['state'], 'damaged')
                menu.launcher_status.side_effect = None
                menu.launcher_status.return_value = dict(version=1, state='ready')
                self.assertEqual(read(), menu.launcher_status.return_value)
                menu.launcher_choice.assert_not_called()
                factory.side_effect = FileExistsError('Profile path is occupied')
                self.assertEqual(read()['state'], 'damaged')
            self.assertFalse((root/'local').exists())
            run.assert_not_called()

    def test_campaign_launcher_start(self):
        with tempfile.TemporaryDirectory() as folder, patch.object(play, 'run_client') as run, \
             patch.object(play.progress, 'stock'), patch.object(play.window, 'Campaign') as factory, \
             patch.dict(play.os.environ, {'COD2_MAC_SHADER_CACHE': folder}):
            root = Path(folder)
            args = self.launcher(root, '--campaign', 'select', '--mission', '2', '--skill', '3')
            menu = factory.return_value
            menu.home = root/'local/window-profile'
            menu.launcher_choice.return_value = ('custom', '3')
            menu.manifest.return_value = b'menu'
            menu.payload.return_value = b'stage'
            run.return_value.returncode = 0
            with patch.object(sys, 'argv', args):
                self.assertEqual(play.main(), 0)
            menu.launcher_choice.assert_called_once_with('select', 3, 2, None)
            _, _, payload, env = run.call_args.args
            self.assertEqual(payload, b'menustage')
            self.assertEqual(env['COD2_CAMPAIGN_PROFILE'], str(menu.home))
            self.assertEqual(env['COD2_CAMPAIGN_MAP'], 'custom')
            self.assertEqual(env['COD2_CAMPAIGN_SKILL'], '3')
            self.assertNotIn('COD2_CAMPAIGN_MENU', env)

    def test_campaign_excludes_a_second_launcher_until_exit(self):
        with tempfile.TemporaryDirectory() as folder, patch.object(play, 'run_client') as run, \
             patch.object(play.progress, 'stock'), patch.object(play.window, 'Campaign') as factory, \
             patch.dict(play.os.environ, {'COD2_MAC_SHADER_CACHE': folder}):
            root = Path(folder)
            args = self.launcher(root, '--campaign', 'new', '--skill', '1')
            menu = factory.return_value
            menu.home = root/'local/window-profile'
            menu.launcher_choice.return_value = ('custom', '1')
            def client(cmd, home, payload, env):
                # Another launcher must fail before it can replace the checkpoint.
                run.side_effect = None
                run.return_value.returncode = 0
                self.assertEqual(play.main(), 28)
                self.assertEqual(menu.launcher_choice.call_count, 1)
                return subprocess.CompletedProcess(cmd, 0)
            run.side_effect = client
            with patch.object(sys, 'argv', args):
                self.assertEqual(play.main(), 0)
                self.assertEqual(play.main(), 0)
            self.assertEqual(menu.launcher_choice.call_count, 2)

    def test_changed_checkpoint_has_a_separate_launcher_exit(self):
        with tempfile.TemporaryDirectory() as folder, patch.object(play, 'run_client') as run, \
             patch.object(play.progress, 'stock'), patch.object(play.window, 'Campaign') as factory, \
             patch.dict(play.os.environ, {'COD2_MAC_SHADER_CACHE': folder}):
            root = Path(folder)
            args = self.launcher(root, '--campaign', 'new', '--skill', '1', '--replace', '999')
            menu = factory.return_value
            menu.launcher_choice.side_effect = play.window.CheckpointChanged('The checkpoint changed.')
            with patch.object(sys, 'argv', args):
                self.assertEqual(play.main(), 27)
            run.assert_not_called()

    def test_failed_continue_returns_to_the_menu_with_slots(self):
        with tempfile.TemporaryDirectory() as folder, patch.object(play, 'run_client') as run, \
             patch.object(play.progress, 'stock'), patch.object(play.window, 'Campaign') as factory, \
             patch.dict(play.os.environ, {'COD2_MAC_SHADER_CACHE': folder}):
            root = Path(folder)
            args = self.launcher(root, '--campaign', 'continue')
            menu = factory.return_value
            menu.home = root/'local/window-profile'
            menu.loading = None
            menu.launcher_choice.return_value = ('custom', '1')
            menu.manifest.return_value = b'menu'
            menu.payload.return_value = b'stage'
            calls = []
            def client(cmd, home, payload, env):
                calls.append((payload, env.copy()))
                return subprocess.CompletedProcess(cmd, 26 if len(calls) == 1 else 0)
            run.side_effect = client
            with patch.object(sys, 'argv', args):
                self.assertEqual(play.main(), 0)
            self.assertEqual(len(calls), 2)
            payload, env = calls[1]
            self.assertEqual(payload, b'menu')
            self.assertEqual(env['COD2_CAMPAIGN_MENU'], '1')
            self.assertEqual(env['COD2_CAMPAIGN_LOAD_ERROR'], '1')
            self.assertNotIn('COD2_CAMPAIGN_PROFILE', env)
            self.assertNotIn('COD2_CAMPAIGN_READ_SLOT', env)
            menu.manifest.assert_called_with(slots=True)
            menu.advance.assert_not_called()
            menu.choose.assert_not_called()

    def test_failure_panel_is_limited_even_without_a_checkpoint(self):
        with tempfile.TemporaryDirectory() as folder, patch.object(play, 'run_client') as run, \
             patch.object(play.progress, 'stock'), patch.object(play.window, 'Campaign') as factory, \
             patch.dict(play.os.environ, {'COD2_MAC_SHADER_CACHE': folder,
                                         'COD2_CAMPAIGN_FAILURE_CHOICE': 'load'}):
            root = Path(folder)
            args = self.launcher(root, '--check', '--session', folder)
            (root/'custom.route').touch()
            menu = factory.return_value
            menu.home = root/'local/session-profile'
            menu.credits = False
            menu.loading = None
            menu.choose.return_value = ('custom', '1')
            menu.profile.return_value = ['profile custom 1 0 0']
            menu.manifest.return_value = b'menu'
            menu.payload.return_value = b'stage'
            exits = iter([24, 23, 24, 20, 23, 1])
            def client(cmd, home, payload, env):
                (home/'selection').write_text('continue')
                return subprocess.CompletedProcess(cmd, next(exits))
            run.side_effect = client
            with patch.object(sys, 'argv', args), patch.object(sys, 'stderr', StringIO()) as log:
                with self.assertRaises(SystemExit):
                    play.main()
                self.assertIn('Three retries exhausted.', log.getvalue())
            self.assertEqual(run.call_count, 5)
            menu.manifest.assert_called_with(slots=True)

    def test_clean_handoff_removes_only_the_finished_run(self):
        with tempfile.TemporaryDirectory() as folder, patch.object(play, 'run_client') as run, \
             patch.object(play.progress, 'stock'), patch.object(play.window, 'Campaign') as factory, \
             patch.dict(play.os.environ, {'COD2_MAC_SHADER_CACHE': folder}):
            root = Path(folder)
            args = self.launcher(root, '--campaign', 'continue')
            menu = factory.return_value
            menu.home = root/'local/window-profile'
            menu.launcher_choice.return_value = ('custom', '1')
            old = root/'local/campaign-unrelated'
            old.mkdir(parents=True)
            homes = []
            def client(cmd, home, payload, env):
                homes.append(home)
                (home/'diagnostic').write_text('session')
                return subprocess.CompletedProcess(cmd, 22 if len(homes) == 1 else 1)
            run.side_effect = client
            with patch.object(sys, 'argv', args):
                self.assertEqual(play.main(), 1)
            self.assertFalse(homes[0].exists())
            self.assertTrue((homes[1]/'diagnostic').is_file())
            self.assertTrue(menu.home.is_dir())
            self.assertTrue(old.is_dir())

    @unittest.skipIf(sys.platform == 'win32', 'The Windows client uses virtual roots')
    def test_path_limits_before_replacing_a_checkpoint(self):
        with tempfile.TemporaryDirectory() as folder, patch.object(play.progress, 'stock') as stock, \
             patch.dict(play.os.environ, {'COD2_MAC_SHADER_CACHE': folder}):
            root = Path(folder)
            for place in ('--data', '--output'):
                args = self.launcher(root, '--campaign', 'status')
                args[args.index(place)+1] = str(root/('é'*80))
                with patch.object(sys, 'argv', args), patch.object(sys, 'stdout', StringIO()) as out:
                    self.assertEqual(play.main(), 0)
                    self.assertEqual(json.loads(out.getvalue())['state'], 'unavailable')
                args[-1:] = ['new', '--skill', '1']
                with patch.object(sys, 'argv', args), patch.object(sys, 'stderr', StringIO()):
                    with self.assertRaises(SystemExit):
                        play.main()
            stock.assert_not_called()

    def test_campaign_launcher_invalid(self):
        with tempfile.TemporaryDirectory() as folder, patch.object(play.progress, 'stock') as stock, \
             patch.object(sys, 'stderr', StringIO()):
            for bad in ('--campaign select --skill 2', '--campaign new', '--mission 0',
                        '--campaign continue --skill 1', '--campaign status --check',
                        '--campaign new --skill 3 --map moscow', '--campaign status --mission 2',
                        '--campaign continue --replace 42', '--campaign continue --play-errors', '--campaign continue --menu'):
                args = self.launcher(Path(folder), *bad.split())
                with patch.object(sys, 'argv', args), self.assertRaises(SystemExit) as caught:
                    play.main()
                self.assertEqual(caught.exception.code, 2)
            stock.assert_not_called()

    def test_drive_waypoint_view(self):
        self.assertEqual(play.drive_route(['sight 48', 'go 1 2 3 12 c 95 -8', 'via 3 . -90 2',
                                           'via 4 .']),
                         '@48 ^95.0 -8.0 0 0 1.0 2.0 3.0 12.0 c;'
                         '@48 ^-90.0 2.0 3 0 0 0 0 14 .;@48 4 0 0 0 0 14 .;')
        for bad in ('via 9 . -90', 'via 9 . nan 0', 'via 3 . 361 5', 'go 1 2 3 5 . 5 86',
                    'go 1 2 3 5 a 0 0', 'via 2 w 0 0', 'path 1 2 3 5 0 86',
                    'compass plant nan 0', 'compass 100 0 -86'):
            with self.assertRaises(ValueError):
                play.drive_route([bad])

    def test_drive_path_view(self):
        self.assertEqual(play.drive_route(['compass 1570 170 -4', 'path 1 2 3 5 90 8',
                                           'compass plant -45 0', 'compass 2000']),
                         '^170.0 -4.0 0 1570 0 0 0 0 .;^90.0 8.0 0 0 1.0 2.0 3.0 -5.0 .;'
                         '^-45.0 0.0 0 0 0 0 0 0 .;0 2000 0 0 0 0 .;')

    def test_drive_sight(self):
        self.assertEqual(play.drive_route(['fire auto', 'sight face', 'compass 30 25 -4',
                                           'sight 40', 'compass 40', 'sight 0', 'compass 50']),
                         '!@face ^25.0 -4.0 0 30 0 0 0 0 .;!@40 0 40 0 0 0 0 .;!0 50 0 0 0 0 .;')
        self.assertEqual(play.drive_route(['compass 30', 'sight 48', 'move 1 0 w',
                                           'compass 50', 'sight 0', 'compass 60']),
                         '0 30 0 0 0 0 .;@48 0 1 0.0 0 -1 14 w;@48 0 50 0 0 0 0 .;0 60 0 0 0 0 .;')
        for value in ('-1', '73', '23.5', '12 2', 'face 2', 'faceoff'):
            with self.assertRaises(ValueError):
                play.drive_route(['sight ' + value, 'compass 500'])

    def test_drive_trigger(self):
        self.assertEqual(play.drive_route(['compass 30', 'fire auto', 'sight 48',
                                           'compass 50 90 2', 'sight 0', 'compass 60',
                                           'fire tap', 'compass 70']),
                         '0 30 0 0 0 0 .;!@48 ^90.0 2.0 0 50 0 0 0 0 .;'
                         '!0 60 0 0 0 0 .;0 70 0 0 0 0 .;')
        for line in ('fire', 'fire 1', 'fire auto 2', 'fire hold'):
            with self.assertRaises(ValueError):
                play.drive_route([line, 'compass 50'])

    def test_drive_seed(self):
        for value in ('0', '1', '4294967295'):
            self.assertEqual(play.drive_seed(value), int(value))
        for value in ('-1', '4294967296', '1.5', 'none'):
            with self.assertRaises(ValueError):
                play.drive_seed(value)

    def test_only_supported_settings_are_imported(self):
        with tempfile.TemporaryDirectory() as tmp:
            cfg = Path(tmp)/'config.cfg'
            cfg.write_bytes(b'''seta sensitivity "5"
set sensitivity 3.25 // later value
seta m_pitch "-0.022"
seta m_yaw ".01"
seta r_mode "1024X768"
seta r_fullscreen 1
seta snd_volume 0.4
seta cg_subtitles "0"
exec another.cfg
seta unrelated "value"
seta r_mode "9999x9999"
seta r_fullscreen "2"
seta m_yaw nan
seta sensitivity "0"
seta sensitivity "3"; quit
''')
            self.assertEqual(play.preferences(cfg), {'COD2_CAMPAIGN_'+key: value for key, value in
                dict(SENSITIVITY='3.25', M_PITCH='-0.022', M_YAW='0.01', R_MODE='1024x768',
                     R_FULLSCREEN='1', SND_VOLUME='0.4', CG_SUBTITLES='0').items()})
            self.assertEqual(play.preferences(None), {})

    def test_window_options_follow_the_profile(self):
        with tempfile.TemporaryDirectory() as tmp:
            profile = Path(tmp)/'profile'
            profile.mkdir()
            stage = Path(tmp)/'stage'
            stage.mkdir()
            self.assertEqual(play.window_options(profile), {})
            self.assertEqual(play.window_options(profile, stage), {})
            keys = ' '.join(map(str, range(4, 24)))
            saved = f'1 2.5 -0.022 0.4 0 {keys}\n'
            (stage/'options').write_text(saved)
            local = play.window_options(profile, stage)
            self.assertEqual(local, {
                'COD2_CAMPAIGN_SENSITIVITY': '2.5', 'COD2_CAMPAIGN_M_PITCH': '-0.022',
                'COD2_CAMPAIGN_SND_VOLUME': '0.4', 'COD2_CAMPAIGN_CG_SUBTITLES': '0',
                'COD2_CAMPAIGN_KEYS': keys})
            self.assertEqual(play.window_options(profile), local)
            self.assertEqual(play.window_options(stage/'separate'), {})
            (stage/'options').write_text(saved.replace('2.5', '4.5'))
            with patch('os.replace', side_effect=OSError('disk full')), self.assertRaises(OSError):
                play.window_options(profile, stage)
            self.assertEqual(play.window_options(profile), local)
            self.assertEqual(list(profile.iterdir()), [profile/'options'])

    def test_battle_detail_is_profile_local(self):
        with tempfile.TemporaryDirectory() as tmp:
            profile, stage = (Path(tmp)/name for name in ('profile', 'stage'))
            profile.mkdir()
            stage.mkdir()
            keys = ' '.join(map(str, range(4, 24)))
            fields = f'2 2.5 0.022 0.75 1 {keys}'
            for value in ('0', '1'):
                (stage/'options').write_text(f'{fields} {value}\n')
                saved = play.window_options(profile, stage)
                self.assertEqual(saved['COD2_CAMPAIGN_REDUCED'], value)
                self.assertEqual(saved['COD2_CAMPAIGN_KEYS'], keys)
                self.assertEqual(play.window_options(profile), saved)
                self.assertEqual(play.window_options(stage/'other'), {})
            for invalid in (fields, fields+' 2', fields+' 01', fields+' 1 1',
                            fields.replace('2 ', '1 ', 1)+' 1'):
                (stage/'options').write_text(invalid)
                with self.assertRaises(ValueError):
                    play.window_options(profile, stage)
                self.assertEqual(play.window_options(profile), saved)

    def test_window_options_reject_bad_records(self):
        with tempfile.TemporaryDirectory() as tmp:
            profile = Path(tmp)/'profile'
            profile.mkdir()
            stage = Path(tmp)/'stage'
            stage.mkdir()
            keys = '-1 -3 ' + ' '.join(map(str, range(4, 22)))
            record = f'1 2.5 0.022 0.75 1 {keys}\n'
            (stage/'options').write_text(record)
            saved = play.window_options(profile, stage)
            self.assertEqual(saved['COD2_CAMPAIGN_KEYS'], keys)
            for bad in (record + 'quit', record.replace('2.5', 'nan'), record.replace('0.75', '2'),
                        record.replace('0.022', '-3'), record.replace('-1', '-3'),
                        record.replace('-1', '41'), record.replace('-1', '512'), record[:24], '0'*1024):
                (stage/'options').write_text(bad)
                with self.assertRaises(ValueError):
                    play.window_options(profile, stage)
                self.assertEqual(play.window_options(profile), saved)
            (stage/'options').unlink()
            (stage/'options').symlink_to(profile/'options')
            with self.assertRaises(ValueError):
                play.window_options(profile, stage)
            (profile/'options').write_text('broken')
            self.assertEqual(play.window_options(profile), {})

    def test_weapon_archives_open_once_in_name_order(self):
        with tempfile.TemporaryDirectory(dir=BUILD) as folder:
            paths = [Path(folder)/f'iw_{i:02}.iwd' for i in range(2)]
            for path, names in zip(paths, [('a', 'b', 'c'), ('b',)]):
                with zipfile.ZipFile(path, 'w') as archive:
                    for name in names:
                        archive.writestr('weapons/sp/'+name, b'WEAPONFILE\\clipSize\\' +
                                         (b'7' if path == paths[1] else b'3'))
            members = sweep.catalogue(paths)
            opened = []
            original = zipfile.ZipFile
            def track(path):
                opened.append(original(path))
                return opened[-1]
            with patch.object(zipfile, 'ZipFile', side_effect=track):
                data = sweep.weapon_input(members)
            self.assertEqual([r for r in data.splitlines() if r.startswith(b'weapon ')],
                             [b'weapon a 4 3 0 0', b'weapon b 4 7 0 0', b'weapon c 4 3 0 0'])
            self.assertEqual(len(opened), 2)
            self.assertTrue(all(f.fp is None for f in opened))
            members['weapons/sp/b'][1].file_size = 8202
            with patch.object(zipfile, 'ZipFile', side_effect=track), self.assertRaisesRegex(ValueError, 'oversized'):
                sweep.weapon_input(members)
            self.assertTrue(all(f.fp is None for f in opened))

    def probe(self, text, **extras):
        payload = sweep.script_input({'maps/demo.gsc': text, **extras})
        return sweep.run_script(BUILD/'campaign_script', 'demo', payload)

    def test_timeline_includes_idle_frames(self):
        data = sweep.script_input({'maps/demo.gsc': b'main() { wait .1; }'})
        result = sweep.run_script(BUILD/'campaign_script', 'demo', data, ticks=4, timeline=True)
        self.assertEqual([x.split()[0] for x in result['timeline']], ['1', '2', '3', '4'])
        self.assertEqual(result['result'], 'returned')

    def test_nonprefixed_attachment_from_model_parts(self):
        with tempfile.TemporaryDirectory(dir=BUILD) as root:
            archive = Path(root)/'iw_00.iwd'
            with zipfile.ZipFile(archive, 'w') as package:
                package.writestr('xmodel/demo', struct.pack('<H', 20)+bytes(29)+b'demo_lod\0')
                package.writestr('xmodelparts/demo_lod',
                                 struct.pack('<HHHB3f3h', 20, 1, 1, 0, 3, 5, 7, 0, 0, 0)
                                 + b'root\0hatch_left\0')
            tags = sweep.model_tags(sweep.catalogue([archive]))
            self.assertIn(b'tag xmodel/demo hatch_left 1 0 0 0 1 0 0 0 1 3 5 7\n', tags)

    def test_drive_input(self):
        self.assertIn(' l;', play.drive_route(['look 1 -80 2 l']))
        self.assertEqual(play.drive_route(['compass plant']), '0 0 0 0 0 0 .;')
        self.assertEqual(play.drive_route(['look 4 25 -2 hf']), '0 4 25.0 -2.0 0 14 hf;')
        self.assertEqual(play.drive_route(['watch 12 15 wh']), '0 12 0 15.0 1 14 wh;')
        self.assertEqual(play.drive_route(['move 15 -75 wx']), '0 15 -75.0 0 -1 14 wx;')
        self.assertEqual(play.drive_route(['compass 5522', 'look 8 0 0 c']),
                         '0 5522 0 0 0 0 .;0 8 0.0 0.0 0 14 c;')
        self.assertEqual(play.drive_route(['via 3 c', 'look 8 -90 0 w', 'go 1 2 3 12 .']),
                         '3 0 0 0 0 14 c;0 8 -90.0 0.0 0 14 w;0 0 1.0 2.0 3.0 12.0 .;')
        self.assertEqual(play.drive_route(['path 128 -32 100 48']),
                         '0 0 128.0 -32.0 100.0 -48.0 .;')
        self.assertIn(' f;', play.drive_route(['look 4 -90 0 f']))
        self.assertEqual(play.drive_route(['aim 8 100 -20 0 hf']),
                         '0 8 100.0 -20.0 0.0 -1 hf;')
        for bad in ['watch 0 1 h', 'watch 72001 0 .', 'watch 4 86 .', 'watch 4 nan h', 'watch 4 0 f',
                    'move 0 0 w', 'move 1 361 a', 'move 3 5 wf', 'move 2 0 e', 'move 1 0 c',
                    'path 1 2 3 0', 'path 1 2 3 257', 'path nan 2 3 4', 'path 1 2 3 4 f',
                    'look 1 0 0 ff', 'via 0 z','via 65536 c','via 2 f','go nan 1 2 12 .','look 0 1 2 .',
                    'look 5 1 90 .','go 0 0 0 1 ;','via 1 ccccccccc',
                    'compass 0', 'compass 72001', 'compass 1 f', 'go 1 1 1 1 f',
                    'aim 0 1 2 3 f', 'aim 72001 1 2 3 f', 'aim 1 0 inf 0 h',
                    'aim 1 1 2 3 ff', 'aim 1 1 2 3', 'aim 2 0 0 1000001 .']:
            with self.assertRaises(ValueError):
                play.drive_route([bad])
        self.assertEqual(play.drive_route(['via 1 .']*1024).count(';'), 1024)
        with self.assertRaises(ValueError):
            play.drive_route(['via 1 .']*1025)

    def test_training_input(self):
        self.assertEqual(play.training_input(['1243 0 0 l']), ('1243 0 0 l;', 0))
        self.assertEqual(play.training_input(['# aim','1243 120 -20 h','1256 0 0 hfp']),
                         ('1243 120 -20 h;1256 0 0 hfp;',1))
        for bad in ([], ['1242 0 0 f'], ['1243 0 0 f','1243 0 0 .'], ['1243 0 0 ;'],
                    ['1243 0 -12'], ['1243 0 2000 p'], ['-1 0 0 e'], ['30001 0 0 e']):
            with self.assertRaises(ValueError):
                play.training_input(bad)

    def test_session_routes_are_local_to_a_stage_and_checkpoint(self):
        with tempfile.TemporaryDirectory(dir=BUILD) as root:
            routes = Path(root)
            (routes/'moscow.training').write_text('1243 0 0 w')
            (routes/'moscow.route').write_text('via 1 .')
            (routes/'moscow-1250.route').write_text('via 2 .')
            env = {}
            play.session_input(env, routes, 'moscow', 0, 9000)
            self.assertEqual(env['COD2_CAMPAIGN_TRAINING'], '1243 0 0 w;')
            self.assertEqual(env['COD2_CAMPAIGN_DRIVE'], '9000')
            self.assertTrue(env['COD2_CAMPAIGN_ROUTE'].startswith('1 '))
            play.session_input(env, routes, 'moscow', 1250, 9000)
            self.assertNotIn('COD2_CAMPAIGN_TRAINING', env)
            self.assertTrue(env['COD2_CAMPAIGN_ROUTE'].startswith('2 '))
            play.session_input(env, routes, 'movie_victory', 0, 9000)
            self.assertFalse(env)
            play.session_input(env, routes, 'credits', 0, 9000)
            self.assertEqual(env, {'COD2_CAMPAIGN_DRIVE': '9000'})
            with self.assertRaises(FileNotFoundError):
                play.session_input(env, routes, 'missing', 0, 9000)

    def test_death_reuses_last_living_checkpoint_then_changes_map(self):
        import os
        import progress
        from types import SimpleNamespace
        runs = []
        def launch(cmd, *, input, cwd, env):
            self.assertEqual(env['HOME'], str(cwd))
            self.assertEqual(env['CFFIXED_USER_HOME'], str(cwd))
            self.assertTrue((cwd/'.cod2/preferences').is_file())
            runs.append((cwd, env.copy(), input))
            if len(runs) == 1:
                (cwd/'campaign-local').mkdir()
                (cwd/'campaign-local/current.sp').touch()
            if len(runs) < 3:
                return SimpleNamespace(returncode=20)
            if len(runs) == 3:
                (cwd/'next-stage').write_text('second 3\n')
                return SimpleNamespace(returncode=21)
            return SimpleNamespace(returncode=0)
        with tempfile.TemporaryDirectory(dir=BUILD) as root:
            argv = ['play.py','--data',str(Path(root)/'game'),'--output',root,'--client','fixture','--skill','2']
            with patch.object(sys,'argv',argv), patch.dict(os.environ, {'COD2_MAC_SHADER_CACHE':root}), \
                 patch.object(play,'catalogue',return_value=b'local'), \
                 patch.object(progress,'stock',return_value=(None,None,None,[SimpleNamespace(name='second')],b'id')), \
                 patch.object(subprocess,'run',side_effect=launch):
                self.assertEqual(play.main(),0)
        self.assertEqual(len(set(run[0] for run in runs)),4)
        self.assertEqual(runs[0][1]['COD2_CAMPAIGN_SKILL'],'2')
        for _, env, payload in runs[1:3]:
            self.assertEqual(env['COD2_CAMPAIGN_RESUME'],str(runs[0][0]))
            self.assertEqual(payload,b'idlocal')
        self.assertNotIn('COD2_CAMPAIGN_RESUME',runs[-1][1])
        self.assertEqual(runs[-1][1]['COD2_CAMPAIGN_MAP'],'second')
        self.assertEqual(runs[-1][1]['COD2_CAMPAIGN_SKILL'],'3')

    def test_standalone_mission_ranks(self):
        row = self.probe(b"""
            main() {
                ranks = getcvar("mis_difficulty");
                if (ranks.size != 50 || ranks[0] != "0" || ranks[49] != "0") bad_ranks();
                setsavedcvar("mis_difficulty", "123");
                if (getcvar("MIS_DIFFICULTY") != "123") lost_update();
                reached();
            }""")
        self.assertEqual(row['result'], 'stopped function reached')

    def test_execution_is_distinct_from_binding(self):
        row = self.probe(b'other() { not_reached(); } main() { first(); second(); }')
        self.assertTrue(row['compiled'])
        self.assertEqual(row['result'], 'stopped function first')
        self.assertEqual(row['requests'], ['function first', 'function not_reached', 'function second'])

    def test_include_is_linked(self):
        row = self.probe(b'#include maps\\common;\nmain() { helper(); }',
                         **{'maps/common.gsc': b'helper() { trace_probe(); }'})
        self.assertEqual(row['files'], 2)
        self.assertEqual(row['requests'], ['function trace_probe'])
        self.assertEqual(row['result'], 'stopped function trace_probe')

    def test_unrelated_include_does_not_hide_native(self):
        row = self.probe(b'main() { command(); }', **{
            'maps/elsewhere.gsc': b'#include maps\\extra;\nother() { command(); }',
            'maps/extra.gsc': b'command() {}'})
        self.assertEqual(row['result'], 'stopped function command')

    def test_animation_reference_and_method(self):
        row = self.probe(b'#using_animtree("fixture");\nmain() { pause_probe(); self act(%walk); }')
        self.assertEqual(row['result'], 'stopped function pause_probe')
        self.assertIn('method act', row['requests'])
        self.assertIn('animation-tree', row['requests'])

    def test_mantle_track(self):
        import calls_walk
        import struct
        raw = struct.pack('<HHHBhHHBB6f', 14, 3, 0, 2, 30, 0, 2, 0, 2, 0, 0, 0, 16, 0, 24)
        rate, points = calls_walk.climb_track(raw)
        self.assertEqual((rate, points[1]), (30, (8, 0, 12)))
        with self.assertRaises(ValueError):
            calls_walk.climb_track(raw[:14]+b'\0'+raw[15:])

    def test_trajectory_input(self):
        import calls_walk
        with tempfile.TemporaryDirectory(dir=BUILD) as folder:
            archive = Path(folder)/'iw_00.iwd'
            with zipfile.ZipFile(archive, 'w') as package:
                package.writestr('weapons/sp/smoke', rb'WEAPONFILE\projectileSpeed\890\fuseTime\2.5'
                                 rb'\parallelWoodBounce\0.5\perpendicularAsphaltBounce\0.2\projExplosionEffect\puff')
            result = calls_walk.flight_input(sweep.catalogue([archive])).split()
        self.assertEqual(result[:6], [b'1',b'smoke',b'890',b'2.5',b'1',b'0'])
        self.assertEqual((len(result), result[6+21], result[-1]), (52, b'0.5', b'0.2'))

    def test_empty_random_selection_reports_caller(self):
        payload = sweep.script_input({'maps/demo.gsc': b"""
            main() { choose(); }
            choose() { randomint(0); }
        """})
        result = subprocess.run([BUILD/'campaign_script','maps/demo'],input=payload,
                                capture_output=True,timeout=10)
        self.assertIn(b'failed random-limit',result.stdout)
        self.assertIn(b'maps/demo.gsc:2 caller',result.stderr)
        self.assertIn(b'maps/demo.gsc:3',result.stderr)

    def test_walk_approach(self):
        import argparse
        import calls_walk
        self.assertEqual(calls_walk.via_node('12/crouch'), (12,1))
        self.assertEqual(calls_walk.via_node('19'), (19,0))
        for bad in ('-1', '0', '65536', '12/run'):
            with self.assertRaises(argparse.ArgumentTypeError):
                calls_walk.via_node(bad)
        seen = calls_walk.report(['walk-via 10 12','walk-via 16 19'])
        self.assertEqual(seen['via_reached'], [12,19])

    def test_walk_result(self):
        import calls_walk
        result = calls_walk.report(['walk-goal 3 2 TASK', 'walk-trigger 5 1',
                                    'blocked 12 function later',
                                    'walk-end 14 at-marker 60 1 4 5 1 2 3 9 10'])
        self.assertEqual(result['contacts'], 1)
        self.assertEqual(result['reason'], 'at-marker')
        self.assertEqual(result['objective'], 'TASK')
        self.assertEqual(result['stop_count'], 1)
        self.assertEqual(calls_walk.report([])['reason'], 'worker-error')
        late = calls_walk.report(['walk-post 1 4']+['blocked 5 method one']*12+
                                 ['tick 1025','failed runtime - 0'])
        self.assertEqual((late['tick'], late['defensive_node']), (1025, 4))
        self.assertEqual(late['stops'][-1], 'failed runtime - 0')
        done = calls_walk.report(['walk-goal 3 2 TASK', 'objective-state 4 1 done',
                                  'objective-state 5 2 done','walk-end 5 approach 60 1 4 5 1 2 3 9 10'])
        self.assertEqual((done['done_tick'], done['reason']), (5, 'completed'))
        win = calls_walk.report(['walk-goal 1 1 REACH', 'walk-destination next',
                                 'walk-end 8 mission-success 60 1 4 5 1 2 3 9 10'])
        self.assertEqual((win['reason'],win['destination']), ('mission-success','next'))
        self.assertNotIn('done_tick',win)
        hit = calls_walk.report(['walk-clearance 95 0 1 1 0 2',
                                 'walk-end 100 obstructed 20 1 0 120 0 5 7 -1 -1'])
        self.assertEqual(hit['stalled_ticks'], 95)
        self.assertEqual(hit['ahead'], dict(stand='world', crouch='world', prone='open', raised='entity'))

    def test_binding_labels(self):
        row = self.probe(b"""
        main() {
            a = getkeybinding("+forward");
            if (a["key1"] != &"W" || a["key2"] != &"KEY_UNBOUND" || a["count"] != 1) wrong_key();
            b = getkeybinding("+unused");
            if (b["key1"] != &"KEY_UNBOUND" || b["key2"] != &"KEY_UNBOUND" || b["count"]) wrong_empty();
            complete();
        }
        """)
        self.assertEqual(row['result'], 'stopped function complete')

    def test_projectile_sight_runner(self):
        import calls_data
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp)/'fx.iwd'
            with zipfile.ZipFile(path, 'w') as archive:
                archive.writestr('fx/wrapper.efx', b"""FxRunner
{
    delay 20 40
    playfx
    [
        /fx/cloud
    ]
}
""")
                archive.writestr('fx/cloud.efx', b"""Particle
{
    flags blocksSight
    life 100
    delay 10
    size { curve [0 15 1 15] }
    alpha { curve [0 0.9 1 0.9] }
}
""")
            with zipfile.ZipFile(path) as archive:
                members = {row.filename: (path,row) for row in archive.infolist()}
            data = calls_data.sight_profiles(members)
        self.assertIn(b'sight wrapper 40 100\n', data)
        self.assertEqual(data.count(b'sight '), 2)
        body = b"""
        main() {
            playfx(loadfx("fx/wrapper.efx"),(100,0,0));
            if (getfxvisibility((0,0,0),(200,0,0)) != 1) early();
            wait .05;
            if (getfxvisibility((0,0,0),(200,0,0)) >= .2) missing_cloud();
            wait .1;
            if (getfxvisibility((0,0,0),(200,0,0)) != 1) late();
        }
        """
        row = sweep.run_script(BUILD/'campaign_script','demo',data+sweep.script_input({'maps/demo.gsc':body}))
        self.assertEqual(row['result'],'returned')

    def test_sight(self):
        data = b'sight test 0 100\n' + b'15 .5\n'*17
        body = b"""
        main() {
            smoke = loadfx("test");
            playfx(smoke,(50,0,0));
            playfx(smoke,(100,0,0));
            if (getfxvisibility((0,0,0),(200,0,0)) != .25) bad_opacity();
            if (getfxvisibility((0,0,0),(60,0,0)) != 1) bad_short_trace();
            if (getfxvisibility((0,30,0),(200,30,0)) != 1) bad_miss();
            wait .1;
            if (getfxvisibility((0,0,0),(200,0,0)) != 1) bad_expiry();
        }
        """
        row = sweep.run_script(BUILD/'campaign_script','demo',data+sweep.script_input({'maps/demo.gsc':body}))
        self.assertEqual(row['result'],'returned')

    def test_soldier_aim_uses_pose_and_turn_time(self):
        body = b'''
        #using_animtree("fixture");
        main() {
            e = spawn("script_model",(0,0,0));
            e setmodel("xmodel/test");
            e setanimknob(%shoot, 1, .1, 1);
            e setanimknob(%stand_aim, 1, .1, 1);
            e setaimanims(%low,%flat,%high,%low_fire,%flat_fire,%high_fire);
            time = e aimatpos((0,100,60));
            if (time < .49 || time > .51 || e.angles[1] != 90) wrong_turn();
            wait time;
            if (e aimatpos((0,100,100)) != 0) turned_twice();
            complete();
        }
        '''
        clips = b"".join(b"clip "+name+b" 4 20 0\n" for name in
                         (b"low",b"flat",b"high",b"low_fire",b"flat_fire",b"high_fire"))
        row = sweep.run_script(BUILD/'campaign_script', 'demo', clips+sweep.script_input({'maps/demo.gsc': body}))
        self.assertEqual(row['result'], 'stopped function complete', row)

    def test_aim_layers_keep_the_flagged_clock(self):
        body = b"""
        #using_animtree("fixture");
        main() {
            e = spawn("script_model",(0,0,0));
            e setmodel("xmodel/test");
            e setanim(%combat_up, .1);
            e setanim(%combat_straight, .5);
            e setanim(%combat_down, .4);
            e setanimknobrestart(%combat_directions, 1, 0, 1);
            e setflaggedanimknobrestart("aim", %test_up, 1, 0, 1);
            e setanimknobrestart(%test_straight, 1, 0, 1);
            e setanimknobrestart(%test_down, 1, 0, 1);
            e waittillmatch("aim", "end");
            complete();
        }
        """
        clips = b"".join(b"clip test_"+d+b" 4 20 0\n" for d in (b"up",b"straight",b"down"))
        row = sweep.run_script(BUILD/'campaign_script', 'demo', clips+sweep.script_input({'maps/demo.gsc': body}))
        self.assertEqual(row['result'], 'stopped function complete')

    def test_two_hands(self):
        row = self.probe(b"""
        main() {
            e = spawn("script_model",(0,0,0));
            e attach("rifle", "tag_weapon_left");
            e attach("smoke", "tag_weapon_right");
            if (e getattachsize() != 2 || e getattachmodelname(1) != "smoke") bad_model();
            e detach("smoke", "tag_weapon_right");
            if (e getattachsize() != 1 || e getattachtagname(0) != "tag_weapon_left") bad_hand();
            e detachall();
            if (e getattachsize()) bad_clear();
            complete();
        }
        """)
        self.assertEqual(row['result'], 'stopped function complete')

    def test_delta_camera_has_no_separate_origin_joint(self):
        import calls_data
        import io
        # The delta track is consumed before reading the remaining joints.
        # Removing the identity origin shifts both the channels and their
        # rotation flags. Camera and feet must still move together.
        channels = (struct.pack('<HhH6f', 1, 8192, 2, 1, 2, 3, 5, 6, 7)
                    +struct.pack('<HH3f', 0, 1, 0, 0, 8)+bytes(1))
        tags = b'tag_view_cam\0tag_guy_feet\0'
        plain, delta = [], []
        calls_data.animation_notes(io.BytesIO(bytes([0,2])+b'tag_origin\0'+tags+bytes(4)+channels),
                                   3, 2, plain)
        calls_data.animation_notes(io.BytesIO(bytes([0,1])+tags+channels), 2, 2, delta)
        self.assertEqual(len(plain), 1)
        self.assertEqual(delta, plain)

    def test_camera_track_holds_last_pose(self):
        import calls_data
        import io
        tracks = []
        rig = (b'\0\0tag_origin\0tag_view_cam\0tag_guy_feet\0'+bytes(4)
               +struct.pack('<HH6f', 0, 2, 1, 2, 3, 5, 6, 7)+bytes(4)+b'\0')
        calls_data.animation_notes(io.BytesIO(rig), 3, 2, tracks)
        self.assertEqual(len(tracks), 1)
        body = b"""
        #using_animtree("fixture");
        main() {
            cam = spawn("script_model",(10,0,0));
            cam setmodel("xmodel/camera");
            cam setflaggedanimknobrestart("flip", %turn);
            if (cam gettagorigin("tag_guy_feet") != (11,2,3)) bad_first();
            cam waittillmatch("flip","end");
            wait .10;
            if (cam gettagorigin("tag_guy_feet") != (15,6,7)) bad_last();
            complete();
        }
        """
        data = (b"clip turn 1 20 0\n"+tracks[0]+
                b"tag xmodel/camera tag_view_cam 1 0 0 0 1 0 0 0 1 0 0 60\n"
                b"tag xmodel/camera tag_guy_feet 1 0 0 0 1 0 0 0 1 0 0 0\n")
        row = sweep.run_script(BUILD/'campaign_script', 'demo', data+sweep.script_input({'maps/demo.gsc': body}))
        self.assertEqual(row['result'], 'stopped function complete')

    def test_two_actors_end_in_one_tick(self):
        body = b"""
        #using_animtree("fixture");
        main() {
            view = spawn("script_model",(0,0,0));
            actor = spawn("script_model",(0,0,0));
            view setflaggedanimknobrestart("camera", %sync);
            actor setflaggedanimknobrestart("body", %sync);
            view waittillmatch("camera", "end");
            actor waittillmatch("body", "end");
            if (gettime() != 100) bad_clock();
            complete();
        }
        """
        row = sweep.run_script(BUILD/'campaign_script', 'demo', b'clip sync 2 20 0\n'+
                               sweep.script_input({'maps/demo.gsc': body}), ticks=10)
        self.assertEqual(row['result'], 'stopped function complete')

    def test_animation_callback(self):
        body = b"""
        main() {
            e = spawn("script_model",(0,0,0));
            e animcustom(::move);
            e waittill("moved");
            if (e.origin != (4,5,6) || gettime() != 50) bad_move();
            complete();
        }
        move() {
            wait .05;
            self.origin = (4,5,6);
            self notify("moved");
        }
        """
        row = sweep.run_script(BUILD/'campaign_script', 'demo', sweep.script_input({'maps/demo.gsc': body}))
        self.assertEqual(row['result'], 'stopped function complete')

    def test_note_library(self):
        import io
        import calls_data
        events = b'\1dialog\0\2\0'
        data = b'\0\1joint\0\1\0\0\0\0\0' + events
        self.assertEqual(calls_data.animation_notes(io.BytesIO(data), 1, 5), events)
        for end in range(len(data)):
            with self.assertRaises(ValueError):
                calls_data.animation_notes(io.BytesIO(data[:end]), 1, 5)
        body = b"""
        #using_animtree("fixture");
        main() {
            if (!animhasnotetrack(%wave, "dialog") || animhasnotetrack("wave", "other")) bad_notes();
            e = spawn("script_model",(0,0,0));
            e setmodel("xmodel/test");
            e setanimrestart(%wave);
            wait .05;
            e animscripted("motion", (0,0,0), (0,0,0), %wave);
            e waittillmatch("motion", "dialog");
            if (gettime() != 150) bad_time();
            e setflaggedanimknoballrestart("reload", %wave, %root, 1, .2, 2);
            e waittillmatch("reload", "dialog");
            if (gettime() != 200) bad_rate();
            complete();
        }
        """
        row = sweep.run_script(BUILD/'campaign_script', 'demo', b'clip wave 4 20 0\nnotes 10\n' +
                               events + sweep.script_input({'maps/demo.gsc': body}))
        self.assertEqual(row['result'], 'stopped function complete')

    def test_flagged_restart_rewinds_the_same_clip(self):
        body = b"""
        #using_animtree("fixture");
        main() {
            e = spawn("script_model",(0,0,0));
            e setmodel("xmodel/test");
            e setflaggedanim("cycle", %swing);
            e waittillmatch("cycle","first");
            e setflaggedanimrestart("cycle", %swing);
            e waittill("cycle", note);
            if (note != "first" || gettime() != 200) stale_cursor();
            e waittillmatch("cycle","end");
            e setflaggedanimrestart("cycle", %swing);
            e waittillmatch("cycle","end");
            if (gettime() != 700) wrong_end();
            complete();
        }
        """
        events = b'\x01first\0\x02\0'
        data = b'clip swing 6 20 0\nnotes %d\n' % len(events) + events
        row = sweep.run_script(BUILD/'campaign_script', 'demo', data+sweep.script_input({'maps/demo.gsc': body}))
        self.assertEqual(row['result'], 'stopped function complete', row)

    def test_resume_paused_flagged_track_keeps_its_note_cursor(self):
        body = b"""
        #using_animtree("fixture");
        main() {
            e = spawn("script_model",(0,0,0));
            e setmodel("xmodel/test");
            e setflaggedanimknobrestart("moving", %swing);
            e waittillmatch("moving","first");
            e setanim(%swing, 1, 0, 0);
            wait .30;
            e setflaggedanimknoball("moving", %swing, %root, 1, .1, 1);
            e waittill("moving", note);
            if (note != "second" || gettime() != 500) wrong_resume();
            e setflaggedanimknob("moving", %swing, 1, 0, 0);
            wait .15;
            e setflaggedanimknob("moving", %swing, 1, 0, 1);
            e waittill("moving", note);
            if (note != "end" || gettime() != 750) wrong_end();
            complete();
        }
        """
        events = b'\x02first\0\x02\0second\0\x04\0'
        data = b'clip swing 6 20 0\nnotes %d\n' % len(events) + events
        row = sweep.run_script(BUILD/'campaign_script', 'demo', data+sweep.script_input({'maps/demo.gsc': body}))
        self.assertEqual(row['result'], 'stopped function complete', row)

    def test_trigger_cleanup_before_same_tick_note(self):
        body = b"""
        #using_animtree("fixture");
        main() {
            actor = spawn("script_model",(0,0,0));
            actor setmodel("xmodel/test");
            marker = getent("sensor","targetname");
            actor thread listen();
            actor animscripted("motion",(0,0,0),(0,0,0),%wave);
            marker waittill("trigger");
            actor delete();
            wait .05;
            if (isdefined(level.called)) late_note();
            complete();
        }
        listen() {
            self waittillmatch("motion","dialog");
            self hide();
            level.called = true;
        }
        """
        blob = b'classname\0trigger_radius\0targetname\0sensor\0radius\00080\0height\00064\0\0'
        setup = f'entities {len(blob)}\n'.encode() + blob
        setup += b'clip wave 4 20 0\nnotes 10\n\1dialog\0\1\0'
        row = sweep.run_script(BUILD/'campaign_script', 'demo', setup + sweep.script_input({'maps/demo.gsc': body}))
        self.assertEqual(row['result'], 'stopped function complete')

    def test_equipment_opens_during_carrier_move(self):
        body = b"""
        #using_animtree("fixture");
        main() {
            e = spawn("script_model",(0,0,0));
            e setmodel("xmodel/test");
            e attach("xmodel/prop_mortar","tag_weapon_left");
            e setanimknob(%mortar_closed_setup,1,0,1);
            e animscripted("move",(0,0,0),(0,0,0),%place);
            wait .10;
            e setanimknob(%mortar_open_setup,1,0,1);
            e waittillmatch("move","end");
            if (gettime() != 250 || distance(e.origin,(1,2,3)) > .001) wrong_landing();
            e detach("xmodel/prop_mortar","tag_weapon_left");
            complete();
        }
        """
        clips = (b'clip place 5 20 0 0 0 0 0 1 2 3 0\n'
                 b'clip mortar_closed_setup 1 20 0\nclip mortar_open_setup 2 20 0\n')
        row = sweep.run_script(BUILD/'campaign_script', 'demo', clips+sweep.script_input({'maps/demo.gsc': body}))
        self.assertEqual(row['result'], 'stopped function complete', row)

    def test_flinch_does_not_replace_a_scripted_move(self):
        body = b"""
        #using_animtree("fixture");
        main() {
            e = spawn("script_model",(0,0,0));
            e setmodel("xmodel/test");
            e animscripted("move",(0,0,0),(0,0,0),%climb);
            wait .10;
            e setanimknobrestart(%minorpain_hit, 1, 0, 1);
            e waittillmatch("move","end");
            if (gettime() != 250 || distance(e.origin,(1,2,3)) > .001) wrong_landing();
            complete();
        }
        """
        clips = b'clip climb 5 20 0 0 0 0 0 1 2 3 0\nclip minorpain_hit 1 20 0\n'
        row = sweep.run_script(BUILD/'campaign_script', 'demo', clips+sweep.script_input({'maps/demo.gsc': body}))
        self.assertEqual(row['result'], 'stopped function complete', row)

    def test_scripted_look_preserves_body_and_face_notes(self):
        body = b"""
        #using_animtree("fixture");
        main() {
            e = spawn("script_model",(0,0,0));
            e setmodel("xmodel/test");
            e animscripted("motion",(0,0,0),(0,0,0),%wave);
            wait .05;
            e setflaggedanimknobrestart("face_done_test",%talk_left,1,.2,1);
            e setanimknobrestart(%talk_right,1,.2,1);
            e setanim(%scripted,.01,.3,1);
            e setanim(%scripted_look_left,.7,.05);
            e setanim(%scripted_look_right,.3,.05);
            e waittillmatch("face_done_test","end");
            if (gettime() != 150) bad_face_time();
            e clearanim(%scripted_look_right,.05);
            e clearanim(%scripted_look_left,.05);
            e waittillmatch("motion","end");
            if (gettime() != 250) bad_body_time();
            complete();
        }
        """
        setup = b'clip wave 5 20 0\nclip talk_left 2 20 0\nclip talk_right 2 20 0\n'
        row = sweep.run_script(BUILD/'campaign_script', 'demo', setup + sweep.script_input({'maps/demo.gsc': body}))
        self.assertEqual(row['result'], 'stopped function complete')

    def test_animation_timing_and_attachment(self):
        script = b"""
        #using_animtree("fixture");
        main() {
            e = spawn("script_model", (10,0,0));
            e setmodel("xmodel/test");
            old = e setcontents(1);
            if (old || e setcontents(old) != 1) wrong_contents();
            if (getpartname("xmodel/test", 0) != "tag_weapon_right") wrong_root();
            part = getpartname("xmodel/test", 1);
            if (part != "tag_seat") wrong_part();
            p = e gettagorigin(part);
            if (p != (12,3,4)) bad_tag();
            e attach("xmodel/sidearm","tag_weapon_right");
            if (e gettagorigin("tag_flash") != (12,9,4)) bad_muzzle();
            e detach("xmodel/sidearm");
            if (getanimlength(%wave) != .25) bad_length();
            d = getcycleoriginoffset((0,90,0),%wave);
            if (distance(d,(-2,1,3)) > .001) bad_cycle();
            e animscripted("done", p, (0,0,0), %wave);
            e setanim(%scripted_look_straight, 1, 0);
            e setflaggedanimknobrestart("face_done_test", %talk, 1, 0, 1);
            e waittillmatch("face_done_test", "end");
            if (gettime() != 100) bad_face_time();
            e clearanim(%scripted_look_straight, 0);
            e waittillmatch("done", "end");
            if (e.origin != (13,5,7)) root_motion_missing();
            e delete();
            if (isdefined(e) || isalive(e)) stale_reference();
            reached();
        }"""
        payload = (b'clip talk 2 20 0 0 0 0 0 0 0 0 0\n'
                   b'clip wave 5 20 0 0 0 0 0 1 2 3 0\n'
                   b'tag xmodel/test tag_weapon_right 0 1 0 -1 0 0 0 0 1 2 3 4\n'
                   b'tag xmodel/sidearm tag_flash 1 0 0 0 1 0 0 0 1 6 0 0\n'
                   b'tag xmodel/test tag_seat 1 0 0 0 1 0 0 0 1 2 3 4\n'
                   + sweep.script_input({'maps/demo.gsc': script}))
        row = sweep.run_script(BUILD/'campaign_script', 'demo', payload)
        self.assertEqual(row['result'], 'stopped function reached')
        self.assertEqual(row['tick'], 5)

    def test_unavailable_fork_does_not_return_to_its_caller(self):
        row = self.probe(b"""
        main() {
            thread worker();
            wait .05;
            if (isdefined(level.leaked)) bad_result();
            finished();
        }
        worker() { helper(); level.leaked = true; }
        helper() { unknown_service(); }
        """)
        self.assertEqual(row['blocked'], ['0 function unknown_service'])
        self.assertEqual(row['result'], 'stopped function finished')

    def test_missing_source_is_a_failure(self):
        row = self.probe(b'main() { maps\\absent::other(); }')
        self.assertNotEqual(row['exit'], 0)
        self.assertFalse(row['compiled'])
        self.assertEqual(row['missing'], ['maps/absent.gsc'])

    def test_wait_returns_and_clock(self):
        row = self.probe(b'main() { wait .10; if (gettime() == 100) right_time(); wrong_time(); }')
        self.assertEqual(row['result'], 'stopped function right_time')
        self.assertEqual(row['first_wait'], 'time 0 2')
        self.assertEqual(row['tick'], 2)
        row = self.probe(b'main() { x = 1; }')
        self.assertEqual(row['result'], 'returned')
        self.assertIsNone(row['first_wait'])

    def test_sound_bank_and_completion(self):
        bank = (b'bank all_sp\nalias common 2\nbank !demo !outside\nalias omitted 1\n'
                b'bank other demo\nalias local 3\nbank other\nalias wrong 1\n')
        body = b"""
            main() {
                if (!soundexists("LOCAL") || !soundexists("common") ||
                    soundexists("omitted") || soundexists("wrong")) wrong_bank();
                level.player playsound("local", "finish");
                level.player waittill("finish");
                if (gettime() != 150) bad_duration();
                done();
            }"""
        row = sweep.run_script(BUILD/'campaign_script', 'demo', bank+sweep.script_input({'maps/demo.gsc': body}), ticks=10)
        self.assertEqual(row['result'], 'stopped function done')

    def test_long_sweep_checks_late_children_and_idle_ticks(self):
        def run(body):
            payload = sweep.script_input({'maps/demo.gsc': body})
            return sweep.run_script(BUILD/'campaign_script', 'demo', payload, ticks=600)
        idle = run(b'main() { level waittill("outside"); }')
        self.assertEqual(idle['tick'], 600)
        self.assertTrue(sweep.live_through(idle, 600))
        self.assertFalse(sweep.live_through(idle, 601))
        late = run(b'main() { wait 30; absent(); }')
        self.assertEqual(late['result'], 'stopped function absent')
        self.assertFalse(sweep.live_through(late, 600))
        child = run(b'main() { thread later(); wait 31; } later() { wait 6; thread fork(); } fork() { missing(); }')
        self.assertEqual(child['blocked'], ['120 function missing'])
        self.assertEqual(child['tick'], 600)
        self.assertFalse(sweep.live_through(child, 600))

    def test_notify_payload_and_endon(self):
        row = self.probe(b'''
        main() {
            level thread listener();
            level thread cancelled();
            wait .05;
            level notify("done", 42);
            wait .1;
            if (level.value == 42) complete();
            missed();
        }
        listener() { level waittill("done", n); level.value = n; }
        cancelled() { level endon("done"); wait .1; leaked(); }
        ''')
        self.assertEqual(row['result'], 'stopped function complete')
        self.assertEqual(row['tick'], 3)
        row = self.probe(b'main() { level waittill("outside"); unreachable(); }')
        self.assertEqual(row['result'], 'waiting')
        self.assertEqual(row['first_wait'], 'notify 0 outside')

    def test_settings_and_resource_identity(self):
        row = self.probe(b'''
        main() {
            if (getcvar("local") != "") leaked();
            setsavedcvar("local", "34");
            if (getcvarint("LOCAL") != 34) lost();
            setcvar("ui_deadquote", &"TEST_DEFEND");
            if (getcvar("ui_deadquote") != "TEST_DEFEND") lost_failure_reason();
            setcullfog(10,100,0,1,.5,2);
            setexpfog(.002,.3,.2,0,0);
            precachemodel("tree");
            precacheitem("kit");
            precacheshellshock("impact");
            a = loadfx("test");
            if (a != loadfx("test") || a == loadfx("other")) bad_id();
            wait .05;
        }
        ''')
        self.assertEqual(row['result'], 'returned')
        self.assertEqual(row['first_wait'], 'time 0 1')
        self.assertEqual(row['resources'], 5)

    def test_setmodel_returns_precached_spelling_as_script_key(self):
        row = self.probe(b'''
        main() {
            precachemodel("xmodel/Truck_A");
            level.damaged["xmodel/Truck_A"] = "xmodel/wreck";
            truck = spawn("script_model", (0,0,0));
            truck setmodel("xmodel/truck_a");
            truck setmodel(level.damaged[truck.model]);
            if (truck.model != "xmodel/wreck") wrong_model();
        }
        ''')
        self.assertEqual(row['result'], 'returned')
        self.assertEqual(row['resources'], 2)

    def test_entity_lookup(self):
        row = self.probe(b'''
        main() {
            if (isdefined(getent("absent", "targetname"))) fake();
            arr = getentarray("player", "classname");
            if (arr.size != 1 || arr[0].classname != "player") bad_player();
            if (arr[0] != getent("player", "classname")) bad_ref();
            arr[0].origin = (4,5,6);
            if (arr[0].origin != (4,5,6)) stale();
            found();
        }
        ''')
        self.assertEqual(row['result'], 'stopped function found')

    def test_endon_is_not_a_wait(self):
        row = self.probe(b'main() { level endon("quit"); next_call(); }')
        self.assertEqual(row['result'], 'stopped function next_call')
        self.assertIsNone(row['first_wait'])

    def test_trigger_listeners_keep_authored_fields_through_delete(self):
        body = b"""
        main() {
            t = getent("gate","targetname");
            t.script_wave = 7;
            t thread read_gate();
            t thread remove_gate();
            t notify("crossed");
            wait .05;
            if (!isdefined(level.seen)) missing_listener();
            complete();
        }
        remove_gate() {
            self waittill("crossed");
            self delete();
        }
        read_gate() {
            self waittill("crossed");
            if (isdefined(self)) wrong_order();
            level.seen = "wave" + self.script_wave;
            if (level.seen != "wave7" || self.script_label != "west") wrong_field();
        }
        """
        blob = (b'classname\0trigger_multiple\0targetname\0gate\0'
                b'script_wave\0003\0script_label\0west\0\0')
        setup = f'entities {len(blob)}\n'.encode() + blob + b'field int script_wave\nfield string script_label\n'
        row = sweep.run_script(BUILD/'campaign_script', 'demo', setup + sweep.script_input({'maps/demo.gsc': body}))
        self.assertEqual(row['result'], 'stopped function complete')

    def test_trigger_listener_keeps_type_of_departing_vehicle(self):
        body = b"""
        main() {
            v = getent("carrier","targetname");
            level thread check_type();
            level thread remove_carrier();
            level notify("crossed", v);
            wait .05;
            if (!isdefined(level.seen)) missing_listener();
            complete();
        }
        remove_carrier() {
            level waittill("crossed", v);
            v delete();
        }
        check_type() {
            level waittill("crossed", v);
            if (isdefined(v)) wrong_order();
            if (v.vehicletype != "runner") wrong_type();
            level.seen = true;
        }
        """
        blob = (b'classname\0script_vehicle\0targetname\0carrier\0'
                b'vehicletype\0runner\0\0')
        setup = f'entities {len(blob)}\n'.encode() + blob + b'field string vehicletype\n'
        row = sweep.run_script(BUILD/'campaign_script', 'demo', setup + sweep.script_input({'maps/demo.gsc': body}))
        self.assertEqual(row['result'], 'stopped function complete')

    def test_authored_struct_and_node_types(self):
        payload = sweep.script_input({'maps/demo.gsc': b"""
            main() {
                if (level.struct.size != 1 || level.struct[0].cost != 23) bad_struct();
                n = getnodearray("entry", "targetname");
                if (n.size != 1 || n[0].cost != 42) bad_node();
                if (level.player != getent("player", "classname")) bad_player();
                wait .05;
            }"""})
        blob = (b'classname\0script_struct\0cost\00023\0\0'
                b'classname\0node_pathnode\0targetname\0entry\0cost\00042\0\0')
        setup = f'entities {len(blob)}\n'.encode() + blob + b'field int cost\n'
        row = sweep.run_script(BUILD/'campaign_script', 'demo', setup + payload)
        self.assertEqual(row['result'], 'returned')
        self.assertEqual(row['first_wait'], 'time 0 1')

    def test_opening_carries_authored_view_and_fog(self):
        blob = (b'classname\0info_player_start\0origin\x00' b'16 32 64\0'
                b'angles\x00' b'0 45 0\0\0')
        setup = f'entities {len(blob)}\n'.encode() + blob
        payload = sweep.script_input({'maps/demo.gsc': b"""
            main() {
                setculldist(1200);
                setexpfog(.125, .25, .75, .5, 1);
                wait .05;
                unavailable();
            }"""})
        row = sweep.run_script(BUILD/'campaign_script', 'demo', setup + payload)
        self.assertEqual(row['result'], 'stopped function unavailable')
        self.assertEqual(row['first_wait'], 'time 0 1')
        self.assertEqual(list(map(float, row['opening'].split())),
                         [16, 32, 64, 0, 45, 0, 1200, 0, 1, .125, .25, .75, .5, 1])

    def test_tag_attachment_requires_model_data(self):
        payload = sweep.script_input({'maps/demo.gsc': b"""
            main() {
                a = spawn("script_model", (0,0,0));
                a setmodel("xmodel/test");
                b = spawn("script_origin", (0,0,1));
                b linkto(a, "tag_demo");
                wait .05;
                b unlink();
            }"""})
        row = sweep.run_script(BUILD/'campaign_script', 'demo', payload)
        self.assertEqual(row['result'], 'stopped method linkto-missing-tag')
        row = sweep.run_script(BUILD/'campaign_script', 'demo', b'tag xmodel/test tag_demo\n' + payload)
        self.assertEqual(row['result'], 'returned')

    def test_mounted_weapon_stays_with_its_parent(self):
        row = self.probe(b"""
            main() {
                base = spawn("script_model", (0,0,0));
                gun = spawnturret("misc_turret", (0,0,8), "demo_weapon");
                gun maketurretunusable();
                if (gun isfiringturret()) bad_initial_state();
                target = spawn("script_model", (300,0,20));
                gun settargetentity(target);
                gun startfiring();
                gun waittill("turret_fire");
                if (!gun isfiringturret()) bad_start();
                gun stopfiring();
                gun cleartargetentity();
                if (gun isfiringturret()) bad_stop();
                gun setmodel("xmodel/test");
                gun linkto(base);
                crew = spawn("script_model", (0,0,9));
                crew linkto(gun);
                if (crew getturret() != gun || gun getturretowner() != crew) bad_crew();
                crew unlink();
                if (isdefined(crew getturret()) || isdefined(gun getturret())) bad_release();
                base moveto((40,10,20), .2);
                base waittill("movedone");
                wait .05;
                if (gun.weapon != "demo_weapon" || gun.origin != (40,10,28)) bad_mount();
            }""")
        self.assertEqual(row['result'], 'returned')

    def test_mover_completion_reaches_waiter(self):
        row = self.probe(b"""
            main() {
                e = spawn("script_origin", (0,0,0));
                e moveto((40,10,20), .2, .05, .05);
                e waittill("movedone");
                if (e.origin != (40,10,20)) bad_position();
                reached();
            }""")
        self.assertEqual(row['result'], 'stopped function reached')
        self.assertEqual(row['tick'], 4)

    def test_live_failure_stops_before_shutdown(self):
        payload = sweep.script_input({'maps/demo.gsc': b"""
            main() { wait .05; randomint(0); }
        """})
        result = subprocess.run([BUILD/'campaign_live_test','failure'], input=payload,
                                capture_output=True, timeout=10)
        self.assertIn(b'failed random-limit', result.stdout)
        self.assertEqual(result.returncode, 0, (result.stdout, result.stderr))

    def test_only_mission_glow_controls_reach_renderer(self):
        payload = sweep.script_input({'maps/demo.gsc': b"""
            main()
            {
                setsavedcvar("r_glowradius0", "7");
                setsavedcvar("R_GLOWRADIUS0", "12");
                setsavedcvar("r_glowbloomcutoff", ".96");
                setsavedcvar("r_glowbloomintensity0", "0");
                setsavedcvar("r_glowskybleedintensity0", "nan");
                setsavedcvar("r_glowskybleedintensity1", "1.0x");
                setsavedcvar("r_glowradius1", "1e90");
                setsavedcvar("r_glowbloomdesaturation", "");
                setsavedcvar("r_glowbloomintensity1", "-1");
                setsavedcvar("r_glow", "0");
                setsavedcvar("r_fullscreen", "1");
            }
        """})
        result = subprocess.run([BUILD/'campaign_live_test', 'glow'], input=payload,
                                capture_output=True, timeout=10)
        self.assertEqual(result.returncode, 0, (result.stdout, result.stderr))
        self.assertCountEqual([row for row in result.stdout.splitlines() if row.startswith(b'Glow ')],
                              [b'Glow r_glowRadius0 12', b'Glow r_glowBloomCutoff 0.96',
                               b'Glow r_glowBloomIntensity0 0'])

    def test_live_loop_effects(self):
        payload = sweep.script_input({'maps/demo.gsc': b"""
            main()
            {
                fire = loadfx("fx/fire.efx");
                smoke = loadfx("fx/smoke.efx");
                a = playloopedfx(fire, .125, (3,4,0), 5, (0,-3,0), (0,1,2));
                playloopedfx(smoke, .2, (40,0,0));
                wait .3;
                a delete();
                spawn("script_origin", (3,4,0));
                wait 1;
            }
        """})
        subprocess.run([BUILD/'campaign_live_test', 'loops'], input=payload, check=True, timeout=10)

    def test_live_grenade_squad(self):
        blob = (b'classname\0info_player_start\0origin\0000 600 0\0\0'
                b'classname\0actor_axis_test\0weapon\0dummy\0targetname\0thrower\0\0'
                b'classname\0actor_axis_test\0origin\000301 0 0\0targetname\0guard\0\0')
        setup = f'entities {len(blob)}\n'.encode() + blob
        setup += b'weapon dummy 2 4 4 4\ngun dummy xmodel/prop_test\n'
        payload = sweep.script_input({
            'campaign/fight.gsc': b'engage() {} react() {} arrive() {}',
            'maps/demo.gsc': b"""
            main() {
                a = getent("thrower","targetname");
                b = getent("guard","targetname");
                a.grenadeweapon = "dummy";
                a.squad = spawnstruct();
                a.squad.members = [];
                a.squad.members[0] = a;
                a.squad.members[1] = b;
                wait .05;
                if (!(a campaignthrow((650,0,0),80,true,0))) no_clear_throw();
                if (a campaignthrow((500,0,0),80,true,0)) endangered_squad();
                if (!(a campaignthrow((501,0,0),80,true,0))) blocked_boundary();
                a.squad.members[1] = undefined;
                if (!(a campaignthrow((300,0,0),80,true,0))) blocked_other_squad();
                if (a campaignthrow((199,0,0),80,true,0)) endangered_thrower();
                a.squad.members[1] = b;
                b.health = 0;
                if (!(a campaignthrow((300,0,0),80,true,0))) counted_dead_member();
                if (!(a campaignthrow((2100,0,800),80,true,0))) missed_ground_retry();
                if (a campaignthrow((0,-2100,800),80,true,0)) unsafe_ground_retry();
                if (a campaignthrow((0,2100,800),80,true,0)) invented_short_throw();
                a.squad = undefined;
                if (a campaignthrow((240,0,0),80,true,0)) missed_fallback();
                complete();
            }"""})
        result = subprocess.run([BUILD/'campaign_live_test', 'throw'], input=setup + payload,
                                capture_output=True, timeout=10)
        self.assertEqual(result.returncode, 0, (result.stdout, result.stderr))
        self.assertIn(b'stopped function complete', result.stdout.splitlines(), result.stderr)

    def test_live_shared_world(self):
        blob = (b'classname\0trigger_use\0targetname\0button\0radius\00080\0height\00064\0\0'
                b'classname\0script_brushmodel\0targetname\0lift\0model\0*2\0\0'
                b'classname\0trigger_once\0targetname\0sensor\0model\0*1\0origin\00020 0 0\0\0'
                b'classname\0worldspawn\0\0'
                b'classname\0actor_axis_test\0weapon\0dummy\0targetname\0guard\0\0'
                b'classname\0script_brushmodel\0targetname\0panel\0model\0*5\0\0'
                b'classname\0trigger_damage\0targetname\0alarm\0model\0*3\0\0'
                b'classname\0trigger_damage\0targetname\0quiet\0model\0*4\0\0')
        setup = f'entities {len(blob)}\n'.encode() + blob
        setup += b'tag xmodel/guard tag_weapon_right 1 0 0 0 1 0 0 0 1 0 0 40\n'
        setup += b'tag xmodel/prop_test tag_flash 1 0 0 0 1 0 0 0 1 12 0 0\n'
        setup += b'shock nearby generic .1 .1 .75 .05 .1 0 .25 2.5 1 .5 1 .5 .1\n'
        setup += b'rumble test 100 200 0\n2\n0 1\n1 0\n2\n0 0\n1 0\n'
        setup += b'weapon dummy 2 4 4 4\ngun dummy xmodel/prop_test\nprojectile dummy xmodel/flying_test\nshot dummy test_voice\nballistics dummy 90 40 400 800 10\n'
        setup += (b'weapon rifle 1 5 30 25\ngun rifle xmodel/test_rifle\n'
                  b'weapon sidearm 1 8 40 40\nweapon launcher 1 1 4 0\ngun launcher xmodel/test_launcher\n')
        setup += b'clip swing 3 20 0\ntag xmodel/arm joint 1 0 0 0 1 0 0 0 1 0 0 3\n'
        setup += b'tag xmodel/arm idle 1 0 0 0 1 0 0 0 1 0 0 4\n'
        payload = sweep.script_input({'maps/demo.gsc': b"""
            #using_animtree("fixture");
            main() {
                e = getent("lift", "targetname");
                marker = spawn("script_model",(20,0,0));
                if (!(marker istouching(getent("sensor","targetname")))) missed_opening_volume();
                marker delete();
                thread check_world_damage();
                getent("alarm","targetname") thread watch_grenade(true);
                getent("quiet","targetname") thread watch_grenade(false);
                blast = loadfx("fx/test.efx");
                playfx(blast, (3,4,5));
                playfx(blast, (8,9,10), (0,-3,0));
                earthquake(.5, .5, (0,0,0), 200);
                earthquake(.1, .5, (0,0,0), 200);
                objective_add(1,"active",&"FIRST");
                objective_add(2,"active",&"SECOND",(25,26,27));
                objective_add(3,"current",&"THIRD",(1,2,3));
                objective_additionalposition(3,0,(0,0,0));
                objective_additionalposition(3,1,(4,5,6));
                objective_state(2,"done");
                objective_position(2,(0,0,0));
                objective_additionalcurrent(1);
                objective_add(4,"active",&"FOURTH",(7,8,9));
                objective_additionalposition(4,0,(1,2,3));
                objective_additionalposition(4,0,(0,0,0));
                objective_current(2,4);
                objective_additionalcurrent(2);
                objective_add(5,"current",&"FIFTH");
                objective_ring(2);
                objective_additionalposition(2,0,(1,2,3));
                objective_additionalposition(2,1,(4,5,6));
                objective_additionalposition(2,0,(0,0,0));
                objective_string_nomessage(2,&"LEFT",7);
                e playlooprumble("test");
                level.player playrumble("test");
                level.player stoprumble("test");
                bullettracer((0,0,20),(300,0,20));
                level.player viewkick(127,level.player.origin);
                level.player shellshock("nearby",.25);
                setsunlight(1,2,3.7);
                musicplay("test_score");
                level.player playsoundasmaster("test_voice", "spoken", true);
                for (j = 0; j < 64; j++)
                    level.player playsound("test_voice", "finished");
                guard = getent("guard","targetname");
                guard setmodel("xmodel/guard");
                guard attach("xmodel/prop_test","tag_weapon_right");
                guard setstablemissile(true);
                guard shoot(1,(500,0,40));
                guard setstablemissile(false);
                guard shoot(1,(500,0,40));
                level.player allowleanleft(false);
                level.player allowleanright(true);
                level.player dontinterpolate();
                level.player allowstand(false);
                level.player allowprone(false);
                level.player allowcrouch(false);
                if (!soundexists("test_voice") || soundexists("no_voice")) wrong_alias();
                level.player setreverb("snd_enveffectsprio_level", "stonecorridor", 1, .25, .75);
                level.player deactivatereverb("snd_enveffectsprio_shellshock", .1);
                e setsoundblend("rain_null","rain",.25);
                e setsoundblend("rain_null","rain",.75);
                e enableaimassist();
                e setcandamage(true);
                e moveto((40,0,0), .15);
                button = getent("button", "targetname");
                button waittill("trigger", who);
                if (who != level.player || who.origin != (10,0,0)) bad_contact();
                arm = spawn("script_model",(100,5,20));
                arm setmodel("xmodel/arm");
                panel = getent("panel","targetname");
                panel linkto(arm,"joint",(2,0,1),(0,0,0));
                if (panel.origin != (102,5,24)) bad_bind();
                arm setmodel("xmodel/prop_test");
                arm setflaggedanimknobrestart("swinging",%swing);
                arm setmodel("xmodel/arm");
                if (arm gettagorigin("joint") != (105,5,28)) wrong_joint();
                if (arm gettagorigin("idle") != (100,5,24)) wrong_bind();
                getent("sensor", "targetname") waittill("trigger");
                if (arm gettagorigin("joint") != (105,5,29)) stale_joint();
                if (panel.origin != (105,7,30) || abs(panel.angles[1]-90) > .01) stuck_panel();
                e waittill("movedone");
                if (gettime() != 150 || e.origin != (40,0,0)) late();
                e notsolid();
                button waittill("trigger");
                if (gettime() != 200) held();
                e waittill("damage", amount, attacker, dir, point, kind);
                if (amount != 5 || attacker != level.player || kind != "MOD_MELEE") wrong_attacker();
                g = getent("grenade", "classname");
                if (!isdefined(g) || g.model != "xmodel/flying_test" || g.origin != (20,0,0)) wrong_projectile();
                if (!g istouching(getent("sensor", "targetname"))) wrong_contact();
                e disableaimassist();
                e setcandamage(false);
                if (gettime() != 250) late_damage();
                level.player giveweapon("rifle");
                level.player giveweapon("sidearm");
                launcher = spawn("weapon_launcher", (45,0,10));
                launcher linkto(e);
                launcher thread watch_swap();
                refill = spawn("weapon_dummy", (50,0,0));
                if (refill.model != "xmodel/prop_test") wrong_refill();
                refill hide();
                choices = [];
                choices[0] = refill;
                choices[1] = g;
                if (getclosestent((22,0,0),choices) != g) wrong_nearest();
                if (physicstrace((10,0,80),(30,8,0)) != (15,2,60)) wrong_ground();
                if (sighttracepassed((0,0,80),(0,0,0),false,level.player)) bad_sight();
                if (!bullettracepassed((0,0,80),(0,0,0),false,level.player)) bad_bullet();
                marker = spawnstruct();
                marker.origin = (10,0,0);
                if (!bullettracepassed((10,0,80),marker.origin,false,marker)) blocked_marker();
                if (sighttracepassed((10,0,80),marker.origin,false,marker)) clear_marker();
                trace = bullettrace((10,0,80),marker.origin,false,marker);
                if (trace["entity"] != e) ignored_brush();
                hit = bullettrace((0,0,80),(0,0,0),false,level.player);
                if (hit["surfacetype"] != "sand") wrong_material();
                if (hit["position"] != (0,0,60) || hit["normal"] != (0,0,1) || hit["entity"] != e) wrong_trace();
                e rotatevelocity((0,100,0), .05);
                level.player openmenu("invert_axis1");
                setblur(5, .1);
                level.player waittill("menuresponse", menu, reply);
                if (menu != "invert_axis1" || reply != "try_invert") bad_response();
                if (!isdefined(level.crossed) || !isdefined(level.source)) missed_grenade();
                if (isdefined(g) || isdefined(getent("grenade","classname"))) stale_grenade();
                if (isdefined(refill)) stale_pickup();
                if (!isdefined(level.swapped)) missed_swap();
                if (e.angles != (0,5,0)) wrong_rotation();
                if (gettime() != 300) early();
                if (panel.origin != (105,7,32)) reset_panel();
                e stoprumble("test");
                resetsunlight();
                level.player allowprone(true);
                musicstop(.75);
                if (!isdefined(level.damaged)) missed_world_damage();
                a = getent("guard","targetname");
                if (!a.dropweapon) missing_flag();
                a.dropweapon = false;
                if (a.dropweapon) wrong_flag();
                a.grenadeweapon = "dummy";
                a.grenadeammo = 1;
                if (isdefined(a checkgrenadethrowpos((0,0,80), "min time", (5000,0,80)))) too_far();
                v = a checkgrenadethrowpos((0,0,80), "min energy", (300,0,80));
                if (!isdefined(v)) missed_arc();
                a magicgrenademanual((12,34,56), (-60,0,40), 4);
                a throwgrenade();
                if (a.grenadeammo != 0) missed_release();
                a magicgrenade((20,0,60), (0,80,40), 7);
                if (a.grenadeammo != 0) empty_throw();
                a.grenadeammo = 2;
                a magicgrenade((20,0,60), (0,80,40), 7);
                if (a.grenadeammo != 2) spent_carried_grenade();
                pickup = a dropweapon(a.weapon, "right", 95);
                if (pickup.classname != "weapon_dummy" || pickup.model != "xmodel/prop_test") wrong_drop();
                wait .05;
                if (!level.player hasweapon("rifle") || level.player hasweapon("launcher")) wrong_return();
                forward = getkeybinding("+forward");
                if (forward["key1"] != &"W") physical_key_in_script();
                prompt = newhudelem();
                prompt.label = &"TEST_LABEL";
                prompt settext(forward["key1"]);
                iprintlnbold(&"TEST_HINT", forward["key1"], getkeybinding("+reload")["key1"],
                             getkeybinding("weapnext")["key1"]);
                reached();
            }
            watch_swap() {
                self waittill("trigger", who, old);
                if (who != level.player || !isdefined(old) || old.classname != "weapon_rifle" ||
                    old.model != "xmodel/test_rifle" || old.origin != self.origin) wrong_swap();
                level.swapped = true;
            }
            watch_grenade(enabled) {
                self enablegrenadetouchdamage();
                if (!enabled) self disablegrenadetouchdamage();
                self thread watch_source();
                self waittill("damage", amount, source);
                if (!enabled || amount != 63 || source.classname != "grenade") bad_grenade_damage();
                level.crossed = true;
            }
            watch_source() {
                self waittill("trigger", who);
                if (who.classname != "grenade") wrong_grenade_source();
                level.source = true;
            }
            check_world_damage() {
                level.player waittill("damage", amount, attacker, dir, point, kind);
                if (amount != 7 || attacker == level.player || attacker.classname != "worldspawn" ||
                    kind != "MOD_UNKNOWN") bad_world_damage();
                level.damaged = true;
            }"""})
        subprocess.run([BUILD/'campaign_live_test'], input=setup + payload, check=True, timeout=10)

    def test_weapon_slots_and_ammunition(self):
        weapons = (b'weapon rifle 1 5 30 25\nweapon sidearm 1 8 40 40\n'
                   b'weapon throwable 2 4 4 4\n')
        payload = sweep.script_input({'maps/demo.gsc': b"""
            main() {
                p = level.player;
                if (p ismeleeing() || p isfiring() || p isthrowinggrenade()) busy();
                p giveweapon("Rifle");
                p giveweapon("sidearm");
                p giveweapon("throwable");
                if (!p hasweapon("rifle") || !p switchtoweapon("sidearm")) missing();
                if (p getweaponslotweapon("primaryb") != "sidearm") slot();
                if (p playerads() != 0 || p meleebuttonpressed()) idle_input();
                if (p getweaponslotammo("primary") != 20) reserve();
                if (p getammocount("rifle") != 25 || p getammocount("throwable") != 4) ammo_count();
                p setweaponslotclipammo("primary", 900);
                if (p getweaponclipammo("rifle") != 5) capacity();
                p setweaponclipammo("throwable", -1);
                if (p getweaponclipammo("throwable") != 0) negative();
                if (p getfractionmaxammo("throwable") != 0) empty();
                p givemaxammo("throwable");
                if (p getfractionmaxammo("throwable") != 1) refill();
                p givemaxammo("rifle");
                if (p getweaponslotammo("primary") != 30) maxammo();
                p takeweapon("rifle");
                if (p switchtoweapon("rifle")) stale();
                p takeallweapons();
                if (p hasweapon("sidearm") || p hasweapon("throwable")) leaked();
                wait .05;
            }"""})
        row = sweep.run_script(BUILD/'campaign_script', 'demo', weapons+payload)
        self.assertEqual(row['result'], 'returned')

    def test_hud_countdown_rounds_up_and_stops_at_zero(self):
        data = sweep.script_input({'maps/demo.gsc': b"""
            main() {
                e = newhudelem();
                e.label = &"FIXTURE_LABEL";
                e settimer(302);
                wait .1;
                e settimer(1.05);
                wait 1.2;
                if (e.label != "FIXTURE_LABEL") bad_label();
                e settimer(3600);
                e settext(&"DONE");
                wait 1.1;
                e destroy();
            }"""})
        run = subprocess.run([BUILD/'campaign_script', 'maps/demo'], input=data,
                             capture_output=True, timeout=10, check=True)
        lines = run.stdout.splitlines()
        self.assertIn(b'returned', lines)
        self.assertEqual([x for x in lines if x.startswith(b'timer ')],
                         [b'timer 0 5:02', b'timer 2 0:02', b'timer 3 0:01',
                          b'timer 23 0:00', b'timer 26 1:00:00'])

    def test_hud_fade_and_transition(self):
        row = self.probe(b"""
            main() {
                e = newhudelem();
                e.alpha = 0;
                e.x = 320;
                e setshader("fixture", 400, 200);
                e moveovertime(.20);
                e.x = 420;
                e scaleovertime(.20,200,100);
                e fadeovertime(.20);
                e.alpha = 1;
                wait .1;
                if (e.alpha != .5 || e.x != 370) bad_midpoint();
                wait .1;
                if (e.alpha != 1 || e.x != 420) bad_finish();
                e setclock(15,60,"watch",64,64);
                e.label = &"FIXTURE_LABEL";
                if (e.label != "FIXTURE_LABEL") bad_label();
                e settext(&"FIXTURE_TEXT");
                e destroy();
                objective_add(1,"active",&"FIXTURE_GOAL",(10,20,30));
                objective_current(1);
                objective_state(1,"done");
                objective_delete(1);
                cinematic("fixture");
                changelevel("next",false);
            }""")
        self.assertEqual(row['result'], 'returned')
        self.assertEqual(row['tick'], 4)
        self.assertEqual(row['movie'], '4 fixture')
        self.assertEqual(row['transition'], '4 next')
        self.assertEqual(row['objective'], '4 1 active FIXTURE_GOAL')

    def test_mp_name_overlap(self):
        found = sweep.mp_bindings()
        self.assertTrue({'function getent', 'method giveweapon', 'method moveto', 'method settext'} <= found)
        self.assertNotIn('function giveweapon', found)


class MapTests(unittest.TestCase):
    def test_stock_precedence(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            for name in ['iw_00', 'iw_10', 'mod']:
                with zipfile.ZipFile(root/(name+'.iwd'), 'w') as archive:
                    archive.writestr('MAPS/DEMO.D3DBSP', name.encode())
                    archive.writestr('maps/mp/test.d3dbsp', b'')
            members = sweep.catalogue(root.glob('*.iwd'))
            self.assertEqual(list(members), ['maps/demo.d3dbsp'])
            self.assertEqual(sweep.read_member(members['maps/demo.d3dbsp'], 100), b'iw_10')

    def test_entity_bounds_and_spawn(self):
        header = bytearray(320)
        header[:8] = b'IBSP\x04\0\0\0'
        entities = b'{"origin" "1 2 3" "classname" "info_player_start" "angles" "0 90 0"}'
        struct.pack_into('<ii', header, 8+37*8, len(entities), 320)
        with self.assertRaises(ValueError):
            sweep.map_info(header)
        counts, starts = sweep.map_info(header + entities)
        self.assertEqual(starts, [[1, 2, 3, 90]])
        self.assertEqual(counts['starts'], 1)

    def test_damaged_bsp_rejected_by_engine(self):
        row = sweep.run_map(BUILD/'campaign_map', bytes(320), [0]*4, 'auto')
        self.assertNotEqual(row['exit'], 0)
        self.assertIn('WRONG_MAP_VERSION', row['error'])

    def test_check_does_not_accept_static_or_empty_frames(self):
        scene = dict(exit=0, grounded=1, steps=4, distance=16, pixels=[4, 4], frames=[1, 2])
        row = dict(map=scene, script=dict(exit=0, compiled=True, result='stopped function example'))
        self.assertTrue(sweep.passed(row))
        for key, value in dict(grounded=0, steps=0, distance=0, pixels=[0, 4], frames=[1, 1]).items():
            self.assertFalse(sweep.passed(dict(row, map=dict(scene, **{key: value}))))


if __name__ == '__main__':
    unittest.main()
