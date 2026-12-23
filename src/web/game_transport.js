/* Addressed game and host frames carry the IPv4 address, network-order port and UDP payload. */
globalThis.CoD2GameTransport ??= class CoD2GameTransport {
  constructor() {
    this.socket = null;
    this.suspended = false;
    this.authSocket = null;
    this.incoming = [];
  }

  // The page asks the server in this tab from an address that no packet from
  // outside can carry. It is reserved, and never leaves this page.
  static pagePeer = Uint8Array.of(192, 0, 2, 3, 0, 1);

  // The verified worker script runs from a blob URL with the page's origin.
  get pageHost() {
    return location.protocol === 'blob:' ? new URL(location.origin).hostname : location.hostname;
  }

  configureRuntime(endpoint, runtime) {
    this.configure(endpoint, runtime._cod2_set_local_identity &&
      (value => runtime.ccall('cod2_set_local_identity', 'number', ['string'], [value])));
  }

  configure(endpoint, acceptIdentity) {
    if (!endpoint) return;
    const url = new URL(endpoint, location.href);
    if (url.protocol === 'http:') url.protocol = 'ws:';
    if (url.protocol === 'https:') url.protocol = 'wss:';
    if (!['ws:', 'wss:'].includes(url.protocol) || url.hostname !== this.pageHost ||
        url.username || url.password) throw Error('Invalid game relay endpoint');
    this.routeURL = new URL('/route', url);
    this.acceptIdentity = acceptIdentity;
  }

  // The page keeps lifecycle and file routing information only. Each handoff
  // has its own id so a delayed close cannot disconnect the next match.
  delegateRoute(control) {
    if (this.suspended || this.socket || this.workerHost || this.workerRoute || !this.routeURL) return 0;
    const id = this.routeGeneration = (this.routeGeneration || 0) + 1;
    this.workerRoute = {id, control, ready:false, files:false, url:this.routeURL.href};
    return id;
  }

  routeState(id, state) {
    const route = this.workerRoute;
    if (route?.id !== id) return;
    route.ready = state > 0;
    route.files = state === 2;
    if (!route.ready) this.onDisconnect?.();
  }

  get suspended() { return this.paused; }

  set suspended(value) {
    if (this.paused === value) return;
    this.paused = value;
    const route = this.workerRoute;
    if (route) route.control(route.id, value ? 1 : 0);
  }

  async checkJoin(address, refused) {
    if (this.room) {
      if (this.connected && this.roomAddress && address === this.roomAddress) return;
      if (refused) return refused('address');
      throw Error('This room is unavailable. Ask for a new invitation.');
    }
    if (!this.routeURL) throw Error('This game has no multiplayer relay configured.');
    const url = new URL('/servers', this.routeURL);
    url.protocol = url.protocol === 'wss:' ? 'https:' : 'http:';
    url.searchParams.set('check', address);
    let result;
    try {
      const response = await fetch(url, {cache:'no-store', credentials:'omit', redirect:'error',
        referrerPolicy:'no-referrer', signal:AbortSignal.timeout(8000)});
      if (!response.ok) throw Error();
      const reply = await response.json();
      // Earlier operators return their full directory even with a query.
      if (Array.isArray(reply)) {
        // A legacy list may be incomplete. Never interrupt a running
        // connection attempt unless the relay explicitly refuses it.
        if (refused) return;
        const [ip, port] = address.split(':');
        const matches = reply.filter(row => Array.isArray(row) && row[0] === ip);
        result = matches.some(row => row[1] === +port) ? 'listed' : matches.length ? 'port' : 'address';
      } else result = reply.result;
      if (!['listed', 'port', 'address'].includes(result)) throw Error();
    } catch {
      if (refused) return; // A failed directory check says nothing about the game socket.
      throw Error('Could not check the server with the relay. Check your connection and try again.');
    }
    if (refused) {
      if (result !== 'listed') refused(result);
      return;
    }
    if (result === 'port') throw Error('This relay does not list that port. Check the server port.');
    if (result === 'address') throw Error('This server is not on the list this relay can reach.');
  }

  async refreshServers(ready, {launcher = false} = {}) {
    const generation = this.directoryGeneration = (this.directoryGeneration || 0) + 1;
    this.directoryReply = undefined;
    this.directoryDetails = undefined;
    if (this.room) {
      // Only a live guest has a server to query. Never send a private
      // address or an invitation to the public directory.
      this.directoryReply = this.connected && this.roomPeer ? this.roomPeer.slice() : null;
      ready();
      return;
    }
    try {
      if (!this.routeURL) throw Error('No game relay configured');
      const url = new URL('/servers', this.routeURL);
      url.protocol = url.protocol === 'wss:' ? 'https:' : 'http:';
      url.searchParams.set('details', '1');
      // Status previews lack some of the native game's filter fields.
      if (launcher) url.searchParams.set('launcher', '1');
      const started = Date.now();
      let relayMs;
      const [response] = await Promise.all([
        fetch(url, {cache:'no-store', signal:AbortSignal.timeout(8000)}).then(reply => {
          relayMs = Math.max(0, Date.now() - started);
          // Older relays report no processing time. Keep their round-trip
          // estimate if the reported duration cannot fit this request.
          const preparation = Number(reply.headers?.get('X-CoD2-Directory-Ms'));
          if (Number.isInteger(preparation) && preparation > 0 && preparation <= relayMs)
            relayMs -= preparation;
          return reply;
        }), this.ensureRoute()
      ]);
      if (!response.ok) throw Error('Server list unavailable');
      const rows = await response.json();
      if (!Array.isArray(rows) || rows.length > 20000) throw Error('Invalid server list');
      if (generation !== this.directoryGeneration) return;
      const addresses = [], details = [];
      for (const row of rows) {
        if (!Array.isArray(row) || (row.length !== 2 && row.length !== 4)) continue;
        const [ip, port, ping, info] = row;
        const octets = typeof ip === 'string' ? ip.split('.') : [];
        if (octets.length === 4 && octets.every(n => /^\d{1,3}$/.test(n) && Number(n) <= 255) &&
            Number.isInteger(port) && port > 0 && port <= 65535) {
          const index = addresses.length / 6;
          addresses.push(...octets.map(Number), port >> 8, port & 255);
          if (!Number.isInteger(ping) || ping < 1 || ping > 3000 || typeof info !== 'string' ||
              info.length >= 1024 || !/^\\[^\x00-\x1f\x7f\u0100-\uffff]+$/.test(info) ||
              details.length + info.length + 5 > 1024 * 1024) continue;
          // Entry index, ping and zero-terminated original bytes, all validated
          // before the game thread imports the fields. Cold rows ping normally.
          const ms = Math.min(32767, ping + relayMs);
          details.push(index & 255, index >> 8, ms & 255, ms >> 8);
          for (let i=0; i<info.length; ++i) details.push(info.charCodeAt(i));
          details.push(0);
        }
      }
      this.directoryReply = Uint8Array.from(addresses);
      this.directoryDetails = Uint8Array.from(details);
    } catch (error) {
      if (generation !== this.directoryGeneration) return;
      this.directoryReply = null;
    }
    ready();
  }

  readDirectory(heap, block, capacity, limit) {
    const result = this.directoryReply, details = this.directoryDetails;
    if (result === undefined) return -2;
    this.directoryReply = this.directoryDetails = undefined;
    if (result === null || result.length > capacity) return -1;
    const size = details && details.length <= limit ? details.length : 0;
    new DataView(heap.buffer).setUint32(block, size, true);
    heap.set(result, block + 4);
    if (size) heap.set(details, block + 4 + result.length);
    return result.length;
  }

  // One question at a time for each kind of answer. A stopped server says nothing.
  askServer(command, timeout = 1000) {
    const packet = Uint8Array.from('\xff\xff\xff\xff' + command, c => c.charCodeAt(0));
    packet.peer = CoD2GameTransport.pagePeer;
    const kind = command.startsWith('rcon ') ? 'print' : 'statusResponse';
    this.answers ??= new Map();
    this.answers.get(kind)?.(null);
    return new Promise(resolve => {
      const answer = text => {
        clearTimeout(timer);
        if (this.answers.get(kind) === answer) this.answers.delete(kind);
        resolve(text);
      };
      const timer = setTimeout(() => answer(null), timeout);
      this.answers.set(kind, answer);
      this.incoming.push(packet);
      this.onPacket?.();
    });
  }

  answerPage(bytes) {
    // The bytes can live in the game's shared memory.
    const text = String.fromCharCode(...bytes.slice(0, 8196));
    const kind = /^\xff{4}(\w+)\n/.exec(text)?.[1];
    this.answers?.get(kind)?.(text.slice(4));
    return true;
  }

  sendAddressed(bytes, address) {
    if (CoD2GameTransport.pagePeer.every((value, i) => value === address[i])) return this.answerPage(bytes);
    if (this.workerHost || this.workerRoute) return false;
    if (this.hosting) return this.sendToPeer(bytes, address);
    if (this.room && (!this.roomPeer || !this.roomPeer.every((value,i) => value === address[i]))) return false;
    if (!this.routeURL || !bytes.length || bytes.length > 2048) return false;
    const packet = new Uint8Array(6 + bytes.length);
    packet.set(address);
    packet.set(bytes, 6);
    if (this.routeReady && this.socket?.readyState === WebSocket.OPEN) {
      if (this.socket.bufferedAmount > 8192) return false;
      this.socket.send(packet);
      return true;
    }
    if (this.room) return false;
    // Only the original socket can carry the last packets of a match.
    if (this.suspended || (this.socket && this.socket.readyState === WebSocket.CLOSING)) return false;
    this.ensureRoute().catch(() => {});
    if (this.pendingRoute.length >= 32) {
      // The relay allows 32 queries in a burst. Only a join can displace
      // a server browser query, and only while the route is opening.
      const isQuery = (frame, command) => {
        const name = '\xff\xff\xff\xff' + command;
        const prefix = String.fromCharCode(...frame.subarray(6, 6 + name.length + 1));
        return prefix === name || prefix === name + ' ';
      };
      if (!isQuery(packet, 'getchallenge')) return false;
      const ping = this.pendingRoute.findLastIndex(p => isQuery(p, 'getinfo') || isQuery(p, 'getstatus'));
      if (ping < 0) return false;
      this.pendingRoute.splice(ping, 1);
    }
    this.pendingRoute.push(packet);
    return true;
  }

  ensureRoute() {
    if (this.suspended || this.workerRoute) return Promise.reject(Error('Game connection is closing.'));
    if (this.routeReady && this.socket?.readyState === WebSocket.OPEN) return Promise.resolve();
    if (this.room) return Promise.reject(Error('The room is closed.'));
    if (!this.openingRoute) {
      const protocols = ['cod2.route.files.v1', 'cod2.route.v1'];
      // export-begin: codx
      if (this.acceptIdentity && this.pageHost === '127.0.0.1' && this.routeURL.hostname === '127.0.0.1')
        protocols.unshift('cod2x.local.route.files.v1', 'cod2x.local.route.v1');
      // export-end
      this.pendingRoute = [];
      const opening = this.open(this.routeURL, protocols, this.acceptIdentity).then(socket => {
        if (this.openingRoute !== opening || socket !== this.socket) return;
        if (!protocols.includes(socket.protocol)) {
          socket.close();
          throw Error('Addressed game transport required.');
        }
        this.routeReady = true;
        this.onRouteOpen?.(socket.protocol.endsWith('.files.v1'));
        for (const p of this.pendingRoute) socket.send(p);
      }).finally(() => {
        if (this.openingRoute === opening) { this.openingRoute = null; this.pendingRoute = []; }
      });
      this.openingRoute = opening;
    }
    return this.openingRoute;
  }

  async connect(url, acceptLocalIdentity) {
    if (this.suspended) throw Error('Game connection is closing.');
    this.close();
    // export-begin: codx
    const local = acceptLocalIdentity && location.hostname === '127.0.0.1' && url.hostname === '127.0.0.1';
    const protocols = local ? ['cod2x.local.files.v1', 'cod2x.local.v1'] : [];
    // export-else
    //| const protocols = [];
    // export-end
    const opening = this.open(url, [...protocols, 'cod2.files.v1', 'cod2.game.v1'], acceptLocalIdentity);
    const socket = this.socket;
    try {
      await opening;
    } catch (error) {
      // The first generation of stock relays accepts only a bare WebSocket.
      if (this.suspended || !socket || socket !== this.socket || socket.protocol) throw error;
      this.close();
      await this.open(url, [], acceptLocalIdentity);
    }
  }

  // Why the relay closed a room, in terms the pages can explain. Only the
  // relay's own codes count. Anything else is this side's lost connection.
  static roomEnding(code, opened) {
    if (!opened) return {1008:'ended', 1013:'full'}[code] || 'offline';
    return {1000:'stopped', 4001:'match', 1001:'host'}[code] || 'offline';
  }

  // Resolves to the invitation, the public address and whether the match is listed.
  async hostRoom({edition = 'stock', listed = false} = {}) {
    return this.openRoom(null, new URLSearchParams({edition, listed:listed ? '1' : '0'}));
  }

  static peerFor(address) {
    const [, ip, port] = /^(\d{1,3}(?:\.\d{1,3}){3}):([1-9]\d{0,4})$/.exec(address) || [];
    if (!ip || +port > 65535 || !ip.split('.').every(n => String(+n) === n && +n <= 255)) return null;
    return Uint8Array.of(...ip.split('.').map(Number), +port >> 8, +port & 255);
  }

  async joinRoom(invitation) {
    if (typeof invitation !== 'string' || !/^[0-9a-f]{32}$/.test(invitation))
      throw Error('Invalid invitation.');
    return this.openRoom(invitation);
  }

  async openRoom(invitation, options = '') {
    if (this.suspended) throw Error('Game connection is closing.');
    const hosting = invitation === null;
    const url = new URL(hosting ? '/match?' + options : '/join', location.origin);
    if (url.protocol !== 'https:') throw Error('Private matches require HTTPS.');
    url.protocol = 'wss:';
    this.close();
    this.room = true;
    this.roomEnd = undefined;
    const protocol = hosting ? 'cod2.host.v1' : 'cod2.route.v1';
    const connected = this.open(url, [protocol]);
    const socket = this.socket;
    const onMessage = socket.onmessage, onOpen = socket.onopen, onClose = socket.onclose;
    let timer, opened = false;
    try {
      const accepted = new Promise((resolve, reject) => {
        const refuse = () => reject(Error('Could not open this room. Ask for a new invitation.'));
        timer = setTimeout(refuse, 8000);
        socket.onopen = event => {
          onOpen(event);
          if (socket !== this.socket || socket.protocol !== protocol) return refuse();
          if (!hosting) socket.send(invitation);
        };
        socket.onclose = event => {
          if (socket === this.socket) this.roomEnd = CoD2GameTransport.roomEnding(event?.code, opened);
          onClose(event);
          refuse();
        };
        socket.onmessage = ({data}) => {
          if (socket !== this.socket || typeof data !== 'string') return refuse();
          let result = data;
          if (hosting) {
            try {
              const {invite, address, listed} = JSON.parse(data);
              if (!/^[0-9a-f]{32}$/.test(invite) || !CoD2GameTransport.peerFor(address)) return refuse();
              result = {invite, address, listed:listed === true};
            } catch { return refuse(); }
          } else {
            const peer = CoD2GameTransport.peerFor(data);
            if (!peer) return refuse();
            this.roomAddress = data;
            this.roomPeer = peer;
            this.routeReady = true;
          }
          opened = true;
          socket.onmessage = onMessage;
          resolve(result);
        };
      });
      const [, result] = await Promise.all([connected, accepted]);
      if (this.socket !== socket || socket.readyState !== WebSocket.OPEN)
        throw Error('The room was closed.');
      return result;
    } catch (error) {
      if (this.socket === socket) {
        this.roomEnd ??= 'offline';
        this.close();
      }
      throw error;
    } finally {
      clearTimeout(timer);
    }
  }

  // An idle host sends nothing, so a connection that died while the computer
  // slept would look open. The relay drops this frame. A dead socket closes.
  probeRoom() {
    if (this.room && this.hosting && this.socket.readyState === WebSocket.OPEN) this.socket.send(new Uint8Array(7));
  }

  async host(url) {
    if (this.suspended) throw Error('Game connection is closing.');
    this.close();
    if (this.pageHost !== '127.0.0.1' || url.hostname !== '127.0.0.1')
      throw new Error('Hosting requires a relay on this computer.');
    const socket = await this.open(url, ['cod2.host.v1']);
    if (socket !== this.socket) throw new Error('Hosting was interrupted.');
    if (socket.protocol !== 'cod2.host.v1') {
      this.close();
      throw new Error('This relay does not support hosting.');
    }
  }

  get hosting() {
    return this.workerHost?.ready || this.socket?.protocol === 'cod2.host.v1';
  }

  get connected() {
    return this.workerRoute?.ready || this.workerHost?.ready || this.socket?.readyState === WebSocket.OPEN;
  }

  readDatagram(heap, out, capacity, ip, port) {
    while (this.incoming.length) {
      const packet = this.incoming.shift();
      if (!packet.length || packet.length > capacity) continue;
      if (packet.peer) {
        heap.set(packet.peer.subarray(0, 4), ip);
        heap.set(packet.peer.subarray(4, 6), port);
      } else {
        if (!packet.authorize) continue;
        heap.set([192, 0, 2, 2], ip);
        heap[port] = 20700 >> 8;
        heap[port + 1] = 20700 & 255;
      }
      heap.set(packet, out);
      if (this.incoming.length) this.onPacket?.();
      return packet.length;
    }
    return 0;
  }

  sendDatagram(heap, data, length, ip, port) {
    const address = new Uint8Array(6);
    address.set(heap.subarray(ip, ip + 4));
    address.set(heap.subarray(port, port + 2), 4);
    return this.sendAddressed(heap.subarray(data, data + length), address);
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
      if (this.hosting || socket.protocol.includes('.route.')) {
        if (packet.length < 7 || packet.length > 65513) return;
        const payload = packet.subarray(6);
        payload.peer = packet.subarray(0, 6);
        // Nobody outside may speak as this page.
        if (CoD2GameTransport.pagePeer.every((value, i) => value === payload.peer[i])) return;
        packet = payload;
      } else if (packet.length > 65507) return;
      if (this.incoming.length >= 128) this.incoming.shift();
      this.incoming.push(packet);
      this.onPacket?.();
    };
    await new Promise((resolve, reject) => {
      const timeout = setTimeout(() => socket.close(), 8000);
      socket.onopen = () => {
        // export-begin: codx
        if (socket.protocol.startsWith('cod2x.local.')) {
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
        if (socket === this.socket) {
          this.routeReady = false;
          this.incoming.length = 0;
          this.onDisconnect?.();
        }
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
    if (!(this.workerRoute?.files || this.socket?.protocol.endsWith('.files.v1'))) {
      // export-begin: codx
      // Only remap the two HTTPS archives from Cod2x_ZpamDirectURL.
      if (this.acceptIdentity && typeof GameLaunch !== 'undefined' && GameLaunch.proxyZpam &&
          location.protocol === 'https:' &&
          /^https:\/\/cod2x\.me\/zpam\/main\/zpam(?:_maps_v)?[0-9]+\.iwd$/i.test(url))
        return location.origin + new URL(url).pathname;
      // export-end
      // Mixed content cannot be fetched from the HTTPS game. The site
      // serves only fixed mirror directories. Keep query strings and credentials out of this route.
      if (typeof GameLaunch !== 'undefined' && GameLaunch.httpMirrors && location.protocol === 'https:' &&
          /^http:\/\/[a-z0-9.-]+(?::[0-9]+)?\/[^?#\\]+[.]iwd$/i.test(url)) {
        let file;
        try { file = new URL(url); } catch { return url; }
        if (!/^(?:127[.]|localhost[.]?$|.*[.]localhost[.]?$)/.test(file.hostname))
          return location.origin + '/iwd/' + file.host + file.pathname;
      }
      return url;
    }
    const endpoint = new URL((this.workerRoute || this.socket).url);
    endpoint.protocol = endpoint.protocol === 'wss:' ? 'https:' : 'http:';
    endpoint.pathname = '/archive';
    endpoint.search = new URLSearchParams({ url });
    // export-begin: codx
    // Only the CoD2x runtime exports the local identity callback. The file
    // worker needs the downloader variant, never the identity itself.
    if (this.acceptIdentity && /^https:/i.test(url)) endpoint.searchParams.set('edition', 'cod2x');
    // export-end
    return endpoint.href;
  }

  closeAuthorization() {
    if (!this.authSocket) return;
    clearTimeout(this.authTimer);
    this.authSocket.close();
    this.authSocket = null;
  }

  writeAuthorization(bytes) {
    this.authSocket.send(bytes);
    // Keep retries on one socket. The next in-game refresh is minutes away,
    // so return the second relay slot while the game route stays open.
    clearTimeout(this.authTimer);
    this.authTimer = setTimeout(() => this.closeAuthorization(), 15000);
  }

  sendAuthorization(bytes) {
    if (this.suspended) return false;
    const url = new URL((this.workerRoute || this.socket).url);
    const local = location.hostname === '127.0.0.1' && url.hostname === '127.0.0.1';
    if (!local && (location.protocol !== 'https:' || url.protocol !== 'wss:' || location.hostname !== url.hostname))
      return false;
    if (this.authSocket?.readyState === WebSocket.OPEN) {
      this.writeAuthorization(bytes);
      return true;
    }
    if (!this.authSocket || this.authSocket.readyState === WebSocket.CLOSED) {
      url.pathname = '/authorize';
      const socket = new WebSocket(url, 'cod2.auth.v1');
      clearTimeout(this.authTimer);
      this.authSocket = socket;
      socket.binaryType = 'arraybuffer';
      const first = bytes.slice();
      socket.onopen = () => {
        socket.onopen = null;
        if (socket.protocol === 'cod2.auth.v1' && this.authSocket === socket) this.writeAuthorization(first);
        else socket.close();
      };
      socket.onmessage = event => {
        if (socket === this.authSocket && event.data instanceof ArrayBuffer &&
            event.data.byteLength <= 65507 && this.incoming.length < 128) {
          const bytes = new Uint8Array(event.data);
          bytes.authorize = true;
          this.incoming.push(bytes);
          this.onPacket?.();
        }
      };
    }
    return false;
  }

  send(bytes, authorize = false) {
    if (this.workerRoute) {
      if (!authorize || !this.workerRoute.ready) return false;
    } else if (this.socket?.readyState !== WebSocket.OPEN || this.socket.bufferedAmount > 262144) return false;
    if (this.hosting) {
      // The room host receives replies on its game socket. Keep the
      // operator relay's authorization endpoint separate from guest peers.
      if (!this.room || !authorize) return false;
      return this.sendToPeer(bytes, Uint8Array.of(192, 0, 2, 2, 20700 >> 8, 20700 & 255));
    }
    // A threaded Wasm heap is shared. WebSocket.send only accepts ordinary
    // ArrayBuffer views, so copy just this datagram before handing it off.
    if (typeof SharedArrayBuffer !== 'undefined' && bytes.buffer instanceof SharedArrayBuffer)
      bytes = bytes.slice();
    if (authorize) return this.sendAuthorization(bytes);
    this.socket.send(bytes);
    return true;
  }

  close(code) {
    this.room = false;
    this.roomAddress = this.roomPeer = undefined;
    if (this.workerRoute) {
      this.workerRoute.control(this.workerRoute.id, -1);
      this.workerRoute = null;
    }
    if (this.workerHost) {
      this.workerHost.stop();
      this.workerHost = null;
    }
    this.directoryReply = undefined;
    this.directoryDetails = undefined;
    this.directoryGeneration = (this.directoryGeneration || 0) + 1;
    this.routeReady = false;
    this.openingRoute = null;
    this.pendingRoute = [];
    this.closeAuthorization();
    // A room's host says why it ends, so the relay can tell the guests.
    if (code) this.socket?.close(code);
    else this.socket?.close();
    this.socket = null;
    this.incoming.length = 0;
    for (const answer of [...this.answers?.values() || []]) answer(null);
  }
};
