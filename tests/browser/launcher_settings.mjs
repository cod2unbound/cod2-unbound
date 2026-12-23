import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
import {test} from 'node:test';
import {runInNewContext} from 'node:vm';

// The launcher's server list, settings and Game Data, without a page: the controllers the screens draw from
// (src/web/launcher/src/lib). The screens only show their state and call their methods.
const root = new URL('../../src/web/', import.meta.url);
const load = name => readFileSync(new URL(name, root), 'utf8');
const {ServerBrowser} = await import(new URL('launcher/src/lib/servers.ts', root));
const {LauncherSettings} = await import(new URL('launcher/src/lib/settings.ts', root));
const {checkFiles, checkRevision, downloadSize, reviewDownloads, trimDownloads} = await import(new URL('launcher/src/lib/game-data.ts', root));

test('server download sizes distinguish small mods from maps and use decimal units', () => {
  for (const [bytes, expected] of [
    [0, '0 B'], [322, '322 B'], [999, '999 B'], [1000, '1 KB'], [16675, '16.7 KB'],
    [999999, '1 MB'], [5746678, '5.75 MB'], [1500000000, '1.5 GB'],
  ]) assert.equal(downloadSize(bytes), expected);
});

function page({saved = {}, recent = [], favorites = [], hash = 'home', fs = {}, fetch, locks} = {}) {
  const calls = [], priorities = [];
  let reply, setupOpen = false;
  const key = 'cod2:/site/:preferences';
  const data = new Map([[key, JSON.stringify(saved)]]);
  data.set('cod2:/site/:recent', JSON.stringify(recent));
  data.set('cod2:/site/:favorites', JSON.stringify(favorites));
  const storage = {getItem: k => data.get(k) ?? null, setItem: (k, v) => data.set(k, String(v)), removeItem: k => data.delete(k)};
  const location = new URL('https://example.invalid/site/?relay=/route#' + hash);
  location.replace = () => {};
  const history = {replaceState(_state, _title, next) { location.hash = next; }};
  const shared = runInNewContext(load('game_launch.js') + '\n' + load('game_config.js') + '\n;({GameLaunch,GameConfig})',
    {URL, URLSearchParams, location, history, localStorage: storage, sessionStorage: storage, crypto, TextEncoder, TextDecoder});
  class LauncherServers {
    servers = new Map();
    unresolved = new Map();
    unanswered = new Set();
    constructor(_transport, _extended, changed) { this.changed = changed; }
    stop(_message, keepRows) { if (!keepRows) this.servers.clear(); }
    prioritize() {}
    halt(message) {
      for (const [address, server] of this.servers) if (server.pending) this.servers.delete(address);
      this.unresolved.clear();
      this.changed(message);
    }
    async ask(_relay, address) { return this.answers?.(address) ?? {result: 'silent'}; }
    keep(server) { this.servers.set(server.address, server); }
    preferList(first) { priorities.push([...first].filter(Boolean)); }
    async refresh(relay, invite, first) {
      this.preferList(first);
      calls.push(relay);
      if (invite) reply = extended => {
        this.servers.set(invite.address, {address: invite.address, extended});
        invite.join(invite.address);
      };
    }
  }
  const env = {
    ...shared, location, history, localStorage: storage, sessionStorage: storage, setTimeout, clearTimeout, AbortController,
    fetch, Cod2Fs: fs, HostedAssets: {manifest: async () => null}, LauncherServers, CoD2GameTransport: class {},
    document: {body: {dataset: {storage: 'cache'}}, baseURI: 'https://example.invalid/site/'},
    navigator: {locks, storage: {persisted: async () => false}},
  };
  const settings = new LauncherSettings(env);
  const servers = new ServerBrowser({
    paired: true, extended: true, preferences: () => settings.preferences, autoRefresh: () => settings.page.autoRefresh,
    setupOpen: () => setupOpen, launch: (...args) => shared.GameLaunch.launch(...args),
  }, env);
  // The page follows the address bar the same way on load, on hashchange and on a restored page.
  servers.navigate();
  return {
    servers, settings, data, key, calls, priorities, env, location,
    get reply() { return reply; },
    go(tab) { location.hash = tab; servers.navigate(); },
    openSetup() { setupOpen = true; },
    closeSetup(finished) { setupOpen = false; servers.setupClosed(finished); },
  };
}

const reply = (address, more) => ({address, name: '^2Oak ^7Hill', map: 'mp_carentan', mode: 'tdm', mod: '', ping: 40, pending: false,
  extended: false, players: 5, capacity: 12, ...more});

test('Stop ends a refresh where it is and keeps the servers that answered', async () => {
  const first = '192.0.2.1:28960', second = '192.0.2.2:28960', third = '192.0.2.3:28960';
  const {servers} = page({hash: 'servers', favorites: [third]});
  await servers.refresh();
  servers.list.servers.set(first, reply(first));
  servers.list.servers.set(second, reply(second, {pending: true}));
  servers.list.unresolved.set(third, {address: third, unresolved: true, pending: true});
  servers.render(true);
  assert.deepEqual({...servers.state.progress}, {answered: 1, total: 3});
  servers.halt();
  assert.equal(servers.state.refreshing, false);
  assert.equal(servers.state.progress, null);
  assert.equal(servers.state.status, 'Refresh stopped');
  assert(servers.state.updated);
  assert.deepEqual(servers.state.rows.map(row => row.address), [first]);
  assert.equal(servers.state.details.canJoin, true);
  // An address that was never reached is not called unavailable.
  servers.page = 'favorites';
  servers.list.unresolved.clear();
  servers.render();
  assert.equal(servers.state.rows[0].reason, 'Not checked yet');
});

