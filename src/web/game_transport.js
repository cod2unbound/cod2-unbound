/* One WebSocket frame carries one UDP datagram. The relay selects the server. */
class CoD2GameTransport {
  constructor() {
    this.socket = null;
    this.authSocket = null;
    this.incoming = [];
  }

  async connect(url, acceptLocalIdentity) {
    this.close();
    // export-begin: codx
    const local = acceptLocalIdentity && location.hostname === '127.0.0.1' && url.hostname === '127.0.0.1';
    const protocols = local ? ['cod2x.local.files.v1', 'cod2x.local.v1'] : [];
    // export-else
    //| const protocols = [];
    // export-end
    try {
      await this.open(url, [...protocols, 'cod2.files.v1', 'cod2.game.v1'], acceptLocalIdentity);
    } catch (error) {
      // The first generation of stock relays accepts only a bare WebSocket.
      if (this.socket?.protocol) throw error;
      this.close();
      await this.open(url, [], acceptLocalIdentity);
    }
  }

  async host(url) {
    this.close();
    if (location.hostname !== '127.0.0.1' || url.hostname !== '127.0.0.1')
      throw new Error('Hosting requires a relay on this computer.');
    const socket = await this.open(url, ['cod2.host.v1']);
    if (socket !== this.socket) throw new Error('Hosting was interrupted.');
    if (socket.protocol !== 'cod2.host.v1') {
      this.close();
      throw new Error('This relay does not support hosting.');
    }
  }

  get hosting() {
    return this.socket?.protocol === 'cod2.host.v1';
  }

  sendToPeer(bytes, address) {
    if (!this.hosting || this.socket.readyState !== WebSocket.OPEN ||
        this.socket.bufferedAmount > 262144) return false;
    const packet = new Uint8Array(6 + bytes.length);
    packet.set(address);
    packet.set(bytes, 6);
    this.socket.send(packet);
    return true;
  }

  async open(url, protocols, acceptLocalIdentity) {
    const socket = new WebSocket(url, protocols);
    this.socket = socket;
    socket.binaryType = 'arraybuffer';
    socket.onmessage = event => {
      if (socket !== this.socket || !(event.data instanceof ArrayBuffer)) return;
      let packet = new Uint8Array(event.data);
      if (this.hosting) {
        if (packet.length < 7 || packet.length > 65513) return;
        const payload = packet.subarray(6);
        payload.peer = packet.subarray(0, 6);
        packet = payload;
      } else if (packet.length > 65507) return;
      if (this.incoming.length >= 128) this.incoming.shift();
      this.incoming.push(packet);
    };
    await new Promise((resolve, reject) => {
      const timeout = setTimeout(() => socket.close(), 8000);
      socket.onopen = () => {
        // export-begin: codx
        if (socket.protocol === 'cod2x.local.v1' || socket.protocol === 'cod2x.local.files.v1') {
          const receivePackets = socket.onmessage;
          socket.onmessage = event => {
            if (typeof event.data !== 'string' || !acceptLocalIdentity(event.data)) {
              socket.close();
              return;
            }
            socket.onmessage = receivePackets;
            clearTimeout(timeout);
            resolve();
          };
        } else
        // export-end
        {
          clearTimeout(timeout);
          resolve();
        }
      };
      socket.onclose = () => {
        clearTimeout(timeout);
        if (socket === this.socket) this.incoming.length = 0;
        reject(new Error('The game relay disconnected.'));
      };
      socket.onerror = () => {
        clearTimeout(timeout);
        reject(new Error('Could not reach the game relay.'));
      };
    });
    return socket;
  }

  archiveURL(url) {
    if (!this.socket?.protocol.endsWith('.files.v1')) return url;
    const endpoint = new URL(this.socket.url);
    endpoint.protocol = endpoint.protocol === 'wss:' ? 'https:' : 'http:';
    endpoint.pathname = '/archive';
    endpoint.search = new URLSearchParams({ url });
    return endpoint.href;
  }

  sendAuthorization(bytes) {
    const url = new URL(this.socket.url);
    if (location.hostname !== '127.0.0.1' || url.hostname !== '127.0.0.1') return false;
    if (this.authSocket?.readyState === WebSocket.OPEN) {
      this.authSocket.send(bytes);
      return true;
    }
    if (!this.authSocket || this.authSocket.readyState === WebSocket.CLOSED) {
      url.pathname = '/authorize';
      const socket = new WebSocket(url, 'cod2.auth.v1');
      this.authSocket = socket;
      socket.binaryType = 'arraybuffer';
      const first = bytes.slice();
      socket.onopen = () => {
        if (socket.protocol === 'cod2.auth.v1' && this.authSocket === socket) socket.send(first);
        else socket.close();
      };
      socket.onmessage = event => {
        if (socket === this.authSocket && event.data instanceof ArrayBuffer &&
            event.data.byteLength <= 65507 && this.incoming.length < 128) {
          const bytes = new Uint8Array(event.data);
          bytes.authorize = true;
          this.incoming.push(bytes);
        }
      };
    }
    return false;
  }

  send(bytes, authorize = false) {
    if (this.socket?.readyState !== WebSocket.OPEN || this.socket.bufferedAmount > 262144) return false;
    if (this.hosting) return false;
    // A threaded Wasm heap is shared. WebSocket.send only accepts ordinary
    // ArrayBuffer views, so copy just this datagram before handing it off.
    if (typeof SharedArrayBuffer !== 'undefined' && bytes.buffer instanceof SharedArrayBuffer)
      bytes = bytes.slice();
    if (authorize) return this.sendAuthorization(bytes);
    this.socket.send(bytes);
    return true;
  }

  close() {
    if (this.authSocket) this.authSocket.close();
    this.authSocket = null;
    if (this.socket) this.socket.close();
    this.socket = null;
    this.incoming.length = 0;
  }
}
