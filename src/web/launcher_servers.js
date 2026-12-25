/* The launcher uses the game's addressed relay and the same public directory.
 * Refresh, a join link or a typed address opens a route. A server on no list must
 * answer the relay first, and every server must echo our challenge before Join. */
class LauncherServers {
  constructor(transport, extended, changed) {
    this.transport = transport;
    this.extended = extended;
    this.changed = changed;
    this.servers = new Map();
    // An address from the directory has no known edition, ping or player
    // count. Keep it out of the server records used for joining.
    this.unresolved = new Map();
    this.waiting = new Map();
    this.followups = new Set();
    this.unanswered = new Set();
    // Servers that are asked on their own for the row the player looks at.
    this.looking = new Set();
    this.asking = 0;
    transport.onPacket = () => {
      while (transport.incoming.length) this.receive(transport.incoming.shift());
    };
    transport.onDisconnect = () => this.lose('Relay disconnected. Refresh to try again.');
  }

  end() {
    this.run = null;
    this.linked = false;
    this.finish = null;
    this.askFirst = null;
    this.shared = this.following = false;
    clearTimeout(this.pollTimer);
    this.looking.clear();
    this.unresolved.clear();
    this.preferred = null;
    this.first = [];
    clearTimeout(this.timer);
    this.timer = null;
    this.followups.clear();
    this.statusReady = false;
    this.infoDelay = 250;
    for (const query of this.waiting.values()) {
      clearTimeout(query.timeout);
      clearTimeout(query.retry);
      for (const answer of query.asked || []) answer(null);
    }
    this.transport.close();
    this.waiting.clear();
    this.asking = 0;
  }

  stop(message = '', keepRows = false) {
    this.end();
    this.unanswered.clear();
    // Preserve the visible list while resolving the relay.
    if (keepRows) this.age();
    else this.servers.clear();
    this.changed(message);
  }

  // No previous reply may enable Join or supply a player roster. Its row is
  // `kept`: worth showing until the server answers again.
  age() {
    for (const [address, server] of this.servers) {
      if (!server.pending) this.servers.set(address, {...server, pending:true, kept:true, relayed:false, roster:null});
    }
  }

  // End a refresh where it is. Servers that answered can be joined, and a
  // server that wasn't reached keeps the row it had. One that never answered
  // is not on the list.
  halt(message) {
    this.end();
    this.dropUnanswered();
    this.changed(message);
  }

  dropUnanswered() {
    for (const [address, server] of this.servers) if (server.pending && !server.kept) this.servers.delete(address);
  }

  // The relay is gone. The list stays to look at, unless it was a link's own server.
  lose(message) {
    if (this.linked) return this.stop(message);
    this.end();
    this.unanswered.clear();
    this.age();
    this.dropUnanswered();
    this.changed(message);
  }

  // The list as a later visit shows it until the next refresh: each server's
  // reply in the game's own format, without its players.
  saved() {
    return [...this.servers.values()].filter(server => !server.pending).map(server => {
      const info = Object.entries({
        protocol:server.protocol, hostname:server.displayName || server.name,
        mapname:server.map, gametype:server.mode, fs_game:server.mod,
        shortversion:server.extended === null ? '' : server.extended ? '1.4' : '1.3',
        clients:server.players ?? '', sv_maxclients:server.capacity ?? '',
        pswrd:+server.locked, sv_punkbuster:+server.punkbuster,
      }).filter(([, value]) => value !== '').map(([key, value]) => `\\${key}\\${value}`).join('');
      return {address:server.address, ping:server.ping, info};
    });
  }

  // Show such a list again and ask nobody. It goes through the same checks as
  // a reply, and like any older row it can't be joined before a fresh one.
  recall(list) {
    for (const {address, ping, info} of list) {
      const [, ip, port] = /^([\d.]{7,15}):(\d{1,5})$/.exec(address) ?? [];
      const bytes = Uint8Array.of(...(ip ?? '').split('.').map(Number), port >> 8, port & 255);
      if (!+port || bytes.length !== 6 || this.address(bytes) !== address || !(ping >= 0 && ping <= 32767)) continue;
      const row = this.row(address, {info:this.fields(info), ping:Math.round(ping)}, true);
      if (row) this.servers.set(address, {...row, kept:true, checkingEdition:false, claims:undefined});
    }
  }

