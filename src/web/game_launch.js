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

  // Extra launch options, one "dvar value" per line, as the desktop reads them.
  // Each line becomes one +set; the engine takes 32 in all and the page needs
  // some for itself.
  const ownDvars = new Set(['r_mode','fs_basepath','fs_homepath','password','cl_cdkey','cdkey','dpi',
    'r_renderer','r_rendererpreference','r_renderscale','r_metalfx','r_hdr','cl_matchsummaries']);
  function launchOptions(text = '') {
    if (typeof text !== 'string') throw Error('Invalid launch options.');
    const options = new Map();
    for (const raw of text.split('\n')) {
      const line = raw.trim().replace(/^\+?seta? /i, '').trim();
      if (!line) continue;
      const [, name = '', rest = ''] = /^([^=\s]+)\s*[=\s]\s*(.*)$/.exec(line) || [];
      const plain = name.toLowerCase();
      if (!/^[a-z_][a-z0-9_]{0,63}$/i.test(name) || ownDvars.has(plain) || /password|codkey/.test(plain))
        throw Error('Extra launch options use one “dvar value” per line. Paths, passwords and the graphics choice are set elsewhere.');
      if (rest.length > 512 || /[^\x20-\x7e]|["';\\+]/.test(rest))
        throw Error('Values can’t contain quotes, separators or control characters.');
      options.delete(name);
      options.set(name, rest);
    }
    const list = [...options];
    if (list.length > 12 || list.reduce((sum, [name, value]) => sum + name.length + value.length + 12, 0) >= 1500)
      throw Error('The game can take 12 extra options at a start. Remove some.');
    return list;
  }

  // The steps of Settings > Display > Render scale: how much of the display's size the game draws its 3D picture
  // with, in percent. Anything else is full size, as on the desktop.
  const renderScales = Object.freeze([100, 85, 75, 67, 50]);

  function settings({name = '', display = '', renderer = '', renderScale = 100, preferExtended = true, extraOptions = '', matchSummaries = true} = {}) {
    // linux_common joins argv with spaces before the engine splits commands on "+".
    if (typeof name !== 'string' || name !== name.trim() || !/^[a-zA-Z0-9 ._()^|[\]{}!@#=-]{0,31}$/.test(name))
      throw Error('Use up to 31 characters. Letters, numbers, spaces and color codes are supported.');
    if (!['', 'window', 'fullscreen'].includes(display)) throw Error('Invalid display choice.');
    if (!['', 'dx7', 'dx9'].includes(renderer)) throw Error('Invalid graphics choice.');
    if (typeof preferExtended !== 'boolean') throw Error('Invalid game version.');
    if (typeof matchSummaries !== 'boolean') throw Error('Invalid match summaries choice.');
    launchOptions(extraOptions);
    return {name, display, renderer, renderScale:renderScales.includes(renderScale) ? renderScale : 100, preferExtended, extraOptions, matchSummaries};
  }

  // Invitations are explicit launcher fragments: a server's address or host
  // name, with port 28960 unless it names another. Never accept commands,
  // edition, a password or persistent settings from an invitation.
  function invitation(hash) {
    const params = new URLSearchParams(hash.slice(1));
    if (!params.has('join')) return null;
    const [, host, port = '28960'] = /^([a-z0-9.-]{1,253})(?::([1-9][0-9]{0,4}))?$/.exec(params.get('join').toLowerCase()) || [];
    const address = host + ':' + port;
    // Digits and dots alone are an IPv4 address or a mistake, never a name.
    if (!host || port > 65535 || (/^[0-9.]+$/.test(host) && !endpoint(address)) || params.getAll('join').length !== 1 || params.getAll('name').length > 1 ||
        [...params.keys()].some(key => key !== 'join' && key !== 'name'))
      throw Error('Invalid server link. Use #join= with an address, an optional port and an optional player name.');
    return {address, name:settings({name:params.get('name') ?? ''}).name};
  }

  const gamePath = edition => edition ? edition + '/cod2.html' : 'cod2.html';

  // `password` and `hosted` name what the encrypted store keeps for this one
  // start: a password to join with, or a server to host with its own. What
  // they stand for is in no request, address or command line.
  const handed = id => typeof id === 'string' && /^[0-9a-f-]{36}$/.test(id);

  // A recording in the player's own folder, and where on its time line to begin. The name becomes an engine
  // argument, so it holds nothing that the game could read as another command. A recording with any other name
  // is watched from the one copy that Library made of it, and its own name only leads back to its page.
  function recordingOf(value) {
    if (value === undefined) return null;
    const {name, time = 0, copied = false} = value ?? {};
    if (typeof name !== 'string' || typeof copied !== 'boolean' ||
        !(copied ? /^[^/\\\p{Cc}]{1,250}\.dm_1$/iu : /^[A-Za-z0-9_-][A-Za-z0-9_.-]{0,240}\.dm_1$/i).test(name) ||
        !Number.isInteger(time) || time < 0 || time > 1209600000) throw Error('Invalid launch request.');
    return {name, time, copied};
  }

  // The lists of servers a join can begin from. Home is the launcher's plain address.
  const serverLists = new Set(['#servers', '#favorites', '#recent']);

  // `loadout` names the choice that stands for this server only; Cod2Fs.settleConnection keeps it.
  function launch(address, options, edition = '', relay, password, recording, hosted, loadout) {
    if (address !== null && !endpoint(address)) throw Error('This server address isn’t valid.');
    if (password !== undefined && (address === null || !handed(password))) throw Error('Invalid launch request.');
    if (loadout !== undefined && (address === null || !handed(loadout))) throw Error('Invalid launch request.');
    if (recordingOf(recording) && address !== null) throw Error('Invalid launch request.');
    if (hosted !== undefined && (address !== null || recording !== undefined || !handed(hosted))) throw Error('Invalid launch request.');
    if (edition !== '' && !editions.has(edition)) throw Error('Invalid game version.');
    const target = page(gamePath(edition));
    const id = crypto.randomUUID();
    const request = JSON.stringify({
      id, address, edition, password, recording, hosted, loadout, relay:address && relays.includes(relay) ? relay : undefined,
      from:address && serverLists.has(location.hash) ? location.hash : undefined, ...settings(options),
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

  // The launcher as the player left it: Home, the recording that was watched, or the server that was started.
  function homeOf(home, recording, hosted) {
    const target = new URL(home);
    if (recording) target.hash = 'library/demos/' + encodeURIComponent(recording.name);
    else if (hosted) target.hash = 'hosting';
    return target;
  }

  // Cancel leads there too, and a join that is given up leads to the list it began from.
  const backTo = ({recording, hosted, from}) =>
    homeOf(page('index.html'), recordingOf(recording), hosted).hash || (serverLists.has(from) ? from : '');

  // The starting card runs in the launcher folder. The parent game page
  // carries the relay choices and owns the pending request for its edition.
  function cancelStart(gameURL) {
    const game = new URL(gameURL);
    if (game.origin !== root.origin ||
        !['', ...editions].some(edition => game.pathname === new URL(gamePath(edition), root).pathname))
      return new URL('index.html', root).href;
    const back = page('index.html', game.search);
    let id = new URLSearchParams(game.hash.slice(1)).get('launch');
    if (!game.hash && globalThis.parent?.location.href === game.href) {
      const state = parent.history.state;
      id = state?.cod2Starting;
      // The game has taken its request by now and left the place here.
      if (typeof state?.cod2Back === 'string') back.hash = state.cod2Back;
    }
    if (id) {
      const ticket = scopeFor(game) + 'pending';
      try {
        const request = JSON.parse(sessionStorage.getItem(ticket));
        if (request?.id === id) {
          sessionStorage.removeItem(ticket);
          back.hash = backTo(request);
          return back.href;
        }
      } catch { /* A storage failure must still let the player go home. */ }
    }
    return back.href;
  }

  // Reload can be the way back to the menu after a failed Join. Keep only
  // the launcher layout and the way back on this history entry, never the
  // invitation or args.
  let reloadEdition = globalThis.history?.state?.cod2Launcher;
  function menuAfterReload() {
    if (location.hash || location.pathname !== page('cod2.html').pathname) return null;
    if (reloadEdition !== '' && !(editions.has(reloadEdition) &&
        root.pathname.endsWith('/' + reloadEdition + '/'))) return null;
    const home = page(reloadEdition ? '../index.html' : 'index.html');
    const homeScope = scopeFor(home);
    return {args:[], address:null, relay:null, home:home.href, scope:homeScope, reloaded:true,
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
    if (data.password !== undefined && (data.address === null || !handed(data.password))) return null;
    if (data.loadout !== undefined && (data.address === null || !handed(data.loadout))) return null;
    let recording;
    try { recording = recordingOf(data.recording); } catch { return null; }
    if (recording && data.address !== null) return null;
    if (data.hosted !== undefined && (data.address !== null || recording || !handed(data.hosted))) return null;
    if (data.edition && (!editions.has(data.edition) || !root.pathname.endsWith('/' + data.edition + '/'))) return null;
    const home = page(data.edition ? '../index.html' : 'index.html');
    const homeScope = scopeFor(home);
    const {name, display, renderer, renderScale, extraOptions, matchSummaries} = settings(data);
    const args = [];
    if (name) args.push('+set', 'name', '"' + name + '"');
    if (display) args.push('+set', 'r_fullscreen', display === 'fullscreen' ? '1' : '0');
    if (renderer) args.push('+set', 'r_rendererPreference', renderer);
    if (renderScale !== 100) args.push('+set', 'r_renderScale', String(renderScale));
    if (!matchSummaries) args.push('+set', 'cl_matchSummaries', '0');
    for (const [option, value] of launchOptions(extraOptions)) {
      // A saved server names its own mod and folders.
      if (data.hosted && /^fs_/i.test(option)) continue;
      args.push('+set', option, '"' + value + '"');
    }
    if (data.address) args.push('+connect', data.address);
    if (recording) args.push('+demo', recording.copied ? '.watching/recording.dm_1' : recording.name, ...(recording.time ? [String(recording.time)] : []));
    // A recording needs no relay. Naming one spares it the timing requests, and the game's own server list still finds it.
    const relay = data.address && relays.includes(data.relay) ? data.relay : recording ? relays[0] || null : null;
    // Archive and profile preparation can fail before the engine runs. Leave
    // the request in this tab until a reload would actually repeat the Join.
    function commit() {
      if (sessionStorage.getItem(ticket) !== request)
        throw Error('The launch request changed. Start again from the launcher.');
      sessionStorage.removeItem(ticket);
      const cod2Back = backTo(data) || undefined;
      history.replaceState({cod2Launcher:data.edition || '', ...cod2Back && {cod2Back}}, '', page('cod2.html').href);
      recentScope = homeScope;
      // A server link can start a game before the first visit to Home.
      try { sessionStorage.setItem(homeScope+'launched','1'); } catch { /* Optional hint. */ }
    }
    return {args, home:homeOf(home, recording, data.hosted).href, scope:homeScope, relay, address:data.address, password:data.password, hosted:data.hosted, loadout:data.loadout, copied:!!recording?.copied, commit};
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
      localStorage.setItem(recentScope + 'recent', JSON.stringify([address, ...recent].slice(0, 30)));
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

  return {launch, cancelStart, prepare, consume, settings, launchOptions, endpoint, invitation, scope, readList, remember, siteRelay,
          proxyZpam: '@WEB_ZPAM_PROXY@' === '1', httpMirrors: '@WEB_HTTP_MIRRORS@' === '1'};
})();
