"""Compile the readers of a server's and a mod's text as the browser build does, and give them too much of it."""
from pathlib import Path
import re
import subprocess
import tempfile

root = Path(__file__).resolve().parents[2]


def read(path):
    return (root / path).read_text()


def part(text, start, end='\n}\n'):
    first = text.index(start)
    return text[first:text.index(end, first) + len(end)] + '\n'


types = read('src/headers/common_types.h')
gamestate = read('src/PC/client_mp/cl_parse_mp.c')
commands = read('src/PC/client_mp/cl_cgame_mp.c')
servers = read('src/PC/client_mp/cl_main_pc_mp.c')
words = read('src/PC/universal/q_parse.c')
menus = read('src/PC/botlib/l_precomp.c')
films = read('src/PC/win32/cinematics.c')
limit = re.search(r'COD2_IS_PATCH_13\n\s*(#define MAX_GAMESTATE_CHARS\s+\w+)', read('src/headers/cod2_feature_config.h'))

with tempfile.TemporaryDirectory() as temp:
    (Path(temp) / 'outside_types.h').write_text(
        limit[1] + '\n' + ''.join(part(types, f'struct {name} {{', '\n};') for name in
                                  ('gameState_t', 'parseInfo_t', 'ParseThreadInfo', 'token_s', 'pc_token_s'))
        + part(read('src/headers/PC/win32/win_types.h'), 'struct cinematics_t {', '\n};'))
    (Path(temp) / 'outside_source.h').write_text(
        # The strings and first entity states of a game state, up to what follows its last command.
        'static void readGamestate(msg_t *msg)\n{\n    int i, newnum, len;\n    char *s;\n    entityState_t nullstate;\n'
        '    clientActive_t *cla = (clientActive_t *)cl;\n'
        + part(gamestate[gamestate.index('void CL_ParseGamestate(msg_t *msg)\n{'):],
               '    cla->gameState.dataCount = 1;', '\n    }\n') + '}\n'
        + part(commands, 'void CL_ConfigstringModified(void)\n{')
        + part(servers, 'void CL_ServerInfoPacket(netadr_t from, msg_t *msg, int time)\n{')
        + part(words, 'const char *punctuation[16] = {', '\n};')
        + part(words, 'static char *Com_ParseExt(const char **data_p, int allowLineBreaks)\n{')
        + part(menus, '#if COD2_RECONCILED\nint PC_StringizeTokens(', '\n#endif\n')
        + part(menus, '#if COD2_RECONCILED\nint PC_ReadTokenHandle(', '\n#endif\n')
        + part(films, '#if COD2_RECONCILED\nstatic void RoQ_CodebookPixel(', '\n/* These checks')
        .split('static void RoQ_CodebookPixel')[0]
        + part(films, '\nstatic qboolean RoQ_InputRange(', '\ne_status ROQ_RunCinematicFromHandle(int handle)\n')
        .rsplit('e_status', 1)[0] + '#endif\n')
    exe = Path(temp) / 'outside_text'
    subprocess.run(['cc', '-std=gnu11', '-O1', '-g', '-w', '-fsanitize=address,undefined', '-fno-sanitize-recover=all',
                    '-I', temp, str(Path(__file__).with_suffix('.c')), '-o', exe], check=True)
    subprocess.run([exe], check=True)
