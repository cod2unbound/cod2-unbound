"""How long a silent key server keeps players out of a match hosted in a browser, in both editions, and on the Mac.

  python3 tests/browser/key_wait.py

It compiles the server's own functions with their real structures, as the browser build does, and the
plain game once more as the Mac does. A thousand packets from a stranger write nothing to the log.
"""
from pathlib import Path
import re
import subprocess
import tempfile

root = Path(__file__).resolve().parents[2]
server = root / 'src/PC/server_mp'
headers = root / 'src/headers'
parts = {
    'sv_client_mp.c': ('void SV_UpdateLastTimeMasterServerCommunicated(netadr_t from)\n{',
                       'void SV_AuthorizeRequest(struct netadr_t from, int challenge, const char *clientPBGuid)\n',
                       'void SV_AuthorizeIpPacket(netadr_t from)\n{', 'void SV_GetChallenge(netadr_t from)\n{'),
    'sv_main_pc_mp.c': ('const netadr_t *SV_MasterAddress(void)\n{',),
    'sv_main_mp.c': ('void SV_ConnectionlessPacket(netadr_t from, msg_t *msg)\n{',),
}


def block(text, start, end):
    first = text.index(start)
    return text[first:text.index(end, first) + len(end)] + '\n'


common, state = (headers / 'common_types.h').read_text(), (headers / 'PC/server_mp/sv_types.h').read_text()
with tempfile.TemporaryDirectory() as temp:
    with (Path(temp) / 'key_wait_types.h').open('w') as stream:
        for name in ('netadrtype_t', 'netsrc_t'):
            stream.write(block(common, f'enum {name} {{', '\n};') + f'typedef enum {name} {name};\n')
        for name in ('netadr_t', 'challenge_t', 'tempBanSlot_t'):
            stream.write(block(common, f'struct {name} {{', '\n};').replace(f'struct {name} {{', f'typedef struct {name} {{')
                         .rstrip()[:-1] + f' {name};\n')
        stream.write(block(state, 'struct serverStatic_t {', '\n};'))
    # The line SV_Startup begins the 20 minutes with, under its own condition.
    begins = re.search(r'#if[^\n]*\n    svs->sv_lastTimeMasterServerCommunicated = svs->time;\n#endif\n',
                       (server / 'sv_init_mp.c').read_text())
    with (Path(temp) / 'key_wait_source.h').open('w') as stream:
        stream.write('static void begin(serverStatic_t *svs)\n{\n' + begins[0] + '}\n')
        for name, starts in parts.items():
            text = (server / name).read_text()
            for start in starts:
                assert text.count(start) == 1, (name, start)
                first = text.index(start)
                function = text[first:text.index('\n}\n', first) + 3]
                if 'SV_AuthorizeRequest(struct' in start:  # Its older form lies between the name and the body.
                    function = re.sub(r'#else\nvoid SV_AuthorizeRequest\(struct netadr_t from, int challenge\)\n#endif\n',
                                      '', function)
                stream.write(function)
    for edition, flags in (('mac', ['-DCOD2_X64=1', '-DMAC_RULES=1']), ('stock', ['-D__EMSCRIPTEN__=1', '-DNDEBUG']),
                           ('cod2x', ['-D__EMSCRIPTEN__=1', '-DNDEBUG', '-DCOD2_CODX=1'])):
        exe = Path(temp) / edition
        # The challenge's number is meant to lose its upper bits in a shift.
        subprocess.run(['cc', '-std=gnu17', '-O1', '-w', '-fsanitize=address,undefined', '-fno-sanitize-recover=all',
                        '-fno-sanitize=shift',
                        *flags,
                        *(f'-I{folder}' for folder in (temp, headers, root / 'src', root / 'src/web/seams')),
                        str(Path(__file__).with_suffix('.c')),
                        str(root / 'src/PC/universal/com_random.c'), '-o', str(exe)], check=True)
        subprocess.run([str(exe)], check=True)