test('one server is asked again without a refresh, and every outcome is said', async () => {
  const address = '192.0.2.1:28960';
  const {servers, calls} = page({hash: 'servers'});
  const {list} = servers;
  servers.env.GameLaunch.siteRelay = async () => '/route';
  list.servers.set(address, reply(address));
  servers.render();
  const said = async answer => {
    list.answers = () => answer;
    const asked = servers.refreshServer(address);
    assert.equal(servers.state.asking, address);
    await asked;
    assert.equal(servers.state.asking, null);
    return servers.state.notice;
  };
  assert.equal(await said({result: 'ready', server: reply(address, {players: 7})}), 'Oak Hill answered: 7 of 12 players, 40 ms.');
  assert.equal(list.servers.get(address).players, 7);
  assert.equal(await said({result: 'silent'}), 'Oak Hill didn’t answer. It may be offline or busy; try again in a moment.');
  assert.match(await said({result: 'offline'}), /^The relay didn’t answer\./);
  assert.equal(list.servers.get(address).players, 7);
  assert.deepEqual(calls, []);
  // Leaving the page drops the answer.
  servers.notify('');
  let finish;
  list.answers = () => new Promise(resolve => { finish = resolve; });
  const asked = servers.refreshServer(address);
  await new Promise(resolve => setImmediate(resolve));
  servers.pagehide();
  finish({result: 'silent'});
  await asked;
  assert.equal(servers.state.notice, '');
});

test('Clear Recent Servers forgets the recent list and its names, and nothing else', async () => {
  const address = '192.0.2.1:28960', other = '192.0.2.2:28960';
  const {servers, data} = page({hash: 'recent', recent: [address, other], favorites: [address]});
  const maple = {name: '^1Maple', map: 'mp_toujane', mode: 'sd', extended: false};
  data.set('cod2:/site/:recentInfo', JSON.stringify({[address]: {...maple, when: 5}, [other]: {...maple, when: 6}}));
  assert.deepEqual({...servers.recentAddresses()[0]}, {address, name: 'Maple', when: 5});
  servers.clearRecent();
  assert.deepEqual(servers.state.rows, []);
  assert.deepEqual([...servers.recentAddresses()], []);
  assert.equal(data.get('cod2:/site/:recent'), '[]');
  assert.deepEqual(JSON.parse(data.get('cod2:/site/:recentInfo')), {[address]: maple}, 'a favorite keeps its name on Home, without the day');
  assert.equal(data.get('cod2:/site/:favorites'), JSON.stringify([address]));
});

test('Connect to Address can add its server to Favorites', async () => {
  const address = '192.0.2.1:28960';
  const {servers, data} = page({hash: 'servers'});
  const started = [];
  servers.launchGame = target => started.push(target);
  const join = async favorite => {
    servers.openConnect();
    assert.equal(servers.state.connect.favorite, false);
    servers.setFavorite(favorite);
    servers.state.connect = {...servers.state.connect, check: 'ready', server: reply(address)};
    await servers.joinTarget();
  };
  await join(false);
  assert.equal(data.get('cod2:/site/:favorites'), '[]');
  await join(true);
  await join(true);
  assert.equal(data.get('cod2:/site/:favorites'), JSON.stringify([address]));
  assert.deepEqual(started, [address, address, address]);
});

test('no automatic refresh without an explicit opt-in, including a direct Servers link', () => {
  for (const autoRefresh of [undefined, false, 'true', 1]) {
    const p = page({saved: {page: {autoRefresh}}, hash: 'servers'});
    p.go('favorites');
    p.go('home');
    p.go('recent');
    assert.deepEqual(p.calls, []);
  }
});

test('one refresh per visit, including restored pages, and no launcher flags in a game ticket', () => {
  const p = page();
  p.settings.save(p.settings.preferences, undefined, {...p.settings.page, autoRefresh: true});
  assert.equal(JSON.parse(p.data.get(p.key)).page.autoRefresh, true);
  p.go('servers');
  p.go('favorites');
  p.go('recent');
  assert.deepEqual(p.calls, ['/route']);
  p.servers.pagehide();
  p.servers.navigate();
  assert.equal(p.calls.length, 2);
  // Back within two minutes shows the same list. Later, it is asked for again.
  p.servers.list.servers.set('192.0.2.1:28960', reply('192.0.2.1:28960'));
  p.servers.list.changed('Updated at 12:00:00');
  p.go('home');
  p.go('servers');
  assert.equal(p.calls.length, 2);
  assert.deepEqual(p.servers.state.rows.map(row => row.address), ['192.0.2.1:28960']);
  p.servers.state.updated -= 120000;
  p.go('home');
  p.go('servers');
  assert.equal(p.calls.length, 3);
  p.servers.start(null);
  const ticket = JSON.parse(p.data.get('cod2:/site/cod2x/:pending'));
  for (const field of ['page', 'autoRefresh', 'appearance', 'configName', 'downloadLimit']) assert(!(field in ticket));
});

test('a stale launcher edits only the chosen favorite and follows the saved lists without a refresh', async () => {
  const first = '192.0.2.1:28960', second = '192.0.2.2:28960';
  const {servers, env, data, calls} = page({hash: 'favorites'});
  const scope = env.GameLaunch.scope;
  servers.list.prioritize = () => {};
  for (const address of [first, second]) {
    servers.list.servers.set(address, {address, name: address, map: '', mode: '', mod: '', ping: 1});
  }
  const visible = () => servers.state.rows.map(row => row.address);
  // A second tab saves a server before this tab gets the storage event.
  data.set(scope + 'favorites', JSON.stringify([first]));
  await servers.toggleFavorite(second);
  assert.deepEqual(JSON.parse(data.get(scope + 'favorites')), [first, second]);
  assert.deepEqual(visible(), [first, second]);

  // Both tabs click Remove on the same star. Don't add it back.
  data.set(scope + 'favorites', JSON.stringify([second]));
  await servers.toggleFavorite(first);
  assert.deepEqual(visible(), [second]);
  assert.equal(servers.state.details.address, second);
  assert.equal(servers.state.details.favorite, true);

  data.delete(scope + 'favorites');
  servers.reloadSaved('other:favorites');
  assert.deepEqual(visible(), [second]);
  servers.reloadSaved(scope + 'favorites');
  assert.deepEqual(visible(), []);
  assert.equal(servers.state.details, null);
  servers.page = 'recent';
  data.set(scope + 'recent', JSON.stringify([second, first]));
  servers.reloadSaved(scope + 'recent');
  assert.deepEqual(visible(), [second, first]);
  data.clear();
  servers.reloadSaved(null);
  assert.deepEqual(visible(), []);
  assert.deepEqual(calls, []);
});

