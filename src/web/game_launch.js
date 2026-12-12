/* One tab, one launch. Neither the URL nor the server name supplies console text. */
const GameLaunch = (() => {
  const root = new URL('./', location.href);
  const scope = 'cod2:' + root.pathname + ':';
  const ticket = scope + 'pending';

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

  function settings({name = '', display = ''} = {}) {
    // linux_common joins argv with spaces before the engine splits commands on "+".
    if (typeof name !== 'string' || name !== name.trim() || !/^[a-zA-Z0-9 ._()^|[\]{}!@#=-]{0,31}$/.test(name))
      throw Error('Use up to 31 characters. Letters, numbers, spaces and color codes are supported.');
    if (!['', 'window', 'fullscreen'].includes(display)) throw Error('Invalid display choice.');
    return {name, display};
  }

  function launch(address, options) {
    if (address !== null && !endpoint(address)) throw Error('Choose a listed server.');
    const target = page('cod2.html');
    const id = crypto.randomUUID();
    sessionStorage.setItem(ticket, JSON.stringify({id, address, ...settings(options)}));
    target.hash = 'launch=' + id;
    location.replace(target.href);
  }

  function consume() {
    const id = new URLSearchParams(location.hash.slice(1)).get('launch');
    if (!id) return null;
    const data = JSON.parse(sessionStorage.getItem(ticket));
    if (!data || id !== data.id) return null;
    sessionStorage.removeItem(ticket);
    history.replaceState(null, '', page('cod2.html').href);
    if (data.address !== null && !endpoint(data.address)) return null;
    const {name, display} = settings(data);
    const args = [];
    if (name) args.push('+set', 'name', '"' + name + '"');
    if (display) args.push('+set', 'r_fullscreen', display === 'fullscreen' ? '1' : '0');
    if (data.address) args.push('+connect', data.address);
    return {args, home:page('index.html').href};
  }

  function readList(key) {
    try {
      const items = JSON.parse(localStorage.getItem(scope + key));
      if (Array.isArray(items)) return [...new Set(items.filter(endpoint))];
    } catch { /* Storage may be disabled. */ }
    return [];
  }

  function remember(address) {
    if (!endpoint(address)) return;
    try {
      const recent = readList('recent').filter(value => value !== address);
      localStorage.setItem(scope + 'recent', JSON.stringify([address, ...recent].slice(0, 10)));
    } catch { /* Losing a recent entry must never interrupt a match. */ }
  }

  return {launch, consume, settings, endpoint, scope, readList, remember};
})();
