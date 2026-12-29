#!/usr/bin/env python3
"""Exercise the Linux adaptive GPU wait on a simulated mailbox timeline."""
import os
from pathlib import Path
import statistics
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
GFX = ROOT / 'src/PC/gfx_d3d'
backend = (GFX / 'rb_backend.c').read_text()


def function(signature):
    start = backend.index(signature + '\n{')
    return backend[start:backend.index('\n}', start) + 2] + '\n'


def engine_waits():
    code = ''.join(function(name + '(void)') for name in (
        'qboolean RB_IsGpuFenceFinished', 'static void RB_WaitForD3D9GpuFence',
        'static void RB_InsertD3D9GpuFence', 'void RB_AdaptiveGpuSyncWait',
        'void RB_AdaptiveGpuSyncTarget'))
    # Take the actual end-of-draw wait and query insertion, up to RB_EndFrame.
    end = backend.index('\ndone:', backend.index('void RB_ExecuteRenderCommands(const void *data)\n{'))
    start = backend.rindex('    dx = (char *)dx_g;\n    deviceState = ((DxGlobals *)dx)->gpuSync;', 0, end)
    return (code + 'static void end_draw(void) { char *dx; int deviceState;\n'
            + backend[start:end] + '\ndone: return; }\n')


def measure(binary, setting):
    # DXVK Native 3.1.1 D3D9SwapChainEx::GetActualFrameLatency. The device
    # defaults to three, the setting to zero (no override), BackBufferCount to one here.
    limit = min(3, setting or 3, 1 + 1)
    output = subprocess.check_output([binary, str(limit)], text=True, timeout=5)
    frames = [tuple(map(int, row.split())) for row in output.splitlines()]
    assert len(frames) == 600
    submit, ready, display = [], [], []
    for i, (sample, present, done) in enumerate(frames):
        assert sample <= present < done
        if i > limit:
            assert sample >= frames[i - limit - 1][2]
        if i < 100:
            continue
        submit.append(present - sample)
        ready.append(done - sample)
        # At each simulated refresh the newest ready image wins. Do not
        # count overwritten images as if they had ever reached the display.
        tick = (done + 16666) // 16667 * 16667
        if i + 1 == len(frames) or tick < frames[i + 1][2]:
            display.append(tick - sample)
    assert 0 < len(display) < len(ready)
    print(f'setting={setting} limit={limit} displayed={len(display)}/{len(ready)} '
          'input to submit / ready / refresh, median and p95 (simulated ms):',
          *(f'{statistics.median(a)/1000:.2f},{sorted(a)[(95*len(a)-1)//100]/1000:.2f}'
            for a in (submit, ready, display)))
    return frames


init = (GFX / 'r_init.c').read_text()
assert 'parameters[3] = 1;' in init and 'd3dpp[3] = 1;' in init
assert 'present->BackBufferCount = words[3];' in (ROOT / 'src/platform/linux_d3d9.c').read_text()
assert 'RB_ExecuteRenderCommands(frontEndDataOut);\n    RB_EndFrame();' in (GFX / 'r_rendercmds.c').read_text()
with tempfile.TemporaryDirectory() as work:
    binary = Path(work) / 'present_latency'
    (Path(work) / 'waits.h').write_text(engine_waits())
    subprocess.run([os.environ.get('CC', 'cc'), '-std=c11', '-Wundef', '-Werror', '-I', work,
                    Path(__file__).with_suffix('.c'), '-o', binary], check=True)
    stock = measure(binary, 0)
    assert measure(binary, 2) == stock
    one = measure(binary, 1)
    assert one != stock
print('PASS: simulated adaptive fence and mailbox timing')