test('All Recent keeps the saved order and names when a server misses a refresh', () => {
  const saved = '192.0.2.1:2981', longer = saved + '0';
  const {servers, go, calls, data} = page({hash: 'recent', recent: [saved, longer]});
  const {list} = servers;
  list.prioritize = () => {};
  const addresses = () => servers.state.rows.map(row => row.address);
  assert.deepEqual(addresses(), [saved, longer]);
  assert.equal(servers.state.showFirst, false);
  assert.deepEqual(calls, []);
  data.set('cod2:/site/:recentInfo', JSON.stringify({
    [saved]: {name: '^3Maple ^7Club', map: 'mp_toujane', mode: 'sd', extended: false},
  }));
  list.unanswered.add(saved);
  servers.render(true);
  assert.equal(servers.state.rows[0].lastName, 'Maple Club');
  assert.equal(servers.state.rows[0].reason, 'No compatible reply');
  assert.equal(servers.state.rows[0].players, undefined);
  assert.equal(list.servers.size, 0);
  servers.choose(saved);
  assert.equal(servers.state.details.canJoin, false);
  servers.setFilter('search', saved);
  assert.deepEqual(addresses(), [saved]);
  servers.setFilter('search', 'maple');
  assert.deepEqual(addresses(), [saved]);
  servers.setFilter('active', true);
  assert.deepEqual(addresses(), []);
  servers.clearFilters();
  servers.setFilter('search', '');
  go('servers');
  assert.deepEqual(addresses(), []);
  go('recent');
  servers.choose(saved);
  list.unanswered.clear();
  list.unresolved.set(saved, {address: saved, pending: true, unresolved: true});
  servers.render(true);
  assert.deepEqual(addresses(), [saved, longer]);
  assert.equal(servers.state.details.canJoin, false);
  list.unresolved.clear();
  list.servers.set(saved, {address: saved, name: 'Birch Club', map: 'mp_brecourt', mode: 'tdm',
    mod: '', extended: false, pending: false, players: 2, capacity: 12, ping: 38});
  servers.render(true);
  assert.deepEqual(addresses(), [saved, longer]);
  assert.equal(servers.state.details.hostname, 'Birch Club');
  assert.equal(servers.state.details.canJoin, true);
  assert.deepEqual(calls, []);
});

test('a saved favorite remains removable without a reply, but only a live reply enables Join', async () => {
  const saved = '192.0.2.1:28960', other = '192.0.2.2:28960';
  const {servers, go, calls, env} = page({hash: 'favorites', favorites: [saved]});
  const {list, state: initial} = servers;
  list.prioritize = () => {};
  assert.equal(initial.showFirst, false);
  assert.deepEqual(initial.rows.map(row => row.address), [saved]);
  assert.deepEqual(calls, []);
  assert.equal(list.servers.size, 0);
  servers.choose(saved);
  assert.equal(servers.state.details.canJoin, false);
  assert.equal(servers.state.details.hostname, 'Not checked yet');
  list.unresolved.set(saved, {address: saved, pending: true, unresolved: true});
  servers.render(true);
  assert.equal(servers.state.rows.length, 1);
  assert.equal(servers.state.details.pending, true);
  list.unresolved.clear();
  list.unanswered.add(saved);
  servers.render(true);
  assert.equal(servers.state.details.hostname, 'No compatible reply');
  assert.equal(servers.state.details.canJoin, false);
  go('servers');
  assert.equal(servers.state.rows.length, 0);
  go('favorites');
  servers.setFilter('active', true);
  assert.equal(servers.state.rows.length, 0);
  servers.clearFilters();
  servers.setFilter('search', other);
  assert.equal(servers.state.rows.length, 0);
  servers.setFilter('search', saved);
  assert.equal(servers.state.rows.length, 1);
  servers.choose(saved);
  list.unanswered.clear();
  list.servers.set(saved, {address: saved, name: 'Live', map: '', mode: '', mod: '', ping: 1, pending: false});
  servers.render(true);
  assert.equal(servers.state.rows.length, 1);
  assert.equal(servers.state.details.hostname, 'Live');
  assert.equal(servers.state.details.canJoin, true);
  list.servers.clear();
  servers.render(true);
  assert.equal(servers.state.details.canJoin, false);
  await servers.toggleFavorite(saved);
  assert.equal(servers.state.rows.length, 0);
  assert.equal(servers.state.details, null);
  assert.deepEqual([...env.GameLaunch.readList('favorites')], []);
  assert.deepEqual(calls, []);
});

test('changing lists during a refresh gives priority to the visible saved addresses', () => {
  const recent = ['192.0.2.1:28960'], favorites = ['192.0.2.2:28960'];
  const p = page({recent, favorites, hash: 'servers', saved: {page: {autoRefresh: true}}});
  p.go('favorites');
  p.go('recent');
  assert.deepEqual(p.calls, ['/route']);
  assert.deepEqual(p.priorities, [[...recent, ...favorites], favorites, recent]);
});

test('editing the address search during refresh updates priority without starting another refresh', async () => {
  const favorites = ['192.0.2.1:28960'];
  const p = page({hash: 'servers', favorites});
  const target = '192.0.2.2:28960';
  p.servers.setFilter('search', target);
  assert.deepEqual(p.calls, []);
  await p.servers.refresh();
  assert.deepEqual(p.priorities.at(-1), [target, ...favorites]);
  p.servers.setFilter('search', '');
  assert.deepEqual(p.priorities.at(-1), favorites);
  p.servers.setFilter('search', '  192.0.2.3:28960  ');
  assert.deepEqual(p.priorities.at(-1), ['192.0.2.3:28960', ...favorites]);
  assert.deepEqual(p.calls, ['/route']);
});

test('manual refresh keeps the chosen game type even if no matching rows have replied', async () => {
  const p = page({hash: 'servers'});
  p.servers.state.modes = ['tdm'];
  p.servers.setFilter('mode', 'tdm');
  await p.servers.refresh();
  assert.deepEqual(p.calls, ['/route']);
  assert.deepEqual(p.servers.state.modes, ['tdm']);
  assert.equal(p.servers.state.mode, 'tdm');
});

function assertNoJoin({data}) {
  assert(!data.has('cod2:/site/cod2x/:pending'));
  assert(!data.has('cod2:/site/stock/:pending'));
  assert(!data.has('cod2:/site/:recentInfo'));
}

