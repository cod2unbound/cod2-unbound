/* The launcher uses the game's addressed relay and the same public directory.
 * Refresh or a join link opens a route. A server must echo our challenge before Join. */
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
    transport.onPacket = () => {
      while (transport.incoming.length) this.receive(transport.incoming.shift());
    };
    transport.onDisconnect = () => this.stop('Relay disconnected. Refresh to try again.');
  }

  stop(message = '', keepRows = false) {
    this.run = null;
    this.queue = null;
    this.unanswered.clear();
    this.unresolved.clear();
    this.lookup = null;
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
    }
    this.transport.close();
    this.waiting.clear();
    if (keepRows) {
      // Preserve the visible list while resolving the relay. No previous
      // reply may enable Join or supply a player roster for this refresh.
      for (const [address, server] of this.servers) {
        if (!server.pending) this.servers.set(address, {...server, pending:true, roster:null});
      }
    } else this.servers.clear();
    this.changed(message);
  }

  // Find Server can run before the directory arrives, while the address
  // is queued, or between its info and status replies. Reuse that check.
  checkAddress(address) {
    this.lookup = null;
    if (this.servers.get(address)?.pending === false) return 'ready';
    if (this.unanswered.has(address)) return 'unavailable';
    if (!address || !this.run ||
        (this.queue && !this.queue.has(address) && !this.waiting.has(address))) return 'missing';
    this.lookup = address;
    return 'checking';
  }

  prioritize(address) {
    this.preferred = (this.unresolved.has(address) || this.servers.get(address)?.pending) && !this.waiting.has(address) ? address : null;
  }

  preferList(addresses) {
    // Only the order changes. The relay directory still supplies every peer.
    this.first = [...new Set(addresses)].reverse();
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

  async refresh(endpoint, invite, first = []) {
    this.stop('Refreshing…', !invite);
    this.preferList(first);
    const run = this.run = crypto.randomUUID();
    try {
      if (!endpoint) throw Error();
      this.transport.configure(endpoint);
      await this.transport.refreshServers(() => {}, {launcher:true});
      if (run !== this.run) return;
      const bytes = this.transport.directoryReply;
      if (!bytes) throw Error();
      const addresses = new Map();
      for (let i=0; i<bytes.length; i+=6) {
        const peer = bytes.slice(i,i+6);
        addresses.set(this.address(peer), peer);
      }
      if (invite && !addresses.has(invite.address)) {
        // A match that its host keeps off the public list is still in reach
        // for whoever has the address. Only the relay knows those.
        const known = await this.transport.checkJoin(invite.address).then(() => true, () => false);
        if (run !== this.run) return;
        if (known) {
          const [ip, port] = invite.address.split(':');
          addresses.set(invite.address, Uint8Array.of(...ip.split('.').map(Number), port >> 8, port & 255));
        }
      }
      if (invite && !addresses.has(invite.address)) {
        const host = invite.address.split(':')[0] + ':';
        this.stop([...addresses.keys()].some(key => key.startsWith(host))
          ? 'This relay does not list that port. Check the server port.'
          : 'This server is not on the list this relay can reach.');
        return;
      }
      // A recent public reply can populate a row immediately. It never
      // satisfies the challenge for a Join or a link.
      if (!invite) {
        for (const address of this.servers.keys()) {
          if (!addresses.has(address)) this.servers.delete(address);
        }
        this.preview(bytes, this.transport.directoryDetails);
        for (const address of addresses.keys()) {
          if (!this.servers.has(address)) this.unresolved.set(address, {address, pending:true, unresolved:true});
        }
        this.changed();
      }
      const queue = invite ? new Map([[invite.address, addresses.get(invite.address)]]) : addresses;
      this.queue = queue;
      const remaining = this.discoveryOrder(queue);
      const discover = () => {
        // Try a direct lookup, then the selected row, saved rows and
        // directory order. Only queued peers can take a slot.
        let address = this.lookup;
        if (!queue.has(address)) {
          address = this.preferred;
          this.preferred = null;
        }
        while (!queue.has(address) && this.first.length) address = this.first.pop();
        const statusFirst = this.statusReady && !invite && !queue.has(address);
        if (!queue.has(address)) address = remaining.next().value;
        const peer = queue.get(address);
        queue.delete(address);
        const challenge = crypto.randomUUID().slice(0, 8);
        const query = {peer, challenge, start:performance.now(), invite, done, sendNext};
        this.waiting.set(address, query);
        query.timeout = setTimeout(() => this.publish(address, query), 3000);
        // Keep priority checks parallel. Once the directory is returning
        // full status replies, ordinary rows often need just that one packet.
        if (statusFirst) {
          this.followUp(query, 'getinfo', this.infoDelay);
        } else {
          query.infoStart = query.start;
          this.send('getinfo', peer, challenge);
        }
        this.send('getstatus', peer, challenge);
        // An invitation checks just one peer. A brief interruption can lose
        // both requests together. Retry once within the original deadline.
        if (invite) query.retry = setTimeout(() => {
          const now = performance.now();
          if (query.info || query.status || now >= query.start + 3000) return;
          query.retryStart = query.infoStart = now;
          this.send('getinfo', peer, challenge);
          this.send('getstatus', peer, challenge);
        }, 1000);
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
              if (pending.command === 'getinfo') {
                if (pending.infoStart == null && this.hasPrivateSlots(pending)) {
                  this.followUp(pending, 'getinfo', 1000);
                }
                pending.infoStart = now;
              }
              this.send(pending.command, pending.peer, pending.challenge);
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
      const done = () => {
        // Each pending server has its own deadline. A complete reply can
        // finish the refresh immediately once every address has been sent.
        if (queue.size || this.waiting.size) return;
        if (invite && !this.servers.size) {
          this.stop('The linked server did not send a compatible reply. Check the address and game version.');
          return;
        }
        this.changed(this.servers.size ? 'Updated at ' + new Date().toLocaleTimeString() : 'No compatible servers replied.');
      };
      if (queue.size) sendNext();
      else this.changed('No servers are listed.');
    } catch {
      if (run === this.run) this.stop('Server list unavailable. Check the relay and refresh.');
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
      this.previewInfo(address, this.fields(this.decode(raw)), ping);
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
    this.unresolved.delete(address);
    const previous = this.servers.get(address);
    if (previous?.pending) this.servers.delete(address);
    const accepted = this.store(address, query, false, previous);
    if (!accepted) this.unanswered.add(address);
    this.changed();
    if (accepted) query.invite?.join();
    query.done();
  }

  store(address, query, pending, previous) {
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
    const count = (key, fallback = 0) => /^\d{1,3}$/.test(value(key)) ? +value(key) : fallback;
    this.servers.set(address, {
      address, protocol, extended, pending, ping:query.ping, roster:query.roster ?? null,
      checkingEdition:pending && extended === null,
      name:name || address, displayName, lastKnownEdition,
      editionUntil:lastKnownEdition ? previous.editionUntil : !pending && extended !== null ? now + 60000 : 0,
      map:this.clean(value('mapname')),
      mode:this.clean(value('g_gametype') || value('gametype')).toLowerCase(),
      mod:this.clean(value('fs_game') || value('game')) || (value('mod') === '1' ? 'Modified' : ''),
      players:count('clients', pending ? null : query.roster?.length),
      capacity:this.hasPrivateSlots(query) && !info?.has('sv_maxclients') ? null : count('sv_maxclients'),
      punkbuster:value('pb') === '1' || value('sv_punkbuster') === '1',
      locked:value('pswrd') === '1' || value('g_password') === '1',
    });
    return true;
  }

  // Keep the plain name for search, recent servers and edition matching.
  // Only the visible list, details and roster need the game's colour codes.
  readName(text) {
    const displayName = text.replace(/[\x00-\x1f\x7f]/g, '').trim();
    const name = this.clean(displayName);
    return name && displayName.length <= 96 && displayName !== name ? {name, displayName} : {name};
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
    else if (!query.invite && this.previewInfo(address, query.info, query.ping)) {
      // Keep the status deadline and Join checks while showing known details.
      this.unresolved.delete(address);
      this.changed();
    }
  }
}