  // The relay asks the servers once for everybody who looks at the list. Its rows are as good as a reply to this page,
  // but without the players' names, and Join asks the server itself first.
  prioritize(address, automatic = false) {
    const row = this.servers.get(address);
    if (row?.relayed ? this.run || !automatic : this.shared && (row?.pending || this.unresolved.has(address)))
      return void this.look(address);
    this.preferred = (this.unresolved.has(address) || this.servers.get(address)?.pending) && !this.waiting.has(address) ? address : null;
  }

  preferList(addresses) {
    // Only the order changes. The relay still supplies every peer.
    this.first = [...new Set(addresses)].reverse();
    if (this.following) this.askFirst?.();
  }

  async look(address) {
    if (this.looking.has(address) || this.waiting.has(address)) return;
    const [ip, port] = address.split(':');
    const peer = Uint8Array.of(...ip.split('.').map(Number), port >> 8, port & 255);
    this.looking.add(address);
    try {
      if (!this.run) this.transport.configure(this.endpoint);
      await this.transport.ensureRoute();
      if (this.looking.has(address) && !this.waiting.has(address)) this.askAlone(address, peer, true);
    } catch { /* The relay's row stays, without the players. */ }
    this.looking.delete(address);
    this.changed();
  }

  // Whether a reply of this server's own is on its way.
  asks(address) {
    return this.looking.has(address) || this.waiting.has(address);
  }

  *discoveryOrder(queue) {
    // After direct and saved choices, recheck one promising match per
    // edition, including one whose version is still unknown. Old replies
    // only affect the order. The normal live checks still decide Join.
    const closest = new Map();
    const unknown = [];
    for (const address of queue.keys()) {
      const row = this.servers.get(address);
      if (!row || row.locked || row.punkbuster ||
          !(row.players > 0 && row.players < row.capacity)) continue;
      if (row.extended === null) unknown.push(row);
      const best = closest.get(row.extended);
      if (!best || row.ping < best.ping) closest.set(row.extended, row);
    }
    for (const row of closest.values()) {
      // A player can select a row while this generator is suspended.
      if (queue.has(row.address)) yield row.address;
    }
    // Protocol 118 can mean either edition. Check the other occupied
    // previews before empty servers. A prior choice may have consumed
    // any of these addresses while the generator was suspended.
    for (const row of unknown.sort((a,b) => a.ping-b.ping)) {
      if (queue.has(row.address)) yield row.address;
    }
    yield* queue.keys();
  }

  // Ask one server by address or name, for a typed address and for one row's
  // own refresh. The list stays as it is and its checks go on beside this one.
  // Only `keep` puts a server on it that was not there.
  async ask(endpoint, text, keep = false) {
    let reply;
    try {
      this.transport.configure(endpoint);
      reply = await this.transport.findServer(text);
    } catch { return {result:'offline'}; }
    const {result, address, peer} = reply;
    if (result !== 'listed' && result !== 'answered') return {result, address};
    // The server has three seconds to answer. Opening the connection takes none of them.
    try { await this.transport.ensureRoute(); } catch { return {result:'offline'}; }
    const server = await new Promise(resolve => {
      let query = this.waiting.get(address);
      query ??= this.askAlone(address, peer, keep);
      (query.asked ??= []).push(resolve);
    });
    return {result:server ? 'ready' : 'silent', address, server};
  }

  askAlone(address, peer, keep) {
    const sendNext = () => {
      this.followups.delete(query);
      if (performance.now() < query.start + 3000) this.sendFollowUp(query);
    };
    const query = this.open(address, {peer, single:true, keep, done:() => this.finish?.(), sendNext});
    this.sendPair(query);
    this.retry(query);
    return query;
  }

