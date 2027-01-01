import assert from 'node:assert/strict';
import {execFileSync} from 'node:child_process';
import {mkdtempSync, readFileSync, rmSync, writeFileSync} from 'node:fs';
import {tmpdir} from 'node:os';
import {join} from 'node:path';
import {test} from 'node:test';
import {runInNewContext} from 'node:vm';
import {browser} from './configs_files.mjs';

// What Home, Jump to, the shortcuts and the news decide, without a page.
const root = new URL('../../src/web/', import.meta.url);
const lib = name => import(new URL('launcher/src/lib/' + name + '.ts', root));
const {NewsFeed, newsAddress, parseNews} = await lib('news');
const {actionFor, shortcutRows} = await lib('shortcuts');
const {GameTab} = await lib('game-tab');
const {attention, gameFilesHere} = await lib('attention');
const {lastMatch, matchSummaries, deleteSummaries} = await lib('last-match');
const {jumpItems, settingsPanes, settingsRows} = await lib('jump');
const {pages, hasPage} = await lib('pages');
const {PlayerKey} = await lib('player-key');
const {browserName, displaySize, issueAddress, reportLines, systemName} = await lib('report');
const {canDraw, loadoutChoices} = await lib('loadouts');

const now = new Date(2026, 11, 23, 12);
const news = file => parseNews(JSON.stringify(file), now);

test('the news file is read as plain text, newest first, with nothing from the future', () => {
  const items = news({
    items: [
      {date: '2026-11-08', title: 'Older', summary: 'Two\nlines  become one'},
      {date: '2026-12-19', title: '<b>Newest</b>', summary: 'x'.repeat(200), link: 'https://github.com/cod2unbound/x', open: 'configs'},
      {date: '2026-12-24', title: 'Tomorrow', summary: ''},
      {date: '2026-02-30', title: 'No such day', summary: ''},
      {date: '2025-12-01', title: 'Before the project', summary: ''},
      {date: '2026-12-01', summary: 'No title'},
      {date: '2026-12-02', title: 'Elsewhere', summary: '', link: 'https://example.invalid/', open: 'nowhere'},
    ],
    next: {title: 'Linux', summary: 'Later'},
  });
  assert.deepEqual(items.map(({stamp, title}) => [stamp, title]),
    [['19 DEC', '<b>Newest</b>'], ['02 DEC', 'Elsewhere'], ['08 NOV', 'Older'], ['NEXT', 'Linux']]);
  assert.equal(items[0].summary.length, 160);
  assert.equal(items[0].open, 'configs');
  assert.deepEqual([items[1].link, items[1].open], [null, null], 'only GitHub links and known places');
  assert.equal(items[2].summary, 'Two lines become one');
  assert.throws(() => parseNews('[]', now), /damaged/);
  assert.throws(() => parseNews(JSON.stringify({pad: 'x'.repeat(66_000)}), now), /too large/);
  assert.equal(news({items: Array.from({length: 9}, (_, day) => ({date: `2026-12-0${day + 1}`, title: 'n'}))}).length, 5);
});

test('the news keep the line that ships with the page until the file arrives', async () => {
  const asked = [];
  const answers = [new Response('no', {status: 500}), new Response(JSON.stringify({items: [{date: '2026-12-19', title: 'Out now'}]}))];
  const feed = new NewsFeed({fetch: async (address, options) => { asked.push([address, options.credentials, options.referrerPolicy]); return answers.shift(); }});
  assert.equal(feed.state.items[0].title, 'CoD2 Unbound in your browser');
  await feed.load(now);
  assert.equal(feed.state.state, 'failed');
  assert.equal(feed.state.checked, null, 'a file that did not come was not checked');
  assert.equal(feed.state.items.length, 1);
  await feed.load(now);
  assert.deepEqual([feed.state.state, feed.state.items[0].title, feed.state.checked], ['ready', 'Out now', now]);
  assert.deepEqual(asked[0], [newsAddress, 'omit', 'no-referrer']);
});

