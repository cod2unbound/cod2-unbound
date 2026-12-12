#!/usr/bin/env python3
"""Build a device-free wasm32 voice send, receive and mixer test for Node or a page."""
import argparse
import json
from pathlib import Path
import subprocess

from server_list import ROOT, functions


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('out', type=Path)
    parser.add_argument('--cod2x', action='store_true')
    args = parser.parse_args()
    out = args.out.resolve()
    out.mkdir(parents=True, exist_ok=True)
    flags = ['emcc', '-std=gnu11', '-O2', '-flto', '-UNDEBUG', '-fno-strict-aliasing',
             '-fwrapv', '-ffp-contract=off', '-I.', '-Isrc/PC/speex', '-Isrc', '-Isrc/headers',
             '-Isrc/web/seams', '-I' + str(out), '-Wno-duplicate-decl-specifier',
             '-Wno-deprecated-non-prototype', '-sUSE_SDL=2']
    # Use the same legacy declaration allowances as the engine CMake target.
    flags.extend('-Wno-error=' + name for name in (
        'incompatible-pointer-types', 'implicit-function-declaration', 'implicit-int',
        'int-conversion', 'return-mismatch'))
    if args.cod2x:
        flags.append('-DCOD2_CODX=1')

    with (out / 'client_receive.h').open('w') as header:
        for path, names in [
            ('src/PC/client_mp/cl_main_mp.c', 'CL_VoicePacket'),
            ('src/PC/client_mp/cl_input.c', 'IN_KeyDown IN_KeyUp IN_TalkDown IN_TalkUp IsTalking'),
        ]:
            header.writelines(functions(flags, path, names))
    with (out / 'client_send.h').open('w') as header:
        for path, names in [
            ('src/PC/client_mp/cl_input.c', 'CL_WriteVoicePacket'),
            ('src/PC/client_mp/cl_main_mp.c',
             'CL_VoiceTransmit Client_SendVoiceData Voice_SendVoiceData CL_GetKeyCatchers'),
            ('src/PC/groupvoice/record.c', 'Record_QueueAudioDataForEncoding'),
        ]:
            header.writelines(functions(flags, path, names))
    with (out / 'host_route.h').open('w') as header:
        header.writelines(functions(flags, 'src/PC/game_mp/g_client_mp.c', 'G_BroadcastVoice'))
        header.writelines(functions(flags, 'src/PC/server_mp/sv_main_mp.c', 'SV_VoicePacket'))
    with (out / 'tone.h').open('w') as header:
        header.writelines(functions(flags, 'tests/voice/playback_rate.c', 'TonePower DominantFrequency'))
        tone = json.loads((ROOT / 'tests/voice/tone_packets.json').read_text())
        packets = [bytes.fromhex(value) for value in tone['packets']]
        size = len(packets[0])
        assert len(packets) == 64 and 0 < size < 256 and all(len(p) == size for p in packets)
        header.write(f'static const byte packets[64][{size}] = {{\n')
        for packet in packets:
            header.write('    {' + ','.join(map(str, packet)) + '},\n')
        header.write('};\n')

    sources = ['src/PC/win32/win_voice.c', 'src/platform/macos_voice.c',
               'src/PC/groupvoice/play.c', 'src/PC/groupvoice/decode.c', 'src/PC/groupvoice/encode.c',
               'src/PC/server_mp/sv_voice_mp.c', 'src/PC/qcommon/msg_mp.c', 'src/PC/universal/com_random.c',
               'src/PC/qcommon/huffman.c', 'src/PC/universal/q_shared.c', 'src/web/voice_input.c',
               'tests/browser/voice_render.c', 'tests/browser/voice_playback.c']
    sources.extend(str(p.relative_to(ROOT)) for p in sorted((ROOT / 'src/PC/speex').glob('*.c')))
    program = out / 'voice.js'
    subprocess.run([*flags, *sources, '-sASSERTIONS=1', '-sSTACK_SIZE=1048576', '-sALLOW_MEMORY_GROWTH=1',
                    '-Wl,--threads=1', '-o', str(program)], cwd=ROOT, check=True)
    subprocess.run(['node', str(program)], check=True)


if __name__ == '__main__':
    main()