test('list, address and link joins keep CoD2x and ask before leaving Original', () => {
  const address = '127.0.0.1:28993';
  for (const route of ['list', 'address', 'link']) {
    for (const preferExtended of [true, false]) {
      for (const extended of [false, true, null]) {
        const p = page({hash: 'servers', saved: {preferExtended, name: 'Pat'}});
        const browser = p.servers;
        if (route === 'link') {
          p.go('join=' + address + '&name=Lee');
          p.reply(extended);
        } else {
          browser.list.servers.set(address, {address, extended});
          if (route === 'address') {
            browser.state.connect = {open: true, target: address, check: 'ready', asked: address,
              server: browser.list.servers.get(address)};
            browser.joinTarget();
          } else {
            browser.selected = address;
            browser.join();
          }
        }
        const needsSwitch = !preferExtended && extended === true;
        assert.equal(!!browser.state.switchJoin, needsSwitch, route);
        if (needsSwitch) {
          assertNoJoin(p);
          browser.answerSwitch(true);
        }
        const edition = preferExtended || needsSwitch ? 'cod2x' : 'stock';
        const ticket = JSON.parse(p.data.get('cod2:/site/' + edition + '/:pending'));
        assert.equal(ticket.address, address);
        assert.equal(ticket.edition, edition);
        assert.equal(JSON.parse(p.data.get('cod2:/site/:recentInfo'))[address].extended, extended);
        assert.equal(ticket.name, route === 'link' ? 'Lee' : 'Pat');
        assert.equal(JSON.parse(p.data.get(p.key)).preferExtended, preferExtended);
      }
    }
  }
});

test('cancelling or leaving a version question cannot start a game or record a join', () => {
  for (const action of ['cancel', 'pagehide', 'home', 'missing', 'pending']) {
    const address = '127.0.0.1:28993';
    const p = page({hash: 'join=' + address, saved: {preferExtended: false}});
    p.reply(true);
    assert(p.servers.state.switchJoin);
    if (action === 'cancel') p.servers.answerSwitch(false);
    if (action === 'pagehide') p.servers.pagehide();
    if (action === 'home') p.go('home');
    if (action === 'missing') p.servers.list.servers.clear();
    if (action === 'pending') p.servers.list.servers.get(address).pending = true;
    p.servers.answerSwitch(true);
    assert(!p.servers.state.switchJoin);
    assertNoJoin(p);
  }
});

test('a same-tab invite waits for Setup and only the latest target launches', () => {
  const p = page();
  p.openSetup();
  p.go('join=127.0.0.1:28993');
  p.go('join=127.0.0.1:28994&name=Lee');
  assert.deepEqual(p.calls, []);
  p.closeSetup(true);
  assert.deepEqual(p.calls, ['/route']);
  p.reply(true);
  const ticket = JSON.parse(p.data.get('cod2:/site/cod2x/:pending'));
  assert.equal(ticket.address, '127.0.0.1:28994');
  assert.equal(ticket.name, 'Lee');
});

test('Setup protects against a late reply and dropping the invitation prevents a launch', () => {
  for (const action of ['finish', 'cancel', 'home', 'favorites', 'pagehide']) {
    const p = page({hash: 'join=127.0.0.1:28993'});
    const stale = p.reply;
    p.openSetup();
    stale(false);
    const key = 'cod2:/site/cod2x/:pending';
    assertNoJoin(p);
    if (action === 'pagehide') p.servers.pagehide();
    if (['home', 'favorites'].includes(action)) p.go(action);
    p.closeSetup(action !== 'cancel');
    stale(false);
    assertNoJoin(p);
    if (action === 'finish') {
      assert.equal(p.calls.length, 2);
      p.reply(false);
      assert.equal(JSON.parse(p.data.get(key)).address, '127.0.0.1:28993');
    } else assert.equal(p.calls.length, 1, action);
  }
});

test('a guest can retry a timed-out invitation until leaving the list or refreshing all', async () => {
  const address = '127.0.0.1:28993', hash = 'join=' + address + '&name=Lee%20Smith';
  // The failed check ends with an empty list.
  const ended = p => { p.servers.state.refreshing = false; p.servers.render(); };
  for (const extended of [false, true]) {
    const p = page({hash, saved: {name: 'Pat'}});
    assert(!p.servers.state.showFirst);
    ended(p);
    assert(p.servers.state.showFirst);
    assert.equal(p.servers.state.firstLabel, 'Retry Join');
    assert(p.servers.state.emptyTitle.includes(address));
    const stale = p.reply;
    await p.servers.retry();
    assert(!p.servers.state.showFirst);
    assert.notEqual(p.reply, stale);
    const key = 'cod2:/site/cod2x/:pending';
    stale(extended);
    assertNoJoin(p);
    p.reply(extended);
    const ticket = JSON.parse(p.data.get(key));
    assert.equal(ticket.address, address);
    assert.equal(ticket.name, 'Lee Smith');
    assert.equal(JSON.parse(p.data.get(p.key)).name, 'Pat');
  }
  for (const action of ['refresh', 'recent', 'home']) {
    const p = page({hash});
    if (action === 'refresh') await p.servers.refresh();
    else { p.go(action); p.go('servers'); }
    ended(p);
    assert.equal(p.servers.state.firstLabel, 'Refresh Server List');
    assert(!p.servers.state.emptyTitle.includes(address));
    const previous = p.reply;
    await p.servers.retry();
    assert.equal(p.reply, previous);
  }
});

test('a late invitation reply cannot launch after the player changes lists', () => {
  const hash = 'join=127.0.0.1:28993';
  for (const extended of [false, true]) {
    const key = 'cod2:/site/cod2x/:pending';
    for (const tab of ['favorites', 'recent', 'home']) {
      const p = page({hash});
      p.go(tab);
      p.go('servers');
      p.reply(extended);
      assertNoJoin(p);
      assert.deepEqual(p.calls, ['/route']);
    }
    const auto = page({hash, saved: {page: {autoRefresh: true}}});
    auto.go('favorites');
    auto.go('recent');
    auto.reply(extended);
    assert.deepEqual(auto.calls, ['/route', '/route']);
    assertNoJoin(auto);

    const p = page({hash});
    p.reply(extended);
    assert.equal(JSON.parse(p.data.get(key)).address, '127.0.0.1:28993');
  }
});

