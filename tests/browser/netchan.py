"""Compile the production packet sequencing with its real structure, as the browser build does."""
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[2]
source = (root / 'src/PC/qcommon/net_chan_mp.c').read_text()
types = (root / 'src/headers/common_types.h').read_text()


def part(text, start, end):
    first = text.index(start)
    return text[first:text.index(end, first) + len(end)] + '\n'


with tempfile.TemporaryDirectory() as temp:
    with (Path(temp) / 'netchan_source.h').open('w') as stream:
        stream.write(part(types, 'struct netchan_t {', '\n};'))
        stream.write('typedef struct netchan_t netchan_t;\n')
        for signature in ('Bool Netchan_TransmitNextFragment(netchan_t *chan)\n{',
                          'Bool Netchan_Transmit(netchan_t *chan, int length, const byte *data)\n{',
                          'qboolean Netchan_Process(netchan_t *chan, msg_t *msg)\n{'):
            stream.write(part(source, signature, '\n}\n'))
    exe = Path(temp) / 'netchan'
    subprocess.run(['cc', '-std=c11', '-O2', '-fsanitize=address,undefined', '-fno-sanitize-recover=all',
                    '-I', temp, str(Path(__file__).with_suffix('.c')), '-o', exe], check=True)
    subprocess.run([exe], check=True)
