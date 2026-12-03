/* One WebSocket frame carries one UDP datagram. The relay selects the server. */
class CoD2GameTransport {
  constructor() {
    this.socket = null;
    this.incoming = [];
  }

  async connect(url, acceptLocalIdentity) {
    this.close();
    const local = acceptLocalIdentity && location.hostname === '127.0.0.1' && url.hostname === '127.0.0.1';
    const socket = new WebSocket(url, local ? ['cod2x.local.v1'] : []);
    this.socket = socket;
    socket.binaryType = 'arraybuffer';
    socket.onmessage = event => {
      if (socket !== this.socket || !(event.data instanceof ArrayBuffer)) return;
      if (event.data.byteLength > 65507) return;
      if (this.incoming.length >= 128) this.incoming.shift();
      this.incoming.push(new Uint8Array(event.data));
    };
    await new Promise((resolve, reject) => {
      const timeout = setTimeout(() => socket.close(), 8000);
      socket.onopen = () => {
        if (socket.protocol === 'cod2x.local.v1') {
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
        } else {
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
  }

  send(bytes) {
    if (this.socket?.readyState !== WebSocket.OPEN || this.socket.bufferedAmount > 262144) return false;
    this.socket.send(bytes);
    return true;
  }

  close() {
    if (this.socket) this.socket.close();
    this.socket = null;
    this.incoming.length = 0;
  }
}