test('Match System follows the system, and a version change keeps the page settings', () => {
  const p = page({saved: {page: {appearance: 'dark', configName: 'vargr.cfg'}}});
  const {settings} = p;
  assert.equal(settings.theme('system', false), 'dark');
  assert.equal(settings.theme('system', true), 'light');
  assert.equal(settings.theme('light', false), 'light');
  assert.equal(settings.theme(undefined, true), 'dark');
  settings.save({...settings.preferences, preferExtended: false});
  const record = JSON.parse(p.data.get(p.key));
  assert.equal(record.page.appearance, 'dark');
  assert.equal(record.page.configName, 'vargr.cfg');
  assert.equal(record.preferExtended, false);
  assert.equal(new LauncherSettings(p.env).page.configName, 'vargr.cfg');
  assert.equal(new LauncherSettings({...p.env, localStorage: {getItem() { throw Error(); }}}).problem,
    'Saved settings are unavailable. Using your game profile.');
});

test('file status checks cached file sizes only on request', async () => {
  const reads = [];
  const files = [{path: 'main/one.iwd', size: 10}, {path: 'main/two.iwd', size: 20}];
  const {env} = page({fs: {hasOpfs: () => true, getCacheMeta: async () => ({files}),
    readCached: async file => { reads.push(file.path); return {size: 10}; }}});
  const quick = await checkFiles(false, true, () => true, env);
  assert.deepEqual(reads, []);
  assert.equal(quick.state, 'ok');
  assert.equal(quick.bytes, 30);
  assert.equal(quick.folderBytes, 30);
  const checked = await checkFiles(true, true, () => true, env);
  assert.deepEqual(reads, files.map(f => f.path));
  assert.match(checked.text, /changed size/);
  assert.equal(checked.state, 'bad');
});

function hostedFiles(sizes) {
  const {env} = page({fs: {hasOpfs: () => true, getCacheMeta: async () => null}});
  const queries = [];
  const shared = {sha256: 'a'.repeat(64), size: 2_000_000};
  const extra = {sha256: 'b'.repeat(64), size: 1_000_000};
  env.HostedAssets = {
    diskDirectory: 'test-archives',
    async manifest(url) {
      queries.push(url.pathname);
      return {files: url.pathname.includes('/cod2x/') ? [shared, extra] : [shared]};
    },
  };
  env.navigator.storage.getDirectory = async () => ({
    async getDirectoryHandle(name, options) {
      assert.equal(name, 'test-archives');
      assert(!options?.create);
      if (!sizes) throw new DOMException('No storage', 'NotFoundError');
      return {async *values() {
        for (const [name, size] of sizes) yield {kind: 'file', name, getFile: async () => ({size})};
      }};
    },
  });
  return {env, queries};
}

test('Game Data counts hosted files once, checks edition sizes on request and ignores staging files', async () => {
  const sizes = new Map([['a'.repeat(64), 2_000_000], ['b'.repeat(64), 0], ['pending.tmp', 9_000_000]]);
  const {env, queries} = hostedFiles(sizes);
  const quick = await checkFiles(false, true, undefined, env);
  assert.equal(quick.bytes, 2_000_000);
  assert.equal(quick.folderBytes, 0);
  assert.match(quick.text, /2 MB/);
  assert.notEqual(quick.state, 'ok');
  assert.deepEqual(queries, []);
  const partial = await checkFiles(true, true, undefined, env);
  assert.deepEqual(queries, ['/site/stock/game-data/', '/site/cod2x/game-data/']);
  assert.match(partial.text, /Original 1.3/);
  assert.match(partial.text, /CoD2x/);
  assert.notEqual(partial.state, 'ok');
  sizes.set('b'.repeat(64), 1_000_000);
  const both = await checkFiles(true, true, undefined, env);
  assert.equal(both.bytes, 3_000_000);
  assert.equal(both.state, 'ok');
  assert.match(both.text, /3 MB/);
  sizes.set('a'.repeat(64), 100);
  assert.notEqual((await checkFiles(true, true, undefined, env)).state, 'ok');
});

test('only imported bytes can be freed by clearing a folder installation', async () => {
  const {env} = hostedFiles(new Map([['a'.repeat(64), 2_000_000]]));
  env.Cod2Fs.getCacheMeta = async () => ({files: [{size: 3_000_000, path: 'main/one.iwd'}]});
  env.Cod2Fs.readCached = async entry => entry;
  const mixed = await checkFiles(true, false, undefined, env);
  assert.equal(mixed.state, 'ok');
  assert.equal(mixed.bytes, 5_000_000);
  assert.equal(mixed.folderBytes, 3_000_000);
});

test('a manifest alone does not mean the archives are in the browser', async () => {
  const {env, queries} = hostedFiles(null);
  const checked = await checkFiles(true, false, undefined, env);
  assert.equal(checked.bytes, 0);
  assert.notEqual(checked.state, 'ok');
  assert.deepEqual(queries, ['/site/game-data/']);
});

test('a cancelled hosted storage check stops before requesting a list', async () => {
  const {env, queries} = hostedFiles(new Map([['a'.repeat(64), 2_000_000]]));
  assert.equal(await checkFiles(true, true, () => false, env), null);
  assert.deepEqual(queries, []);
});

test('only a requested, valid launcher revision establishes update status', async () => {
  for (const [result, expected] of [['a'.repeat(64), 'current'], ['b'.repeat(64), 'newer'], ['', 'failed']]) {
    let calls = 0;
    const {env} = page({fetch: async (url, options) => {
      assert.equal(url, 'launcher-revision.txt');
      assert.equal(options.cache, 'no-store');
      ++calls;
      return {ok: true, text: async () => result};
    }});
    assert.equal(calls, 0);
    assert.equal(await checkRevision('a'.repeat(64), undefined, env), expected);
    assert.equal(calls, 1);
  }
});

