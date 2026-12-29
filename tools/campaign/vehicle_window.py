"""Check both views of the local tank without running a mission's other threads."""
import sweep
import vehicle_data


def fixture(game, args):
    if not args.check or args.map not in ('libya', '88ridge'):
        raise ValueError('the vehicle fixture requires --check on libya or 88ridge')
    members = sweep.catalogue(sweep.require_archives(game/'main'))
    bsp = sweep.read_member(members[f'maps/{args.map}.d3dbsp'], 192*sweep.MIB)
    script = b"""
        main() {
            setculldist(8192);
            v = getent("startinside","script_noteworthy");
            cars = getentarray("script_vehicle","classname");
            for (i = 0; i < cars.size; i++) {
                if (cars[i] != v && distance(cars[i].origin,v.origin) < 2000)
                    cars[i] addvehicletocompass();
            }
            v useby(level.player);
            v waittill("turret_fire");
            v waittill("turret_fire");
            savegame("second_shot");
        }
    """
    return (sweep.entity_input(bsp) + vehicle_data.definitions(members) +
            sweep.weapon_input(members) + sweep.model_tags(members) +
            sweep.script_input({f'maps/{args.map}.gsc': script}))


def configure(env, args):
    env.pop('COD2_CAMPAIGN_VEHICLE_CHECK', None)
    if args.vehicle:
        env['COD2_CAMPAIGN_VEHICLE_CHECK'] = '1'
