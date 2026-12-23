/* A server in this tab that other players can join. The relay gives it a public
 * address. This side opens and closes it, and reads and steers the game's own
 * server the way the desktop launcher does, over the server's admin channel. */
globalThis.CoD2GameHost ??= class CoD2GameHost {
  // The browser build has no CoD2x server side yet: it checks neither the
  // version nor the identity of who joins. Until it does, nobody else can join
  // such a server. The relay refuses it as well (MATCH_EDITIONS).
  static editions = ['stock'];
  static poll = 3000;
  // The engine drops an admin command within half a second of the last one.
  static pause = 550;

  constructor({transport, password, link, changed, edition = 'stock'}) {
    this.transport = transport;
    this.password = password;
    this.link = link;
    this.changed = changed;
    this.edition = edition;
    this.commands = Promise.resolve();
    this.run = 0;
    this.state = {phase:'none', listing:false, available:false};
  }

  set(patch) {
    this.state = {...this.state, ...patch};
    this.changed(this.state);
  }

  // The game started or ended its server. A map change is neither.
  async serverRunning(running) {
    if (!running) {
      ++this.run;
      clearTimeout(this.timer);
      const open = this.state.phase === 'open' || this.state.phase === 'opening';
      this.set({...this.empty(), phase:'none'});
      // Players in other browsers are told that the match is over.
      if (open) this.transport.close(4001);
      return;
    }
    if (this.state.phase !== 'none' || location.protocol !== 'https:') return;
    const run = ++this.run;
    let reply;
    try {
      reply = await fetch(new URL('/match', location.origin), {method:'HEAD', cache:'no-store', credentials:'omit',
        redirect:'error', referrerPolicy:'no-referrer', signal:AbortSignal.timeout(8000)});
    } catch { return; }
    if (run !== this.run || reply.status !== 204 || reply.headers.get('X-CoD2-Matches') !== '1') return;
    const available = CoD2GameHost.editions.includes(this.edition);
    const listing = available && (reply.headers.get('X-CoD2-Listing') || '').split(',').includes(this.edition);
    this.set({...this.empty(), phase:'closed', available, listing, edition:this.edition});
  }

  empty() {
    return {address:'', link:'', listed:false, status:null, rotation:false, rotating:false, problem:'', notice:''};
  }

  async open(listed) {
    if (this.state.phase !== 'closed' || !this.state.available) return;
    const run = ++this.run;
    this.set({...this.empty(), phase:'opening', listed:!!listed && this.state.listing});
    try {
      const match = await this.transport.hostRoom({edition:this.edition, listed:this.state.listed});
      if (run !== this.run) return;
      this.set({phase:'open', address:match.address, link:this.link(match.address), listed:match.listed,
        // A list the server's operator turned off a moment ago is no reason to refuse players.
        notice:this.state.listed && !match.listed ? 'unlisted' : ''});
      this.command('sv_maprotation').then(text => {
        const rotation = /is:\s*"((?:\^[0-9])?[^"]*?)(?:\^7)?"/.exec(text || '');
        if (run === this.run && rotation?.[1].replace(/\^[0-9]/g, '').trim()) this.set({rotation:true});
      });
      this.refresh(run);
    } catch {
      if (run !== this.run) return;
      this.set({...this.empty(), phase:'closed', problem:this.transport.roomProblem || 'offline'});
    }
  }

  stop() {
    if (this.state.phase !== 'open') return;
    ++this.run;
    clearTimeout(this.timer);
    this.transport.close(1000);
    this.set({...this.empty(), phase:'closed', notice:'stopped'});
  }

  // The connection to the relay ended by itself. The game goes on.
  disconnected() {
    if (this.state.phase !== 'open') return;
    ++this.run;
    clearTimeout(this.timer);
    this.transport.close();
    this.set({...this.empty(), phase:'closed', notice:'lost'});
  }

  async refresh(run) {
    const text = await this.transport.askServer('getstatus');
    if (run !== this.run) return;
    const status = CoD2GameHost.parseStatus(text);
    if (status) this.set({status});
    this.transport.probeRoom();
    this.timer = setTimeout(() => this.refresh(run), CoD2GameHost.poll);
  }

  command(text) {
    const run = this.run;
    const reply = this.commands.then(() => run === this.run && this.password
      ? this.transport.askServer('rcon ' + this.password + ' ' + text) : null);
    this.commands = reply.then(() => new Promise(done => setTimeout(done, CoD2GameHost.pause)));
    return reply;
  }

  nextMap() {
    if (this.state.phase !== 'open' || !this.state.rotation || this.state.rotating) return;
    const run = this.run;
    // A second click while the map changes would skip one.
    this.set({rotating:true});
    this.command('map_rotate');
    setTimeout(() => { if (run === this.run) this.set({rotating:false}); }, 5000);
  }

  kick(id) {
    const player = this.state.status?.players.find(player => player.id === id);
    if (this.state.phase !== 'open' || !player?.canKick) return;
    this.command('kick "' + player.name + '"');
  }

  static plain(text) {
    return text.replace(/\^[0-9]/g, '').replace(/[\x00-\x1f\x7f]/g, '');
  }

  // A line of \key\value pairs, then one `score ping "name"` line per player.
  static parseStatus(text) {
    const lines = (text || '').split('\n');
    if (lines.length < 2 || !lines[0].endsWith('statusResponse')) return null;
    const pairs = lines[1].split('\\'), fields = new Map();
    for (let i=1; i+1<pairs.length; i+=2) fields.set(pairs[i].toLowerCase(), pairs[i+1]);
    const players = [];
    lines.slice(2).forEach((line, id) => {
      const row = /^(-?\d+) +(-?\d+) +"(.*)"$/.exec(line);
      if (row) players.push({id, name:CoD2GameHost.plain(row[3]), score:+row[1], ping:+row[2]});
    });
    // The engine takes a name, so it has to be one that names a single player.
    // The first place is the player who runs the server in this tab.
    const same = name => players.filter(other => other.name.toLowerCase() === name.toLowerCase()).length === 1;
    for (const [index, player] of players.entries()) {
      player.host = index === 0;
      // "all" is the engine's word for everybody.
      player.canKick = index > 0 && player.name.length <= 32 && player.name === player.name.trim() &&
        player.name.toLowerCase() !== 'all' &&
        /^(?!.*\/\/)[ !#-:<-~]+$/.test(player.name) && same(player.name);
    }
    return {name:CoD2GameHost.plain(fields.get('sv_hostname') || ''), map:fields.get('mapname') || '',
      mode:fields.get('g_gametype') || '', limit:Number.parseInt(fields.get('sv_maxclients'), 10) || 0, players};
  }
};

