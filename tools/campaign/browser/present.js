// SDL keeps the original canvas for keyboard, pointer lock and mouse events.
// WebGL gives us bottom-up rows. The display canvas flips them in CSS.
if (!ENVIRONMENT_IS_PTHREAD) {
  Module['attachDisplay'] = (display, show) => {
    const target = display.getContext('2d', {alpha:false});
    if (!target) throw Error('This browser cannot display the campaign.');
    let image;
    Module['present'] = (width, height, pixels, pending) => {
      requestAnimationFrame(() => {
        if (!image || image.width !== width || image.height !== height) {
          display.width = width;
          display.height = height;
          image = target.createImageData(width, height);
        }
        image.data.set(HEAPU8.subarray(pixels, pixels + image.data.length));
        Atomics.store(HEAP32, pending >> 2, 0);
        Atomics.notify(HEAP32, pending >> 2, 1);
        target.putImageData(image, 0, 0);
        show();
      });
    };
  };
}