  // A server that answered `ask` joins the list when the player joins it.
  keep(server) {
    this.servers.set(server.address, server);
    this.unresolved.delete(server.address);
    this.unanswered.delete(server.address);
  }

  open(address, options) {
    const query = {challenge:crypto.randomUUID().slice(0, 8), start:performance.now(), ...options};
    this.waiting.set(address, query);
    query.timeout = setTimeout(() => this.publish(address, query), 3000);
    return query;
  }

  sendPair(query) {
    query.infoStart = performance.now();
    this.send('getinfo', query.peer, query.challenge);
    this.send('getstatus', query.peer, query.challenge);
  }

  // A brief interruption can lose both requests together. Retry once within
  // the original deadline where only one server is asked.
  retry(query) {
    query.retry = setTimeout(() => {
      const now = performance.now();
      if (query.info || query.status || now >= query.start + 3000) return;
      query.retryStart = now;
      this.sendPair(query);
    }, 1000);
  }

  sendFollowUp(query) {
    if (query.command === 'getinfo') {
      if (query.infoStart == null && this.hasPrivateSlots(query)) this.followUp(query, 'getinfo', 1000);
      query.infoStart = performance.now();
    }
    this.send(query.command, query.peer, query.challenge);
  }

  // Saved servers can be on no list. The relay asks each one before the list does.
  async askSaved(run, saved, queue, sendNext, done) {
    const remaining = saved.values();
    const next = async () => {
      for (const address of remaining) {
        const {result, peer} = await this.transport.findServer(address).catch(() => ({}));
        if (run !== this.run) return;
        --this.asking;
        if (result === 'listed' || result === 'answered') {
          queue.set(address, peer);
          sendNext();
          continue;
        }
        this.unresolved.delete(address);
        this.servers.delete(address);
        if (result === 'silent') this.unanswered.add(address);
        this.changed();
        done();
      }
    };
    await Promise.all(Array.from({length:4}, next));
  }