test('Game Data reviews only installed game-home archives under the player lock', async () => {
  const values = async function* (...files) { yield* files; };
  const makeFile = (name, size, lastModified) => ({name, kind: 'file', getFile: async () => ({size, lastModified})});
  const dir = (name, ...entries) => ({name, kind: 'directory', values: () => values(...entries)});
  const home = dir('home',
    dir('mod', makeFile('map.iwd', 100, 20), makeFile('map.iwd.tmp', 50, 5)),
    dir('main', makeFile('map.IWD', 200, 10), dir('players', makeFile('backup.iwd', 33, 4))),
    dir('players', makeFile('private.iwd', 70, 2)), makeFile('unrelated.iwd', 44, 5));
  let held = false, opens = 0;
  const {env} = page({fs: {hasOpfs: () => true, async opfsHomeDir(create) {
    assert.equal(create, false);
    assert.ok(held);
    opens++;
    return home;
  }}, locks: {async request(key, options, fn) {
    assert.equal(key, 'cod2-player-home');
    assert.equal(options.ifAvailable, true);
    held = true;
    try { return await fn({}); } finally { held = false; }
  }}});
  assert.equal(opens, 0);
  const review = await reviewDownloads(undefined, () => true, env);
  assert.equal(opens, 1);
  assert.deepEqual(review.entries.map(x => x.path), ['main/map.IWD', 'mod/map.iwd']);
  assert.match(review.info, /2 files.*300 B/);
  assert.equal(held, false);
});

test('nested server mods count separately and removal uses the reviewed folder', async () => {
  const file = size => ({
    kind: 'file', name: 'map.iwd',
    async getFile() { return {size, lastModified: size}; },
    async isSameEntry(other) { return this === other; },
  });
  const dir = (name, ...entries) => ({
    name, kind: 'directory',
    async *values() { yield* entries; },
    async getDirectoryHandle(key) { return entries.find(entry => entry.name === key); },
    async getFileHandle(key) { assert.equal(key, 'map.iwd'); return entries[0]; },
    async removeEntry(key) {
      assert.equal(name, 'cup');
      assert.equal(key, 'map.iwd');
      entries.shift();
    },
  });
  const home = dir('home', dir('mods', dir('league', file(100)), dir('cup', file(200)),
    dir('Players', file(300)), dir('profiles', file(400)), dir('demos', file(500)),
    dir('extra', dir('too-deep', file(600)))));
  const {env} = page({fs: {hasOpfs: () => true, opfsHomeDir: async () => home},
    locks: {request: async (key, options, fn) => fn({})}});
  const review = await reviewDownloads(undefined, () => true, env);
  assert.match(review.info, /2 files.*300 B/);
  assert.deepEqual(review.entries.map(x => x.path), ['mods/league/map.iwd', 'mods/cup/map.iwd']);
  const after = await reviewDownloads(review.entries[1], () => true, env);
  assert.match(after.info, /1 file.*100 B/);
  assert.equal(after.entries[0].path, 'mods/league/map.iwd');
});

test('removing a download needs exclusive access and the same unchanged file', async () => {
  let busy = false, changed = false, gone = false, held = false;
  const file = {
    name: 'map.iwd', kind: 'file',
    isSameEntry: async other => file === other,
    getFile: async () => ({size: 100, lastModified: changed ? 2 : 1}),
  };
  const mod = {
    name: 'mod', kind: 'directory',
    async *values() { if (!gone) yield file; },
    async getFileHandle(name) { assert.equal(name, file.name); return file; },
    async removeEntry(name) { assert.ok(held); assert.equal(name, file.name); gone = true; },
  };
  const home = {
    async *values() { yield mod; },
    async getDirectoryHandle(name) { assert.equal(name, mod.name); return mod; },
  };
  const {env} = page({fs: {hasOpfs: () => true, opfsHomeDir: async () => home},
    locks: {async request(key, options, fn) {
      held = !busy;
      try { return await fn(held ? {} : null); } finally { held = false; }
    }}});
  let review = await reviewDownloads(undefined, () => true, env);
  busy = true;
  const blocked = await reviewDownloads(review.entries[0], () => true, env);
  assert.match(blocked.info, /other tab/);
  assert.equal(gone, false);
  busy = false;
  review = await reviewDownloads(undefined, () => true, env);
  changed = true;
  const stale = await reviewDownloads(review.entries[0], () => true, env);
  assert.match(stale.info, /changed/);
  assert.equal(gone, false);
  review = await reviewDownloads(undefined, () => true, env);
  const removed = await reviewDownloads(review.entries[0], () => true, env);
  assert.ok(gone);
  assert.match(removed.info, /No downloaded/);
});

function downloads({limit, busy = false} = {}) {
  const MiB = 1024 * 1024;
  const removed = [];
  let held = false;
  const file = (name, mb, time) => ({
    name, kind: 'file', getFile: async () => ({size: mb * MiB, lastModified: time}),
    async isSameEntry(other) { return this === other; },
  });
  const dir = (name, ...entries) => ({
    name, kind: 'directory',
    async *values() { yield* entries; },
    async getDirectoryHandle(key) { return entries.find(e => e.name === key); },
    async getFileHandle(key) { return entries.find(e => e.name === key); },
    async removeEntry(key) {
      assert(held);
      const index = entries.findIndex(e => e.name === key);
      assert(index >= 0);
      entries.splice(index, 1);
      removed.push(name + '/' + key);
    },
  });
  const home = dir('home', dir('main', file('map.iwd', 100, 2), file('map.iwd.tmp', 800, 0),
    dir('players', file('saved.iwd', 800, 0))), dir('mods', dir('league', file('map.iwd', 101, 1))),
  dir('other', file('new.IWD', 450, 3)));
  const p = page({saved: {page: {downloadLimit: limit}},
    fs: {hasOpfs: () => true, opfsHomeDir: async () => home},
    locks: {request(key, options, fn) {
      assert.equal(key, 'cod2-player-home');
      assert.equal(options.ifAvailable, true);
      held = !busy;
      return Promise.resolve(fn(held ? {} : null)).finally(() => { held = false; });
    }},
  });
  return {...p, removed, trim: () => trimDownloads(() => p.settings.storedLimit(), p.env)};
}

test('Remove All locks once and removes only reviewed archives, including duplicate names', async () => {
  const {env, removed} = downloads();
  const review = await reviewDownloads(undefined, () => true, env);
  // A file outside the confirmed selection must survive even if it is in the new listing.
  const selected = review.entries.slice(0, 2);
  let requests = 0, scans = 0;
  const lock = env.navigator.locks.request;
  env.navigator.locks.request = (...args) => { ++requests; return lock(...args); };
  const home = await env.Cod2Fs.opfsHomeDir();
  const list = home.values;
  home.values = function () { ++scans; return list.call(this); };
  const after = await reviewDownloads(selected, () => true, env);
  assert.deepEqual(removed, ['league/map.iwd', 'main/map.iwd']);
  assert.deepEqual(after.entries.map(entry => entry.path), ['other/new.IWD']);
  assert.equal(requests, 1);
  assert.equal(scans, 1);
});

