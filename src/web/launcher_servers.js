/* The launcher uses the game's addressed relay and the same public directory.
 * Only Refresh opens a route. A server must echo our challenge before Join. */
class LauncherServers {
  constructor(transport, extended, changed) {
    this.transport = transport;
    this.extended = extended;
    this.changed = changed;
    this.servers = new Map();
    this.waiting = new Map();
    transport.onPacket = () => {
      while (transport.incoming.length) this.receive(transport.incoming.shift());
    };
    transport.onDisconnect = () => this.stop('Relay disconnected. Refresh to try again.');
  }

  stop(message = '') {
    this.run = null;
    clearTimeout(this.timer);
    clearTimeout(this.rosterTimer);
    this.transport.close();
    this.waiting.clear();
    this.pendingRoster = null;
    this.servers.clear();
    this.changed(message);
  }

  async refresh(endpoint) {
    this.stop('Refreshing…');
    const run = this.run = crypto.randomUUID();
    try {
      if (!endpoint) throw Error();
      this.transport.configure(endpoint);
      await this.transport.refreshServers(() => {});
      if (run !== this.run) return;
      const bytes = this.transport.directoryReply;
      if (!bytes) throw Error();
      const addresses = new Map();
      for (let i=0; i<bytes.length; i+=6) {
        const peer = bytes.slice(i,i+6);
        addresses.set(this.address(peer), peer);
      }
      const queue = [...addresses].reverse();
      const next = () => {
        if (run !== this.run) return;
        const [address, peer] = queue.pop();
        const challenge = crypto.randomUUID().slice(0, 8);
        this.waiting.set(address, {peer, challenge, start:performance.now()});
        this.send('getinfo', peer, challenge);
        // Keep room for status requests within the relay's 32 queries per second.
        this.timer = setTimeout(queue.length ? next : done, queue.length ? 45 : 3000);
      };
      const done = () => {
        this.waiting.clear();
        this.changed(this.servers.size ? 'Updated at ' + new Date().toLocaleTimeString() : 'No compatible servers replied.');
      };
      if (queue.length) next();
      else this.changed('No servers are listed.');
    } catch {
      if (run === this.run) this.stop('Server list unavailable. Check the relay and refresh.');
    }
  }

  address(bytes) {
    return bytes.subarray(0,4).join('.') + ':' + (bytes[4]*256 + bytes[5]);
  }

  send(command, peer, challenge) {
    const message = new TextEncoder().encode(command + ' ' + challenge);
    this.transport.sendAddressed(Uint8Array.of(255,255,255,255,...message), peer);
  }

  roster(address) {
    clearTimeout(this.rosterTimer);
    const server = this.servers.get(address);
    this.pendingRoster = null;
    if (!server) return;
    this.rosterTimer = setTimeout(() => {
      const challenge = crypto.randomUUID().slice(0, 8);
      this.pendingRoster = {address, challenge};
      this.send('getstatus', server.peer, challenge);
      this.rosterTimer = setTimeout(() => {
        this.pendingRoster = null;
        server.roster = null;
        this.changed();
      }, 3000);
    }, 200);
  }

  receive(packet) {
    if (packet.peer?.length !== 6 || packet.length < 5 || packet.length > 16384 ||
        !packet.subarray(0,4).every(n => n === 255)) return;
    const address = this.address(packet.peer);
    const lines = new TextDecoder('windows-1252').decode(packet.subarray(4)).split('\0',1)[0].split(/\r?\n/);
    const [command, info] = lines;
    if (!info?.startsWith('\\')) return;
    const pairs = info.slice(1).split('\\');
    const fields = new Map();
    for (let i=1; i<pairs.length; i+=2) fields.set(pairs[i-1].toLowerCase(), pairs[i]);
    const clean = s => (s || '').replace(/\^[0-9]|[\x00-\x1f\x7f]/g, '').trim().slice(0,96);
    if (command === 'statusResponse') {
      const pending = this.pendingRoster;
      if (pending?.address !== address || pending.challenge !== fields.get('challenge')) return;
      clearTimeout(this.rosterTimer);
      this.pendingRoster = null;
      const server = this.servers.get(address);
      server.roster = [];
      for (const line of lines.slice(2,66)) {
        const row = /^(-?\d+) +(-?\d+) +"(.*)"$/.exec(line);
        if (row) server.roster.push({score:row[1], ping:row[2], name:clean(row[3])});
      }
      this.changed();
      return;
    }
    const query = this.waiting.get(address);
    if (!query || command !== 'infoResponse' || query.challenge !== fields.get('challenge')) return;
    const ping = performance.now() - query.start;
    const protocol = fields.get('protocol');
    if (ping > 3000 || (protocol !== '118' && !(this.extended && protocol === '120'))) return;
    this.waiting.delete(address);
    const count = key => /^\d{1,3}$/.test(fields.get(key)) ? +fields.get(key) : 0;
    this.servers.set(address, {
      address, peer:query.peer, ping:Math.round(ping), protocol,
      name:clean(fields.get('hostname')) || address, map:clean(fields.get('mapname')),
      mode:clean(fields.get('gametype')), mod:clean(fields.get('game')) || (fields.get('mod') === '1' ? 'Modified' : ''),
      players:count('clients'), capacity:count('sv_maxclients'), locked:fields.get('pswrd') === '1',
    });
    this.changed();
  }
}
