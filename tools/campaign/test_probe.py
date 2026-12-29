"""Small synthetic cases. The licensed sweep is a separate, explicit check."""
from pathlib import Path
import struct
import sys
import tempfile
import unittest
import zipfile

import sweep

BUILD = Path(sys.argv.pop(1))


class ScriptTests(unittest.TestCase):
    def probe(self, text, **extras):
        payload = sweep.script_input({'maps/demo.gsc': text, **extras})
        return sweep.run_script(BUILD/'campaign_script', 'demo', payload)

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
