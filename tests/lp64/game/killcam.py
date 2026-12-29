#!/usr/bin/env python3
"""A killcam from the server's archive to the player's client: the real archive, spectator, writer and reader together."""
import production_unit

production_unit.run(__doc__, ['src/PC/game_mp/g_active_mp.c', 'src/PC/qcommon/msg_mp.c', 'src/PC/qcommon/huffman.c',
                              'src/PC/client_mp/cl_parse_mp.c', 'src/PC/universal/q_shared.c', 'src/PC/universal/com_shared.c',
                              'src/PC/cgame_mp/cg_predict_mp.c', 'src/PC/cgame_mp/cg_ents_mp.c',
                              'src/PC/universal/com_math.c'],
                    'tests/lp64/game/killcam.c', ['two-seconds-back', 'longer-than-the-game', 'joined-later', 'killer-left',
                                                 'follow-motion', 'killcam-motion'],
                    # the wire format is unaligned by design, and a signed field is filled by a shift
                    ['-fno-sanitize=alignment,shift-base'])
