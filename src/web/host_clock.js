// Wait for the host to finish each frame so ticks cannot accumulate in its queue.
let lastTick = 0;
self.onmessage = () => {
  const delay = Math.max(0, lastTick + 50 - performance.now());
  setTimeout(() => {
    lastTick = performance.now();
    self.postMessage(null);
  }, delay);
};