  async refresh(endpoint, invite, first = [], saved = []) {
    this.stop('Refreshing…', !invite);
    this.linked = !!invite;
    this.preferList(first);
    const run = this.run = crypto.randomUUID();
    try {
      if (!endpoint) throw Error();
      this.endpoint = endpoint;
      this.transport.configure(endpoint);
      const addresses = new Map();
      let unlisted = [];
      if (invite) {
        // A link names one server. Neither the list nor any other server is asked.
        const {result, address, peer} = await this.transport.findServer(invite.address);
        if (run !== this.run) return;
        if (result !== 'listed' && result !== 'answered') {
          this.stop('This server could not be reached.');
          invite.failed?.(result);
          return;
        }
        invite = {...invite, address};
        addresses.set(address, peer);
      } else {
        await this.visible();
        if (run !== this.run) return;
        await this.transport.refreshServers(() => {}, {launcher:true});
        if (run !== this.run) return;
        this.shared = this.following = !!this.transport.directoryLeft;
        const bytes = this.transport.directoryReply;
        if (!bytes) throw Error();
        for (let i=0; i<bytes.length; i+=6) {
          const peer = bytes.slice(i,i+6);
          addresses.set(this.address(peer), peer);
        }
        unlisted = [...new Set(saved)].filter(address => !addresses.has(address)).slice(0, 40);
        this.asking = unlisted.length;
        // A recent public reply can populate a row immediately. It never
        // satisfies the challenge for a Join or a link.
        for (const address of this.servers.keys()) {
          if (!addresses.has(address) && !unlisted.includes(address)) this.servers.delete(address);
        }
        this.preview(bytes, this.transport.directoryDetails);
        for (const address of [...addresses.keys(), ...unlisted]) {
          if (!this.servers.has(address)) this.unresolved.set(address, {address, pending:true, unresolved:true});
        }
        this.changed();
      }
      // Each server has three seconds to answer. Opening the connection takes none of them.
      if (addresses.size) await this.transport.ensureRoute();
      if (run !== this.run) return;
      // What the relay asks is not asked again from here, but for the servers that matter most to this player.
      const queue = this.shared ? new Map(this.first.filter(address => addresses.has(address)).slice(-20)
        .map(address => [address, addresses.get(address)])) : addresses;
      const remaining = this.discoveryOrder(queue);
      const discover = () => {
        // Try the selected row, then saved rows and directory order.
        // Only queued peers can take a slot.
        let address = this.preferred;
        this.preferred = null;
        while (!queue.has(address) && this.first.length) address = this.first.pop();
        const statusFirst = this.statusReady && !invite && !queue.has(address);
        if (!queue.has(address)) address = remaining.next().value;
        // A saved server can answer the relay after everything else was sent.
        address ??= queue.keys().next().value;
        const peer = queue.get(address);
        queue.delete(address);
        const query = this.open(address, {peer, invite, done, sendNext});
        // Keep priority checks parallel. Once the directory is returning
        // full status replies, ordinary rows often need just that one packet.
        if (statusFirst) {
          this.followUp(query, 'getinfo', this.infoDelay);
          this.send('getstatus', peer, query.challenge);
        } else this.sendPair(query);
        if (invite) this.retry(query);
        return statusFirst ? 38 : 75;
      };
      // A single query takes half a discovery pair's slot. Existing rows
      // have a deadline, so finish them before starting another row.
      let available = 0;
      const sendNext = () => {
        if (run !== this.run || this.timer != null || (!queue.size && !this.followups.size)) return;
        const now = performance.now();
        if (now >= available) {
          const pending = this.followups.values().next().value;
          if (pending) {
            this.followups.delete(pending);
            // A suspended tab may wake up after the query deadline.
            if (now < pending.start + 3000) {
              available = now + 38;
              this.sendFollowUp(pending);
            }
          } else {
            available = now + discover();
          }
        }
        if (queue.size || this.followups.size) {
          this.timer = setTimeout(() => {
            this.timer = null;
            sendNext();
          }, Math.max(0, Math.ceil(available - now)));
        }
      };
      const done = this.finish = () => {
        // Each pending server has its own deadline. A complete reply can
        // finish the refresh immediately once every address has been sent.
        if (queue.size || this.waiting.size || this.asking || this.following) return;
        if (invite && !this.servers.size) {
          this.stop('The linked server did not send a compatible reply. Check the address and game version.');
          return;
        }
        this.changed(this.servers.size ? 'Updated at ' + new Date().toLocaleTimeString() : 'No compatible servers replied.');
      };
      const asked = new Set(queue.keys());
      this.askFirst = () => {
        for (const address of this.first) {
          if (asked.has(address) || !addresses.has(address) || this.asks(address) || asked.size >= 40) continue;
          asked.add(address);
          queue.set(address, addresses.get(address));
        }
        sendNext();
      };
      if (this.shared) this.follow(run, addresses, queue, sendNext, done);
      if (queue.size) sendNext();
      else if (!this.asking && !this.shared) this.changed('No servers are listed.');
      if (this.asking) await this.askSaved(run, unlisted, queue, sendNext, done);
    } catch {
      if (run === this.run) this.lose('Server list unavailable. Check the relay and refresh.');
    }
  }

  // Take the relay's rows as they come in, until it has asked every server.
  async follow(run, addresses, queue, sendNext, done) {
    let {directoryLeft:left, directoryMark:mark} = this.transport;
    for (let polls = 0;; ++polls) {
      if (this.following && !left.missing) {
        this.following = false;
        for (const address of addresses.keys()) {
          const row = this.servers.get(address);
          if ((row && !row.pending) || queue.has(address) || this.waiting.has(address)) continue;
          this.unresolved.delete(address);
          this.servers.delete(address);
          this.unanswered.add(address);
        }
        this.changed();
        done();
      }
      // The public places of some servers come after everything else.
      if (!left.missing && !left.unfinished || polls > 60) break;
      await new Promise(resolve => { this.pollTimer = setTimeout(resolve, polls ? 750 : 300); });
      await this.visible();
      if (run !== this.run) return;
      await this.transport.refreshServers(() => {}, {launcher:true, since:mark});
      if (run !== this.run) return;
      const {directoryReply:bytes, directoryLeft} = this.transport;
      if (!bytes || !directoryLeft) break;
      left = directoryLeft;
      mark = this.transport.directoryMark;
      this.preview(bytes, this.transport.directoryDetails);
      this.changed();
    }
    if (!this.following) return;
    // The relay stopped saying anything. Ask the rest from here.
    this.following = false;
    for (const address of this.unresolved.keys()) {
      if (addresses.has(address) && !this.waiting.has(address)) queue.set(address, addresses.get(address));
    }
    sendNext();
    done();
  }

