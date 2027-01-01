"""Instrument a disposable source export. Never edit a checkout or installed client."""
import argparse
from pathlib import Path


def build(root, fixture):
    if (root / '.git').exists() or not (root / '.private-frame-queue').is_file():
        raise ValueError('expected a marked, disposable source export')
    src = root / 'src'
    changes = {}

    def insert(name, old, new):
        path = src / name
        text = changes.get(path, path.read_text())
        if text.count(old) != 1:
            raise ValueError(f'{name} needs a renewed check of {old!r}')
        changes[path] = text.replace(old, new)

    # The probe uses its own fixed sandbox and no stored credentials. Preserve
    # the normal folder checks, game validation and the sample's validation.
    insert('win32/win_paths.c', r'Join(canonical, L"CoD2 Unbound")',
           r'Join(canonical, L"Temp\\cod2-lead-queue")')
    key_path = src / 'win32/win_key.c'
    old = key_path.read_text()
    sample, = [line for line in fixture.read_text().splitlines() if line.startswith('static const char sample[]')]
    changes[key_path] = (old[:old.index('static wchar_t realTarget')] + sample + '\n' +
                         old[old.index('static int ValidKey'):old.index('static int LegacyKey')] +
                         '''int Win_ReadCDKey(char key[21])
{
    wchar_t slot[WIN_TEST_KEY_TARGET_SIZE];
    if (!Win_TestKeyTarget(slot)) return 0;
    memcpy(key, sample, sizeof(sample));
    return ValidKey(key);
}
int Win_WriteCDKey(const char key[21]) { (void)key; return 0; }
#endif
''')
    insert('Mac/Main/mac_main.c', '    Win_LauncherJoinStartup();',
           '    if (!getenv("COD2_QUEUE_LOCAL")) return 1;')
    insert('win32/win_d3d9.c', 'extern SDL_Window *sdl_gl_window;',
           'extern SDL_Window *sdl_gl_window;\n#include "queue_probe.inc"')
    insert('PC/client_mp/cl_input.c', '    CL_SyncGpu();', '''    extern void ProbeSync(void);
    extern int ProbeMouse(void);
    extern void ProbeCommand(float before, float after);
    clientActive_t *probeClient = *(clientActive_t **)imp_cl;
    float probeYaw = probeClient->viewangles[1];
    CL_SyncGpu();
    ProbeSync();''')
    insert('PC/client_mp/cl_input.c', '    CL_SendCmdInternal();\n}\n\nvoid CL_SendCmd(void)',
           '''    int motion = ProbeMouse();
    if (motion) CL_MouseEvent(motion, 0);
    CL_SendCmdInternal();
    ProbeCommand(probeYaw, probeClient->viewangles[1]);
}

void CL_SendCmd(void)''')
    insert('PC/cgame_mp/cg_view_mp.c', '    CG_CalcViewValues(detachedCamera);',
           '''    CG_CalcViewValues(detachedCamera);
    extern void ProbeView(float x, float y);
    ProbeView(cg->refdef.viewaxis[0][0], cg->refdef.viewaxis[0][1]);''')
    insert('PC/gfx_d3d/rb_backend.c', '        uint64_t presentStart = Win_FrameTraceActive',
           '''        extern void ProbeBegin(void *);
        extern void ProbeEnd(int);
        ProbeBegin(device);
        uint64_t presentStart = Win_FrameTraceActive''')
    insert('PC/gfx_d3d/rb_backend.c', '        if (presentStart && hr == 0)',
           '''        ProbeEnd(hr == 0);
        if (presentStart && hr == 0)''')
    changes[src / 'win32/queue_probe.inc'] = Path(__file__).with_name('queue_probe.inc').read_text()
    for path, content in changes.items():
        path.write_text(content)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('export', type=Path)
    parser.add_argument('fixture', type=Path)
    args = parser.parse_args()
    build(args.export, args.fixture)