test('one key does one thing, and the browser keeps its own', () => {
  const press = (key, more = {}) => ({key, altKey: false, ctrlKey: false, metaKey: false, shiftKey: false, repeat: false, isComposing: false, ...more});
  const mac = event => actionFor(event, true), other = event => actionFor(event, false);
  assert.deepEqual(['1', '2', ',', '/', 'r', 'L', 'f', 'Enter'].map(key => mac(press(key))),
    ['home', 'servers', 'settings', 'find', 'refresh', 'connect', 'favorite', 'join']);
  assert.equal(mac(press('?', {shiftKey: true})), 'shortcuts');
  assert.equal(mac(press('/', {shiftKey: true})), 'find', 'some keyboards need Shift for the slash');
  assert.equal(mac(press('R', {shiftKey: true})), null);
  assert.equal(mac(press('k', {metaKey: true})), 'jump');
  assert.equal(mac(press('k', {ctrlKey: true})), null, 'Control belongs to the Mac');
  assert.equal(other(press('k', {ctrlKey: true})), 'jump');
  assert.equal(other(press('Enter', {ctrlKey: true})), 'launch');
  for (const key of ['r', 'l', '1', 't']) assert.equal(mac(press(key, {metaKey: true})), null, `Command ${key} is the browser's`);
  for (const state of ['repeat', 'isComposing', 'altKey']) assert.equal(mac(press('r', {[state]: true})), null);
  const missingPage = ['3', '4'].filter((key, index) => !hasPage(['library', 'configs'][index]));
  for (const key of missingPage) assert.equal(mac(press(key)), null, 'no key for a page that is not there');
  assert.deepEqual(shortcutRows(false).find(({title}) => title === 'Launch').keys, ['Ctrl', '↩']);
  assert.equal(shortcutRows(true).filter(({title}) => ['Home', 'Servers', 'Library', 'Configs'].includes(title)).length, pages.length);
});

test('Home notices a game in another tab and that it ended', async () => {
  const page = browser();
  const tab = new GameTab(page.env);
  const seen = [];
  tab.subscribe(() => seen.push(tab.state.running));
  await tab.look();
  assert.deepEqual(seen, []);
  const quit = await page.play();
  const looking = tab.look();
  await new Promise(done => tab.subscribe(done));
  assert.deepEqual(seen, [true]);
  await quit();
  await looking;
  assert.deepEqual(seen, [true, false]);
  await new GameTab({navigator: {}}).look();
});

test('one warning at a time: missing files before a full browser', async () => {
  const files = [{path: 'main/a.iwd', size: 3}, {path: 'main/b.iwd', size: 5}, {path: 'main/c.iwd', size: 7}];
  const env = (kept, left, meta = {files}) => ({
    navigator: {storage: {estimate: async () => ({usage: 4e9, quota: 4e9 + left})}},
    Cod2Fs: {hasOpfs: () => true, getCacheMeta: async () => meta, readCached: async ({path}) => {
      if (!(path in kept)) throw Error('gone');
      return {size: kept[path]};
    }},
  });
  const whole = {'main/a.iwd': 3, 'main/b.iwd': 5, 'main/c.iwd': 7};
  assert.equal(await attention(env(whole, 38e9)), null);
  assert.equal((await attention(env({'main/a.iwd': 3, 'main/b.iwd': 4}, 1e6))).title, '2 game files are missing');
  assert.equal((await attention(env({...whole, 'main/a.iwd': 0}, 38e9))).title, '1 game file is missing');
  const low = await attention(env(whole, 40e6));
  assert.deepEqual([low.kind, low.title], ['storage', 'Storage is nearly full']);
  assert.match(low.spoken, /about 40 MB left/);
  const brave = env(whole, 0);
  brave.navigator.storage.estimate = async () => ({usage: 4e9, quota: 2 ** 31});
  assert.equal(await attention(brave), null, 'the figure that Brave tells every site is no limit');
  assert.equal(await attention(env({}, 38e9, null)), null, 'nothing was copied here, so nothing is missing');
});

