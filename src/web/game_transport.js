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

  // How long the relay keeps a player's port on a server after the line broke, a little longer than this.
  static returnTime = 28000;
  // A server sends many times a second. After this silence the relay is asked whether it is still there.
  static quiet = 2500;

  // The word that brings this page back to its place on a server. The page keeps it for a game that runs on its own
  // thread.
  get place() { return this.word ?? null; }
  set place(word) {
    this.word = word;
    this.onPlace?.(word || '');
  }

  // The page is left. A browser can keep it as it is, with its connection open and its game stopped, and the player
  // would stand on the server.
  leavePlace(word = this.place) {
    if (!word || !this.routeURL) return;
    const url = new URL(this.routeURL);
    url.protocol = url.protocol === 'wss:' ? 'https:' : 'http:';
    fetch(url, {method:'POST', body:'leave ' + word, keepalive:true, credentials:'omit', redirect:'error',
      referrerPolicy:'no-referrer'}).catch(() => {});
  }

  // Why the relay closed a route during a browser player's match. Any other
  // close is this side's own lost connection.
  static endings = {4000:'stopped', 4001:'match', 4002:'host'};
  // The game's thread passes the reason to the page as one number.
  get endState() {
    return -(1 + Object.values(CoD2GameTransport.endings).indexOf(this.ending));
  }

  routeState(id, state) {
    const route = this.workerRoute;
    if (route?.id !== id) return;
    if (state <= 0) this.ending = Object.values(CoD2GameTransport.endings)[-1 - state] || 'offline';
    route.ready = state > 0;
    route.files = state === 2;
    if (!route.ready) this.onDisconnect?.();
    this.sendEarlyAuthorization(route.ready);
  }

  get suspended() { return this.paused; }

  set suspended(value) {
    if (this.paused === value) return;
    this.paused = value;
    const route = this.workerRoute;
    if (route) route.control(route.id, value ? 1 : 0);
  }

  // Whether the relay can take this player to one server, by address or name.
  // It resolves a name and asks a server on no list before it answers. The
  // address travels in the body, so no link, address bar or log keeps it.
  async findServer(server) {
    if (!this.routeURL) throw Error('This game has no multiplayer relay configured.');
    const url = new URL('/servers', this.routeURL);
    url.protocol = url.protocol === 'wss:' ? 'https:' : 'http:';
    const ask = options => fetch(url, {cache:'no-store', credentials:'omit', redirect:'error',
      referrerPolicy:'no-referrer', signal:AbortSignal.timeout(10000), ...options});
    try {
      const response = await ask({method:'POST', body:server});
      const {result, address} = response.ok ? await response.json() : {};
      const peer = CoD2GameTransport.peerFor(address);
      if (['listed', 'answered'].includes(result) ? peer : typeof result === 'string') return {result, address, peer};
    } catch { /* A relay that knows only its directory refuses this. */ }
    const peer = CoD2GameTransport.peerFor(server);
    if (!peer) throw Error('Relay unavailable');
    url.searchParams.set('check', server);
    const response = await ask();
    if (!response.ok) throw Error('Relay unavailable');
    const reply = await response.json();
    // Earlier operators return their full directory even with a query. It may
    // be incomplete, so only a match says anything for certain.
    if (Array.isArray(reply)) {
      const [ip, port] = server.split(':');
      const matches = reply.filter(row => Array.isArray(row) && row[0] === ip);
      const listed = matches.some(row => row[1] === +port);
      return {result:listed ? 'listed' : matches.length ? 'port' : 'address', address:server, peer, partial:!listed};
    }
    if (!['listed', 'port', 'address'].includes(reply.result)) throw Error('Relay unavailable');
    return {result:reply.result, address:server, peer};
  }

  // Whether the key server answers a match of this site: 'silent' or 'answers'. Null for every other server, and
  // undefined when the relay could not be asked.
  async keyServer(address) {
    try {
      const url = new URL('/servers?keys', this.room ? location.origin : this.routeURL);
      url.protocol = url.protocol.replace(/^ws/, 'http');
      const response = await fetch(url, {method:'POST', body:address, cache:'no-store', credentials:'omit', redirect:'error',
        referrerPolicy:'no-referrer', signal:AbortSignal.timeout(8000)});
      if (response.status >= 500) return undefined;
      const {keyServer} = response.ok ? await response.json() : {};
      return ['silent', 'answers'].includes(keyServer) ? keyServer : null;
    } catch { return undefined; }
  }

  async checkJoin(address, refused) {
    if (!this.routeURL) throw Error('This game has no multiplayer relay configured.');
    let reply;
    try { reply = await this.findServer(address); }
    catch {
      if (refused) return; // A failed directory check says nothing about the game socket.
      throw Error('Could not check the server with the relay. Check your connection and try again.');
    }
    // A server that is slow to answer can still answer the game itself.
    if (['listed', 'answered', 'silent', 'busy'].includes(reply.result)) return;
    if (reply.result === 'full') {
      if (refused) return;
      throw Error('All places for players on this site are taken right now. Try again in a few minutes.');
    }
    const reason = reply.result === 'port' ? 'port' : 'address';
    if (refused) {
      // Never interrupt a running attempt unless the relay refuses it.
      if (!reply.partial) refused(reason);
      return;
    }
    throw Error(reason === 'port' ? 'This relay does not reach that port. Check the server port.'
      : 'This relay does not reach that server.');
  }

  static peerFor(address) {
    const [, ip, port] = /^(\d{1,3}(?:\.\d{1,3}){3}):([1-9]\d{0,4})$/.exec(address) || [];
    if (!ip || +port > 65535 || !ip.split('.').every(n => String(+n) === n && +n <= 255)) return null;
    return Uint8Array.of(...ip.split('.').map(Number), +port >> 8, +port & 255);
  }

  async refreshServers(ready, {launcher = false, since} = {}) {
    const generation = this.directoryGeneration = (this.directoryGeneration || 0) + 1;
    this.directoryReply = undefined;
    this.directoryDetails = undefined;
    this.directoryMark = this.directoryLeft = undefined;
    try {
      if (!this.routeURL) throw Error('No game relay configured');
      const url = new URL('/servers', this.routeURL);
      url.protocol = url.protocol === 'wss:' ? 'https:' : 'http:';
      url.searchParams.set('details', '1');
      // Status previews lack some of the native game's filter fields.
      if (launcher) url.searchParams.set('launcher', '1');
      // Only the rows that are new since then.
      if (since !== undefined) url.searchParams.set('since', since);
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
      // A relay that asks the servers for everybody says how many it still waits for: rows that are missing, and rows
      // that can still gain something. Other relays say nothing.
      const left = /^(\d+) (\d+)$/.exec(response.headers?.get('X-CoD2-Directory-Left') ?? '');
      const mark = Number(response.headers?.get('X-CoD2-Directory-Mark') ?? NaN);
      if (left && Number.isSafeInteger(mark)) {
        this.directoryLeft = {missing:+left[1], unfinished:+left[2]};
        this.directoryMark = mark;
      }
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
  askServer(timeout = 1000) {
    const packet = Uint8Array.from('\xff\xff\xff\xffgetstatus', c => c.charCodeAt(0));
    packet.peer = CoD2GameTransport.pagePeer;
    this.answer?.(null);
    return new Promise(resolve => {
      const answer = text => {
        clearTimeout(timer);
        if (this.answer === answer) this.answer = null;
        resolve(text);
      };
      const timer = setTimeout(() => answer(null), timeout);
      this.answer = answer;
      this.incoming.push(packet);
      this.onPacket?.();
    });
  }

  answerPage(bytes) {
    // The bytes can live in the game's shared memory.
    const text = String.fromCharCode(...bytes.slice(0, 8196));
    if (text.startsWith('\xff\xff\xff\xffstatusResponse\n')) this.answer?.(text.slice(4));
    return true;
  }

  sendAddressed(bytes, address) {
    if (CoD2GameTransport.pagePeer.every((value, i) => value === address[i])) return this.answerPage(bytes);
    if (this.workerHost || this.workerRoute) return false;
    if (this.hosting) return this.sendToPeer(bytes, address);
    if (!this.routeURL || !bytes.length || bytes.length > 2048) return false;
    const packet = new Uint8Array(6 + bytes.length);
    packet.set(address);
    packet.set(bytes, 6);
    if (this.routeReady && this.socket?.readyState === WebSocket.OPEN) {
      if (this.lineIsDead()) return false;
      if (this.socket.bufferedAmount > 8192) return false;
      this.socket.send(packet);
      return true;
    }
    // Only the original socket can carry the last packets of a match.
    if (this.suspended || this.returning || (this.socket && this.socket.readyState === WebSocket.CLOSING)) return false;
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

  get routeProtocols() {
    const protocols = ['cod2.route.files.v1', 'cod2.route.v1'];
    // export-begin: codx
    if (this.acceptIdentity && this.pageHost === '127.0.0.1' && this.routeURL.hostname === '127.0.0.1')
      protocols.unshift('cod2x.local.route.files.v1', 'cod2x.local.route.v1');
    // export-end
    return protocols;
  }

  // The relay's own words come as text. What a server or a player sends never does.
  heard(text) {
    let words;
    try { words = JSON.parse(text); } catch { return; }
    if (/^[0-9a-f]{32}$/.test(words?.place)) {
      this.place = words.place;
      this.onReturn?.();
    }
    if (this.room && Array.isArray(words?.offered)) this.onOffered?.(words.offered);
    if (this.room && typeof words?.send === 'string') this.sendFile(words.send, this.files?.get(words.file));
  }

  // The maps and mods of this page's own match, by name. The relay answers with those it passes on to players.
  offerFiles(files) {
    this.files = files;
    const answered = new Promise(resolve => { this.onOffered = resolve; });
    this.socket.send(JSON.stringify({files:Object.fromEntries([...files].map(([name, {size}]) => [name, size]))}));
    return answered;
  }

  // One of them for a player, over a connection of its own. The relay asks for each piece when this home's line has
  // room for it, so that the match goes on undisturbed.
  sendFile(ticket, file) {
    if (!file) return;
    const url = new URL('/match/send?' + new URLSearchParams({ticket}), location.origin), {ahead} = CoD2GameTransport;
    url.protocol = url.protocol === 'https:' ? 'wss:' : 'ws:';
    const socket = new WebSocket(url, ['cod2.send.v1']), room = this.socket;
    let at = 0, start = 0, held = new Uint8Array(), turn = Promise.resolve();
    const send = async size => {
      if (at + size > start + held.length) {
        start = at;
        held = new Uint8Array(await file.slice(at, at + Math.max(size, ahead)).arrayBuffer());
      }
      if (room !== this.socket) return socket.close();
      if (socket.readyState === WebSocket.OPEN) socket.send(held.subarray(at - start, at - start + size));
      at += size;
    };
    // A file that can't be read any more ends the connection, and the player takes it from the game itself.
    socket.onmessage = ({data}) => { turn = turn.then(() => send(+data)).catch(() => socket.close()); };
  }

  static ahead = 1 << 20;

  // A line can be gone for half a minute before the browser notices, and a server that loads a map is silent too. So
  // the relay is asked. The game sends all the time, and each packet looks here first.
  lineIsDead() {
    if (!this.place || this.returning) return false;
    const now = performance.now(), slept = now - this.checkedAt > 2000;
    this.checkedAt = now;
    // While the game loads a map nothing that arrives is read.
    if (slept) this.heardAt = now;
    if (now - this.heardAt < CoD2GameTransport.quiet) this.askedAt = 0;
    else if (!this.askedAt) {
      this.askedAt = now;
      this.socket.send('here');
    } else if (now - this.askedAt >= CoD2GameTransport.quiet) {
      this.askedAt = 0;
      this.comeBack();
      return true;
    }
    return false;
  }

  // The line broke while the player is on a server. The relay keeps the port the server knows, and the game waits as
  // it does for a server that is slow. The old connection is closed only when the new one is there: its farewell
  // would end the player's place.
  async comeBack() {
    const {place} = this, run = this.returning = {old:this.socket}, until = performance.now() + CoD2GameTransport.returnTime;
    const over = () => run !== this.returning || this.suspended;
    this.routeReady = false;
    this.incoming.length = 0;
    while (!over() && performance.now() < until) {
      const began = performance.now();
      try {
        const socket = await this.open(this.routeURL, this.routeProtocols, this.acceptIdentity, 3000);
        if (over() || socket !== this.socket) return socket.close();
        this.place = null;
        socket.send('return ' + place);
        const answer = await this.returned(socket);
        if (over()) return;
        if (answer) {
          this.returning = null;
          this.routeReady = true;
          run.old.close();
          return;
        }
        if (answer === false) break;
        this.place = place;
      } catch { /* The line can still be down. */ }
      if (!over()) await new Promise(resolve => setTimeout(resolve, Math.max(0, began + 1000 - performance.now())));
    }
    if (run !== this.returning) return;
    this.returning = this.place = null;
    run.old.close();
    this.onDisconnect?.();
  }

  // Whether the relay has the place: false when it is gone, null when the line broke again.
  returned(socket) {
    return new Promise(resolve => {
      const timer = setTimeout(() => done(null), 3000);
      const {onclose} = socket;
      const done = answer => {
        clearTimeout(timer);
        this.onReturn = null;
        resolve(answer);
      };
      this.onReturn = () => done(true);
      socket.onclose = event => {
        onclose(event);
        socket.onclose = onclose;
        done(event?.code === 1006 ? null : false);
      };
    });
  }

  ensureRoute() {
    if (this.suspended || this.workerRoute || this.returning) return Promise.reject(Error('Game connection is closing.'));
    if (this.routeReady && this.socket?.readyState === WebSocket.OPEN) return Promise.resolve();
    if (!this.openingRoute) {
      const protocols = this.routeProtocols;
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
        this.sendEarlyAuthorization(true);
      }).finally(() => {
        if (this.openingRoute !== opening) return;
        this.openingRoute = null;
        this.pendingRoute = [];
        this.sendEarlyAuthorization(false);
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

  // Opens a match for others on this site's relay. Resolves to its public
  // address and whether the match is listed.
  async hostRoom({edition = 'stock', listed = false} = {}) {
    if (this.suspended) throw Error('Game connection is closing.');
    const url = new URL('/match?' + new URLSearchParams({edition, listed:listed ? '1' : '0'}), location.origin);
    if (url.protocol !== 'https:') throw Error('Hosting for others requires HTTPS.');
    url.protocol = 'wss:';
    this.close();
    this.room = true;
    this.roomProblem = 'offline';
    const connected = this.open(url, ['cod2.host.v1']);
    const socket = this.socket;
    const onMessage = socket.onmessage, onOpen = socket.onopen, onClose = socket.onclose;
    let timer;
    try {
      const accepted = new Promise((resolve, reject) => {
        const refuse = () => reject(Error('Could not open this match.'));
        timer = setTimeout(refuse, 8000);
        socket.onopen = event => {
          onOpen(event);
          if (socket !== this.socket || socket.protocol !== 'cod2.host.v1') refuse();
        };
        socket.onclose = event => {
          // The relay's own codes for a person with too many matches and for no free port.
          if (socket === this.socket) this.roomProblem = {1008:'limit', 1013:'busy'}[event?.code] || 'offline';
          onClose(event);
          refuse();
        };
        socket.onmessage = ({data}) => {
          if (socket !== this.socket || typeof data !== 'string') return refuse();
          try {
            const {address, listed, files} = JSON.parse(data);
            if (!/^\d{1,3}(?:\.\d{1,3}){3}:[1-9]\d{0,4}$/.test(address) || +address.split(':')[1] > 65535 ||
                address.split(':')[0].split('.').some(n => String(+n) !== n || +n > 255)) return refuse();
            socket.onmessage = onMessage;
            // Where this match's players find its maps and mods, from a relay that passes them on.
            resolve({address, listed:listed === true,
              files:typeof files === 'string' && files.startsWith(location.origin + '/match/files/') ? files : ''});
          } catch { refuse(); }
        };
      });
      const [, match] = await Promise.all([connected, accepted]);
      if (this.socket !== socket || socket.readyState !== WebSocket.OPEN)
        throw Error('The match was closed.');
      return match;
    } catch (error) {
      if (this.socket === socket) this.close();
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

  async open(url, protocols, acceptLocalIdentity, patience = 8000) {
    const socket = new WebSocket(url, protocols);
    this.socket = socket;
    socket.binaryType = 'arraybuffer';
    socket.onmessage = event => {
      if (socket !== this.socket) return;
      this.heardAt = performance.now();
      if (typeof event.data === 'string') return this.heard(event.data);
      if (!(event.data instanceof ArrayBuffer)) return;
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
      const timeout = setTimeout(() => socket.close(), patience);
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
      socket.onclose = event => {
        clearTimeout(timeout);
        if (socket === this.socket && this.returning)
          this.ending = CoD2GameTransport.endings[event?.code] || 'offline';
        // 1006 is the browser's word for a line that broke without a farewell.
        else if (socket === this.socket && this.place && this.routeReady && !this.suspended && event?.code === 1006)
          this.comeBack();
        else if (socket === this.socket) {
          this.place = null;
          this.ending = CoD2GameTransport.endings[event?.code] || 'offline';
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
    // export-begin: codx
    // Only remap the two HTTPS archives from Cod2x_ZpamDirectURL. The game asks
    // for them itself, and a relay passes on only what the server named.
    if (this.acceptIdentity && typeof GameLaunch !== 'undefined' && GameLaunch.proxyZpam &&
        location.protocol === 'https:' &&
        /^https:\/\/cod2x\.me\/zpam\/main\/zpam(?:_maps_v)?[0-9]+\.iwd$/i.test(url))
      return location.origin + new URL(url).pathname;
    // export-end
    if (!(this.workerRoute?.files || this.socket?.protocol.endsWith('.files.v1'))) {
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

  // The game shows its key as the first thing in a join and not again before
  // it is let in or gives up, and that comes before the relay's connection.
  sendEarlyAuthorization(connected) {
    const bytes = this.earlyAuthorization;
    this.earlyAuthorization = null;
    if (connected && bytes) this.sendAuthorization(bytes);
    bytes?.fill(0);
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
        first.fill(0);
      };
      socket.onclose = () => first.fill(0);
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
    if (authorize && this.routeURL && !this.suspended && !this.connected) {
      this.earlyAuthorization?.fill(0);
      this.earlyAuthorization = bytes.slice();
      return true;
    }
    if (this.workerRoute) {
      if (!authorize || !this.workerRoute.ready) return false;
    } else if (this.socket?.readyState !== WebSocket.OPEN || this.socket.bufferedAmount > 262144) return false;
    if (this.hosting) {
      // A match on this site's relay gets the key server's replies on its
      // own socket, from an address no player can have.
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
    this.returning?.old.close();
    this.place = this.returning = null;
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
    this.sendEarlyAuthorization(false);
    this.closeAuthorization();
    // A host says why its match ends, so the relay can tell the players.
    if (code) this.socket?.close(code);
    else this.socket?.close();
    this.socket = null;
    this.incoming.length = 0;
    this.answer?.(null);
  }
};
