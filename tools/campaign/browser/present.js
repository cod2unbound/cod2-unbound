// The original canvas continues receiving SDL keyboard and mouse events.
if (!ENVIRONMENT_IS_PTHREAD) {
  Module['attachDisplay'] = (display, show) => {
    const target = display.getContext('bitmaprenderer');
    if (!target) throw Error('This browser cannot display the campaign.');
    for (const worker of [...PThread.unusedWorkers, ...PThread.runningWorkers]) {
      worker.addEventListener('message', event => {
        if (!event.data?.campaignFrame) return;
        event.stopImmediatePropagation();
        const {campaignFrame, pending} = event.data;
        // The script clock can advance faster than the compositor in
        // checks. Keep at most one transferred frame per refresh.
        requestAnimationFrame(() => {
          try {
            target.transferFromImageBitmap(campaignFrame);
            show();
          } finally {
            Atomics.store(HEAP32, pending >> 2, 0);
          }
        });
      }, true);
    }
  };
}
