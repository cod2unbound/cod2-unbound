/* A server in this tab that other players can join. The relay gives it a public
 * address. This side opens and closes it, reads the server's own status and
 * gives it console lines. */
globalThis.CoD2GameHost ??= class CoD2GameHost {
  // The editions whose server side is complete in a browser. Nobody else can
  // join a server of another one, and the relay refuses it as well
  // (MATCH_EDITIONS).
  static editions = [
    'stock',
    // export-begin: codx
    'cod2x',
    // export-end
  ];
  static poll = 3000;
  // The relay is asked about the key server with every fourth of these.
  static keyPolls = 4;

  // `start` opens the first server by itself: the player asked for that in the launcher. `names` are those that its
  // own maps and mod give, by their keys.
  constructor({transport, command, kickPlayer, matchAddress, matchFiles, archives, link, changed, edition = 'stock', notice = '', start = null, names = {}}) {
    this.transport = transport;
    this.command = command;
    this.kickPlayer = kickPlayer;
    this.matchAddress = matchAddress;
    this.matchFiles = matchFiles;
    this.archives = archives;
    this.link = link;
    this.changed = changed;
    this.edition = edition;
    this.start = start;
    this.run = 0;
    this.state = {...this.empty(), phase:'none', listing:false, available:false, notice, names};
  }

  set(patch) {
    if (this.shares && patch.phase && patch.phase !== 'open') this.shares = this.matchFiles('', '');
    this.state = {...this.state, ...patch};
    this.changed(this.state);
  }

  // The game started or ended its server. A map change is neither.
  async serverRunning(running) {
    if (!running) {
      ++this.run;
      this.clearing = false;
      clearTimeout(this.timer);
      const open = this.state.phase === 'open' || this.state.phase === 'opening';
      this.set({...this.empty(), phase:'none', notice:this.state.notice === 'away' ? 'away' : ''});
      // Players in other browsers are told that the match is over.
      if (open) this.transport.close(4001);
      return;
    }
    if (this.state.phase !== 'none' || location.protocol !== 'https:') return;
    const run = ++this.run, {start} = this;
    this.start = null;
    const lists = await this.askSite();
    if (run !== this.run || (!lists && !start)) return;
    const available = CoD2GameHost.editions.includes(this.edition);
    const listing = available && !!lists?.includes(this.edition);
    this.set({...this.empty(), phase:'closed', available, listing, edition:this.edition});
    if (!available) return;
    if (!lists) return this.set({problem:'offline', startFailed:true, wanted:start.listed});
    await this.learnLock(run);
    if (start && run === this.run) await this.open(start.listed, '', true);
  }

  // The editions this site can put on the public list, or null when it gives no addresses.
  async askSite() {
    try {
      const reply = await fetch(new URL('/match', location.origin), {method:'HEAD', cache:'no-store', credentials:'omit',
        redirect:'error', referrerPolicy:'no-referrer', signal:AbortSignal.timeout(8000)});
      if (reply.status !== 204 || reply.headers.get('X-CoD2-Matches') !== '1') return null;
      return (reply.headers.get('X-CoD2-Listing') || '').split(',');
    } catch { return null; }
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
    return {address:'', link:'', listed:false, locked:false, status:null, players:[], rotation:false, rotating:false, problem:'', notice:'',
      startFailed:false, wanted:false, keysSilent:false};
  }

  // An empty password leaves the server as it is.
  async open(listed, password = '', start = false) {
    if (this.state.phase !== 'closed' || !this.state.available || !CoD2GameHost.passwordFits(password)) return;
    const run = ++this.run;
    this.set({...this.empty(), phase:'opening', listed:!!listed && this.state.listing, locked:this.state.locked || !!password});
    // Before anybody can reach the server.
    if (password) this.command('set g_password "' + password + '"');
    try {
      const match = await this.transport.hostRoom({edition:this.edition, listed:this.state.listed});
      if (run !== this.run) return;
      // Before anybody has it. Players in other browsers will all come from there.
      this.matchAddress?.(...match.address.split(':')[0].split('.').map(Number));
      this.set({phase:'open', address:match.address, link:this.link(match.address), listed:match.listed,
        // A list the server's operator turned off a moment ago is no reason to refuse players.
        notice:this.state.listed && !match.listed ? 'unlisted' : ''});
      this.polls = 0;
      this.refresh(run);
      this.shareFiles(run, match.files);
    } catch {
      if (run !== this.run) return;
      this.set({...this.empty(), phase:'closed', locked:this.state.locked, problem:this.transport.roomProblem || 'offline',
        startFailed:start, wanted:!!listed});
    }
  }

  // Players who lack the server's own maps and mods get them through the relay, many times faster than from the game.
  // Whatever goes wrong here, the game sends them itself.
  async shareFiles(run, address) {
    if (!address || !this.archives) return;
    try {
      const files = await this.archives();
      if (run !== this.run || !files.size) return;
      const offered = await this.transport.offerFiles(files);
      if (run !== this.run) return;
      this.matchFiles(address, offered.join('\n'));
      this.shares = true;
    } catch { /* As above. */ }
  }

  stop() {
    if (this.state.phase !== 'open') return;
    ++this.run;
    clearTimeout(this.timer);
    this.transport.close(1000);
    this.set({...this.empty(), phase:'closed', locked:this.state.locked, notice:'stopped'});
    this.clear();
  }

  // The page is going away. A browser can keep it, stopped, with its connection
  // open: the players would wait in a match that stands still. When such a page
  // comes back, its game ends the match.
  leave() {
    if (this.state.phase !== 'open' && this.state.phase !== 'opening') return;
    ++this.run;
    clearTimeout(this.timer);
    this.transport.close();
    this.set({...this.empty(), phase:'none', notice:'away'});
  }

  // Nobody can reach the server any more. Those who were on it would keep their
  // places until the game's own timeout, so its next report frees them.
  clear() {
    this.clearing = true;
    this.command('');
  }

  // The connection to the relay ended by itself. The game goes on.
  disconnected() {
    if (this.state.phase !== 'open') return;
    ++this.run;
    clearTimeout(this.timer);
    this.transport.close();
    this.set({...this.empty(), phase:'closed', locked:this.state.locked, notice:'lost'});
    this.clear();
  }

  async refresh(run) {
    // The game answers with its report.
    this.command('');
    const text = await this.transport.askServer();
    if (run !== this.run) return;
    const status = CoD2GameHost.parseStatus(text);
    if (status) this.set({status, locked:status.locked});
    this.transport.probeRoom();
    if (++this.polls % CoD2GameHost.keyPolls === 0) this.askKeys(run);
    this.timer = setTimeout(() => this.refresh(run), CoD2GameHost.poll);
  }

  // Without the key server the original game lets nobody new in. The host learns it here, and when it is over.
  async askKeys(run) {
    if (this.edition !== 'stock') return;
    const answer = await this.transport.keyServer?.(this.state.address), keysSilent = answer === 'silent';
    if (run === this.run && keysSilent !== this.state.keysSilent) this.set({keysSilent});
  }

  // The game's report: whether there is a rotation, and who is in which place.
  reported(rotation, roster) {
    const players = CoD2GameHost.parseRoster(roster);
    if (this.clearing) {
      this.clearing = false;
      for (const {id, host} of players) if (!host) this.command('clientkick ' + id);
    }
    if (this.state.phase === 'open') this.set({rotation, players});
  }

  // The player has read the last notice.
  dismiss() {
    if (this.state.notice || this.state.startFailed) this.set({notice:'', startFailed:false});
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

/* A server that the player saved in the launcher and started here: its files and its settings for the game, its log,
 * and a word for the launcher when it ends without being stopped. */
globalThis.CoD2HostedServer ??= class CoD2HostedServer {
  // The game's own files stand behind it, as they do for a server of the desktop, so that a server's archive can
  // replace one of the game's. A site that brings its own game files has them in /hosted.
  static folder = '/server';
  static config = 'unbound_server.cfg';
  static lines = 2000;
  // A tab that crashes, or a browser that gives its page no time at the end, loses no more than this of the log.
  static pause = 2000;

  // What the launcher put into the encrypted store, or null.
  static read(text, options) {
    let server;
    try { server = JSON.parse(text); } catch { return null; }
    const folder = name => /^[A-Za-z0-9_-]{1,32}$/.test(name);
    const good = server && /^[\w-]{1,64}$/.test(server.id) && typeof server.name === 'string' && typeof server.config === 'string' &&
      (server.mod === '' || folder(server.mod)) && Array.isArray(server.secrets) && server.names && server.files &&
      Object.values(server.names).every(name => typeof name === 'string') &&
      Object.entries(server.files).every(([path, stored]) => {
        const [top, ...rest] = path.split('/');
        return folder(top) && rest.length && rest.every(part => part && part !== '.' && part !== '..') && /^[0-9a-f-]{36}$/.test(stored);
      });
    return good ? new CoD2HostedServer(server, options) : null;
  }

  constructor(server, {scope, storage}) {
    this.server = server;
    this.scope = scope;
    this.storage = storage;
    this.log = [];
  }

  // One tab runs a server at a time, and the launcher in another tab sees which. False when another tab has it.
  claim() {
    return new Promise((resolve, reject) => {
      navigator.locks.request('cod2-hosting:' + this.server.id, {ifAvailable:true}, lock => {
        resolve(!!lock);
        if (!lock) return;
        this.claimed = true;
        this.kept = this.storage.keepLog(this.server.id);
        this.tell();
        return new Promise(done => { this.release = done; });
      }).then(() => this.tell(), reject);
    });
  }
  // Another tab's launcher looks again when this changes.
  tell() {
    try { localStorage.setItem(this.scope + 'hosting-run', String(Date.now())); } catch { /* It looks again when it is shown. */ }
  }

  // The files stay where the browser keeps them. The settings hold a password, so they are only in memory. The archives
  // in the player's own folder stay out of a server (src/web/hosted_server.c), all but the ones named here.
  mount(FS, own = []) {
    const {folder, config} = CoD2HostedServer;
    FS.mkdirTree(folder + '/main');
    for (const path of own) FS.symlink('/opfs/home/' + path, folder + '/' + path);
    for (const [path, stored] of Object.entries(this.server.files)) {
      const place = folder + '/' + path;
      FS.mkdirTree(place.slice(0, place.lastIndexOf('/')));
      FS.symlink('/opfs/' + this.storage.directory + '/' + stored, place);
    }
    // One byte for each letter, as the game reads them.
    FS.writeFile(folder + '/main/' + config, Uint8Array.from(this.server.config, letter => {
      const code = letter.charCodeAt(0);
      return code < 256 ? code : 63;
    }));
  }
  // The server's archives by the names that its players ask for.
  async archives() {
    const files = new Map();
    for (const [path, stored] of Object.entries(this.server.files))
      if (/^[^/]+\/[^/]+\.iwd$/i.test(path)) files.set(path, await this.storage.read(stored));
    return files;
  }
  // `args` name the game's folder. It moves to the last place (fs_cdpath), and the server's takes its own.
  into(args) {
    const {folder, config} = CoD2HostedServer, base = args.indexOf('fs_basepath') + 1;
    args.push('+set', 'fs_cdpath', args[base], ...(this.server.mod ? ['+set', 'fs_game', this.server.mod] : []), '+exec', config);
    args[base] = folder;
  }

  note(value) {
    const key = this.scope + 'hosting-ended';
    try { value ? sessionStorage.setItem(key, JSON.stringify({id:this.server.id, ...value})) : sessionStorage.removeItem(key); }
    catch { /* Only the launcher's word about the end is lost. */ }
  }
  // This page has told the player already.
  static told(scope) {
    try {
      const key = scope + 'hosting-ended';
      if (!JSON.parse(sessionStorage.getItem(key))?.error) sessionStorage.removeItem(key);
    } catch { /* As above. */ }
  }

  // The game started or ended its server. Whatever it starts afterwards is not this one.
  running(on) {
    if (this.over || on === !!this.ran) return;
    if (on) {
      this.ran = true;
      this.missing = null;
      // Taken back when the server is stopped. A reload can't do that.
      this.note({});
    } else if (this.broken) this.failed();
    else this.end();
  }
  // The engine ends the server because of an error. `map` is the one it was loading then.
  broke(reason, map) {
    if (this.over || !this.claimed) return;
    this.broken = {map};
    // Its last lines can be on their way still.
    this.add('ERROR: ' + String(reason).replace(/[\x00-\x08\x0b-\x1f]/g, ''));
  }
  // The game was started for this server and shows something else.
  get idle() { return !!this.claimed && !this.ran && !this.over; }
  // The page is going away, and a browser can keep it with its lock.
  leave() {
    if (!this.over) this.save();
    this.release?.();
  }
  // What the launcher's words need when the game never ran it, or could not go on with a later map. Before the game
  // itself started, the page knows why. The engine's reason goes into the log here, as above.
  failed(reason) {
    if (this.over || !this.claimed) return null;
    const {broken} = this, start = !this.ran && this.launched;
    // The engine names a damaged first map before it runs the server.
    const first = start && !broken && /^Map maps\/mp\/([^\s"]+)\.d3dbsp /m.exec(reason)?.[1];
    if (first) this.broken = {map:first};
    const {missing} = this, map = missing || this.broken?.map;
    const words = start || this.ran && map ? {...start && {start:true},
      ...map && {map, name:this.server.names[map.toLowerCase()], ...!missing && {damaged:true}}} : null;
    if (start && reason && !broken) this.add(reason);
    this.end();
    if (this.ran || start) this.note({error:true, ...words});
    return words;
  }
  end() {
    this.over = true;
    this.note(null);
    this.release?.();
    this.save();
    this.kept?.close();
  }

  // The server's log for the player: without color codes, and never with a password in it.
  add(line) {
    if (this.over) return;
    let text = String(line).replace(/\^[0-9]/g, '');
    for (const secret of this.server.secrets) text = text.replaceAll(secret, '•••');
    // The address of this match's files is for its players only, and the engine names it when a download fails.
    text = text.replace(/(\/match\/files\/)[\w-]+/g, '$1•••');
    const missing = /Can't find map maps\/mp\/([^\s"]+)\.\w+/.exec(text)?.[1];
    if (!this.ran) this.missing ||= missing;
    this.log.push(text);
    if (this.log.length > CoD2HostedServer.lines) this.log.shift();
    this.timer ??= setTimeout(() => this.save(), CoD2HostedServer.pause);
    // The rotation named it. The engine would stand still at the end of the last map, and nobody could play on. A
    // name that somebody typed wrong changes nothing.
    this.next = /^Setting map: ([^\s"]+)\.$/.exec(text)?.[1].toLowerCase() ?? this.next;
    if (!this.ran || !missing || missing.toLowerCase() !== this.next) return;
    this.missing = missing;
    this.stuck?.();
  }
  save() {
    clearTimeout(this.timer);
    this.timer = null;
    if (this.log.length) this.kept?.write(this.log.join('\n') + '\n').catch(() => {});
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
    const over = state.phase === 'none' && !!state.notice;
    if (state.phase === 'none' && !this.ended) this.wide = false;
    // An open sheet stays until the player closes it.
    const visible = !!this.ended || (state.phase !== 'none' && (this.free() || this.wide || state.startFailed)) || (over && this.menu());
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
