// The page owns transfers. Publish lengths first and the completion order
// last. The game worker allocates the result only once the size is known.
addToLibrary({
  $modHttp: { jobs: {}, serial: 0 },

  Web_HttpStart__deps: ['$modHttp', '$UTF8ToString'],
  Web_HttpStart__proxy: 'sync',
  Web_HttpStart: function(ready, lengths, address, verb, data, size, lines, timeout, limit) {
    var url, init, controller = new AbortController();
    try {
      url = new URL(UTF8ToString(address));
      // Only a site operator can opt in a service. A mod, server, launch
      // parameter or redirect cannot add an origin or use browser cookies.
      if (url.username || url.password ||
          !(url.protocol === 'https:' || (url.protocol === 'http:' &&
            ['127.0.0.1', '[::1]', 'localhost'].includes(url.hostname)))) return 0;
      if (!Array.from(document.querySelectorAll('meta[name="cod2x-mod-service"]'))
          .some(entry => entry.content === url.origin)) return 0;
      var headers = new Headers();
      for (var line of UTF8ToString(lines).split(/\r?\n/)) {
        if (!line) continue;
        var colon = line.indexOf(':');
        if (colon < 1) return 0;
        headers.append(line.slice(0, colon), line.slice(colon + 1).trim());
      }
      init = {
        method: UTF8ToString(verb) || 'GET', headers, signal: controller.signal,
        redirect: 'error', credentials: 'omit', cache: 'no-store', referrerPolicy: 'no-referrer'
      };
      if (size) init.body = new Uint8Array(HEAPU8.subarray(data, data + size));
    } catch (e) {
      return 0;
    }

    var job = modHttp.jobs[ready] = { chunks: [] };
    var finish = function(status, head, length) {
      if (job.finished) return;
      job.finished = true;
      clearTimeout(job.timer);
      job.status = status;
      job.head = head;
      HEAP32[lengths >> 2] = head ? head.length : 0;
      HEAP32[(lengths >> 2) + 1] = length || 0;
      modHttp.serial = ((modHttp.serial + 1) >>> 0) || 1;
      Atomics.store(HEAPU32, ready >> 2, modHttp.serial);
    };
    job.cancel = function(status) {
      if (job.finished) return;
      controller.abort();
      finish(status);
    };
    if (timeout > 0) job.timer = setTimeout(() => job.cancel(-1), timeout);
    fetch(url, init).then(async response => {
      var text = 'HTTP/1.1 ' + response.status + ' ' + response.statusText + '\r\n';
      for (var pair of response.headers) text += pair[0] + ': ' + pair[1] + '\r\n';
      var head = new TextEncoder().encode(text + '\r\n');
      if (head.length > limit) return job.cancel(-2);
      var length = 0;
      if (response.body) {
        var reader = response.body.getReader();
        while (!job.finished) {
          var part = await reader.read();
          if (part.done) break;
          length += part.value.byteLength;
          if (length + head.length > limit) return job.cancel(-2);
          job.chunks.push(part.value);
        }
      }
      finish(response.status, head, length);
    }).catch(() => finish(0));
    return 1;
  },

  Web_HttpCancel__deps: ['$modHttp'],
  Web_HttpCancel__proxy: 'sync',
  Web_HttpCancel: function(ready) {
    modHttp.jobs[ready].cancel(-3);
  },

  Web_HttpTake__deps: ['$modHttp'],
  Web_HttpTake__proxy: 'sync',
  Web_HttpTake: function(ready, dest) {
    var job = modHttp.jobs[ready];
    delete modHttp.jobs[ready];
    if (dest && job.status > 0) {
      HEAPU8.set(job.head, dest);
      dest += job.head.length;
      HEAPU8[dest++] = 0;
      for (var chunk of job.chunks) {
        HEAPU8.set(chunk, dest);
        dest += chunk.byteLength;
      }
      HEAPU8[dest] = 0;
    }
    return job.status;
  }
});
