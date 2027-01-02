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
    def test_script_reads_the_hull_while_the_route_keeps_marker_height(self):
        data = (b'classname\0script_vehicle\0model\0xmodel/ferry\0vehicletype\0demo\0'
                b'targetname\0template\0script_vehiclespawngroup\x002\0origin\x000 0 50\0\0'
                b'classname\0script_vehicle\0model\0xmodel/ferry\0vehicletype\0demo\0'
                b'targetname\0moving\0script_vehicleride\x001\0origin\x000 0 50\0\0'
                b'classname\0info_vehicle_node\0targetname\0start\0target\0end\0origin\x000 0 160\0\0'
                b'classname\0info_vehicle_node\0targetname\0end\0origin\x00100 0 160\0\0')
        payload = (f'entities {len(data)}\n'.encode() + data +
                   b'vehicle demo 4_wheel 10 0 90 0 0 0 0 0 -\n'
                   b'tag xmodel/ferry tag_wake 1 0 0 0 1 0 0 0 1 0 0 44\n')
        script = sweep.script_input({'maps/demo.gsc': b"""
            main() {
                template = getent("template","targetname");
                if (template.origin != (0,0,50)) moved_template();
                v = getent("moving","targetname");
                start = getvehiclenode("start","targetname");
                v.origin = start.origin;
                v attachpath(start);
                v startpath();
                v waittill("reached_end_node");
                if (distance(v.origin,(100,0,-34)) > .01) bad_hull();
                if (distance(v gettagorigin("tag_wake"),(100,0,10)) > .01) bad_wake();
                v waittill("death");
                copy = spawn("script_model",v getorigin());
                copy setmodel("xmodel/sinking");
                v hide();
                v setmodel("xmodel/wreck");
                wait 1;
            }
        """})
        result = subprocess.run([BUILD/'campaign_vehicle_clip_test', 'landing'],
                                input=payload+script, capture_output=True, timeout=10)
        self.assertEqual(result.returncode, 0, (result.stdout,result.stderr))

    def test_moving_vehicle_contacts(self):
        data = (b'classname\0script_vehicle\0model\0truck\0vehicletype\0demo\0targetname\0moving\0\0'
                b'classname\0script_vehicle_collmap\0targetname\0truck\0model\0*3\0\0'
                b'classname\0info_vehicle_node\0targetname\0end\0origin\x00100 0 0\0\0')
        base = f'entities {len(data)}\n'.encode() + data + b'vehicle demo 4_wheel 10 0 90 0 0 0 0 0 -\n'
        script = sweep.script_input({'maps/demo.gsc': b"""
            main() {
                v = getent("moving","targetname");
                v setmodel("truck_damaged");
                v attachpath(getvehiclenode("end","targetname"));
                v startpath();
                wait 1;
            }
        """})
        impact = b'impact demo 80 20\nsuspension demo 7\n'
        for case in ('miss','side','front','wall','prone','hidden','ghost','passenger'):
            with self.subTest(case=case):
                result = subprocess.run([BUILD/'campaign_vehicle_clip_test',case],
                                        input=base+impact+script,capture_output=True,timeout=10)
                self.assertEqual(result.returncode,0,(result.stdout,result.stderr))
        for bad in (b'impact demo -1 20\n',b'impact demo 80 nan\n',b'impact other 80 20\n',
                    b'suspension demo -1\n',b'suspension demo nan\n',b'suspension other 7\n'):
            result = subprocess.run([BUILD/'campaign_script','maps/demo'],input=base+bad+script,
                                    capture_output=True,timeout=10)
            self.assertNotEqual(result.returncode,0)

    def test_scripted_flyover_fires_along_limited_barrel(self):
        rows = [dict(classname='info_player_start', origin='0 300 0'),
                dict(classname='node_pathnode', origin='0 0 0'),
                dict(classname='node_cover_crouch', origin='60 0 0'),
                dict(classname='misc_turret',targetname='mount'),
                dict(classname='script_model',targetname='far',origin='0 300 12',health='10')]
        body = b'''
        main() {
            g = getent("mount","targetname");
            t = getent("far","targetname");
            g setleftarc(6);
            g setrightarc(8);
            g settoparc(4);
            g setbottomarc(7);
            if (g.leftarc != 6 || g.rightarc != 8 || g.toparc != 4 || g.bottomarc != 7) wrong_arc();
            g setconvergencetime(0);
            g setaispread(.5);
            g setmode("auto_nonai");
            g settargetentity(t);
            wait .2;
            if (g isfiringturret()) early_fire();
            g shootturret();
            wait .05;
            if (!g isfiringturret() || g.angles[1] != 6) wrong_shot();
            if (g getturrettarget() != t || t.health != 10) wrong_target();
            complete();
        }
        '''
        for actors in (False, True):
            with self.subTest(actors=actors):
                result = run(rows, body, actors=actors)
                self.assertIn(b'stopped function complete',result[1],result)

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

    def test_vehicle_damage_flags(self):
        vehicle = b'vehicle dummy tank 20 15 90 90 90 15 15 30 -\n'
        flags = b'protection dummy 0 1 0 1 0\n'
        body = b'''
        main() {
            v = getent("truck","targetname");
            v.health = 100;
            g = getent("gun","targetname");
            g setturrettargetent(v);
            g shootturret();
            g waittill("turret_fire");
            if (v.health != 100) bullet_penetrated();
            v dodamage(25, v.origin);
            if (v.health != 75) lost_script_damage();
            complete();
        }
        '''
        records = [dict(classname='info_player_start', origin='0 300 0'),
                   dict(classname='node_pathnode', origin='0 0 0'),
                   dict(classname='node_cover_crouch', origin='60 0 0'),
                   dict(classname='misc_turret', targetname='gun', origin='0 0 0'),
                   dict(classname='script_vehicle', targetname='truck', vehicletype='dummy', origin='400 0 0')]
        result = run(records, body, vehicle+flags, actors=True)
        self.assertIn(b'stopped function complete', result[1], result)
        bare = run(records, body, vehicle, actors=True)
        self.assertIn(b'stopped function bullet_penetrated', bare[1], bare)
        for bad in (flags.replace(b'dummy', b'other'), flags.replace(b'1', b'2'),
                    flags[:-3]+b'\n', flags+b'protection dummy 0 0 0 0 0 extra\n'):
            self.assertNotEqual(run(records, body, vehicle+bad)[0], 0)
        self.assertNotEqual(run(records, body, flags)[0], 0)

    def test_directed_fire_reads_current_ai_spread(self):
        rows = [dict(classname='info_player_start', origin='0 300 0'),
                dict(classname='node_pathnode', origin='0 0 0'),
                dict(classname='node_cover_crouch', origin='60 0 0'),
                dict(classname='misc_turret', targetname='gun', origin='80 0 0'),
                dict(classname='script_vehicle', targetname='board', origin='2000 0 0',
                     model='demo', vehicletype='dummy')]
        vehicle = b'vehicle dummy tank 20 15 90 90 90 15 15 30 -\n'
        result = run(rows, b'''
        main() {
            g = getent("gun","targetname");
            t = getent("board","targetname");
            t.health = 100;
            g setturrettargetvec((2200, 0, 12));
            g.playerSpread = 0;
            g.aiSpread = 45;
            g shootturret();
            g waittill("turret_fire");
            if (t.health != 100) ignored_spread();
            wait .15;
            g.aiSpread = 0;
            g.playerSpread = 45;
            g shootturret();
            g waittill("turret_fire");
            if (t.health != 80) ignored_zero();
            complete();
        }
        ''', vehicle, actors=True)
        self.assertIn(b'stopped function complete', result[1], result)

    def test_mount_player_spread_override(self):
        rows = [dict(classname='misc_turret', targetname='gun', playerspread=.5)]
        result = run(rows, b'''
        main() {
            g = getent("gun","targetname");
            if (!isdefined(g.playerSpread) || g.playerSpread != .5) missing_map_value();
            g.playerSpread = 0;
            wait .05;
            if (g.playerSpread != 0) ignored_zero();
            complete();
        }
        ''')
        self.assertIn(b'stopped function complete', result[1], result)

    def test_live_mount_limits(self):
        rows = [dict(classname='misc_turret', targetname='gun', leftarc=45)]
        result = run(rows, b'''
        main() {
            g = getent("gun","targetname");
            g.leftarc = 12;
            g.rightarc = 7;
            g.toparc = 5;
            g.bottomarc = 3;
            g setturrettargetvec((100, 100, 112));
            wait .75;
            if (g.angles[1] != 12 || g.angles[0] != -5) outside_left();
            g setturrettargetvec((100, -100, -88));
            wait .75;
            if (g.angles[1] != -7 || g.angles[0] != 3) outside_right();
            g.maxrange = 50;
            g setturrettargetvec((100, 0, 12));
            g startfiring();
            wait .5;
            if (g isfiringturret()) outside_range();
            g.maxrange = 150;
            g waittill("turret_on_target");
            if (!g isfiringturret()) no_shot();
            complete();
        }
        ''')
        self.assertIn(b'stopped function complete', result[1], result)

    def test_each_new_aim_order_can_wake_a_waiter(self):
        rows = [dict(classname='misc_turret', targetname='gun'),
                dict(classname='script_origin', targetname='mark', origin='100 1 12')]
        result = run(rows, b'''
        main() {
            g = getent("gun","targetname");
            g setturrettargetvec((100,0,12));
            g waittill("turret_on_target");
            g setturrettargetent(getent("mark","targetname"));
            g waittill("turret_on_target");
            g setturrettargetvec((100,2,12));
            g waittill("turret_on_target");
            complete();
        }
        ''')
        self.assertIn(b'stopped function complete', result[1], result)

    def test_script_can_release_a_player_from_a_fixed_gun(self):
        rows = [dict(classname='misc_turret', targetname='gun', origin='36 0 0')]
        result = run(rows, b'''
        main() {
            g = getent("gun","targetname");
            level.player useturret(g);
            if (g getturretowner() != level.player) not_mounted();
            wait .05;
            g useby(level.player);
            level.player waittill("turret_deactivate");
            if (isdefined(g getturretowner()) || isdefined(level.player getturret())) retained();
            g useby(level.player);
            g waittill("trigger");
            if (g getturretowner() != level.player) lost_owner();
            complete();
        }
        ''')
        self.assertIn(b'stopped function complete', result[1], result)

    def test_passenger_animation_rebases_the_vehicle_link(self):
        rows = [dict(classname='script_vehicle', targetname='truck', model='xmodel/demo', origin='100 0 0')]
        result = run(rows, b'''
        #using_animtree("fixture");
        main() {
            v = getent("truck","targetname");
            a = spawn("script_model",(15,20,30));
            a linkto(v,"tag_seat");
            if (a.origin != (15,20,30)) snapped_early();
            a animscripted("ride",v gettagorigin("tag_seat"),(0,0,0),%ride);
            v.origin = (110,0,0);
            wait .05;
            if (a.origin != (112,3,4)) lost_seat();
            a unlink();
            a waittillmatch("ride","end");
            if (a.origin != (122,3,4)) wrong_exit();
            a linkto(v,"tag_seat");
            a animscripted("exit",v gettagorigin("tag_seat"),(0,0,0),%ride);
            a waittillmatch("exit","end");
            a unlink();
            if (a.origin != (122,3,4)) lost_exit_on_unlink();
            a linkto(v,"tag_seat");
            a animscripted("later",v gettagorigin("tag_seat"),(0,0,0),%ride);
            a waittillmatch("later","end");
            v.origin = (120,0,0);
            wait .05;
            a unlink();
            if (a.origin != (132,3,4)) lost_exit_on_move();
            complete();
        }
        ''', b'tag xmodel/demo tag_seat 1 0 0 0 1 0 0 0 1 2 3 4\nclip ride 3 20 0 0 0 0 0 10 0 0 0\n')
        self.assertIn(b'stopped function complete', result[1], result)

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

    def test_manual_gunner_waits_for_the_signal(self):
        records = [dict(classname='info_player_start', origin='0 300 0'),
                   dict(classname='node_pathnode', origin='0 0 0'),
                   dict(classname='node_cover_crouch', origin='60 0 0'),
                   dict(classname='actor_ally_demo', origin='0 0 0', targetname='crew'),
                   dict(classname='misc_turret', origin='96 0 0', targetname='gun'),
                   dict(classname='script_origin', origin='300 0 12', targetname='mark')]
        result = run(records, b'''
        main() {
            g = getent("gun","targetname");
            a = getent("crew","targetname");
            a useturret(g);
            g setmode("manual_ai");
            g settargetentity(getent("mark","targetname"));
            a waittill("turret_active");
            if (g isfiringturret()) early_fire();
            wait .1;
            if (g isfiringturret()) early_burst();
            g shootturret();
            g waittill("turret_fire");
            wait .1;
            if (g isfiringturret()) repeated_shot();
            g startfiring();
            g waittill("turret_fire");
            g stopfiring();
            wait .1;
            if (g isfiringturret()) late_fire();
            complete();
        }
        ''', actors=True)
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
        data += b'classname\0script_vehicle\0model\0xmodel/demo\0targetname\0car\0\0'
        data += b'classname\0script_vehicle_collmap\0targetname\0xmodel/demo\0model\0*1\0\0'
        data += b'classname\0script_vehicle\0model\0tank\0origin\x000 0 0\0health\x00100\0\0'
        data += b'classname\0script_vehicle_collmap\0targetname\0tank\0model\0*2\0\0'
        payload = f'entities {len(data)}\n'.encode() + data
        payload += sweep.script_input({'maps/demo.gsc': b"""
            main() {
                car = getent("car","targetname");
                car setturrettargetvec((100,0,12));
                tank = getent("tank","model");
                tank setvehiclelookattext("Lucky Star", &"VEHICLENAME_TEST_TANK");
                car useby(level.player);
                wait 1;
            }
        """})
        result = subprocess.run([BUILD/'campaign_vehicle_clip_test'], input=payload,
                                capture_output=True, timeout=10)
        self.assertEqual(result.returncode, 0, (result.stdout, result.stderr))

    def test_restoring_vehicle_health_replaces_temporary_buffer(self):
        records = [dict(classname='info_player_start', origin='0 300 0'),
                   dict(classname='node_pathnode', origin='0 0 0'),
                   dict(classname='node_cover_crouch', origin='60 0 0'),
                   dict(classname='script_vehicle', targetname='truck', health=500, origin='0 0 0')]
        result = run(records, b'''
        main() {
            v = getent("truck","targetname");
            saved = v.health;
            v.health = 100000;
            wait .1;
            v dodamage(25, v.origin);
            v.health = saved;
            wait 1.2;
            if (v.health != saved) burned_after_restore();
            v dodamage(50, v.origin);
            if (v.health != saved - 50) ignored_hit();
            complete();
        }
        ''', actors=True)
        self.assertIn(b'stopped function complete', result[1], result)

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
