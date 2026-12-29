"""Small independent missions using the real compiler, waits and entity IDs."""
from pathlib import Path
import subprocess
import sys
import unittest

import sweep

BUILD = Path(sys.argv.pop(1))


def run(records, body, extra=b'', actors=False):
    data = bytearray()
    for record in records:
        for key, value in record.items():
            data.extend(f'{key}\0{value}\0'.encode())
        data.append(0)
    payload = f'entities {len(data)}\n'.encode() + data + extra
    payload += sweep.script_input({'maps/demo.gsc': body})
    cmd = [BUILD/'campaign_actor_vm_test'] if actors else [BUILD/'campaign_script', 'maps/demo']
    result = subprocess.run(cmd, input=payload,
                            capture_output=True, timeout=10)
    return result.returncode, result.stdout.splitlines(), result.stderr


class Vehicles(unittest.TestCase):
    def test_motor_parameters_and_wheel_name(self):
        vehicle = b'vehicle dummy tank 20 15 90 90 90 15 15 30 -\n'
        motor = b'motor dummy 2.5 0.1 idle idle2 low high - -\n'
        body = b'''
        main() {
            v = getent("truck","targetname");
            if (v getwheelsurface("back_left") != "default") wrong();
            complete();
        }
        '''
        records = [dict(classname='script_vehicle', targetname='truck', vehicletype='dummy')]
        result = run(records, body, vehicle+motor)
        self.assertIn(b'stopped function complete', result[1], result)
        for bad in (motor.replace(b'2.5', b'nan'), motor.replace(b'dummy', b'other'), motor+b'motor x\n'):
            self.assertNotEqual(run(records, body, vehicle+bad)[0], 0)
        self.assertNotEqual(run(records, body, motor)[0], 0)

    def test_portable_gun_drop_pitch(self):
        rows = [dict(classname='misc_turret', targetname='gun', angles='5 0 0')]
        result = run(rows, b'''
        main() {
            g = getent("gun","targetname");
            g setdefaultdroppitch(-8);
            wait .05;
            if (g.angles[0] != -3) no_drop();
            g restoredefaultdroppitch();
            wait .05;
            if (g.angles[0] != 5) not_restored();
            complete();
        }
        ''')
        self.assertIn(b'stopped function complete', result[1], result)

    def test_gun_target_follows_entity_lifetime(self):
        rows = [dict(classname='misc_turret', targetname='gun'),
                dict(classname='script_origin', targetname='mark', origin='120 0 0')]
        result = run(rows, b'''
        main() {
            g = getent("gun","targetname");
            t = getent("mark","targetname");
            if (isdefined(g getturrettarget())) initial_target();
            g settargetentity(t);
            if (g getturrettarget() != t) wrong();
            g cleartargetentity();
            if (isdefined(g getturrettarget())) retained();
            g setturrettargetent(t);
            t delete();
            if (isdefined(g getturrettarget())) stale();
            g shootturret();
            g waittill("turret_fire");
            complete();
        }
        ''')
        self.assertIn(b'stopped function complete', result[1], result)

    def test_soldier_reserves_walks_and_leaves(self):
        records = [dict(classname='info_player_start', origin='0 300 0'),
                   dict(classname='node_pathnode', origin='0 0 0'),
                   dict(classname='node_cover_crouch', origin='60 0 0'),
                   dict(classname='actor_ally_demo', origin='0 0 0', targetname='first'),
                   dict(classname='actor_ally_demo', origin='0 150 0', targetname='other'),
                   dict(classname='misc_turret', origin='96 0 0', targetname='gun')]
        result = run(records, b'''
        main() {
            g = getent("gun","targetname");
            a = getent("first","targetname");
            b = getent("other","targetname");
            if (!(a canuseturret(g))) unavailable();
            a.health = 90;
            if (!(a useturret(g)) || !(a useturret(g))) failed_claim();
            if (b useturret(g)) stolen();
            if (!isturretactive(g) || b canuseturret(g)) double_claim();
            a waittill("turret_active");
            if (a getturret() != g || g getturretowner() != a) no_owner();
            if (a.origin != (60,0,0)) did_not_walk();
            a stopuseturret();
            if (isturretactive(g) || isdefined(g getturretowner()) || !(b canuseturret(g))) retained();
            complete();
        }
        ''', actors=True)
        self.assertEqual(result[0], 0, result)
        self.assertIn(b'stopped function complete', result[1], result)

    def test_wreck_collision(self):
        data = b'classname\0script_vehicle\0origin\x000 0 0\0health\x00100\0\0'
        payload = f'entities {len(data)}\n'.encode() + data
        payload += sweep.script_input({'maps/demo.gsc': b'main() { wait 1; }'})
        result = subprocess.run([BUILD/'campaign_vehicle_clip_test'], input=payload,
                                capture_output=True, timeout=10)
        self.assertEqual(result.returncode, 0, (result.stdout, result.stderr))

    def test_delayed_death(self):
        records = [dict(classname='script_vehicle', targetname='truck', health=200, origin='0 0 0')]
        result = run(records, b'''
        main() {
            v = getent("truck","targetname");
            v thread later();
            v waittill("death");
            if (v.health > 0) alive();
            complete();
        }
        later() { wait .1; self.health = 0; }
        ''')
        self.assertEqual(result[0], 0, result)
        self.assertIn(b'stopped function complete', result[1], result)

    def test_junction_speed_and_notifications(self):
        records = [dict(classname='script_vehicle', targetname='truck', origin='0 0 0'),
                   dict(classname='info_vehicle_node', targetname='a', target='b', origin='60 0 0', speed=10),
                   dict(classname='info_vehicle_node', targetname='b', origin='120 0 0'),
                   dict(classname='info_vehicle_node_rotate', targetname='c', origin='60 100 0', angles='0 90 0')]
        result = run(records, b'''
        main() {
            all = getallvehiclenodes();
            if (all.size != 3) bad_count();
            v = getent("truck","targetname");
            a = getvehiclenode("a","targetname");
            c = getvehiclenode("c","targetname");
            v attachpath(a);
            v setswitchnode(a,c);
            v setwaitnode(a);
            v startpath();
            v setwaitspeed(2);
            v waittill("reached_wait_speed");
            v setspeed(0,0);
            wait .1;
            here = v.origin;
            wait .1;
            if (here != v.origin || v getspeedmph() != 0) rolling();
            v resumespeed(20);
            v waittill("reached_wait_node");
            v waittill("reached_end_node");
            if (v.origin != c.origin || v getspeed() != 0) missed();
            complete();
        }
        ''')
        self.assertEqual(result[0], 0, result)
        self.assertIn(b'stopped function complete', result[1], result)


if __name__ == '__main__':
    unittest.main()