test('Remove All stops if a reviewed file was replaced or the game holds the lock', async () => {
  const {env, removed} = downloads();
  const {entries} = await reviewDownloads(undefined, () => true, env);
  const stale = entries.map((entry, i) => i === 1 ? {...entry, time: entry.time - 1} : entry);
  const result = await reviewDownloads(stale, () => true, env);
  assert.match(result.info, /changed/);
  assert.deepEqual(removed, ['league/map.iwd']);
  const busy = downloads({busy: true});
  assert.match((await reviewDownloads(entries, () => true, busy.env)).info, /other tab/);
  assert.deepEqual(busy.removed, []);
});

test('automatic download cleanup is off unless a valid limit is saved', async () => {
  for (const limit of [undefined, 0, -1, true, '512', 513]) {
    const p = downloads({limit});
    assert.equal(p.settings.storedLimit(), 0);
    assert.equal(await p.trim(), '');
    assert.deepEqual(p.removed, []);
    // Saving other settings never turns cleanup on.
    p.settings.save({...p.settings.preferences, preferExtended: false});
    assert.equal(JSON.parse(p.data.get(p.key)).page.downloadLimit, 0);
  }
});

test('a saved download limit removes only the oldest installed archives, for both editions', async () => {
  const p = downloads();
  p.settings.save(p.settings.preferences, undefined, {...p.settings.page, downloadLimit: 512});
  assert.match(await p.trim(), /Removed 2 files/);
  assert.deepEqual(p.removed, ['league/map.iwd', 'main/map.iwd']);
  p.settings.save({...p.settings.preferences, preferExtended: false});
  assert.equal(JSON.parse(p.data.get(p.key)).page.downloadLimit, 512);
  p.settings.save(p.settings.preferences, undefined, {...p.settings.page, downloadLimit: 0});
  assert.equal(JSON.parse(p.data.get(p.key)).page.downloadLimit, 0);
});

test('saved download limits apply on return, respect a busy game and ignore stale tab choices', async () => {
  const enabled = downloads({limit: 512});
  await enabled.trim();
  assert.deepEqual(enabled.removed, ['league/map.iwd', 'main/map.iwd']);
  const busy = downloads({limit: 512, busy: true});
  assert.match(await busy.trim(), /game/i);
  assert.deepEqual(busy.removed, []);
  const roomy = downloads({limit: 1024});
  await roomy.trim();
  assert.deepEqual(roomy.removed, []);
  // Another tab turned cleanup off after this one opened: saving here must not turn it back on.
  const stale = downloads({limit: 512});
  stale.data.set(stale.key, JSON.stringify({page: {downloadLimit: 0}}));
  stale.settings.save({...stale.settings.preferences, name: 'Pat'});
  await stale.trim();
  assert.deepEqual(stale.removed, []);
  assert.equal(JSON.parse(stale.data.get(stale.key)).page.downloadLimit, 0);
});

test('Download a Copy takes the active profile under the same lock as the game and exports only supported controls', async () => {
  const {profileCopy} = await import(new URL('launcher/src/lib/profile-config.ts', root));
  const reads = [];
  let held = false;
  const dir = path => ({
    async getDirectoryHandle(name, options) {
      assert(held && !options?.create);
      return dir(path + '/' + name);
    },
    async getFileHandle(name, options) {
      assert(held && !options?.create);
      reads.push(path + '/' + name);
      const text = name === 'active.txt' ? '"Second Player"\n' :
        'seta sensitivity "3.75"\nseta name "Example"\nbind w "+forward"\nexec unrelated.cfg\n';
      return {getFile: async () => new File([text], name)};
    },
  });
  const {env} = page({fs: {opfsHomeDir: async create => {
    assert.equal(create, false);
    return dir('home');
  }}, locks: {request: async (name, opts, read) => {
    assert.equal(name, 'cod2-player-home');
    assert.equal(opts.ifAvailable, true);
    held = true;
    try { return await read({}); } finally { held = false; }
  }}});
  const copy = await profileCopy(env);
  assert.equal(held, false);
  assert.deepEqual(reads, ['home/main/players/active.txt', 'home/main/players/Second Player/config_mp.cfg']);
  assert.equal(copy.script, 'seta sensitivity "3.75"\nbind w "+forward"\n');
  assert.equal(env.GameConfig.parse(copy.script).script, copy.script);
});

test('config export refuses a busy profile, creates no files and rejects ambiguous active names', async () => {
  const {profileCopy} = await import(new URL('launcher/src/lib/profile-config.ts', root));
  let reads = 0;
  let active;
  const dir = {
    async getDirectoryHandle(name) {
      assert(['main', 'players'].includes(name));
      return dir;
    },
    async getFileHandle(name) {
      assert.equal(name, 'active.txt');
      if (!active) throw new DOMException('missing','NotFoundError');
      return {getFile: async () => new File([active], name)};
    },
  };
  const {env} = page({fs: {opfsHomeDir: async () => { reads++; return dir; }},
    locks: {request: async (_name, _opts, read) => read(null)}});
  await assert.rejects(profileCopy(env), /Close the game/);
  assert.equal(reads, 0);
  env.navigator.locks.request = async (_name, _opts, read) => read({});
  await assert.rejects(profileCopy(env), /Launch/);
  for (active of ['..', '../next', 'bad\\name', 'first second', '"first" extra', 'a'.repeat(200)]) {
    await assert.rejects(profileCopy(env), /active profile/);
  }
  env.navigator.locks = undefined;
  await assert.rejects(profileCopy(env), /storage/);
});

