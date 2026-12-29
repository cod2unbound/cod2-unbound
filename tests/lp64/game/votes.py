#!/usr/bin/env python3
"""A vote from the call to its end with three players: the real commands, the real count and the real clock together."""
import production_unit

production_unit.run(__doc__, ['src/PC/game_mp/g_cmds_mp.c', 'src/PC/game_mp/g_main_mp.c'], 'tests/lp64/game/votes.c',
                    ['test-client', 'pass', 'fail', 'abstain', 'one-vote-each', 'refused', 'by-script'])