test('Home knows whether the game has its files here', async () => {
  const asked = [];
  const env = ({meta = null, lists = {}, storage = 'cache', opfs = true} = {}) => ({
    document: {body: {dataset: {storage}}, baseURI: 'https://site.test/play/'},
    Cod2Fs: {hasOpfs: () => opfs, getCacheMeta: async () => { if (meta instanceof Error) throw meta; return meta; }},
    HostedAssets: {manifest: async url => { asked.push(url.pathname); return lists[url.pathname] ?? null; }},
  });
  const both = ['stock/', 'cod2x/'];
  assert.equal(await gameFilesHere(both, env({meta: {files: [{size: 1}]}})), true);
  assert.deepEqual(asked, [], 'files that were copied need no question to the site');
  assert.equal(await gameFilesHere(both, env()), false);
  assert.deepEqual(asked, ['/play/stock/game-data/', '/play/cod2x/game-data/']);
  assert.equal(await gameFilesHere(both, env({lists: {'/play/stock/game-data/': {}}})), false);
  assert.equal(await gameFilesHere([''], env({lists: {'/play/game-data/': {}}})), true);
  assert.equal(await gameFilesHere([''], env({meta: Error('blocked')})), true, 'no answer is not a missing file');
  assert.equal(await gameFilesHere([''], env({storage: 'direct'})), true);
  assert.equal(await gameFilesHere([''], env({opfs: false})), true);
  const blocked = env();
  blocked.Cod2Fs.hasOpfs = () => { throw Error('Storage access blocked'); };
  assert.equal(await gameFilesHere(both, blocked), true, 'a refused storage probe does not mean files are missing');
});

const match = more => JSON.stringify({
  schemaVersion: 1, endedAt: '2026-12-22T19:30:00Z', endReason: 'mapChange', map: 'mp_toujane', mode: 'sd', serverAddress: '192.0.2.1:28960',
  durationSeconds: 1290, frameCount: 0, frameTimeP50MS: null, frameTimeP99MS: null, frameTimeMaxMS: null, frameTimeHistogramLimitMS: null,
  framesUnderCap: null, capSampleFrames: 0, capFPS: 0, pingAverageMS: 38.4, pingMaximumMS: 60, pingSamples: 10, packetsReceived: 1000,
  packetsLost: 0, packetLossPercent: 0, snapshotsReceived: 100, hitchCount: 0, hitchesOmitted: 0, hitches: [], ruleHints: {}, ...more,
});

test('the last match is the newest one the game wrote whole', async () => {
  const page = browser();
  assert.deepEqual(await matchSummaries(page.env), [], 'no folder yet');
  const home = await page.env.Cod2Fs.opfsHomeDir(true);
  const stats = await (await home.getDirectoryHandle('main', {create: true})).getDirectoryHandle('stats', {create: true});
  const file = await stats.getFileHandle('matches.jsonl', {create: true});
  file.data = new TextEncoder().encode([match({map: 'mp_carentan'}), match(), '{"cut": '].join('\n'));
  const last = lastMatch(await matchSummaries(page.env), now);
  assert.deepEqual([last.title, last.ping], ['Toujane · Search & Destroy', '38 ms']);
  assert.equal(last.when.toUpperCase(), 'YESTERDAY · 21 MIN');
  assert.equal(lastMatch([]), null);

  const quit = await page.play();
  await assert.rejects(deleteSummaries(page.env), /Close the game/);
  assert.equal(stats.children.size, 1);
  await quit();
  await deleteSummaries(page.env);
  assert.equal(stats.children.size, 0);
  await deleteSummaries(page.env);
});

const answered = (address, more) => ({address, name: '^2Northern ^7Lights', map: 'mp_toujane', mode: 'tdm', mod: '', ping: 46, pending: false,
  extended: true, players: 18, capacity: 24, ...more});
const source = more => ({servers: [], recent: [], loadouts: [], refreshing: false, launchKeys: '⌘↩', ...more});

