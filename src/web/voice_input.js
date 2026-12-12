/* Loaded by the page and by its microphone worklet. Only a held talk
 * binding in the active game can start a session. No device at startup. */
(() => {
  const rate = 8192, frame = 160, capacity = 10;
  if (typeof registerProcessor === 'function') {
    // Filter before decimation. Equal time spans at 44.1, 48 or 96 kHz
    // use about the same filter width in seconds and have unity DC gain.
    const phases = 128;
    const taps = 2 * Math.ceil(sampleRate / 800);
    const cutoff = Math.min(3500 / sampleRate, 0.45);
    const kernel = Array.from({length:phases}, (_, phase) => {
      const weights = new Float32Array(taps);
      let total = 0;
      for (let i=0; i<taps; ++i) {
        const x = i - taps/2 + phase/phases;
        const w = 2*Math.PI*x/taps;
        const window = .42 + .5*Math.cos(w) + .08*Math.cos(2*w);
        weights[i] = window * (x ? Math.sin(2*Math.PI*cutoff*x)/(Math.PI*x) : 2*cutoff);
        total += weights[i];
      }
      for (let i=0; i<taps; ++i) weights[i] /= total;
      return weights;
    });

    registerProcessor('cod2-voice', class extends AudioWorkletProcessor {
      constructor() {
        super();
        this.ring = new Float32Array(taps);
        this.position = this.phase = this.used = this.pending = 0;
        this.pcm = new Int16Array(frame);
        this.port.onmessage = () => { if (this.pending) --this.pending; };
      }

      process(inputs) {
        // Leave the output silent. Only the engine controls local monitoring.
        const input = inputs[0]?.[0];
        if (!input) return true;
        for (let i=0; i<input.length; ++i) {
          this.ring[this.position] = input[i];
          if (++this.position === taps) this.position = 0;
          while (this.phase < rate) {
            const weights = kernel[Math.floor(this.phase*phases/rate)];
            let value = 0, index = this.position;
            for (let j=0; j<taps; ++j) {
              if (!index) index = taps;
              value += weights[j]*this.ring[--index];
            }
            this.phase += sampleRate;
            this.pcm[this.used++] = Math.max(-32768, Math.min(32767, Math.round(value*32768)));
            if (this.used === frame) {
              if (this.pending < capacity) {
                this.port.postMessage({pcm:this.pcm, time:currentTime}, [this.pcm.buffer]);
                this.pcm = new Int16Array(frame);
                ++this.pending;
              }
              this.used = 0;
            }
          }
          this.phase -= rate;
        }
        return true;
      }
    });
    return;
  }

  globalThis.CoD2VoiceInput = class {
    constructor(allowed) {
      this.allowed = allowed;
      this.held = new Set();
    }

    input(event, down) {
      if (!event.isTrusted) return;
      const key = event.code || 'mouse' + event.button;
      if (down) {
        if (!event.repeat && this.allowed()) this.held.add(key);
      } else {
        this.held.delete(key);
        if (!this.held.size) this.stop();
      }
    }

    reset() {
      this.held.clear();
      this.stop();
    }

    stop(session = this.session) {
      if (!session || session !== this.session) return;
      this.session = null;
      clearTimeout(session.timer);
      session.frames.length = 0;
      for (const track of session.stream?.getTracks() || []) track.stop();
      session.source?.disconnect();
      session.node?.port.close();
      session.node?.disconnect();
      session.context?.close().catch(() => {});
    }

    async start() {
      if (this.session || !this.held.size || !this.allowed() ||
          !navigator.mediaDevices?.getUserMedia || !globalThis.AudioWorkletNode) return;
      const session = this.session = {frames:[]};
      const stop = () => this.stop(session);
      // A stalled worker must not leave the microphone open.
      session.timer = setTimeout(stop, 1500);
      try {
        const context = session.context = new AudioContext();
        await Promise.all([context.resume(), context.audioWorklet.addModule('voice_input.js')]);
        if (this.session !== session || !this.allowed()) return stop();
        const stream = await navigator.mediaDevices.getUserMedia({audio:{channelCount:1,
          autoGainControl:false, echoCancellation:false, noiseSuppression:false}});
        if (this.session !== session) {
          for (const track of stream.getTracks()) track.stop();
          return;
        }
        session.stream = stream;
        if (!this.allowed()) return stop();
        const track = stream.getAudioTracks()[0];
        if (!track || track.readyState === 'ended') return stop();
        track.onended = stop;
        session.source = context.createMediaStreamSource(stream);
        const node = session.node = new AudioWorkletNode(context, 'cod2-voice',
          {channelCount:1, channelCountMode:'explicit', outputChannelCount:[1]});
        node.onprocessorerror = stop;
        node.port.onmessage = ({data}) => {
          if (this.session !== session) return;
          if (!this.allowed()) return stop();
          node.port.postMessage(null);
          if (data.pcm?.length !== frame) return;
          if (session.frames.length === capacity) session.frames.shift();
          session.frames.push(data);
        };
        session.source.connect(node);
        node.connect(context.destination);
      } catch {
        // Permission denied, unsupported device or a cancelled press.
        stop();
      }
    }

    read(heap, offset, limit) {
      const session = this.session;
      if (!session) return -1;
      if (!this.allowed()) {
        this.stop();
        return -1;
      }
      clearTimeout(session.timer);
      session.timer = setTimeout(() => this.stop(session), 1500);
      let count = 0;
      while (session.frames.length && count < limit) {
        const {pcm,time} = session.frames.shift();
        if (session.context.currentTime - time > .2) continue;
        heap.set(pcm, offset + frame*count++);
      }
      return count;
    }
  };
})();
