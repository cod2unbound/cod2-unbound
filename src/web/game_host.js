/* A server in this tab that other players can join. The relay gives it a public
 * address. This side opens and closes it, reads the server's own status and
 * gives it console lines. */
globalThis.CoD2GameHost ??= class CoD2GameHost {
  // Only the original game's server side is complete in a browser: the other
  // edition's checks neither the version nor the identity of who joins. Until
  // it does, nobody else can join such a server. The relay refuses it as well
  // (MATCH_EDITIONS).
  static editions = ['stock'];
  static poll = 3000;

  constructor({transport, command, kickPlayer, link, changed, edition = 'stock', notice = ''}) {
    this.transport = transport;
    this.command = command;
    this.kickPlayer = kickPlayer;
    this.link = link;
    this.changed = changed;
    this.edition = edition;
    this.run = 0;
    this.state = {...this.empty(), phase:'none', listing:false, available:false, notice};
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
    if (available) this.learnLock(run);
  }

  // Whether players need a password already, before the match is opened.
  async learnLock(run) {
    const status = CoD2GameHost.parseStatus(await this.transport.askServer());
    if (status && run === this.run) this.set({locked:status.locked});
  }

  // What the game takes on one console line, and the desktop's limit.
  static passwordFits(password) {
    return typeof password === 'string' && /^[!#-:<-[\]-~]{0,32}$/.test(password);
  }

  empty() {
    return {address:'', link:'', listed:false, locked:false, status:null, players:[], rotation:false, rotating:false, problem:'', notice:''};
  }

  // An empty password leaves the server as it is.
  async open(listed, password = '') {
    if (this.state.phase !== 'closed' || !this.state.available || !CoD2GameHost.passwordFits(password)) return;
    const run = ++this.run;
    this.set({...this.empty(), phase:'opening', listed:!!listed && this.state.listing, locked:this.state.locked || !!password});
    // Before anybody can reach the server.
    if (password) this.command('set g_password "' + password + '"');
    try {
      const match = await this.transport.hostRoom({edition:this.edition, listed:this.state.listed});
      if (run !== this.run) return;
      this.set({phase:'open', address:match.address, link:this.link(match.address), listed:match.listed,
        // A list the server's operator turned off a moment ago is no reason to refuse players.
        notice:this.state.listed && !match.listed ? 'unlisted' : ''});
      this.refresh(run);
    } catch {
      if (run !== this.run) return;
      this.set({...this.empty(), phase:'closed', locked:this.state.locked, problem:this.transport.roomProblem || 'offline'});
    }
  }

  stop() {
    if (this.state.phase !== 'open') return;
    ++this.run;
    clearTimeout(this.timer);
    this.transport.close(1000);
    this.set({...this.empty(), phase:'closed', locked:this.state.locked, notice:'stopped'});
  }

  // The connection to the relay ended by itself. The game goes on.
  disconnected() {
    if (this.state.phase !== 'open') return;
    ++this.run;
    clearTimeout(this.timer);
    this.transport.close();
    this.set({...this.empty(), phase:'closed', locked:this.state.locked, notice:'lost'});
  }

  async refresh(run) {
    // The game answers with its report.
    this.command('');
    const text = await this.transport.askServer();
    if (run !== this.run) return;
    const status = CoD2GameHost.parseStatus(text);
    if (status) this.set({status, locked:status.locked});
    this.transport.probeRoom();
    this.timer = setTimeout(() => this.refresh(run), CoD2GameHost.poll);
  }

  // The game's report: whether there is a rotation, and who is in which place.
  reported(rotation, roster) {
    if (this.state.phase === 'open') this.set({rotation, players:CoD2GameHost.parseRoster(roster)});
  }

  // The player has read the last notice.
  dismiss() {
    if (this.state.notice) this.set({notice:''});
  }

  nextMap() {
    if (this.state.phase !== 'open' || !this.state.rotation || this.state.rotating) return;
    const run = this.run;
    // A second click while the map changes would skip one.
    this.set({rotating:true});
    this.command('map_rotate');
    setTimeout(() => { if (run === this.run) this.set({rotating:false}); }, 5000);
  }

  // By place and connection, never by name: anybody can pick a name that is
  // no use on a console line, or somebody else's. The game compares both once
  // more, because the place can have changed hands since the last report.
  kick(id, session) {
    const player = this.state.players.find(player => player.id === id && player.session === session);
    if (this.state.phase === 'open' && player && !player.host) this.kickPlayer(id, session);
  }

  static plain(text) {
    return text.replace(/\^[0-9]/g, '').replace(/[\x00-\x1f\x7f]/g, '');
  }

  // One line for each player: number, challenge, host, score, ping, name. Names
  // are single bytes, as the game draws them.
  static parseRoster(bytes) {
    return [...String.fromCharCode(...bytes).matchAll(/^(\d+) (-?\d+) ([01]) (-?\d+) (-?\d+) (.*)$/gm)].map(
      ([, id, session, host, score, ping, name]) => ({id:+id, session:+session, host:host === '1',
        name:CoD2GameHost.plain(name).trim() || 'Player ' + (+id + 1), score:+score, ping:+ping}));
  }

  // A line of \key\value pairs. The players come with the game's report.
  static parseStatus(text) {
    const lines = (text || '').split('\n');
    if (lines.length < 2 || !lines[0].endsWith('statusResponse')) return null;
    const pairs = lines[1].split('\\'), fields = new Map();
    for (let i=1; i+1<pairs.length; i+=2) fields.set(pairs[i].toLowerCase(), pairs[i+1]);
    return {name:CoD2GameHost.plain(fields.get('sv_hostname') || ''), map:fields.get('mapname') || '',
      mode:fields.get('g_gametype') || '', limit:Number.parseInt(fields.get('sv_maxclients'), 10) || 0,
      locked:fields.get('pswrd') === '1'};
  }
};

/* The launcher's page `?host` over the game: a bar while the game's own menu is
 * open, a sheet above the whole page when the player asks for one, and a card
 * that says why a server the player was on is gone. */
globalThis.CoD2HostPanel ??= class CoD2HostPanel {
  // free() says whether the mouse belongs to the page and not to the match.
  // menu() says the same for the game's main menu, outside a match.
  constructor({home, control, closed, free, menu, leave}) {
    this.home = home;
    this.control = control;
    this.closed = closed;
    this.free = free;
    this.menu = menu;
    this.leave = leave;
    this.wide = false;
  }

  show() {
    if (this.gone) return;
    const {state} = this.control;
    const reloaded = state.phase === 'none' && state.notice === 'reloaded';
    if (state.phase === 'none' && !this.ended) this.wide = false;
    // An open sheet stays until the player closes it.
    const visible = !!this.ended || (state.phase !== 'none' && (this.free() || this.wide)) || (reloaded && this.menu());
    if (visible && !this.frame) this.load();
    if (!this.frame) return;
    this.frame.hidden = !visible;
    this.frame.classList.toggle('wide', this.wide);
    try { this.page?.update({...state, ended:this.ended || null}); } catch { /* The panel is gone. */ }
  }

  // Keep the card ready while the player is on a server. Without a connection
  // it could not be fetched any more.
  prepare() {
    if (this.gone || this.frame) return;
    this.load();
    this.show();
  }

  // why: stopped, match, host or offline (CoD2GameTransport.endings).
  serverEnded(why, link) {
    if (this.gone) return;
    this.ended = {why, link};
    this.show();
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
        open:(listed, password) => this.control.open(listed, password), stop:() => this.control.stop(),
        nextMap:() => this.control.nextMap(), kick:(id, session) => this.control.kick(id, session),
        dismiss:() => {
          this.ended = null;
          this.control.dismiss();
          this.show();
          this.closed();
        },
        leave:again => this.leave(again ? this.ended?.link : undefined),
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