test('Jump to finds servers, loadouts, settings and actions by their visible names', () => {
  const servers = [answered('192.0.2.1:28960', {ping: 90}), answered('192.0.2.2:28960', {name: 'Great North Road', map: 'mp_carentan', ping: 61}),
    answered('192.0.2.3:28960', {name: 'North, still asked', pending: true})];
  const found = jumpItems(source({servers, loadouts: [{id: 'Main', name: 'Main', inUse: true}]}), ' NORTH ');
  assert.deepEqual(found.map(({title, detail}) => [title, detail]), [
    ['Great North Road', 'Carentan · 18/24 · 61 ms'], ['Northern Lights', 'Toujane · 18/24 · 90 ms'],
  ]);
  assert.equal(jumpItems(source({loadouts: [{id: 'Main', name: 'Main', inUse: true}]}), 'mai')[0].detail, 'Loadout · used for your next game');
  assert.deepEqual(jumpItems(source(), 'refresh').map(({section, title}) => [section, title]),
    [['Settings', 'Refresh the server list when Servers opens'], ['Actions', 'Refresh Server List']]);
  assert.deepEqual(jumpItems(source({refreshing: true}), 'refresh').map(({section}) => section), ['Settings']);
  assert.deepEqual(jumpItems(source(), 'zzz'), []);

  const start = jumpItems(source({servers, recent: [1, 2, 3, 4].map(n => ({address: `192.0.2.${n}:28960`, name: 'Old', map: ''}))}), '');
  assert.deepEqual(start.map(({section}) => section), [...Array(3).fill('Servers'), ...Array(6).fill('Actions')]);
  assert.equal(new Set(jumpItems(source({servers}), 'e').map(({id}) => id)).size, jumpItems(source({servers}), 'e').length, 'every row has its own id');
});

test('on the starting card the gold button leads to what helps, and home only where nothing does', async () => {
  const {startButtons, serversPage} = await lib('start-card');
  // From left to right; the last one has the focus.
  const card = state => startButtons({progress: 0.5, ...state}).map(({act, label, gold}) => `${act}: ${label}${gold ? ' (gold)' : ''}`);
  const failed = 'Why it failed.';
  for (const [state, buttons] of [
    [{}, ['back: Cancel']],
    [{offerSetup: 'key'}, ['help: Replace CD Key…', 'back: Cancel']],
    [{failed}, ['back: Back to Home (gold)']],
    [{failed, offerSetup: false}, ['back: Back to Home (gold)']],
    [{failed, offerSetup: true}, ['back: Back to Home', 'help: Set Up Again… (gold)']],
    [{failed, offerSetup: 'key'}, ['back: Back to Home', 'help: Enter CD Key… (gold)']],
    [{failed, server: {map: 'mp_old_mill', called: 'LAN night', log: ''}}, ['back: Back to Hosting (gold)']],
    [{failed, server: {called: 'LAN night', log: 'one'}}, ['log: Download Log', 'back: Back to Hosting (gold)']],
    [{failed, punkbuster: ''}, ['back: Back to Servers (gold)']],
  ]) assert.deepEqual(card(state), buttons);
  // Back to the list the game was started from; a link or Home has none.
  for (const [back, list] of [['', 'servers'], ['#home', 'servers'], ['#servers', 'servers'], ['#favorites', 'favorites'], ['#recent', 'recent']])
    assert.equal(serversPage('https://example.invalid/site/index.html' + back), 'https://example.invalid/site/index.html#' + list);
});

test('Escape cancels a start, and a start that failed keeps its card', async () => {
  const {escapeCancels} = await lib('start-card');
  const cancels = (event = {}, state = {}) => escapeCancels({progress: 0.5, ...state}, {key: 'Escape', ...event});
  assert.equal(cancels(), true);
  assert.equal(cancels({}, {offerSetup: 'key'}), true);
  for (const event of [{key: 'Enter'}, {key: ' '}, {repeat: true}, {isComposing: true}, {defaultPrevented: true},
    {altKey: true}, {ctrlKey: true}, {metaKey: true}, {shiftKey: true}])
    assert.equal(cancels(event), false, JSON.stringify(event));
  for (const offerSetup of [false, true, 'key'])
    assert.equal(cancels({}, {failed: 'Why it failed.', offerSetup}), false);
});

test('every row Jump to knows is in the pane it names', () => {
  const screens = ['settings', 'settings-data', 'settings-privacy', 'settings-advanced', 'settings-cod2x', 'name-field']
    .map(name => readFileSync(new URL(`launcher/src/components/${name}.tsx`, root), 'utf8')).join('\n');
  for (const [title, pane] of settingsRows) {
    assert(settingsPanes.some(({id}) => id === pane), pane);
    assert(screens.includes(`"${title}"`), `${title} is a row in Settings`);
  }
});