/* The launcher's page `?host` over the game: a bar while the game's own menu is
 * open, and a sheet above the whole page when the player asks for one. */
globalThis.CoD2HostPanel ??= class CoD2HostPanel {
  // free() says whether the mouse belongs to the page and not to the match.
  constructor({home, control, closed, free}) {
    this.home = home;
    this.control = control;
    this.closed = closed;
    this.free = free;
    this.wide = false;
  }

  show() {
    if (this.gone) return;
    const {state} = this.control;
    if (state.phase === 'none') this.wide = false;
    // An open sheet stays until the player closes it.
    const visible = state.phase !== 'none' && (this.free() || this.wide);
    if (visible && !this.frame) this.load();
    if (!this.frame) return;
    this.frame.hidden = !visible;
    this.frame.classList.toggle('wide', this.wide);
    try { this.page?.update(state); } catch { /* The panel is gone. */ }
  }

  load() {
    const url = new URL(this.home);
    url.search = 'host';
    url.hash = '';
    const frame = this.frame = document.createElement('iframe');
    frame.id = 'hostPanel';
    frame.title = 'Who can join this match';
    frame.src = url.href;
    frame.addEventListener('load', () => {
      this.page = frame.contentWindow?.cod2Host;
      // A launcher without the panel leaves the match as it is.
      if (!this.page) return this.remove();
      this.page.connect({
        open:listed => this.control.open(listed), stop:() => this.control.stop(),
        nextMap:() => this.control.nextMap(), kick:id => this.control.kick(id),
        size:(width, height) => {
          frame.style.setProperty('--bar-width', Math.ceil(width) + 'px');
          frame.style.setProperty('--bar-height', Math.ceil(height) + 'px');
        },
        wide:open => {
          if (open === this.wide) return;
          this.wide = open;
          this.show();
          if (!open) this.closed();
        },
      });
      this.show();
    }, {once:true});
    document.body.append(frame);
  }

  // The game is over, and an open match with it.
  remove() {
    this.gone = true;
    if (this.control.state.phase !== 'none') this.control.serverRunning(false);
    this.frame?.remove();
    this.page = null;
  }
};