  // Nobody looks at a page in the background, so nothing is asked for it.
  async visible() {
    const page = globalThis.document;
    while (page?.hidden) await new Promise(resolve => page.addEventListener('visibilitychange', resolve, {once:true}));
  }

  share(address, status, ping) {
    const previous = this.servers.get(address);
    // This page's own answer has the players as well.
    if (previous && !previous.pending && !previous.relayed) return;
    const row = this.row(address, {status, ping}, false, previous);
    this.unresolved.delete(address);
    this.unanswered.delete(address);
    if (row) this.servers.set(address, {...row, relayed:true});
    else {
      this.servers.delete(address);
      this.unanswered.add(address);
    }
  }

  preview(addresses, details) {
    // Same little-endian index, ping and terminated info bytes as the game.
    if (!details?.length) return;
    for (let cursor = 0; cursor + 4 < details.length;) {
      const offset = (details[cursor] | details[cursor+1] << 8) * 6;
      const ping = details[cursor+2] | details[cursor+3] << 8;
      cursor += 4;
      const end = details.indexOf(0, cursor);
      if (end < 0 || end - cursor >= 1024) break;
      const raw = details.subarray(cursor, end);
      cursor = end + 1;
      if (!ping || offset+6 > addresses.length) continue;
      const address = this.address(addresses.subarray(offset,offset+6));
      const fields = this.fields(this.decode(raw));
      if (!this.shared) this.previewInfo(address, fields, ping);
      else if (fields) this.share(address, fields, ping);
    }
  }

  previewInfo(address, info, ping) {
    // A prior status reply can identify the extended edition and mod even when
    // getinfo reports 118. Only the final result replaces an existing row.
    if (this.servers.has(address) || !info?.get('hostname') ||
        !info.get('mapname') || !info.get('gametype')) return false;
    return this.store(address, {info, ping}, true);
  }

  address(bytes) {
    return bytes.subarray(0,4).join('.') + ':' + (bytes[4]*256 + bytes[5]);
  }

  send(command, peer, challenge) {
    const message = new TextEncoder().encode(command + ' ' + challenge);
    this.transport.sendAddressed(Uint8Array.of(255,255,255,255,...message), peer);
  }

  followUp(query, command, delay) {
    // A silent invitation retries the pair. If only its versionless info
    // arrives, the first accepted info can still request the edition once.
    if (query.retryStart != null && command !== 'getstatus') return;
    if (this.followups.has(query)) return;
    clearTimeout(query.retry);
    query.command = command;
    query.retry = setTimeout(() => {
      this.followups.add(query);
      query.sendNext();
    }, delay);
  }

  hasPrivateSlots(query) {
    return Number(query.status?.get('sv_privateclients')) > 0;
  }

  completeStatus(fields, lines, players) {
    // Status advertises total slots. Only getinfo subtracts unoccupied
    // private slots, so never infer public capacity when any are reserved.
    return ['118','120'].includes(fields.get('protocol')) &&
      fields.get('shortversion') && fields.get('sv_hostname') &&
      fields.get('mapname') && fields.get('g_gametype') &&
      fields.get('sv_privateclients') === '0' &&
      /^[1-9]\d?$/.test(fields.get('sv_maxclients')) &&
      ['pswrd','sv_punkbuster','mod'].every(key => /^[01]$/.test(fields.get(key))) &&
      lines.at(-1) === '' && lines.length === players + 3 &&
      (!fields.has('clients') || fields.get('clients') === String(players)) &&
      players <= Number(fields.get('sv_maxclients'));
  }