test('the page only ever shows the end of the CD key', async () => {
  let stored = '';
  const env = {PlayerKeyStore: class { load = async () => stored; save = async key => { stored = key; }; forget = async () => { stored = ''; }; }};
  const {keyChecksum} = await lib('key');
  const make = first => first + keyChecksum(first).toUpperCase();
  const [one, two] = [make('TESTTESTTESTTEST'), make('ABCDABCDABCDABCD')];
  const key = new PlayerKey(env);
  assert.equal(key.state.lastFour, null);
  await key.load();
  assert.equal(key.state.lastFour, '');
  await key.replace(one.toLowerCase().replace(/(.{4})/g, '$1 '));
  assert.equal(stored, one);
  assert.deepEqual(key.state, {lastFour: one.slice(-4)});
  await assert.rejects(key.replace('AAAA BBBB'), /isn’t a valid/);
  assert.equal(stored, one, 'the old key stays');
  await key.replace(two);
  assert.deepEqual(key.state, {lastFour: two.slice(-4)});
  await key.forget();
  assert.deepEqual([stored, key.state.lastFour], ['', '']);
});

test('only Safari is said to clear a site after a week, and Esc leaves full screen wherever a page can’t hold it', async () => {
  const {clearsAfterWeek, escapeNote, fullScreenNote} = await lib('browser-notes');
  const chrome = 'Mozilla/5.0 (Macintosh; Intel Mac OS X 10_15_7) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/156.0.0.0 Safari/537.36';
  const safari = 'Mozilla/5.0 (Macintosh; Intel Mac OS X 10_15_7) AppleWebKit/605.1.15 (KHTML, like Gecko) Version/27.1 Safari/605.1.15';
  const firefox = 'Mozilla/5.0 (X11; Linux x86_64; rv:161.0) Gecko/20100101 Firefox/161.0';
  assert.deepEqual([chrome, chrome + ' Edg/156.0.0.0', firefox, safari].map(userAgent => clearsAfterWeek({userAgent})), [false, false, false, true]);
  const holds = {userAgent: chrome, keyboard: {lock() {}}};
  assert.match(escapeNote(holds), /^In this tab, /);
  assert.match(fullScreenNote(holds), /more of your keys/);
  // Brave has the name and null behind it.
  for (const env of [{userAgent: safari}, {userAgent: firefox}, {userAgent: chrome, keyboard: {}}, {userAgent: chrome, keyboard: null}]) {
    assert.match(escapeNote(env), /leaves full screen/);
    assert.doesNotMatch(fullScreenNote(env), /more of your keys/);
    assert.match(fullScreenNote(env), /next click in the game brings it back/);
  }
});

test('a report names the browser and never the player', () => {
  const agents = {
    'Chrome 156': 'Mozilla/5.0 (Macintosh; Intel Mac OS X 10_15_7) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/156.0.0.0 Safari/537.36',
    'Edge 156': 'Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/156.0.0.0 Safari/537.36 Edg/156.0.0.0',
    'Firefox 151': 'Mozilla/5.0 (X11; Linux x86_64; rv:151.0) Gecko/20100101 Firefox/151.0',
    'Safari 27.1': 'Mozilla/5.0 (Macintosh; Intel Mac OS X 10_15_7) AppleWebKit/605.1.15 (KHTML, like Gecko) Version/27.1 Safari/605.1.15',
  };
  for (const [name, userAgent] of Object.entries(agents)) assert.equal(browserName({userAgent}), name);
  // Brave calls itself Chrome, and tells every site a made-up screen.
  const brave = {userAgent: agents['Chrome 156'], brave: {}}, screen = {width: 1440, height: 900};
  assert.equal(browserName(brave), 'Brave 156');
  assert.equal(displaySize({screen, devicePixelRatio: 2, navigator: brave}), null);
  assert.deepEqual(displaySize({screen, devicePixelRatio: 2, navigator: {userAgent: agents['Chrome 156']}}), {width: 2880, height: 1800});
  assert.deepEqual(Object.values(agents).map(userAgent => systemName({userAgent})), ['macOS', 'Windows', 'Linux', 'macOS']);
  const facts = {version: '0.6.0', editions: ['CoD2x 1.4.6.8', 'Original 1.3'], browser: 'Chrome 156', system: 'macOS', graphics: 'Direct3D 9', window: '1440 × 900'};
  assert.deepEqual(reportLines(facts), ['CoD2 Unbound 0.6.0, in the browser', 'CoD2x 1.4.6.8 · Original 1.3', 'Chrome 156 · macOS', 'Graphics: Direct3D 9 · Picture: 1440 × 900']);
  const address = new URL(issueAddress(facts));
  assert.equal(address.origin + address.pathname, 'https://github.com/cod2unbound/cod2-unbound/issues/new');
  assert.deepEqual([...address.searchParams.keys()].toSorted(), ['browser', 'game_versions', 'graphics_display', 'system', 'template', 'version']);
});

