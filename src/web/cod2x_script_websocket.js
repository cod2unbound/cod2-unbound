// The page owns the WebSocket while the game worker owns the script slot.
// The first queued event stays immutable until the worker takes it.
addToLibrary({
  $modSockets: {},

  Web_ModSocketStart__deps: ['$modSockets', '$UTF8ToString'],
  Web_ModSocketStart__proxy: 'sync',
  Web_ModSocketStart: function(ready, address, headers, delay) {
    var lifetime = Module['gameLifetime'];
    if (lifetime.aborted) return 0;
    var url;
    try {
      url = new URL(UTF8ToString(address));
      if (url.protocol === 'https:') url.protocol = 'wss:';
      if (url.protocol === 'http:') url.protocol = 'ws:';
      // Unlike Fetch, WebSocket cannot omit cookies or set custom headers.
      // Require a separate, exact endpoint, never the HTTP origin grant.
      if (url.username || url.password || url.hash || UTF8ToString(headers) ||
          !(url.protocol === 'wss:' || (url.protocol === 'ws:' &&
            ['127.0.0.1', '[::1]', 'localhost'].includes(url.hostname)))) return 0;
      if (!Array.from(document.querySelectorAll('meta[name="cod2x-mod-socket"]'))
          .some(entry => entry.content === url.href)) return 0;
    } catch (e) {
      return 0;
    }

    var job = modSockets[ready] = { events: [], bytes: 0 };
    var encoder = new TextEncoder();
    delay = Math.min(delay >>> 0, 2147483647);
    job.publish = function() {
      var first = job.events[0];
      Atomics.store(HEAP32, ready >> 2, first ? first.data.length + 1 : job.done ? -1 : 0);
    };
    var push = function(flags, data) {
      job.events.push({flags, data});
      job.bytes += data.length;
      if (job.events.length === 1) job.publish();
    };
    var empty = new Uint8Array(0);
    var detach = function() {
      clearTimeout(job.timer);
      var peer = job.peer;
      job.peer = null;
      if (peer) {
        peer.onopen = peer.onmessage = peer.onclose = null;
        peer.close();
      }
    };
    job.close = function() {
      if (job.done) return;
      job.done = true;
      lifetime.removeEventListener('abort', job.close);
      window.removeEventListener('pagehide', job.close);
      detach();
      // The native client sends close and ends its session immediately.
      // A pending connection or a retry has no open session to close.
      if (job.open) push(3 | 512, empty);
      job.open = false;
      job.publish();
    };
    var retry = function(error, remote) {
      detach();
      if (error) push(4, encoder.encode(error));
      if (job.open) push(3 | (remote ? 256 : 0), empty);
      job.open = false;
      job.timer = setTimeout(connect, delay || 50);
    };
    var connect = function() {
      if (job.done) return;
      // Do not accumulate more failures if the worker has stopped polling.
      if (job.events.length >= 256) {
        job.timer = setTimeout(connect, delay || 50);
        return;
      }
      if (!delay) return retry('Connect timeout');
      var peer;
      try {
        peer = job.peer = new WebSocket(url.href);
      } catch (e) {
        return retry('Failed to connect');
      }
      job.timer = setTimeout(() => {
        if (job.peer === peer && !job.open) retry('Connect timeout');
      }, delay);
      peer.onopen = function() {
        if (job.peer !== peer) return;
        clearTimeout(job.timer);
        job.open = true;
        push(1, empty);
      };
      peer.onmessage = function(event) {
        if (job.peer !== peer || typeof event.data !== 'string') return;
        var limit = 3 * 1024 * 1024 - job.bytes;
        if (job.events.length >= 256 || event.data.length > limit)
          return retry('MG_MAX_RECV_SIZE', true);
        var data = encoder.encode(event.data);
        if (data.length > limit) return retry('MG_MAX_RECV_SIZE', true);
        push(2, data);
      };
      peer.onclose = function(event) {
        if (job.peer === peer) retry(job.open ? null : 'Failed to connect', event.code === 1006);
      };
    };
    // A worker abort or cached page need not run another game frame.
    lifetime.addEventListener('abort', job.close);
    window.addEventListener('pagehide', job.close);
    connect();
    return 1;
  },

  Web_ModSocketSend__deps: ['$modSockets', '$UTF8ToString'],
  Web_ModSocketSend__proxy: 'sync',
  Web_ModSocketSend: function(ready, text) {
    var job = modSockets[ready];
    if (!job.open || job.peer.readyState !== 1) return 0;
    try {
      job.peer.send(UTF8ToString(text));
      return 1;
    } catch (e) {
      return 0;
    }
  },

  Web_ModSocketTake__deps: ['$modSockets'],
  Web_ModSocketTake__proxy: 'sync',
  Web_ModSocketTake: function(ready, dest) {
    var job = modSockets[ready];
    var event = job.events.shift();
    job.bytes -= event.data.length;
    if (dest) {
      HEAPU8.set(event.data, dest);
      HEAPU8[dest + event.data.length] = 0;
    }
    job.publish();
    return event.flags;
  },

  Web_ModSocketClose__deps: ['$modSockets'],
  Web_ModSocketClose__proxy: 'sync',
  Web_ModSocketClose: function(ready) {
    modSockets[ready].close();
  },

  Web_ModSocketFree__deps: ['$modSockets'],
  Web_ModSocketFree__proxy: 'sync',
  Web_ModSocketFree: function(ready) {
    modSockets[ready].close();
    delete modSockets[ready];
  }
});