  publish(address, query) {
    if (this.waiting.get(address) !== query) return;
    this.waiting.delete(address);
    clearTimeout(query.timeout);
    clearTimeout(query.retry);
    this.followups.delete(query);
    const previous = this.servers.get(address);
    const server = this.row(address, query, false, previous);
    // Asking for one server on its own changes no other row, and a typed
    // address that is not on the list stays off it.
    const listed = !query.single || query.keep || previous || this.unresolved.has(address);
    if (server && listed) this.keep(server);
    else if (!query.single || (query.keep && !previous)) {
      this.unresolved.delete(address);
      this.servers.delete(address);
      this.unanswered.add(address);
    }
    this.changed();
    if (server) query.invite?.join(address);
    for (const answer of query.asked || []) answer(server || null);
    query.done();
  }

  store(address, query, pending) {
    const server = this.row(address, query, pending);
    if (server) this.servers.set(address, server);
    return !!server;
  }

  row(address, query, pending, previous) {
    const {info, status} = query;
    if (!info && !status) return;
    const value = key => info?.get(key) || status?.get(key) || '';
    const protocol = value('protocol');
    if (!['118','120'].includes(protocol)) return;
    const {name, displayName} = this.readName(value('sv_hostname') || value('hostname'));
    // Both editions advertise 118. Only an explicit version or protocol
    // 120 identifies the edition. Keep an ambiguous result as null.
    const now = performance.now();
    const reportsExtended = [info,status].some(reply =>
      reply?.get('protocol') === '120' || reply?.get('shortversion')?.startsWith('1.4'));
    let extended = null;
    if (reportsExtended) extended = true;
    else if (value('shortversion')) extended = false;
    // A live reply can reuse a recent confirmation for the same address
    // and name. Never renew a confirmation on a partial reply or preview.
    const lastKnownEdition = extended === null && !!name && previous?.name === name &&
      previous.editionUntil > now;
    if (lastKnownEdition) extended = previous.extended;
    if (extended && !this.extended) return;
    // The game's own folder is no mod, whatever a server calls it.
    const folder = this.clean(value('fs_game') || value('game')).replace(/^main$/i, '');
    const count = (key, fallback = 0) => /^\d{1,3}$/.test(value(key)) ? +value(key) : fallback;
    return {
      address, protocol, extended, pending, ping:query.ping, roster:query.roster ?? null,
      checkingEdition:pending && extended === null,
      name:name || address, displayName, lastKnownEdition,
      editionUntil:lastKnownEdition ? previous.editionUntil : !pending && extended !== null ? now + 60000 : 0,
      map:this.clean(value('mapname')),
      mode:this.clean(value('g_gametype') || value('gametype')).toLowerCase(),
      mod:folder || (value('mod') === '1' ? 'Modified' : ''),
      players:count('clients', pending ? null : query.roster?.length),
      capacity:this.hasPrivateSlots(query) && !info?.has('sv_maxclients') ? null : count('sv_maxclients'),
      punkbuster:this.punkbusterIsOn(value('pb')) || this.punkbusterIsOn(value('sv_punkbuster')),
      locked:value('pswrd') === '1' || value('g_password') === '1',
      claims:this.claims(query),
    };
  }

  // The original server writes a one-byte setting as a whole number and leaves the other bytes as they
  // were: 12962304 is off and 12962305 is on. The game's own menu reads the lowest byte too.
  punkbusterIsOn(value) {
    const number = /^[+-]?\d+$/.test(value) ? +value : NaN;
    return number === (number | 0) && (number & 255) === 1;
  }

  // What the server said about itself, for the check of a loadout against its
  // rules. Both replies name some fields; where they disagree neither is right.
  claims({info, status}) {
    const fields = new Map(status);
    const conflicts = [];
    for (const [key, value] of info ?? []) {
      // A server with protocol 120 keeps 118 in the short reply, so that old lists show it.
      if (key === 'protocol' && value === '118' && fields.get(key) === '120') continue;
      if (fields.has(key) && fields.get(key) !== value) conflicts.push(key);
      fields.set(key, value);
    }
    return {fields:Object.fromEntries(fields), conflicts, observedAt:Date.now()};
  }

