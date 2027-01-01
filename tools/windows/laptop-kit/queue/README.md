# Measuring mouse input at the Windows frame boundary

Use a private Original x64 Direct3D 9 build. The shipping client has no probe.
The two arms keep the same cap, clock, command generation and renderer settings.
Both issue an extra GPU event immediately before each Present. A keeps the
ordinary adaptive wait. B also waits for prior event markers before sampling
motion. An unsignalled marker counts earlier drawing whose completion the
driver has yet to report. It cannot count finished pictures waiting for the
compositor or measure scanout. A poll uses [GetData](https://learn.microsoft.com/windows/win32/api/d3d9/nf-d3d9-idirect3dquery9-getdata) with flags zero. Only B
flushes on the extra wait, which has a half-second deadline.

## What each renderer can limit

* Windows uses Direct3DCreate9, one back buffer and an EVENT query. With
  r_gpuSync 3 the client polls on entry to input for a limited time. The
  renderer waits for its last issued event before issuing the next at the
  end of drawing. This bounds outstanding draw events, not display latency.
  The Windows trace in docs/macos-port/release-0.5.1-verification.md records
  the query placement in all four modes. The driver queue has no measured
  fixed length here. [SetMaximumFrameLatency](https://learn.microsoft.com/windows/win32/api/d3d9/nf-d3d9-idirect3ddevice9ex-setmaximumframelatency) belongs to the Ex interface.
  No setting or count for the retail executable follows from the port's trace.
* Linux issues the same query before gamma. DXVK Native 3.1.1 uses the lesser
  of the device limit, any positive override and one plus the back buffer
  count. That gives two by default and one with d3d9.maxFrameLatency set to 1.
  Mailbox presentation can discard completed pictures. See docs/linux.md and
  tests/linux/present_latency.py for the simulated case.
* On Mac, the Metal backend uses present.maxFrameLatency=2 when r_gpuSync is
  on. Its GL fence stand-ins are immediately ready. The separate OpenGL path
  reaches SDL_GL_SwapWindow. With r_presentMode 1 a pending GL sync can skip
  a swap. Neither a count of drawables nor a swap return is a display time.
* In the browser, a visible live match can have two WebGL fences outstanding.
  The worker polls after servicing events and can defer drawing. Stale fences
  expire after 200 ms. Hidden pages and demos skip that limiter. See
  src/web/host_main_loop.c and src/web/frame_clock.h.

## Private run

Make a fresh archive of the tree and create an empty .private-frame-queue
marker in its root. Run prepare.py with the archive directory and the
repository's laptop-kit/test-key.c as inputs. It refuses a checkout.
Build that copy using the Original x64 D3D9 entry of the Windows matrix.
Place cod2_win32.exe, its hexadecimal SHA256 in client.sha256 and Run.ps1
in a new directory within %LOCALAPPDATA%\Temp\cod2-lead-queue. Use a private
offline desktop and pass the read-only game folder to Run.ps1 with -GameData.
Keep the pointer still. The game uses a local Toujane match and closes itself.

Run read_queue.py on the resulting results-* folder. Each mode and cap gets
four ten-second blocks in A B B A order. Ignore the first second of every
block. At deterministic irregular times the probe schedules a signed 64-count
turn. At the first sample after that time it feeds that delta to CL_MouseEvent
and checks both the command yaw and the actual view direction before Present.
Ages include time from the scheduled arrival to the sample. No OS, USB or
touchpad delay is represented. Each pair of times is p50 and p95 in ms.
The mean uses successive Present returns within each block. Compare both
modes with the same cap. Check that the high cap is out of reach and the
lower cap holds before drawing conclusions about load.
