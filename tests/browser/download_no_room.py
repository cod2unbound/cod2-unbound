"""Run a server's file through the browser's download code with no room for it.

The production functions are compiled for this computer. A limit on the size of
a file makes a real write fall short, as it does on a full disk.
"""
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[2]
web = (root / 'src/web/web_download.c').read_text()
parser = (root / 'src/PC/client_mp/cl_parse_mp.c').read_text()
main = (root / 'src/PC/client_mp/cl_main_mp.c').read_text()
checks = (root / 'src/PC/qcommon/net_hardening.c').read_text()


def function(text, signature):
    start = text.index(signature + '\n{')
    return text[start:text.index('\n}', start) + 2] + '\n'


with tempfile.TemporaryDirectory() as temp:
    # The saved parts of a file go below the test's own folder.
    cache = (root / 'src/web/download_cache.h').read_text()
    assert cache.count('"/opfs/server-parts-v1"') == 1
    (Path(temp) / 'cache.h').write_text(cache.replace('"/opfs/server-parts-v1"', '"parts"'))
    with (Path(temp) / 'no_room_source.h').open('w') as stream:
        stream.write(web[web.index('enum { DL_NO_ROOM'):].split('\n', 1)[0] + '\n')
        for signature in (
                'int DL_CanRetryFromServer(void)', 'int DL_CannotStore(void)',
                'static void Web_DropStage(int keep_partial)', 'static void Web_CannotStore(void)',
                'EMSCRIPTEN_KEEPALIVE int Web_WriteArchiveChunk(int size)',
                'EMSCRIPTEN_KEEPALIVE void Web_ReportArchiveProgress(int percent)',
                'EMSCRIPTEN_KEEPALIVE int Web_ResetArchive(int total)',
                'static int Web_ArchiveHeader(FILE *file)',
                'EMSCRIPTEN_KEEPALIVE void Web_FinishArchive(int result)'):
            stream.write(function(web, signature))
        stream.write('static int install_error;\n')
        for signature in (
                'static int Web_InstallFile(const char *source, const char *destination)',
                'int DL_InstallArchive(const char *source, const char *destination)',
                'void DL_CancelDownload(void)',
                'int DL_BeginDownload(const char *path, const char *url, int debug)'):
            stream.write(function(web, signature))
        stream.write(function(main, 'int CL_ClearStaticDownload(void)'))
        stream.write((root / 'src/web/seams/cl_parse_mp/01.inc').read_text())
        stream.write(function(parser, 'void CL_ParseWWWDownload(msg_t *msg)'))
        stream.write(function(parser, 'void CL_WWWDownload(void)'))
        # export-begin: codx
        stream.write('#ifdef COD2_CODX\n')
        stream.write(function(main, 'static int CL_Cod2xDirectDownload(const char *localName, const char *remoteName)'))
        stream.write('#endif\n')
        # export-end
    editions = [[]]
    # export-begin: codx
    editions.append(['-DCOD2_CODX=1'])
    # export-end
    for edition in editions:
        exe = Path(temp) / 'no_room'
        subprocess.run(['cc', '-std=c11', '-O1', '-Wall', '-Wno-unused', '-fsanitize=undefined',
                        '-fno-sanitize-recover=all', *edition, '-I', temp, '-I', str(root),
                        str(Path(__file__).with_suffix('.c')), str(root / 'tools/shadergen/sha256.c'),
                        '-o', exe], check=True)
        with tempfile.TemporaryDirectory() as home:
            subprocess.run([exe], cwd=home, check=True)