  // Keep the plain name for search, recent servers and edition matching.
  // Only the visible list, details and roster need the game's colour codes.
  readName(text) {
    // The limit counts what is seen, so that many colour changes don't cost a name its colours.
    const [displayName] = /^(?:(?:\^[0-9])*[^]){0,96}/.exec(text.replace(/[\x00-\x1f\x7f]/g, '').trim());
    const name = this.clean(displayName);
    return name && displayName !== name ? {name, displayName} : {name};
  }

  clean(text) {
    return text.replace(/\^[0-9]|[\x00-\x1f\x7f]/g, '').trim().slice(0,96);
  }

  decode(bytes) {
    try { return new TextDecoder('utf-8', {fatal:true}).decode(bytes); }
    catch { return new TextDecoder('windows-1252').decode(bytes); }
  }

  fields(info) {
    if (!info?.startsWith('\\')) return null;
    const pairs = info.slice(1).split('\\');
    if (pairs.length % 2 || pairs.length > 1024) return null;
    const fields = new Map();
    for (let i=1; i<pairs.length; i+=2) {
      const key = pairs[i-1].toLowerCase();
      if (!key || key.length > 128 || pairs[i].length > 2048) return null;
      if (fields.has(key) && fields.get(key) !== pairs[i]) return null;
      fields.set(key, pairs[i]);
    }
    return fields;
  }

  receive(packet) {
    if (packet.peer?.length !== 6 || packet.length < 5 || packet.length > 16384 ||
        !packet.subarray(0,4).every(n => n === 255)) return;
    const address = this.address(packet.peer);
    const query = this.waiting.get(address);
    if (!query) return;
    const now = performance.now();
    if (now - query.start > 3000) return;
    const ping = now - (query.retryStart ?? query.start);
    const lines = this.decode(packet.subarray(4)).split('\0',1)[0].split(/\r?\n/);
    const [command, info] = lines;
    const fields = this.fields(info);
    if (!fields) return;
    if (query.challenge !== fields.get('challenge')) return;
    if (command === 'statusResponse' && !query.status) {
      query.status = fields;
      query.roster = [];
      for (const line of lines.slice(2,66)) {
        const row = /^(-?\d+) +(-?\d+) +"(.*)"$/.exec(line);
        if (row) query.roster.push({score:row[1], ping:row[2], ...this.readName(row[3])});
      }
      if (this.completeStatus(fields, lines, query.roster.length)) {
        this.statusReady = true;
        // Don't spend a second discovery slot just before a complete status
        // arrives. Allow for jitter, then taper back on faster replies.
        // Leave time for info and an edition retry within the 3 s deadline.
        if (query.retryStart == null && query.command !== 'getstatus') {
          this.infoDelay = Math.max(250, this.infoDelay - 10, Math.min(500, Math.ceil(ping * 1.25)));
        }
        // A saved row or invitation also sends getinfo in parallel. A
        // complete status already supplies every field needed for Join.
        query.ping ??= Math.round(ping);
        this.publish(address, query);
        return;
      } else if (query.infoStart == null) {
        this.followUp(query, 'getinfo', 0);
      } else if (!query.info && this.hasPrivateSlots(query)) {
        // The parallel or fallback info request may have been lost.
        this.followUp(query, 'getinfo', 1000);
      }
    } else if (command === 'infoResponse' && !query.info && query.infoStart != null) {
      query.ping ??= Math.round(now - query.infoStart);
      query.info = fields;
      if (!query.status && fields.get('protocol') === '118' && !fields.get('shortversion')) {
        this.followUp(query, 'getstatus', 1000);
      }
    } else return;
    query.ping ??= Math.round(ping);
    if (query.info && query.status) this.publish(address, query);
    else if (!query.invite && !query.single && this.previewInfo(address, query.info, query.ping)) {
      // Keep the status deadline and Join checks while showing known details.
      this.unresolved.delete(address);
      this.changed();
    }
  }
}
