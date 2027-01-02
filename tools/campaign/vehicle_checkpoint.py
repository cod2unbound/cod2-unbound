"""Check every later state and command in a fresh VM with the same controls."""
from pathlib import Path
import sys
import tempfile
import unittest

import save_sweep as replay
import sweep

BUILD = Path(sys.argv.pop(1)).resolve()


class VehicleCheckpoints(unittest.TestCase):
    def resume(self, records, script, route, at, extra=b''):
        data = bytearray()
        for row in records:
            for k, v in row.items():
                data.extend(f'{k}\0{v}\0'.encode())
            data.append(0)
        payload = f'entities {len(data)}\n'.encode() + data + extra
        payload += sweep.script_input({'maps/demo.gsc': script})
        with tempfile.TemporaryDirectory(dir=BUILD) as tmp:
            def invoke(mode, commands, tick=0):
                return replay.lines(replay.worker(BUILD, Path(tmp), 'demo', payload, mode, commands, tick))
            control = invoke('run', route)
            saved = invoke('save', route, at)
            self.assertEqual(replay.frames(saved), replay.frames(control))
            self.assertFalse(any(s.startswith(('stopped ', 'blocked ')) for s in saved), saved[-8:])
            marker, = [s for s in saved if s.startswith(f'saved {at} ')]
            self.assertGreater(int(marker.split()[2]), 0)
            loaded = invoke('load', route[at:])
            self.assertEqual(replay.stream(saved, marker), replay.stream(loaded, f'restored {at}'))
            self.assertTrue(any(s.startswith('transition ') and s.endswith(' next') for s in loaded), loaded[-8:])

    def test_junction_rider_and_queued_destruction(self):
        rows = [dict(classname='script_vehicle', targetname='truck', health=200),
                dict(classname='info_vehicle_node', targetname='a', origin='100 0 0'),
                dict(classname='info_vehicle_node', targetname='b', origin='100 80 0')]
        script = b'''
        main() {
            v = getent("truck","targetname");
            a = getvehiclenode("a","targetname");
            b = getvehiclenode("b","targetname");
            level.player playerlinktodelta(v);
            v stopenginesound();
            v addvehicletocompass();
            v attachpath(a);
            v setswitchnode(a,b);
            v setspeed(20,0);
            v startpath();
            v waittill("reached_end_node");
            if (v.origin != b.origin || level.player.origin != v.origin) slipped();
            v startenginesound();
            v removevehiclefromcompass();
            v.health = 0;
            v waittill("death");
            changelevel("next",false);
        }
        '''
        self.resume(rows, script, '.'*15, 3)
        self.resume(rows, script, '.'*15, 11)

    def test_locked_vehicle_reopens_for_use(self):
        rows = [dict(classname='script_vehicle', targetname='truck', model='xmodel/truck', origin='100 0 0')]
        self.resume(rows, b'''
        main() {
            v = getent("truck","targetname");
            v makevehicleunusable();
            wait .1;
            if (isdefined(v getvehicleowner())) locked();
            v makevehicleusable();
            v waittill("trigger");
            if (v getvehicleowner() != level.player) wrong();
            changelevel("next",false);
        }
        ''', 'e..e...', 1)

    def test_passenger_column_starts_together(self):
        # The path script places both vehicles on the first marker.
        # The crew boards lower down while the vehicles are still parked.
        rows = [dict(classname='script_vehicle', targetname='front', origin='10 0 38',
                     vehicletype='demo', script_vehicleride=1),
                dict(classname='script_vehicle', targetname='back', origin='-90 0 10',
                     vehicletype='demo'),
                dict(classname='info_vehicle_node', targetname='a', target='c', origin='10 0 100'),
                dict(classname='info_vehicle_node', targetname='b', target='c', origin='-90 0 100'),
                dict(classname='info_vehicle_node', targetname='c', origin='310 0 100')]
        script = b"""
        main() {
            front = getent("front","targetname");
            back = getent("back","targetname");
            a = getvehiclenode("a","targetname");
            b = getvehiclenode("b","targetname");
            front.origin = a.origin;
            back.origin = b.origin;
            front attachpath(a);
            back attachpath(b);
            wait .1;
            if (front.origin != (10,0,38)) bad_boarding_height();
            front setspeed(10,0);
            back setspeed(10,0);
            front startpath();
            back startpath();
            wait .2;
            if (distance(front.origin,back.origin) > 100.01 ||
                distance(front.origin,back.origin) < 99.99) lost_spacing();
            changelevel("next",false);
        }
        """
        for kind in ('tank', '4_wheel'):
            with self.subTest(kind=kind):
                extra = f'vehicle demo {kind} 10 0 90 0 0 0 0 0 -\n'.encode()
                self.resume(rows, script, '.'*10, 1, extra)

    def test_passenger_turn_fraction(self):
        rows = [dict(classname='script_origin', targetname='anchor', angles='0 350 0')]
        self.resume(rows, b'''
        main() {
            anchor = getent("anchor","targetname");
            level.player playerlinktodelta(anchor, undefined, .5);
            level.player setplayerangles((0,15,0));
            wait .1;
            anchor.angles = (0,10,0);
            wait .1;
            if (distance(anglestoforward(level.player.angles),anglestoforward((0,25,0))) > .001)
                wrong_turn();
            level.player unlink();
            level.player playerlinktodelta(anchor);
            anchor.angles = (0,45,0);
            wait .1;
            if (distance(anglestoforward(level.player.angles),anglestoforward((0,25,0))) > .001)
                unexpected_turn();
            changelevel("next",false);
        }
        ''', '.'*10, 1)

    def test_linked_player_input_survives_a_checkpoint(self):
        rows = [dict(classname='script_origin', targetname='anchor', origin='0 0 32')]
        self.resume(rows, b'''
        main() {
            anchor = getent("anchor","targetname");
            level.player playerlinktodelta(anchor);
            wait .05;
            if (level.player getnormalizedmovement() != (1,0,0)) no_forward();
            wait .05;
            if (level.player getnormalizedmovement() != (-1,0,0)) no_reverse();
            wait .05;
            if (level.player getnormalizedmovement() != (0,1,0)) no_right();
            level.player freezecontrols(true);
            wait .05;
            if (level.player getnormalizedmovement() != (0,0,0)) moved_while_locked();
            level.player freezecontrols(false);
            wait .05;
            if (level.player getnormalizedmovement() != (0,-1,0)) no_left();
            if (level.player.origin != anchor.origin) slipped();
            changelevel("next",false);
        }
        ''', 'wsdwa..', 2)

    def test_mounted_cooldown_and_exit(self):
        rows = [dict(classname='misc_turret', targetname='gun', origin='36 0 0')]
        self.resume(rows, b'''
        main() {
            g = getent("gun","targetname");
            level.player useturret(g);
            g waittill("turret_fire");
            g waittill("turret_fire");
            level.player waittill("turret_deactivate");
            if (isdefined(g getturretowner())) occupied();
            changelevel("next",false);
        }
        ''', 'kkk.e..', 1)

    def test_script_changes_spread_between_player_shots(self):
        rows = [dict(classname='misc_turret', targetname='gun', origin='36 0 0'),
                dict(classname='script_vehicle', targetname='target', origin='3000 0 0', model='xmodel/truck')]
        self.resume(rows, b'''
        main() {
            g = getent("gun","targetname");
            t = getent("target","targetname");
            t.health = 100;
            level.player useturret(g);
            g.playerSpread = 30.0;
            g waittill("turret_fire");
            if (t.health != 100) ignored_spread();
            g.playerSpread = 0;
            g waittill("turret_fire");
            if (t.health != 80) missed_on_axis();
            changelevel("next",false);
        }
        ''', 'kkk...', 1)

    def test_tank_hull_and_turret(self):
        rows = [dict(classname='script_vehicle', vehicletype='demo', targetname='tank',
                     script_noteworthy='startinside', origin='0 0 0')]
        self.resume(rows, b'''
        main() {
            v = getent("tank","targetname");
            v useby(level.player);
            v waittill("turret_fire");
            v waittill("turret_fire");
            if (distance(v.origin,(0,0,0)) < 10) stationary();
            changelevel("next",false);
        }
        ''', 'wwwwdkjwk...', 6, b'vehicle demo tank 25 15 60 180 180 40 40 90 gun\n')


if __name__ == '__main__':
    unittest.main()
