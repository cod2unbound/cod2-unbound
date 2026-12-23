/* One tab, one launch. Neither the URL nor the server name supplies console text. */
const GameLaunch = (() => {
  const root = new URL('./', location.href);
  const scopeFor = url => 'cod2:' + new URL('./', url).pathname + ':';
  const scope = scopeFor(root);
  let recentScope = scope;
  const editions = new Set([
    // export-begin: app
    'stock', 'cod2x',
    // export-end
  ]);

  // The operator supplies only port numbers. Keep the page's hostname and
  // transport security even when resuming a Join from a different edition.
  const relays = [...new Set('@COD2_WEB_RELAY_PORTS@'.split(','))]
    .filter(port => /^[1-9][0-9]{0,4}$/.test(port) && +port <= 65535)
    .map(port => {
      const relay = new URL('/route', root);
      relay.port = port;
      return relay.href;
    });

  async function siteRelay(preferred, signal) {
    if (signal?.aborted) return null;
    if (relays.includes(preferred)) return preferred;
    if (relays.length <= 1) return relays[0] || null;
    const results = await Promise.all(relays.map(async relay => {
      const samples = [];
      const url = new URL('/ping', relay);
      try {
        for (let i=0; i<3; ++i) {
          if (signal?.aborted) return null;
          const timeout = AbortSignal.timeout(900);
          const start = performance.now();
          const response = await fetch(url, {
            cache:'no-store', credentials:'omit', redirect:'error', referrerPolicy:'no-referrer',
            signal:signal ? AbortSignal.any([signal, timeout]) : timeout,
          });
          if (response.status !== 204) return null;
          samples.push(performance.now()-start);
        }
        // A fresh TLS connection or a single fast response can skew a mean.
        return {relay, delay:samples.sort((a,b) => a-b)[1]};
      } catch { return null; }
    }));
    if (signal?.aborted) return null;
    return results.filter(Boolean).sort((a,b) => a.delay-b.delay)[0]?.relay || null;
  }

  function page(file, search = location.search) {
    const target = new URL(file, root);
    const params = new URLSearchParams(search);
    for (const key of ['relay', 'hostRelay']) {
      if (params.get(key)) target.searchParams.set(key, params.get(key));
    }
    return target;
  }

  function endpoint(value) {
    if (typeof value !== 'string') return false;
    const match = /^(\d{1,3}(?:\.\d{1,3}){3}):([1-9]\d{0,4})$/.exec(value);
    return !!match && +match[2] <= 65535 &&
      match[1].split('.').every(n => String(+n) === n && +n <= 255);
  }

  function settings({name = '', display = '', renderer = '', preferExtended = true} = {}) {
    // linux_common joins argv with spaces before the engine splits commands on "+".
    if (typeof name !== 'string' || name !== name.trim() || !/^[a-zA-Z0-9 ._()^|[\]{}!@#=-]{0,31}$/.test(name))
      throw Error('Use up to 31 characters. Letters, numbers, spaces and color codes are supported.');
    if (!['', 'window', 'fullscreen'].includes(display)) throw Error('Invalid display choice.');
    if (!['', 'dx7', 'dx9'].includes(renderer)) throw Error('Invalid graphics choice.');
    if (typeof preferExtended !== 'boolean') throw Error('Invalid game version.');
    return {name, display, renderer, preferExtended};
  }

  // Invitations are explicit launcher fragments. Never accept commands,
  // edition, ports for the relay or persistent settings from an invitation.
  function invitation(hash) {
    const params = new URLSearchParams(hash.slice(1));
    if (params.has('invite') || !params.has('join')) return null;
    const address = params.get('join');
    if (!endpoint(address) || params.getAll('join').length !== 1 || params.getAll('name').length > 1 ||
        [...params.keys()].some(key => key !== 'join' && key !== 'name'))
      throw Error('Invalid server link. Use #join=IPv4:port with an optional player name.');
    return {address, name:settings({name:params.get('name') ?? ''}).name};
  }

  // A friend's invitation carries one random code and nothing else. It is
  // never a command, an address or a setting, and only an HTTPS page can use it.
  const inviteCode = code => typeof code === 'string' && /^[a-f0-9]{32}$/.test(code);

  function friendInvitation(hash) {
    const params = new URLSearchParams(hash.slice(1));
    if (!params.has('invite')) return null;
    const code = params.get('invite');
    if (location.protocol !== 'https:' || !inviteCode(code) || params.size !== 1)
      throw Error('This link isn’t complete.');
    return code;
  }

  function inviteLink(code, home) {
    const link = new URL(home);
    if (!inviteCode(code) || link.origin !== location.origin || link.protocol !== 'https:' ||
        link.username || link.password || !link.pathname.endsWith('/index.html'))
      throw Error('Invalid invitation.');
    link.search = '';
    link.hash = 'invite=' + code;
    return link.href;
  }

  // One word for the invitation page about how the player came back to it.
  // It names a state the page knows, never text to show.
  const inviteNotes = new Set(['left', 'setup', 'ended', 'full', 'offline']);
  function noteInvite(note, homeScope = scope) {
    try { sessionStorage.setItem(homeScope + 'inviteNote', note); }
    catch { /* The invitation still opens, without the explanation. */ }
  }
  function takeInviteNote() {
    try {
      const note = sessionStorage.getItem(scope + 'inviteNote');
      sessionStorage.removeItem(scope + 'inviteNote');
      return inviteNotes.has(note) ? note : '';
    } catch { return ''; }
  }

  function backToInvite(code, home, note) {
    noteInvite(note, scopeFor(home));
    location.replace(inviteLink(code, home));
  }

  const gamePath = edition => edition ? edition + '/cod2.html' : 'cod2.html';

  function launch(address, options, edition = '', relay, invite) {
    if (invite !== undefined && (!inviteCode(invite) || address !== null || location.protocol !== 'https:'))
      throw Error('This link isn’t complete.');
    if (address !== null && !endpoint(address)) throw Error('Choose a listed server.');
    if (edition !== '' && !editions.has(edition)) throw Error('Invalid game version.');
    // An invitation always uses the site it was opened on.
    const target = invite ? page(gamePath(edition), '') : page(gamePath(edition));
    const id = crypto.randomUUID();
    const request = JSON.stringify({
      id, address, edition, invite, relay:address && relays.includes(relay) ? relay : undefined, ...settings(options),
    });
    try { sessionStorage.setItem(scopeFor(target) + 'pending', request); }
    catch (error) {
      if (error?.name === 'QuotaExceededError')
        throw Error('Browser storage is full. Free some space, then try again.');
      throw Error('Allow site storage in this browser to start the game.');
    }
    // Desktop Safari restores the Mac arrow on a URL change, even over
    // cursor:none, until the mouse moves. Publish the final URL first.
    // Keep only the ticket ID in this history entry so consuming a Join
    // won't change the URL again. Other browsers keep the direct handoff.
    if (globalThis.navigator?.vendor === 'Apple Computer, Inc.' &&
        navigator.userAgent.includes('Macintosh') && navigator.userAgent.includes('Safari/')) {
      history.replaceState({cod2Starting:id}, '', target.href);
      document.body.inert = true;
      // Let WebKit finish its cursor reset, then paint the hidden cursor
      // before reloading at the new address. Timers also run in hidden tabs.
      setTimeout(() => {
        document.documentElement.style.cursor = 'none';
        setTimeout(() => location.reload(), 50);
      }, 100);
      return;
    }
    target.hash = 'launch=' + id;
    location.replace(target.href);
  }

  // The starting card runs in the launcher folder. The parent game page
  // carries the relay choices and owns the pending request for its edition.
  const ownGame = game => game.origin === root.origin &&
    ['', ...editions].some(edition => game.pathname === new URL(gamePath(edition), root).pathname);
  function startingId(game) {
    if (!game.hash && globalThis.parent?.location.href === game.href)
      return parent.history.state?.cod2Starting;
    return new URLSearchParams(game.hash.slice(1)).get('launch');
  }

  // The invitation a start belongs to, for a card that offers setup first.
  function startInvite(gameURL) {
    const game = new URL(gameURL);
    if (!ownGame(game)) return null;
    let code;
    try {
      const id = startingId(game);
      if (id) {
        const data = JSON.parse(sessionStorage.getItem(scopeFor(game) + 'pending'));
        if (data?.id === id) code = data.invite;
      } else if (globalThis.parent?.location.href === game.href) code = parent.history.state?.cod2Invite;
    } catch { /* Setup still opens, without the invitation. */ }
    return inviteCode(code) ? code : null;
  }

  function cancelStart(gameURL) {
    const game = new URL(gameURL);
    if (!ownGame(game)) return new URL('index.html', root).href;
    const id = startingId(game);
    if (id) {
      const ticket = scopeFor(game) + 'pending';
      try {
        if (JSON.parse(sessionStorage.getItem(ticket))?.id === id) sessionStorage.removeItem(ticket);
      } catch { /* A storage failure must still let the player go home. */ }
    }
    return page('index.html', game.search).href;
  }

  // Reload can be the way back to the menu after a failed Join. Keep only
  // the launcher layout on this history entry, never the invitation or args.
  let reloadEdition = globalThis.history?.state?.cod2Launcher;
  function reloadHome() {
    if (location.hash || location.pathname !== page('cod2.html').pathname) return null;
    if (reloadEdition !== '' && !(editions.has(reloadEdition) &&
        root.pathname.endsWith('/' + reloadEdition + '/'))) return null;
    return page(reloadEdition ? '../index.html' : 'index.html');
  }
  // A match joined from an invitation ends with its page. Show the invitation
  // again instead of the game's menu. Only a click there joins once more.
  function reopenInvite() {
    const code = globalThis.history?.state?.cod2Invite, home = inviteCode(code) && reloadHome();
    if (!home || location.protocol !== 'https:') return false;
    backToInvite(code, home, 'left');
    return true;
  }
  function menuAfterReload() {
    const home = reloadHome();
    if (!home) return null;
    const homeScope = scopeFor(home);
    return {args:[], address:null, relay:null, home:home.href, scope:homeScope,
      commit() {
        reloadEdition = undefined;
        recentScope = homeScope;
      }};
  }

  function prepare() {
    const id = location.hash ? new URLSearchParams(location.hash.slice(1)).get('launch')
      : globalThis.history?.state?.cod2Starting;
    if (!id) return menuAfterReload();
    const ticket = scope + 'pending';
    let request, data;
    try {
      request = sessionStorage.getItem(ticket);
      data = JSON.parse(request);
      if (!data || id !== data.id) return null;
    } catch (error) {
      if (error?.name === 'SyntaxError') return null;
      throw Error('Could not read the launch request. Allow site storage in this browser, then reload.');
    }
    if (data.address !== null && !endpoint(data.address)) return null;
    if (data.invite !== undefined && (location.protocol !== 'https:' || data.address !== null ||
        data.relay !== undefined || !inviteCode(data.invite))) return null;
    if (data.edition && (!editions.has(data.edition) || !root.pathname.endsWith('/' + data.edition + '/'))) return null;
    const home = page(data.edition ? '../index.html' : 'index.html');
    const homeScope = scopeFor(home);
    const {name, display, renderer} = settings(data);
    const args = [];
    if (name) args.push('+set', 'name', '"' + name + '"');
    if (display) args.push('+set', 'r_fullscreen', display === 'fullscreen' ? '1' : '0');
    if (renderer) args.push('+set', 'r_rendererPreference', renderer);
    if (data.address) args.push('+connect', data.address);
    const relay = data.address && relays.includes(data.relay) ? data.relay : null;
    // Archive and profile preparation can fail before the engine runs. Leave
    // the request in this tab until a reload would actually repeat the Join.
    function commit() {
      if (sessionStorage.getItem(ticket) !== request)
        throw Error('The launch request changed. Start again from the launcher.');
      sessionStorage.removeItem(ticket);
      history.replaceState({cod2Launcher:data.edition || '', ...(data.invite ? {cod2Invite:data.invite} : {})},
        '', page('cod2.html').href);
      recentScope = homeScope;
      // A server link can start a game before the first visit to Home.
      try { sessionStorage.setItem(homeScope+'launched','1'); } catch { /* Optional hint. */ }
    }
    // The match is over, or never opened. Later reloads show the game's menu.
    function forgetInvite() {
      const {cod2Invite, ...state} = history.state || {};
      if (cod2Invite) history.replaceState(state, '', location.href);
    }
    function returnToInvite(note) {
      if (sessionStorage.getItem(ticket) === request) sessionStorage.removeItem(ticket);
      forgetInvite();
      backToInvite(data.invite, home, note);
    }
    return {args, home:home.href, scope:homeScope, relay, address:data.address, commit,
      ...(data.invite ? {invite:data.invite, forgetInvite, returnToInvite} : {})};
  }

  // Older game pages consume the launch in one step.
  function consume() {
    const launch = prepare();
    launch?.commit();
    return launch;
  }

  function readList(key, prefix = scope) {
    try {
      const items = JSON.parse(localStorage.getItem(prefix + key));
      if (Array.isArray(items)) return [...new Set(items.filter(endpoint))];
    } catch { /* Storage may be disabled. */ }
    return [];
  }

  function remember(address, map, mode) {
    if (!endpoint(address)) return;
    try {
      const recent = readList('recent', recentScope).filter(value => value !== address);
      localStorage.setItem(recentScope + 'recent', JSON.stringify([address, ...recent].slice(0, 10)));
      // A server can rotate several times after its last directory reply.
      // Keep the listed name, edition and join time, even on a mixed-edition join.
      if (!map || !mode) return;
      const key = recentScope + 'recentInfo';
      const info = JSON.parse(localStorage.getItem(key) || '{}');
      const listed = info?.[address];
      if (!listed || (listed.map === map && listed.mode === mode)) return;
      info[address] = {...listed, map, mode};
      localStorage.setItem(key, JSON.stringify(info));
    } catch { /* Losing a recent entry must never interrupt a match. */ }
  }

  return {launch, cancelStart, prepare, consume, settings, endpoint, invitation, friendInvitation, inviteLink,
          noteInvite, takeInviteNote, startInvite, reopenInvite, scope, readList, remember, siteRelay,
          proxyZpam: '@WEB_ZPAM_PROXY@' === '1', httpMirrors: '@WEB_HTTP_MIRRORS@' === '1'};
})();
