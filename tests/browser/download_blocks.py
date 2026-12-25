"""Compile the production download block reader and parser in isolation."""
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[2]
parser = (root / 'src/PC/client_mp/cl_parse_mp.c').read_text()
checks = (root / 'src/PC/qcommon/net_hardening.c').read_text()
reader = (root / 'src/PC/qcommon/msg_mp.c').read_text()
web = (root / 'src/web/web_download.c').read_text()
client = (root / 'src/web/seams/cl_main_mp/01.inc').read_text()
frame = (root / 'src/PC/client_mp/cl_main_mp.c').read_text()


def function(text, signature):
    start = text.index(signature if signature.endswith('(') else signature + '\n{')
    return text[start:text.index('\n}', start) + 2] + '\n'


with tempfile.TemporaryDirectory() as temp:
    header = Path(temp) / 'download_blocks_source.h'
    with header.open('w') as stream:
        for name in ('Short', 'Long'):
            stream.write(function(reader, f'static inline __attribute__((always_inline)) int MSG_Read{name}_core(msg_t *msg)'))
            stream.write(function(reader, f'int MSG_Read{name}(msg_t *msg)'))
        stream.write(function(reader, 'void MSG_WriteShort(msg_t *msg, int c)'))
        stream.write(function(client, 'static int Host_RetryDownloadGameState(const clientConnection_t *conn)'))
        stream.write(client[client.index('static enum { DOWNLOAD_READY'):client.index('static int Host_DownloadRequestExpired(')])
        stream.write(function(client, 'static void Host_TrackDownloadCommands('))
        stream.write(function(client, 'static int Host_DownloadWaitExpired('))
        stream.write(function(client, 'static int Host_DownloadRequestExpired('))
        stream.write(function(client, 'static int Host_WaitForDownloadAck('))
        stream.write(function(client, 'static int Host_DownloadStateExpired('))
        stream.write(web[web.index('enum { DL_NO_ROOM'):].split('\n', 1)[0] + '\n')
        stream.write(function(web, 'int DL_CanRetryFromServer(void)'))
        stream.write(function(web, 'int DL_CannotStore(void)'))
        stream.write((root / 'src/web/seams/cl_parse_mp/01.inc').read_text())
        stream.write(function(web, 'static int Web_ArchiveHeader(FILE *file)'))
        stream.write(function(web, 'int DL_DownloadBlock(int wire, int expected)'))
        for name in ('static int NetHardening_Lower', 'static int NetHardening_EndsWith',
                     'int NetHardening_ValidDownloadName', 'static int NetHardening_HasScheme',
                     'int NetHardening_ValidUrl'):
            stream.write(function(checks, name + '('))
        stream.write(parser[parser.index('#define CL_DOWNLOAD_BLOCK_BYTES'):parser.index('static void CL_RefuseDownload')])
        stream.write(function(parser, 'static void CL_RefuseDownload('))
        stream.write(function(parser, 'void CL_ParseWWWDownload(msg_t *msg)'))
        stream.write(function(parser, 'void CL_ParseDownload(msg_t *msg)'))
    watch = frame[frame.index('static struct {', frame.index('A required file asked for over')):
                  frame.index('extern void CL_WriteVoicePacket(void);')]
    (Path(temp) / 'download_watch_source.h').write_text(watch[:watch.rindex('#endif')])
    exe = Path(temp) / 'blocks'
    subprocess.run(['cc', '-std=c11', '-O2', '-fsanitize=undefined', '-fno-sanitize-recover=all',
                    '-I', temp, str(Path(__file__).with_suffix('.c')), '-o', exe], check=True)
    subprocess.run([exe], check=True)
