"""Instrument a disposable source snapshot for the private Linux mouse test."""
import argparse
from pathlib import Path


def prepare(root):
    if (root / '.git').exists() or not (root / '.private-linux-queue').is_file():
        raise ValueError('expected a marked disposable source snapshot')
    src = root / 'src'
    changes = {}

    def insert(name, old, new):
        path = src / name
        text = changes.get(path, path.read_text())
        if text.count(old) != 1:
            raise ValueError(f'{name} needs a renewed check of {old!r}')
        changes[path] = text.replace(old, new)

    insert('platform/linux_d3d9.c', 'extern SDL_Window *sdl_gl_window;',
           'extern SDL_Window *sdl_gl_window;\n#include "queue_probe.inc"')
    insert('unix/linux_input.c', '                    LinuxRawMouse_Motion(ev.motion.xrel, ev.motion.yrel);',
           '''                    LinuxRawMouse_Motion(ev.motion.xrel, ev.motion.yrel);
                extern void QueueMotion(const SDL_MouseMotionEvent *, int);
                QueueMotion(&ev.motion, mac_use_raw);''')
    insert('PC/client_mp/cl_input.c', '    CL_SyncGpu();', '''    extern void QueueInput(void);
    extern void QueueCommand(float, float);
    clientActive_t *queueClient = *(clientActive_t **)imp_cl;
    float queueYaw = queueClient->viewangles[1];
    QueueInput();
    CL_SyncGpu();''')
    insert('PC/client_mp/cl_input.c', '    CL_SendCmdInternal();\n}\n\nvoid CL_SendCmd(void)',
           '''    CL_SendCmdInternal();
    QueueCommand(queueYaw, queueClient->viewangles[1]);
}

void CL_SendCmd(void)''')
    insert('PC/cgame_mp/cg_view_mp.c', '    CG_CalcViewValues(detachedCamera);',
           '''    CG_CalcViewValues(detachedCamera);
    extern void QueueView(float, float);
    QueueView(cg->refdef.viewaxis[0][0], cg->refdef.viewaxis[0][1]);''')
    for needle, call in [('        uint64_t presentStart = Win_FrameTraceActive', 'Begin(device)'),
                         ('        if (presentStart && hr == 0)', 'End(hr == 0)')]:
        guard = '#if COD2_WINDOWS_NATIVE\n' + needle
        declaration = 'Begin(void *)' if 'Begin' in call else 'End(int)'
        insert('PC/gfx_d3d/rb_backend.c', guard,
               f'#if COD2_LINUX_D3D9\n        extern void Queue{declaration};\n'
               f'        Queue{call};\n#endif\n' + guard)
    changes[src / 'platform/queue_probe.inc'] = Path(__file__).with_name('queue_probe.inc').read_text()
    for path, content in changes.items():
        path.write_text(content)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('export', type=Path)
    prepare(parser.parse_args().export)
