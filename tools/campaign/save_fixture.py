"""Synthetic timed and notification waits for the VM, optionally on real geometry."""
import sweep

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
    if (getcvar("mapname") == "moscow")
        level thread soldier_test();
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
    if (getcvar("mapname") == "moscow" && !isdefined(level.saw_death))
        missed_death();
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

// Save on the tick a health setter queues a notification for the next tick.
soldier_test() {
    sources = getspawnerarray();
    source = sources[0];
    source.count = 1;
    unit = source dospawn();
    unit.pacifist = true;
    badplace_cylinder("zone", -1, (10,0,0), 16, 64, "axis");
    wait .10;
    unit.health = 0;
    unit waittill("death");
    if (source.count != 0 || isalive(unit))
        missed_death();
    badplace_delete("zone");
    level.saw_death = true;
}
'''


def scenario(name):
    return b'weapon fixture 1 5 30 25\n' + sweep.script_input({f'maps/{name}.gsc': SOURCE})
