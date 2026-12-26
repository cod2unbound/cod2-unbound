#!/usr/bin/env python3
"""Getting on and off a machine gun, from the use key to the gun: the real key handling and the real gun together."""
import production_unit

production_unit.run(__doc__, ['src/PC/game_mp/g_misc_mp.c', 'src/PC/game_mp/player_use_mp.c', 'src/PC/universal/com_math.c'],
                    'tests/lp64/game/guns.c', ['stances', 'taken', 'two-presses', 'after-a-fall', 'death', 'restart'])
