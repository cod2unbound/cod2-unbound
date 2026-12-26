#!/usr/bin/env python3
"""Who stands above whom: the Windows sort for equal entries, and the players' order on the scoreboard."""
import production_unit

production_unit.run(__doc__, 'src/PC/game_mp/g_main_mp.c', 'tests/lp64/game/tie_order.c', ['windows-sort', 'players'])
