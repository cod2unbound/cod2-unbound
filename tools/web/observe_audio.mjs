// The game registers SDL's callback synchronously. Read its output afterwards.
// Only return aggregate levels, never the sample buffers.
export function observeOutput() {
  const create = AudioContext.prototype.createScriptProcessor;
  let context, channels;
  window.takeLevels = () => {
    const result = {state: context?.state, rate: context?.sampleRate, channels};
    channels = undefined;
    return result;
  };
  AudioContext.prototype.createScriptProcessor = function(...args) {
    const node = create.apply(this, args);
    context = this;
    queueMicrotask(() => node.addEventListener('audioprocess', ({outputBuffer}) => {
      channels ??= Array.from({length: outputBuffer.numberOfChannels}, () => ({frames: 0, nonzero: 0, peak: 0}));
      for (let i = 0; i < outputBuffer.numberOfChannels; i++) {
        const channel = channels[i];
        const data = outputBuffer.getChannelData(i);
        channel.frames += data.length;
        for (const sample of data) {
          if (sample !== 0) channel.nonzero++;
          channel.peak = Math.max(channel.peak, Math.abs(sample));
        }
      }
    }));
    return node;
  };
}
