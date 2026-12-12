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

  function page(file) {
    const target = new URL(file, root);
    const params = new URLSearchParams(location.search);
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

  function launch(address, options, edition = '') {
    if (address !== null && !endpoint(address)) throw Error('Choose a listed server.');
    if (edition !== '' && !editions.has(edition)) throw Error('Invalid game version.');
    const target = page(edition ? edition + '/cod2.html' : 'cod2.html');
    const id = crypto.randomUUID();
    sessionStorage.setItem(scopeFor(target) + 'pending', JSON.stringify({id, address, edition, ...settings(options)}));
    target.hash = 'launch=' + id;
    location.replace(target.href);
  }

  function consume() {
    const id = new URLSearchParams(location.hash.slice(1)).get('launch');
    if (!id) return null;
    const ticket = scope + 'pending';
    const data = JSON.parse(sessionStorage.getItem(ticket));
    if (!data || id !== data.id) return null;
    sessionStorage.removeItem(ticket);
    history.replaceState(null, '', page('cod2.html').href);
    if (data.address !== null && !endpoint(data.address)) return null;
    if (data.edition && (!editions.has(data.edition) || !root.pathname.endsWith('/' + data.edition + '/'))) return null;
    const home = page(data.edition ? '../index.html' : 'index.html');
    recentScope = scopeFor(home);
    const {name, display, renderer} = settings(data);
    const args = [];
    if (name) args.push('+set', 'name', '"' + name + '"');
    if (display) args.push('+set', 'r_fullscreen', display === 'fullscreen' ? '1' : '0');
    if (renderer) args.push('+set', 'r_rendererPreference', renderer);
    if (data.address) args.push('+connect', data.address);
    return {args, home:home.href, scope:recentScope};
  }

  function readList(key, prefix = scope) {
    try {
      const items = JSON.parse(localStorage.getItem(prefix + key));
      if (Array.isArray(items)) return [...new Set(items.filter(endpoint))];
    } catch { /* Storage may be disabled. */ }
    return [];
  }

  function remember(address) {
    if (!endpoint(address)) return;
    try {
      const recent = readList('recent', recentScope).filter(value => value !== address);
      localStorage.setItem(recentScope + 'recent', JSON.stringify([address, ...recent].slice(0, 10)));
    } catch { /* Losing a recent entry must never interrupt a match. */ }
  }

  return {launch, consume, settings, endpoint, scope, readList, remember};
})();