test('Home reads the loadouts by itself, and names a size only when the loadout does', async () => {
  const page = browser();
  assert.deepEqual(await loadoutChoices(page.env), [], 'no folder yet');
  const {ProfileFiles} = await lib('configs-files');
  const {Configs} = await lib('configs');
  const configs = new Configs(new ProfileFiles(page.env), 'cod2x');
  await configs.open(null);
  await configs.create('Main');
  await configs.create('Scrim nights');
  await configs.create('Odd');
  for (const [id, mode] of [['Main', '2560x1440'], ['Odd', '5120x2880']]) {
    await configs.show(id);
    await configs.edit('Changed Resolution', ({document}) => ({document: document.setSetting('r_mode', mode)}));
  }
  assert.equal(configs.state.failure, null);
  const choices = await loadoutChoices(page.env);
  assert.deepEqual(choices.map(({id, name, size, inUse}) => [id, name, size && `${size.width}x${size.height}`, inUse]),
    [['Main', 'Main', '2560x1440', true], ['Odd', 'Odd', '5120x2880', false], ['Scrim_nights', 'Scrim nights', null, false]]);
  assert.deepEqual(choices.map(({id}) => id), configs.state.loadouts.map(({id}) => id), 'the same ones in the same order as in Configs');
  assert.deepEqual(choices.filter(({size}) => size).map(({size}) => canDraw(size)), [true, false]);
  await configs.use('Odd');
  assert.deepEqual((await loadoutChoices(page.env)).filter(({inUse}) => inUse).map(({id}) => id), ['Odd']);
});

test('extra launch options reach the game as settings and nothing else', () => {
  const session = new Map();
  const storage = {getItem: key => session.get(key) ?? null, setItem: (key, value) => session.set(key, value), removeItem: key => session.delete(key)};
  const location = new URL('https://example.invalid/site/');
  location.replace = href => { location.href = href; };
  const GameLaunch = runInNewContext(readFileSync(new URL('game_launch.js', root), 'utf8') + '\n;GameLaunch',
    {URL, URLSearchParams, location, localStorage: storage, sessionStorage: storage, crypto});
  const options = text => Array.from(GameLaunch.launchOptions(text), pair => [...pair]);
  assert.deepEqual(options('+set com_introplayed 1\r\n\n  developer=0\nseta cg_fov 80\ndeveloper 1'),
    [['com_introplayed', '1'], ['cg_fov', '80'], ['developer', '1']], 'the last line for a name counts');
  for (const line of ['nextmap', '+connect 192.0.2.1', 'cl_cdkey ABCD', 'RCON_PASSWORD x', 'r_mode 1', 'fs_homepath /tmp', 'cl_matchSummaries 1'])
    assert.throws(() => options(line), /one “dvar value” per line/, line);
  for (const value of ['1 +quit', 'a;quit', '"a', "it's", 'a\\b', 'caf\u00e9', 'x'.repeat(513)]) assert.throws(() => options('cg_fov ' + value), /can’t contain/, value);
  assert.throws(() => options(Array.from({length: 13}, (_, n) => `a${n} 1`).join('\n')), /12 extra options/);

  GameLaunch.launch('192.0.2.1:28960', {name: 'Pat', display: 'window', renderer: 'dx7', extraOptions: 'cg_fov 80', matchSummaries: false});
  assert.deepEqual([...GameLaunch.prepare().args], ['+set', 'name', '"Pat"', '+set', 'r_fullscreen', '0', '+set', 'r_rendererPreference', 'dx7',
    '+set', 'cl_matchSummaries', '0', '+set', 'cg_fov', '"80"', '+connect', '192.0.2.1:28960']);
  assert.throws(() => GameLaunch.launch(null, {extraOptions: 'password x'}), /per line/);
});