test('switching editions cannot restore a reset config name or rename another tab’s import', () => {
  const {settings, env, data, key} = page({saved: {page: {configName: 'old.cfg'}}});
  const other = new LauncherSettings(env);
  settings.recordProfileReset();
  // The other tab can save before its storage event arrives.
  other.save({...other.preferences, preferExtended: false});
  assert.equal(other.page.configName, '');
  assert.equal(JSON.parse(data.get(key)).page.configName, '');
  settings.save(settings.preferences, env.GameConfig.parse('seta sensitivity 2'), {...settings.page, configName: 'next.cfg'});
  other.save({...other.preferences, preferExtended: true});
  assert.equal(other.page.configName, 'next.cfg');
  assert.equal(other.pending().script, settings.pending().script);
  other.cancelImport();
  assert.equal(other.page.configName, '');
});

test('cancelling successive imports restores the applied file name even after reloading Settings', () => {
  const {settings, env, key, data} = page({saved: {page: {configName: 'applied.cfg'}}});
  for (const configName of ['one.cfg', 'two.cfg']) {
    settings.save(settings.preferences, env.GameConfig.parse('seta sensitivity 2'), {...settings.page, configName});
  }
  const reloaded = new LauncherSettings(env);
  reloaded.cancelImport();
  assert.equal(reloaded.page.configName, 'applied.cfg');
  assert.equal(JSON.parse(data.get(key)).pending, undefined);
  reloaded.save(reloaded.preferences, env.GameConfig.parse('seta sensitivity 3'), {...reloaded.page, configName: 'new.cfg'});
  reloaded.pending().applied();
  const next = new LauncherSettings(env);
  next.save(next.preferences, env.GameConfig.parse('seta sensitivity 4'), {...next.page, configName: 'another.cfg'});
  next.cancelImport();
  assert.equal(next.page.configName, 'new.cfg');
});

test('reset only removes the confirmed active config and keeps current launcher choices', async () => {
  const {resetProfileConfig} = await import(new URL('launcher/src/lib/profile-config.ts', root));
  const removed = [];
  let active = 'First', modified = 12, busy = false, held = false, denied = false;
  const dir = path => ({
    async getDirectoryHandle(name, options) {
      assert(held && !options?.create);
      return dir(path + '/' + name);
    },
    async getFileHandle(name, options) {
      assert(held && !options?.create);
      return {
        path,
        isSameEntry: async other => other.path === path,
        getFile: async () => new File([name === 'active.txt' ? active : 'saved'], name, {lastModified: modified}),
      };
    },
    async removeEntry(name, options) {
      assert(held && !options?.recursive);
      if (denied) throw Error('Read only');
      removed.push(path + '/' + name);
    },
  });
  const {settings, env, data, key} = page({
    saved: {page: {configName: 'match.cfg', downloadLimit: 512}},
    fs: {opfsHomeDir: async create => {
      assert.equal(create, false);
      return dir('home');
    }},
    locks: {request: async (name, opts, task) => {
      assert.equal(name, 'cod2-player-home');
      assert.equal(opts.ifAvailable, true);
      assert.equal(opts.mode, 'exclusive');
      held = !busy;
      try { return await task(held ? {} : null); } finally { held = false; }
    }},
  });
  const reset = ask => resetProfileConfig(settings, ask, env);
  assert.equal(await reset(async name => {
    assert.equal(name, 'First');
    assert(!held);
    return false;
  }), false);
  await assert.rejects(reset(async () => { busy = true; return true; }), /other tab/);
  busy = false;
  await assert.rejects(reset(async () => { active = 'Other'; return true; }), /changed/);
  active = 'First';
  await assert.rejects(reset(async () => { modified++; return true; }), /changed/);
  denied = true;
  await assert.rejects(reset(async () => true), /Read only/);
  denied = false;
  assert.equal(settings.page.configName, 'match.cfg');
  const other = new LauncherSettings(env);
  await assert.rejects(reset(async () => {
    other.save(other.preferences, env.GameConfig.parse('seta sensitivity 2'), {...other.page, configName: 'next.cfg'});
    return true;
  }), /import/i);
  assert.equal(new LauncherSettings(env).page.configName, 'next.cfg');
  assert.deepEqual(removed, []);
  other.cancelImport();
  other.save({...other.preferences, name: 'Taylor'}, null, {...other.page, appearance: 'light'});
  assert.equal(await reset(async () => true), true);
  assert.deepEqual(removed, ['home/main/players/First/config_mp.cfg']);
  assert.equal(settings.page.configName, '');
  const after = new LauncherSettings(env);
  assert.equal(after.page.configName, '');
  assert.equal(after.preferences.name, 'Taylor');
  assert.equal(after.page.appearance, 'light');
  assert.equal(JSON.parse(data.get(key)).page.downloadLimit, 512);
});

test('Server Details checks the actual import or active profile without consuming either', async () => {
  const {configReady} = await import(new URL('launcher/src/lib/profile-config.ts', root));
  let busy = false, profile = '', held = false, reads = 0;
  const dir = {
    async getDirectoryHandle() { return dir; },
    async getFileHandle(name) {
      assert(held);
      if (!profile) throw new DOMException('Missing', 'NotFoundError');
      return {getFile: async () => new File([name === 'active.txt' ? 'Player' : profile], name)};
    },
  };
  const {settings, env, key, data} = page({
    saved: {page: {configName: 'stale.cfg'}},
    locks: {request: async (name, opts, task) => {
      assert.equal(name, 'cod2-player-home');
      assert(opts.ifAvailable);
      assert.equal(opts.mode, 'shared');
      held = !busy;
      try { return await task(held ? {} : null); } finally { held = false; }
    }},
    fs: {opfsHomeDir: async create => {
      assert(held && create === false);
      reads++;
      return dir;
    }},
  });
  const ready = () => configReady(settings, env);
  assert.equal(await ready(), false);
  profile = 'exec unrelated.cfg';
  assert.equal(await ready(), false);
  profile = 'bind w "+forward"';
  assert.equal(await ready(), true);
  busy = true;
  assert.equal(await ready(), false);
  settings.save(settings.preferences, env.GameConfig.parse('seta sensitivity 2'), {...settings.page, configName: 'new.cfg'});
  const queued = data.get(key);
  assert.equal(await ready(), false);
  busy = false;
  profile = '';
  assert.equal(await ready(), true);
  assert.equal(data.get(key), queued);
  assert.equal(reads, 3);
  data.set(key, JSON.stringify({pending: 'exec unexpected.cfg'}));
  profile = 'bind w "+forward"';
  assert.equal(await ready(), false);
  assert.equal(reads, 3);
});
