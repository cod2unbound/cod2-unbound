"""Run a synthetic two-node mission through the actual compiler and VM."""
from pathlib import Path
import subprocess
import sys
import unittest

import sweep

BUILD = Path(sys.argv.pop(1))


class TestActors(unittest.TestCase):
    def run_script(self, body, stop, clips=b'', extra=(), play_errors=False, protect=False, labels=False, chain=False, **scripts):
        records = [
            ('info_player_start', '0 300 0', {}),
            ('node_pathnode', '0 0 0', {'targetname': 'near'}),
            ('node_cover_crouch', '60 0 0', {'targetname': 'safe', 'radius': '18'}),
            ('actor_axis_demo', '0 0 0', {'spawnflags': '1', 'count': '1', 'targetname': 'wave'}),
        ]
        if chain:
            records[1][2]['target'] = 'safe'
        records.extend(extra)
        data = bytearray()
        for cls, origin, extra in records:
            for k, v in dict(classname=cls, origin=origin, **extra).items():
                data.extend(f'{k}\0{v}\0'.encode())
            data.append(0)
        payload = f'entities {len(data)}\n'.encode() + data
        payload += b'weapon rifle 1 4 4 4\nballistics rifle 80 20 100 200 1\n'
        payload += clips + sweep.script_input({'maps/demo.gsc': body, **scripts})
        command = [BUILD/'campaign_actor_vm_test']
        if play_errors:
            command.append('--play-errors')
        if protect:
            command.append('--protect-squad')
        if labels:
            command.append("--labels")
        result = subprocess.run(command, input=payload,
                                capture_output=True, timeout=10)
        if stop is None:
            self.assertEqual(result.returncode, 2, (result.stdout, result.stderr))
            self.assertIn(b'failed runtime', result.stdout)
            self.assertNotIn(b'VM continued', result.stderr)
            return
        self.assertEqual(result.returncode, 0, (result.stdout, result.stderr))
        self.assertIn(b'stopped ' + stop, result.stdout.splitlines(), (result.stdout, result.stderr))
        return result.stderr

    def test_protected_opening_records_orders_and_arrivals(self):
        log = self.run_script(b"""
        main() {
            sp = getspawnerarray();
            sp[0] setspawnerteam("allies");
            a = sp[0] dospawn();
            a setgoalnode(getnode("safe","targetname"));
            a waittill("goal");
            complete();
        }
        """, b'function complete', protect=True)
        self.assertIn(b'maps/demo.gsc:6 Squad order 0', log)
        self.assertIn(b'node 1 living 1', log)
        self.assertIn(b'Squad arrival', log)

    def test_errors_are_strict_unless_playing(self):
        body = b"""
        main() {
            for (i = 0; i < 3; i++) {
                a = [];
                if (isdefined(a[undefined])) invented_element();
                wait .05;
            }
            complete();
        }
        """
        self.run_script(body, None)
        log = self.run_script(body, b'function complete', play_errors=True)
        self.assertEqual(log.count(b'maps/demo.gsc:5 VM continued'), 1, log)

    def test_exhausted_marks_preserve_orders_and_the_rest_of_the_roster(self):
        log = self.run_script(b"""
        main() {
            sp = getspawnerarray();
            sp[0] setspawnerteam("allies");
            a = sp[0] dospawn();
            a.goalradius = 1;
            a setgoalnode(getnode("safe","targetname"));
            marks = [];
            a setgoalnode(marks[0]);
            node = choose(marks);
            if (isdefined(node)) invented_mark();
            a setgoalnode(node);
            allies = getaiarray("allies");
            if (allies.size != 2) lost_ally();
            b = getent("reserve","targetname");
            b setgoalnode(getnode("near","targetname"));
            a waittill("goal");
            if (a.origin != (60,0,0)) lost_order();
            if (!isalive(b)) lost_reserve();
            complete();
        }
        choose(list) { return list[randomint(list.size)]; }
        """, b'function complete', play_errors=True, extra=[
            ('actor_ally_demo', '0 90 0', dict(targetname='reserve')),
        ])
        self.assertIn(b'maps/demo.gsc:10 caller', log)
        self.assertEqual(log.count(b'VM continued'), 4, log)

    def test_friendly_gunner_offers_and_withdraws_use(self):
        self.run_script(b"""
        main() {
            sp = getspawnerarray();
            sp[0] setspawnerteam("allies");
            a = sp[0] dospawn();
            if (a.useable) already_offered();
            a.useable = true;
            a setcursorhint("HINT_NONE");
            a sethintstring(&"TAKE_OVER");
            wait .05;
            if (!a.useable) lost_offer();
            a.useable = false;
            a sethintstring("");
            if (a.useable) still_offered();
            complete();
        }
        """, b'function complete')

    def test_look_forward_tracks_the_current_facing_without_an_enemy(self):
        self.run_script(b"""
        main() {
            sp = getspawnerarray();
            a = sp[0] dospawn();
            a.angles = (0,90,0);
            if (distance(a.lookforward,(0,1,0)) > .001) wrong_yaw();
            a.angles = (90,0,0);
            if (distance(a.lookforward,(0,0,-1)) > .001) wrong_pitch();
            complete();
        }
        """, b'function complete')

    def test_relocation_discards_the_old_link_but_keeps_the_order(self):
        for move in [b'a teleport((48,0,0),(0,90,0))',
                     b'a setorigin((48,0,0))', b'a.origin = (48,0,0)']:
            with self.subTest(move=move):
                self.run_script(b"""
                main() {
                    sp = getspawnerarray();
                    a = sp[0] dospawn();
                    a.goalradius = 1;
                    a setgoalnode(getnode("safe","targetname"));
                    wait .1;
                    if (!isdefined(a.node)) missing_start();
                    MOVE;
                    if (isdefined(a.node)) stale_start();
                    a waittill("goal");
                    if (a.origin != (60,0,0)) wrong_arrival();
                    complete();
                }
                """.replace(b'MOVE', move), b'function complete')

    def test_team_touch_reports_the_crossing_actor(self):
        for team, flags in [('axis', '9'), ('allies', '10')]:
            zones = [('trigger_radius', '42 0 0', dict(targetname='zone', radius='12', height='70', spawnflags=flags)),
                     ('trigger_radius', '42 0 0', dict(targetname='other', radius='12', height='70',
                                                       spawnflags='10' if flags == '9' else '9'))]
            self.run_script(b"""
            main() {
                sp = getspawnerarray();
                sp[0] setspawnerteam("TEAM");
                a = sp[0] dospawn();
                a.pacifist = true;
                getent("other","targetname") thread reject();
                z = getent("zone","targetname");
                a setgoalnode(getnode("safe","targetname"));
                z waittill("trigger", who);
                if (who != a || !a istouching(z)) wrong_contact();
                z thread reject();
                a waittill("goal");
                complete();
            }
            reject() { self waittill("trigger"); extra_contact(); }
            """.replace(b'TEAM', team.encode()), b'function complete', extra=zones)

    def test_simultaneous_crossings_wake_the_same_listener_twice(self):
        self.run_script(b"""
        main() {
            sp = getspawnerarray();
            a = sp[0] dospawn();
            b = sp[1] dospawn();
            a traversemode("noclip");
            b traversemode("noclip");
            a setgoalpos((60,0,0));
            b setgoalpos((60,60,0));
            zone = getent("zone","targetname");
            zone waittill("trigger", first);
            time = gettime();
            zone waittill("trigger", second);
            if (gettime() != time || first == second) wrong_pair();
            if ((first != a && first != b) || (second != a && second != b)) wrong_actor();
            complete();
        }
        """, b'function complete', extra=[
            ('actor_axis_demo', '0 60 0', dict(spawnflags='1', count='1')),
            ('trigger_radius', '42 30 0', dict(targetname='zone', radius='34', height='70', spawnflags='9'))])

    def test_ordered_waits_can_observe_an_earlier_node_arrival_once(self):
        self.run_script(b'''
        main() {
            sp = getspawnerarray();
            a = sp[0] dospawn();
            b = sp[1] dospawn();
            a.goalradius = 1;
            b.goalradius = 1;
            a.origin = (36,0,0);
            b.origin = (0,0,0);
            a setgoalnode(getnode("safe","targetname"));
            b setgoalnode(getnode("near","targetname"));
            a waittill("goal");
            b waittill("goal");
            if (a.origin != (60,0,0) || b.origin != (0,0,0)) wrong_arrival();
            b thread again();
            wait .2;
            if (b.visits != 1) repeated_action();
            complete();
        }
        again() { self waittill("goal"); repeated_goal(); }
        ''', b'function complete', extra=[
            ('actor_axis_demo', '0 60 0', dict(spawnflags='1',count='1'))],
            **{'campaign/fight.gsc': b'''
        engage() {}
        react() {}
        arrive() { if (!isdefined(self.visits)) self.visits = 0; self.visits++; }
        '''})

    def test_replacing_a_goal_discards_an_unobserved_arrival(self):
        self.run_script(b'''
        main() {
            sp = getspawnerarray();
            a = sp[0] dospawn();
            a.goalradius = 1;
            a setgoalnode(getnode("near","targetname"));
            wait .2;
            a setgoalnode(getnode("safe","targetname"));
            a waittill("goal");
            if (a.origin != (60,0,0)) stale_goal();
            complete();
        }
        ''', b'function complete')

    def test_combat_arrival_runs_on_the_soldier_after_reaching_cover(self):
        self.run_script(b'''
        main() {
            sp = getspawnerteamarray("axis");
            a = sp[0] dospawn();
            a.goalradius = 4;
            a setgoalnode(getnode("safe","targetname"));
            a waittill("goal");
            wait .05;
            if (a.arrived != (60,0,0)) wrong_arrival();
            complete();
        }
        ''', b'function complete', **{'campaign/fight.gsc': b'''
        engage() {}
        react() {}
        arrive() { self.arrived = self.origin; }
        '''})

    def test_use_prompt_starts_disabled(self):
        self.run_script(b'''
        main() {
            sp = getspawnerarray();
            a = sp[0] dospawn();
            if (a.useable) unexpected_prompt();
            a.useable = true;
            a setcursorhint("HINT_NONE");
            a sethintstring("USE");
            if (!a.useable) missing_prompt();
            a.useable = false;
            if (a.useable) stuck_prompt();
            complete();
        }
        ''', b'function complete')

    def test_position_order_finishes_current_idle_cycle(self):
        self.run_script(b'''
        #using_animtree("fixture");
        main() {
            sp = getspawnerarray();
            a = sp[0] dospawn();
            a setmodel("xmodel/test");
            a.cycles = 0;
            a thread count_cycles();
            a animscripted("idle", (0,0,0), (0,0,0), %rest);
            wait .25;
            if (a.cycles != 1) no_loop();
            a setgoalpos((60,0,0));
            wait .6;
            if (a.cycles != 2) wrong_cycle_count();
            complete();
        }
        count_cycles() {
            for (;;) {
                self waittillmatch("idle","end");
                self.cycles++;
            }
        }
        ''', b'function complete', clips=b'clip rest 4 20 1\n')

    def test_aim_target_removed_during_wait(self):
        self.run_script(b"""
        main() {
            sp = getspawnerarray();
            target = sp[0] dospawn();
            if (!issentient(target) || !isai(target)) missing_actor();
            target delete();
            wait .05;
            if (issentient(target) || isai(target)) stale_actor();
            if (issentient(sp) || isai(sp)) array_is_actor();
            if (issentient(undefined) || isai(undefined)) undefined_actor();
            complete();
        }
        """, b'function complete')

    def test_idle_uses_body_offset_for_traffic(self):
        self.run_script(b'''
        #using_animtree("fixture");
        main() {
            sp = getspawnerarray();
            a = sp[0] dospawn();
            b = sp[1] dospawn();
            a.pacifist = true;
            b.pacifist = true;
            b setmodel("xmodel/test");
            b animscripted("idle", (60,0,0), (0,90,0), %rest);
            a.goalradius = 3;
            a setgoalpos((60,0,0));
            wait 1;
            if (distance(a.origin,(60,0,0)) > 3) blocked_at_marker();
            if (distance(b.origin,(60,0,0)) > 1) moved_marker();
            b animscripted("idle", (30,-60,0), (0,90,0), %rest);
            a setgoalpos((0,0,0));
            wait .1;
            if (a.origin[0] < 59) walked_through_body();
            complete();
        }
        ''', b'function complete', b'clip rest 4 20 1 60 0 0 0 60 0 0 0\n',
                        [('actor_axis_demo', '60 0 0', {'spawnflags': '1', 'count': '1'})])

    def test_follow_positions(self):
        for trigger in (False, True):
            with self.subTest(trigger=trigger):
                start = b'level.player setfriendlychain(getnode("near","targetname"));'
                areas = []
                if trigger:
                    start = b'wait .15;'
                    areas.append(('trigger_friendlychain', '0 300 0',
                                  dict(radius='24', height='70', target='near')))
                self.run_script(b"""
                main() {
                    sp = getspawnerarray();
                    sp[0] setspawnerteam("allies");
                    a = sp[0] dospawn();
                    a.pacifist = true;
                    if (a.followmin != -5 || a.followmax != -1) bad_defaults();
                    a.followmin = 1;
                    a.followmax = 1;
                    if (a.followmin != 1 || a.followmax != 1) bad_bounds();
                    """ + start + b"""
                    a setgoalentity(level.player);
                    a waittill("goal");
                    n = getnode("safe","targetname");
                    if (a.covernode != n || !(a isingoal())) bad_chain();
                    if (a isingoal(level.player.origin)) wrong_destination();
                    if (a getstance() != "crouch") wrong_stance();
                    level.player setfriendlychain(undefined);
                    wait .15;
                    if (isdefined(a.covernode)) leaked_claim();
                    complete();
                }
                """, b'function complete', extra=areas, chain=True)


    def test_spawn_cover_and_goal_notify(self):
        self.run_script(b'''
        main() {
            sp = getspawnerteamarray("axis");
            if (sp.size != 1 || isai(sp[0])) bad_source();
            wave = getentarray(sp[0].targetname, "targetname");
            if (wave.size != 1 || wave[0] != sp[0]) missing_wave();
            sp[0] setspawnerteam("allies");
            a = sp[0] dospawn();
            if (!isai(a) || a.team != "allies" || sp[0].count != 0) bad_spawn();
            if (isdefined(sp[0] dospawn())) duplicate();
            wave = getentarray("wave", "targetname");
            if (wave.size != 1 || wave[0] != sp[0]) cloned_wave();
            ai = getaiarray("allies");
            if (ai.size != 1 || ai[0] != a || !issentient(level.player)) bad_list();
            n = getnode("safe","targetname");
            nodes = getallnodes();
            if (nodes.size != 2 || n.type != "Cover Crouch" || n.radius != 18) bad_node();
            level.player setfriendlychain(n);
            level.player setfriendlychain(undefined);
            a allowedstances("crouch", "stand");
            if (a isstanceallowed("prone")) bad_stance();
            a.goalradius = 4;
            if (!(a usecovernode(n)) || a.covernode != n) bad_claim();
            a waittill("goal");
            if (a.origin != n.origin || a getstance() != "crouch") bad_arrival();
            if (a findbestcovernode("prefer",n) != n) lost_claim();
            if (isdefined(a findbestcovernode("ignore",n))) repeated_cover();
            if (isdefined(a findbestcovernode("better",n))) false_improvement();
            a setgoalentity(level.player);
            if (isdefined(a.covernode)) leaked();
            a.team = "neutral";
            neutral = getaiarray("neutral");
            if (neutral.size != 1 || neutral[0] != a || a.team != "neutral") missing_neutral();
            if (getaiarray("allies").size) wrong_team();
            complete();
        }
        ''', b'function complete')

    def test_launched_model_and_direction(self):
        self.run_script(b'''
        main() {
            sp = getspawnerarray();
            a = sp[0] dospawn();
            a.pacifist = true;
            a.angles = (0,90,0);
            a setgoalnode(getnode("safe","targetname"));
            hat = spawn("script_model", (0,0,64));
            hat launch((100,0,100));
            wait .10;
            if (a getmotionangle() != -90) wrong_direction();
            if (hat.origin[0] < 9 || hat.origin[2] <= 64) no_launch();
            giveachievement("fixture");
            complete();
        }
        ''', b'function complete')

    def test_exposed_volley_and_bolt_recovery(self):
        self.run_fight(br"""
        main() {
            wait .05;
            start = gettime();
            wait 0;
            wait 0;
            if (gettime() != start) wrong_volley_tick();
            sp = getspawnerarray();
            a = sp[0] dospawn();
            if (a campaignmuzzle() != a.origin + (0,0,57)) wrong_missing_tag_origin();
            if (a campaign\fight::firstAim("stand","semi") != 0 ||
                a campaign\fight::firstAim("stand","auto") != 0 ||
                a campaign\fight::firstAim("stand","bolt") != .2 ||
                a campaign\fight::firstAim("crouch","auto") != .2 ||
                a campaign\fight::firstAim("crouch","bolt") != .4) wrong_aim();
            a.campaignTarget = 42;
            a.campaignBurst = 4;
            a campaign\fight::lostSight(false);
            if (isdefined(a.campaignTarget) || a.campaignBurst) stale_burst();
            if (a campaign\fight::startThrow("stand",(0,0,0))) early_grenade();
            a.bulletsInClip = 30;
            for (i = 0; i < 32; i++) {
                n = a campaign\fight::autoVolley();
                if (n < 4 || n > 8) wrong_volley();
            }
            a.bulletsInClip = 2;
            if (a campaign\fight::autoVolley() != 2) clip_overrun();
            a.bulletsInClip = 30;
            a.goalradius = 10;
            node = getnode("safe","targetname");
            if (!(a usecovernode(node))) no_claim();
            if (a campaign\fight::autoVolley() > 8) fired_from_future_cover();
            a.origin = node.origin;
            if (a campaign\fight::autoVolley() != 11) no_cover_volley();
            a thread campaign\fight::recoverBolt("stand");
            wait 1.4;
            if (!isdefined(a.campaignWaiting)) skipped_rechamber();
            wait .6;
            if (isdefined(a.campaignWaiting)) held_too_long();
            complete();
        }
        """)

    def run_fight(self, body):
        # Compile the real adapter with fixtures for the installed script calls.
        self.run_script(body, b'function complete',
            clips=b'range rifle 50 100\nclip stand_rechamber 20 20 0 0 0 0 0 0 0 0 0\n',
            **{'campaign/fight.gsc': Path(__file__).with_name('fight.gsc').read_bytes(),
               'maps/_gameskill.gsc': b"""
               waitTimeIfPlayerIsHit() { return .25; }
               resetAccuracyAndPause() {} resetAccuracyAuto() {} resetAccuracyBolt() {}
               shootQueueDecrement() {} shotsAfterPlayerBecomesInvul() {}""",
               'maps/_utility.gsc': b'flag() {} flag_waitopen() {}',
               'animscripts/utility.gsc': b"""
               randomVec(length) {} hasSuppressableEnemy() {}
               foundGoodSuppressSpot(start) {} getEnemySightPos() {}""",
               'animscripts/combat_utility.gsc': b'getNumShots() { return 11; } grenadeCoolDownElapsed() {}',
               'animscripts/weaponlist.gsc': b"""
               RefillClip() {} crouchAimShootAnims() {} standAimShootAnims() {}
               shootAnimTime() {} waitAfterShot() {}""",
               'animscripts/death.gsc': b'playDeathAnim() {}',
               'animscripts/exposedcombat.gsc': b'panzerGuyShootsTarget() { wait .2; }',
               'animscripts/pain.gsc': b'PlayHitAnimation() {}',
               'animscripts/shared.gsc': b'DropAIWeapon() {}'})

    def test_scripted_rocket_owns_the_weapon_until_the_shot_finishes(self):
        self.run_fight(br"""
        main() {
            wait .05;
            a = spawnstruct();
            a.panzer_node = getnode("safe","targetname");
            a.panzer_pos = (60,0,0);
            a.origin = (0,0,0);
            a.enemy = level.player;
            a.weapon = "rifle";
            anim.aiweapon["rifle"]["type"] = "bolt";
            // An ordinary engagement drops a target beyond the weapon's range.
            a.campaignTarget = 42;
            a thread campaign\fight::arrive();
            wait .05;
            a campaign\fight::engage();
            if (!isdefined(a.campaignTarget)) interrupted_aim();
            wait .2;
            a campaign\fight::engage();
            if (isdefined(a.campaignTarget)) stuck_after_shot();
            complete();
        }
        """)

    def test_death_reports_the_attacker(self):
        self.run_script(b"""
        main() {
            sp = getspawnerarray();
            a = sp[0] dospawn();
            a.pacifist = true;
            for (i = 0; i < 5; i++)
                magicbullet("rifle", (0,300,45), (0,-30,45));
            a waittill("death", killer);
            if (!isdefined(killer) || killer != level.player) wrong_attacker();
            complete();
        }
        """, b'function complete')

    def test_death_notify(self):
        self.run_script(b'''
        main() {
            sp = getspawnerarray();
            a = sp[0] dospawn();
            a thread kill_later();
            a waittill("death");
            ai = getaiarray();
            if (isalive(a) || ai.size) ghost();
            // The corpse is still defined while a delayed order wakes.
            atDeath = a.origin;
            n = getnode("safe","targetname");
            a setgoalnode(n);
            if (a usecovernode(n)) reclaimed_cover();
            wait .05;
            if (isalive(a) || a.origin != atDeath) moved_after_death();
            complete();
        }
        kill_later() { wait .05; self.health = 0; }
        ''', b'function complete')

    def test_wave_lookup_drops_casualties_after_death_delivery(self):
        self.run_script(b"""
        main() {
            sp = getspawnerarray();
            a = sp[0] dospawn();
            a.targetname = "guards";
            if (getent("guards","targetname") != a) missing_guard();
            a.health = 0;
            if (getent("guards","targetname") != a) early_removal();
            a waittill("death");
            wait .05;
            if (isdefined(getent("guards","targetname"))) stale_guard();
            marker = spawn("script_origin", (0,0,0));
            marker.targetname = "guards";
            guards = getentarray("guards","targetname");
            if (guards.size != 1 || guards[0] != marker) stale_wave();
            if (a.targetname != "guards" || isalive(a)) lost_reference();
            if (getent("wave","targetname") != sp[0]) lost_spawner();
            complete();
        }
        """, b'function complete')

    def test_repeated_waves_reuse_the_variable_pool(self):
        # More entries than fit in the pool over the run, but only a
        # small fraction are live together. No actor is explicitly deleted.
        self.run_script(b"""
        main() {
            sp = getspawnerarray();
            sp[0].count = 160;
            for (wave = 0; wave < 160; wave++) {
                a = sp[0] dospawn();
                a thread goal_wait();
                for (j = 0; j < 500; j++) a.history[j] = j;
                a.health = 0;
                a waittill("death");
                if (a.history[499] != 499) early_release();
                a = undefined;
            }
            wait 1.1;
            all = getentarray("actor_axis_demo","classname");
            if (all.size != 1 || all[0] != sp[0]) retained_wave();
            complete();
        }
        goal_wait() { self waittill("goal"); unexpected_goal(); }
        """, b'function complete', clips=b'sweep 1000\n')

    def test_retire_after_last_reference_and_self_wait(self):
        self.run_script(b"""
        main() {
            sp = getspawnerarray();
            a = sp[0] dospawn();
            a.token = 7;
            a thread goal_wait();
            a thread later();
            a.health = 0;
            a waittill("death");
            a = undefined;
            wait 1.3;
            if (level.token != 7) missed_delayed_read();
            wait 1;
            all = getentarray("actor_axis_demo","classname");
            if (all.size != 1 || all[0] != sp[0]) retained_soldier();
            complete();
        }
        later() { wait 1.15; level.token = self.token; }
        goal_wait() { self waittill("goal"); unexpected_goal(); }
        """, b'function complete')

    def test_retire_wait_output_but_keep_other_locals(self):
        self.run_script(b"""
        main() {
            sp = getspawnerarray();
            thread listener();
            a = sp[0] dospawn();
            level notify("next", a, a);
            wait .10;
            a.health = 0;
            a waittill("death");
            a = undefined;
            wait 1.1;
            all = getentarray("actor_axis_demo","classname");
            if (all.size != 1 || all[0] != sp[0]) pinned_by_wait_output();
            level notify("next", level.player);
            wait .10;
            if (!level.resumed) lost_listener();
            complete();
        }
        listener() {
            before = level.player;
            nested();
            if (before != level.player) lost_outer_frame();
            level.resumed = true;
        }
        nested() {
            other = level.player;
            level waittill("next", first, second);
            if (!isdefined(first) || first != second) bad_first_delivery();
            after = level.player;
            level waittill("next", first, second);
            if (first != level.player || isdefined(second)) bad_second_delivery();
            if (other != level.player || after != level.player) lost_other_local();
        }
        """, b'function complete')

    def test_retire_private_event_but_keep_shared_event(self):
        self.run_script(b"""
        main() {
            sp = getspawnerarray();
            a = sp[0] dospawn();
            a.token = 13;
            a.curevent = spawnstruct();
            a.curevent.owner = a;
            a.attacker = a;
            level.event = a.curevent;
            a.health = 0;
            a waittill("death");
            a = undefined;
            wait 1.1;
            if (level.event.owner.token != 13) lost_shared_event();
            level.event = undefined;
            wait 1.1;
            all = getentarray("actor_axis_demo","classname");
            if (all.size != 1 || all[0] != sp[0]) retained_private_event();
            complete();
        }
        """, b'function complete')

    def test_target_identity_does_not_hold_a_dead_attacker(self):
        self.run_script(b"""
        main() {
            sp = getspawnerarray();
            a = sp[0] dospawn();
            b = sp[1] dospawn();
            a.campaignTarget = b campaigngeneration();
            b.attacker = a;
            a.token = 13;
            a.health = 0;
            b.health = 0;
            a = undefined;
            wait 1.1;
            if (b.attacker.token != 13) lost_attacker();
            old = b campaigngeneration();
            slot = b getentitynumber();
            if (old != b.attacker.campaignTarget) changed_target_identity();
            b = undefined;
            wait 2.1;
            all = getentarray("actor_axis_demo","classname");
            if (all.size != 2) retained_pair();
            x = spawn("script_model", (0,0,0));
            y = spawn("script_model", (0,0,0));
            if (slot != y getentitynumber()) did_not_reuse_slot();
            if (old == y campaigngeneration()) reused_identity();
            complete();
        }
        """, b'function complete', extra=[
            ('actor_axis_demo', '0 60 0', dict(spawnflags='1', count='1'))])

    def test_retire_silent_loops_after_death(self):
        self.run_script(b"""
        #using_animtree("fixture");
        main() {
            sp = getspawnerarray();
            a = sp[0] dospawn();
            a setmodel("xmodel/test");
            a setanim(%rest, 1, 0, 1);
            a setanimknobrestart(%generic_talker_axis, 1, 0, 1);
            a.health = 0;
            a waittill("death");
            a = undefined;
            wait 1.1;
            all = getentarray("actor_axis_demo","classname");
            if (all.size != 1 || all[0] != sp[0]) retained_silent_loop();
            complete();
        }
        """, b'function complete', clips=b'clip rest 16 20 1\nclip generic_talker_axis 124 20 1\n')

    def test_death_preserves_flagged_face_callback(self):
        self.run_script(b"""
        #using_animtree("fixture");
        main() {
            sp = getspawnerarray();
            a = sp[0] dospawn();
            a setmodel("xmodel/test");
            a thread listen();
            a setflaggedanimknobrestart("face_done_test", %expression, 1, 0, 1);
            a.health = 0;
            a waittill("death");
            a = undefined;
            wait 1.7;
            if (!level.finished) missed_callback();
            complete();
        }
        listen() {
            self waittillmatch("face_done_test","end");
            level.finished = true;
        }
        """, b'function complete', clips=b'clip expression 30 20 0\n')

    def test_retained_corpse_survives_external_notify(self):
        self.run_script(b"""
        main() {
            sp = getspawnerarray();
            a = sp[0] dospawn();
            a.token = 13;
            level.keepers[0] = a;
            a thread delayed();
            a.health = 0;
            a waittill("death");
            a = undefined;
            wait 1.1;
            if (level.keepers[0].token != 13) lost_array_reference();
            level.keepers = undefined;
            wait 1;
            level notify("later", "read");
            wait .10;
            if (level.result != 13) lost_external_wait();
            complete();
        }
        delayed() { level waittillmatch("later","read"); level.result = self.token; }
        """, b'function complete')

    def test_dead_rider_leaves_with_parent(self):
        self.run_script(b"""
        main() {
            sp = getspawnerarray();
            a = sp[0] dospawn();
            carrier = spawn("script_model", (0,0,0));
            a linkto(carrier);
            a thread watch_carrier(carrier);
            a.health = 0;
            a waittill("death");
            wait .10;
            if (!isdefined(a)) early_release();
            carrier delete();
            wait .05;
            if (isdefined(a)) stale_rider();
            complete();
        }
        watch_carrier(carrier) {
            carrier waittill("death");
            if (isdefined(self)) stale_listener();
        }
        """, b'function complete')

    def test_parent_removal_preserves_rider_and_pending_death(self):
        self.run_script(b"""
        main() {
            sp = getspawnerarray();
            a = sp[0] dospawn();
            carrier = spawn("script_model", (0,0,0));
            a linkto(carrier);
            carrier delete();
            wait .05;
            if (!isalive(a)) lost_rider();
            replacement = spawn("script_model", (0,0,0));
            a linkto(replacement);
            a.health = 0;
            replacement delete();
            a waittill("death");
            if (isalive(a)) still_alive();
            complete();
        }
        """, b'function complete')

    def test_order_during_death_notification(self):
        self.run_script(b'''
        main() {
            sp = getspawnerarray();
            a = sp[0] dospawn();
            a thread last_order();
            a waittill("death");
            if (isalive(a) || isdefined(a.covernode)) ghost();
            complete();
        }
        last_order() {
            wait .05;
            n = getnode("safe","targetname");
            self.health = 0;
            self setgoalnode(n);
            self setgoalpos((60,0,0));
            if (self usecovernode(n)) claimed();
        }
        ''', b'function complete')

    def test_scripted_crossing_restores_collision(self):
        self.run_script(b'''
        main() {
            sp = getspawnerarray();
            a = sp[0] dospawn();
            a.pacifist = true;
            badplace_cylinder("x", -1, (30,0,0), 12, 72, "axis");
            a.goalradius = 1;
            a traversemode("noclip");
            a setgoalpos((60,0,0));
            a waittill("goal");
            if (a.origin != (60,0,0)) missed_mark();
            a traversemode("gravity");
            a setgoalpos((0,0,0));
            wait 1;
            if (a.origin != (60,0,0)) ignored_hazard();
            complete();
        }
        ''', b'function complete')

    def test_script_hazard_and_block(self):
        self.run_script(b'''
        main() {
            sp = getspawnerarray();
            a = sp[0] dospawn();
            a.pacifist = true;
            n = getnode("safe", "targetname");
            a setgoalnode(n);
            n disconnectpaths();
            wait .10;
            if (a.origin != (0,0,0)) ignored_block();
            n connectpaths();
            badplace_cylinder("x", -1, (30,0,0), 12, 72, "axis");
            wait .10;
            if (a.origin != (0,0,0)) ignored_hazard();
            badplace_delete("x");
            a waittill("goal");
            complete();
        }
        ''', b'function complete')

    def test_perception_damage_and_arc(self):
        self.run_script(b"""
        main() {
            sp = getspawnerarray();
            a = sp[0] dospawn();
            if (!(a cansee(level.player)) || a getclosestenemysqdist() != 90000) blind();
            if (a geteye() != (0,0,60) || !(a maymovetopoint((50,0,0)))) blocked();
            a dodamage(10, a.origin);
            if (a.health != 90) wrong_health();
            badplace_arc("sector", 1, (20,-20,0), 50, 72, (0,1,0), 10, 10, "axis");
            a setgoalpos((60,0,0));
            wait .3;
            if (a.origin != (0,0,0)) ignored_arc();
            badplace_delete("sector");
            a waittill("goal");
            complete();
        }
        """, b'function complete')

    def test_shoot_offsets_start_at_the_weapon_tag(self):
        # The friendly player stands halfway along the Y axis. At the
        # midpoint the unshifted muzzle ray passes 20 units to the side.
        self.run_script(b"""
        main() {
            sp = getspawnerarray();
            sp[0] setspawnerteam("allies");
            a = sp[0] dospawn();
            a setmodel("xmodel/test");
            muzzle = a gettagorigin("tag_flash");
            if (muzzle != (40,0,57)) wrong_tag();
            if (a campaignmuzzle() != muzzle) wrong_muzzle();
            if (!(a canshoot((0,600,57), (0,0,0)))) ignored_muzzle();
            if (a canshoot((0,600,57), (-40,0,0))) missed_friend();
            eyeOffset = a geteye() - muzzle;
            if (!(a canshoot((0,600,100), eyeOffset))) blocked_high_shot();
            if (a canshoot((0,600,100), eyeOffset - (0,0,20))) ignored_crouch();
            complete();
        }
        """, b'function complete',
             clips=b'tag xmodel/test tag_flash 1 0 0 0 1 0 0 0 1 40 0 57\n')

    def test_shoot_offsets_without_a_weapon_tag(self):
        self.run_script(b"""
        main() {
            sp = getspawnerarray();
            sp[0] setspawnerteam("allies");
            a = sp[0] dospawn();
            if (!(a canshoot((0,600,100), (0,0,0)))) blocked_high_shot();
            if (a canshoot((0,600,100), (0,0,-20))) ignored_crouch();
            complete();
        }
        """, b'function complete')

    def test_fractional_script_damage(self):
        self.run_script(b"""
        main() {
            level.player dodamage(99.5,level.player.origin);
            if (level.player.health != 1) wrong_rounding();
            level.player dodamage(level.player.health * .8,level.player.origin);
            level.player dodamage(0,level.player.origin);
            if (level.player.health != 1) extra_hit();
            complete();
        }
        """, b'function complete')

    def test_shield_and_overlapping_damage(self):
        self.run_script(b"""
        main() {
            sp = getspawnerarray();
            a = sp[0] dospawn();
            a dodamage(120,a.origin);
            a dodamage(120,a.origin);
            a.health = 150;
            if (a.health != -20 || isalive(a)) duplicate_hit();
            level.player enablehealthshield(true);
            level.player dodamage(120,level.player.origin);
            if (level.player.health != 1) shield();
            level.player setnormalhealth(1);
            level.player enablehealthshield(false);
            level.player dodamage(100,level.player.origin);
            if (level.player.health > 0) survived();
            level.player dodamage(level.player.health,level.player.origin);
            complete();
        }
        """, b'function complete')

    def test_suppression_requires_a_passing_round(self):
        self.run_script(b"""
        main() {
            sp = getspawnerarray();
            a = sp[0] dospawn();
            a.pacifist = true;
            a.suppressionwait = .2;
            magicbullet("rifle", (0,300,45), (80,-30,45));
            if (a issuppressed()) far_miss();
            magicbullet("rifle", (0,300,45), (0,30,45));
            if (a issuppressed()) short_round();
            magicbullet("rifle", (0,300,45), (40,-30,45));
            if (!(a issuppressed()) || a.health != 100) missed_pass();
            wait .25;
            if (a issuppressed()) stale();
            a.suppressionwait = 0;
            magicbullet("rifle", (0,300,45), (40,-30,45));
            if (a issuppressed()) disabled();
            complete();
        }
        """, b'function complete')

    def test_directed_bullets(self):
        self.run_script(b"""
        main() {
            sp = getspawnerarray();
            a = sp[0] dospawn();
            magicbullet("rifle", (0,0,45), (50,0,45));
            if (a.health != 100) hit_shooter();
            magicbullet("rifle", (-165,0,45), (30,0,45));
            if (a.health != 50) wrong_falloff();
            magicbullet("rifle", (-30,0,45), (30,0,45));
            if (isalive(a)) survived();
            complete();
        }
        """, b'function complete')

    def test_threat_bias_can_be_saved_and_restored(self):
        self.run_script(b"""
        main() {
            sp = getspawnerarray();
            a = sp[0] dospawn();
            saved = a.threatbias;
            if (saved != 0 || level.player.threatbias != 0) bad_default();
            level.player.threatbias = -50;
            a.threatbias = -4000;
            wait .05;
            if (a.threatbias != -4000 || level.player.threatbias != -50) bad_bias();
            a.threatbias = saved;
            if (a.threatbias != 0) bad_restore();
            complete();
        }
        """, b'function complete')

    def test_companion_identity(self):
        log = self.run_script(b"""
        main() {
            friend = getent("reserve","targetname");
            friend.name = "Pvt. Sample";
            bullettrace((0,0,45),(30,0,45),false,friend);
            friend setlookattext("Medic","Treatment");
            bullettrace((0,0,45),(30,0,45),false,friend);
            sp = getspawnerarray();
            other = sp[0] dospawn();
            other.name = "Enemy";
            bullettrace((0,0,45),(30,0,45),false,other);
            complete();
        }
        """, b'function complete', clips=b'field string name\n', labels=True, extra=[
            ('actor_ally_demo', '0 90 0', dict(targetname='reserve')),
        ])
        self.assertIn(b'Identity [Pvt. Sample] []', log)
        self.assertIn(b'Identity [Medic] [Treatment]', log)
        self.assertNotIn(b'Identity [Enemy]', log)

    def test_trace_actor_bounds(self):
        self.run_script(b"""
        main() {
            sp = getspawnerarray();
            a = sp[0] dospawn();
            a.pacifist = true;
            hit = bullettrace((-30,0,45),(30,0,45),true,level.player);
            if (hit["surfacetype"] != "flesh") wrong_soldier();
            if (hit["entity"] != a || hit["fraction"] != .25 || hit["normal"] != (-1,0,0)) missed();
            hit = bullettrace((-30,0,45),(30,0,45),true,a);
            if (hit["fraction"] != 1) ignored_self();
            if (hit["surfacetype"] != "default") wrong_miss();
            old = a setcontents(0);
            hit = bullettrace((-30,0,45),(30,0,45),true,level.player);
            if (hit["fraction"] != 1 || !old) still_solid();
            cleared = a setcontents(old);
            hit = bullettrace((-30,0,45),(30,0,45),true,level.player);
            if (cleared || hit["entity"] != a) not_restored();
            hit = bullettrace((0,0,80),(0,0,90),true,level.player);
            if (hit["fraction"] != 1) missed_height();
            a setlookattext("Soldier","Medic");
            a.health = 0;
            hit = bullettrace((-30,0,45),(30,0,45),true,level.player);
            if (hit["fraction"] != 1) hit_dead();
            complete();
        }
        """, b'function complete')

    def test_forced_spawn_and_goal_volume(self):
        self.run_script(b"""
        main() {
            sp = getspawnerarray();
            a = sp[0] stalingradspawn();
            if (!isai(a) || sp[0].count != 0) bad_forced_spawn();
            a.pacifist = true;
            a setgoalpos((60,0,0));
            a.goalradius = 100;
            a setgoalvolume(getnode("safe","targetname"));
            if (a isingoal()) outside();
            a waittill("goal");
            if (!(a isingoal()) || a.origin[0] < 42) early();
            a setgoalvolume(undefined);
            if (!(a isingoal((0,0,0)))) uncleared();
            complete();
        }
        """, b'function complete')

    def test_blast_falloff_and_damage_event(self):
        self.run_script(b"""
        main() {
            sp = getspawnerarray();
            a = sp[0] dospawn();
            a.pacifist = true;
            radiusdamage(a.origin,0,0,0);
            if (a.health != 100 || level.player.health != 100) bad_effect();
            radiusdamage((65,0,45),100,80,20);
            if (a.health != 50 || level.player.health != 100) bad_falloff();
            a waittill("damage", amount, attacker, dir, point, cause);
            if (amount != 50 || cause != "MOD_EXPLOSIVE" || point != (15,0,45)) bad_blast();
            complete();
        }
        """, b'function complete')

    def test_player_blast_protection(self):
        self.run_script(b"""
        main() {
            sp = getspawnerarray();
            a = sp[0] dospawn();
            a.pacifist = true;
            radiusdamage(level.player.origin,32,5,5);
            if (level.player.health != 95) initially_protected();
            setplayerignoreradiusdamage(true);
            radiusdamage((0,150,30),200,20,20);
            if (level.player.health != 95 || a.health != 80) bad_protection();
            setplayerignoreradiusdamage(false);
            radiusdamage(level.player.origin,32,10,10);
            if (level.player.health != 85) still_protected();
            complete();
        }
        """, b'function complete')

    def test_named_stops(self):
        self.run_script(b'main() { sp=getspawnerarray(); a=sp[0] dospawn(); a reacquirestep(); }',
                        b'method reacquirestep')
        self.run_script(b'main() { sp=getspawnerarray(); a=sp[0] dospawn(); a.baseaccuracy=.7; }',
                        b'field actor.baseaccuracy')


if __name__ == '__main__':
    unittest.main()