test('Jump back in keeps what a server last said, favorites included', async () => {
  const {savedServers} = await lib('home-servers');
  const [north, south, quiet] = ['192.0.2.1:28960', '192.0.2.2:28960', '192.0.2.3:28960'];
  const info = {[north]: {name: '^2North', map: 'mp_toujane', mode: 'tdm', extended: true, when: Date.now()}};
  const browser = {
    recent: [north, quiet], favorites: new Set([south, north]),
    list: {servers: new Map([[south, answered(south, {extended: false})]]), unanswered: new Set([quiet])},
    env: {GameLaunch: {scope: 's:'}, localStorage: {getItem: () => JSON.stringify(info)}},
  };
  assert.deepEqual(savedServers(browser, 'recent').map(({name, meta, when, silent, favorite}) => [name, meta, when, silent, favorite]), [
    ['^2North', 'Toujane · Team Deathmatch · CoD2x', 'Today', false, true], ['', 'Didn’t answer', '', true, false],
  ]);
  assert.deepEqual(savedServers(browser, 'favorites').map(({meta, when}) => [meta, when]), [
    ['Toujane · Team Deathmatch · Original 1.3', '18 / 24'], ['Toujane · Team Deathmatch · CoD2x', ''],
  ]);
  // The list of the last visit says how full a server was. What was heard since then names it.
  for (const address of [north, south]) browser.list.servers.set(address, answered(address, {map: 'mp_burgundy', pending: true, kept: true}));
  assert.deepEqual(savedServers(browser, 'favorites').map(({meta, when}) => [meta, when]), [
    ['Burgundy · Team Deathmatch · CoD2x', '18 / 24'], ['Toujane · Team Deathmatch · CoD2x', '18 / 24'],
  ]);
});

test('files are saved to the computer as one ZIP that others can open', async t => {
  const {bundle, savedFiles} = await lib('save-files');
  const page = browser();
  assert.deepEqual(await savedFiles(['loadouts', 'media'], page.env), []);
  let folder = await page.env.Cod2Fs.opfsHomeDir(true);
  for (const name of ['main', 'demos']) folder = await folder.getDirectoryHandle(name, {create: true});
  (await folder.getFileHandle('caf\u00e9.dm_1', {create: true})).data = new TextEncoder().encode('recording');
  (await folder.getFileHandle('.moving', {create: true})).data = new Uint8Array(4);
  const found = await savedFiles(['loadouts', 'media'], page.env);
  assert.deepEqual(found.map(({path}) => path), ['main/demos/caf\u00e9.dm_1']);
  const archive = await bundle([...found, {path: 'main/players/Main/config_mp.cfg', file: new File(['seta name "x"'], 'config_mp.cfg')}]);
  const folderPath = mkdtempSync(join(tmpdir(), 'cod2-save-'));
  t.after(() => rmSync(folderPath, {recursive: true}));
  const path = join(folderPath, 'files.zip');
  writeFileSync(path, new Uint8Array(await archive.arrayBuffer()));
  const script = 'import json,sys,zipfile\nz=zipfile.ZipFile(sys.argv[1])\nassert z.testzip() is None\nprint(json.dumps({n:z.read(n).decode() for n in z.namelist()}))';
  assert.deepEqual(JSON.parse(execFileSync('python3', ['-c', script, path])),
    {'main/demos/caf\u00e9.dm_1': 'recording', 'main/players/Main/config_mp.cfg': 'seta name "x"'});
});

test('launcher shortcuts respect controls from a different document', async () => {
  const {keyIsTaken, returnIsTaken} = await lib('shortcuts');
  const field = runInNewContext('({nodeType: 1, closest(selector) { return selector.includes("input") ? this : null; }})');
  const button = runInNewContext('({nodeType: 1, closest(selector) { return selector.includes("button") ? this : null; }})');
  const page = {querySelector: () => null, body: {inert: false}};
  assert.equal(keyIsTaken(field, page), true);
  assert.equal(returnIsTaken(button), true);
  assert.equal(keyIsTaken(null, page), false);
  assert.equal(returnIsTaken({nodeType: 3}), false);
});
