import assert from 'node:assert/strict';
import {createServer} from 'node:http';
import {after, before, beforeEach, test} from 'node:test';
import {runInNewContext} from 'node:vm';
import {readFileSync} from 'node:fs';
import {Locks, PrivateFolder} from './configs_files.mjs';

// Crash reports and usage data against a stand-in on this computer. Nothing here knows a real address or key.
const lib = name => import(new URL('../../src/web/launcher/src/lib/' + name + '.ts', import.meta.url));
const {UsageData} = await lib('usage-data');
const {isUsageEvent, usageCapture, usageFacts} = await lib('usage-events');
const {CrashSender, sendable} = await lib('crash-reports');
const {crashService, usageService} = await lib('services');
const {settingChanges, configsScreen, recordStart, recordEnd} = await lib('usage-watch');
const {crashText, crashName} = await lib('crash-text');
const {contacts} = await lib('contacts');
const {tipPage, tips} = await lib('tips');
const {LauncherSettings} = await lib('settings');
const root = new URL('../../', import.meta.url);
const source = name => readFileSync(new URL(name, root), 'utf8');

let server, base, requests = [], waiting = [], reply = 200;
before(async () => {
  server = createServer(async (request, response) => {
    let body = '';
    for await (const part of request) body += part;
    requests.push({url: request.url, headers: request.headers, body});
    waiting.shift()?.();
    if (reply === 'stall') return response.on('close', () => requests.push('closed'));
    response.writeHead(reply).end('{}');
  });
  await new Promise(done => server.listen(0, '127.0.0.1', done));
  base = `http://127.0.0.1:${server.address().port}`;
});
after(() => { server.closeAllConnections(); server.close(); });
beforeEach(() => { requests = []; waiting = []; reply = 200; });
const nextRequest = () => new Promise(done => waiting.push(done));
const pause = (time = 20) => new Promise(done => setTimeout(done, time));

const facts = {app: '0.6.0', browser: 'Chrome 156', system: 'macOS', display_width: 2880, display_height: 1800, language: 'en'};
const uuid = /^[0-9a-f]{8}-[0-9a-f]{4}-4[0-9a-f]{3}-[89ab][0-9a-f]{3}-[0-9a-f]{12}$/;

/** One browser with any number of tabs. Its timers run when the test says so. */
function browser() {
  const values = new Map();
  const locks = new Locks();
  const localStorage = {getItem: key => values.get(key) ?? null, setItem: (key, value) => values.set(key, String(value)), removeItem: key => values.delete(key)};
  let now = Date.parse('2026-12-23T18:30:40Z');
  const tab = () => {
    const {GameLaunch, GameConfig} = runInNewContext(`${source('src/web/game_launch.js')}\n${source('src/web/game_config.js')}\n;({GameLaunch,GameConfig})`,
      {URL, URLSearchParams, location: new URL('https://site.test/'), localStorage, sessionStorage: localStorage, crypto, history: {replaceState() {}}});
    const timers = new Map();
    let last = 0;
    const env = {
      GameLaunch, GameConfig, localStorage, location: new URL('https://site.test/'), navigator: {locks}, fetch,
      setTimeout: (run, delay) => { timers.set(++last, {run, delay}); return last; }, clearTimeout: id => timers.delete(id),
    };
    const settings = new LauncherSettings(env);
    const usage = new UsageData({service: usageService('phc_standin', base), settings, facts: () => facts, now: () => now}, env);
    return {settings, usage, env, timers, run() { for (const [id, {run}] of [...timers]) { timers.delete(id); run(); } }};
  };
  return {values, tab, scope: 'cod2:/:', later: minutes => { now += minutes * 60_000; }};
}

test('only events and fields from the list can be recorded', () => {
  for (const [name, fields] of [
    ['app opened', {}], ['screen opened', {screen: 'Settings › Privacy'}], ['server joined', {how: 'from a link'}], ['server joined', {how: 'from the list', game: 'CoD2x'}],
    ['game started', {game: 'Original 1.3', renderer: 'DirectX 7', display_mode: 'in the tab'}], ['setting changed', {setting: 'CD key'}],
    ['setting changed', {setting: 'Appearance', value: 'dark'}], ['setting changed', {setting: 'Match summaries', value: true}], ['player setup viewed', {setup_id: 'harrow'}],
  ]) assert(isUsageEvent(name, fields), JSON.stringify([name, fields]));
  for (const [name, fields] of [
    ['app opened', {name: 'Sgt. Morrow'}], ['chat', {}], ['toString', {}], ['screen opened', {screen: 'Servers › 203.0.113.9:28960'}], ['screen opened', {}],
    ['server joined', {how: 'from the list', address: '203.0.113.9:28960'}], ['server joined', {game: 'CoD2x'}], ['server joined', {how: 'from the list', game: 'zPAM'}],
    ['setting changed', {setting: 'CD key', value: 'D4KT'}], ['setting changed', {setting: 'Extra launch options', value: '+set rcon_password x'}],
    ['setting changed', {setting: 'Match summaries', value: 'true'}], ['setting changed', {setting: 'constructor'}], ['player setup viewed', {setup_id: 'My Setup'}],
    ['game ended', {how: 'closed normally', minutes: 1.5}], ['error shown', {kind: 'Could not open C:\\Users\\me'}], ['app opened', null],
  ]) assert(!isUsageEvent(name, fields), JSON.stringify([name, fields]));
  assert.deepEqual(usageFacts({app: 'my build', browser: 'Chrome/156 (me)', system: 'macOS 27 on a Mac', display_width: -4, display_height: NaN, language: 'en-GB'}),
    {app: 'unknown', browser: 'unknown', system: 'unknown', display_width: 0, display_height: 0, language: 'unknown'});
  assert.equal(usageFacts({app: '0.6.0+12.g9b86c940'}).app, '0.6.0');
  assert.equal(usageFacts({browser: 'Brave 159'}).browser, 'Brave 159');
});

test('without a yes nothing is kept and no request is sent, whatever happens on the page', async () => {
  for (const answer of [null, false]) {
    const {values, tab, scope} = browser();
    const {usage, timers, run} = tab();
    usage.start();
    if (answer === false) assert(usage.answer(false, 'setup'));
    usage.record('screen opened', {screen: 'Servers'});
    usage.record('game started', {game: 'CoD2x', renderer: 'Direct3D 9', display_mode: 'full screen'});
    usage.gameEnded('crashed', Date.now());
    usage.hold(true);
    usage.hold(false);
    run();
    await pause();
    assert.equal(timers.size, 0);
    assert(!values.has(`${scope}usage`));
    assert.equal(usage.state.visitor, null);
    assert.equal(usage.resetNumber(), false);
  }
  assert.deepEqual(requests, []);
});

test('a yes sends each event once, with exactly these fields', async () => {
  const {values, tab, scope, later} = browser();
  const {usage, run} = tab();
  usage.start();
  assert(usage.answer(true, 'settings'));
  later(3);
  usage.record('server joined', {how: 'from the list', game: 'CoD2x'});
  usage.record('server joined', {how: 'from the list', address: '203.0.113.9'});
  const arrived = nextRequest();
  run();
  await arrived;
  await pause();
  const [{url, headers, body}] = requests;
  assert.equal(url, '/batch/');
  assert.equal(headers['content-type'], 'application/json');
  assert(!headers.cookie && !headers.referer);
  const {api_key: key, batch, ...more} = JSON.parse(body);
  assert.deepEqual([key, more, batch.length], ['phc_standin', {}, 2]);
  const {visitor} = usage.state;
  assert.match(visitor, uuid);
  const common = {...facts, $process_person_profile: false, $lib: 'cod2unbound-browser'};
  assert.deepEqual(batch.map(({uuid: id, ...event}) => (assert.match(id, uuid), event)), [
    {event: 'usage data turned on', distinct_id: visitor, timestamp: '2026-12-23T18:30:00Z', properties: {...common, where: 'settings'}},
    {event: 'server joined', distinct_id: visitor, timestamp: '2026-12-23T18:33:00Z', properties: {...common, how: 'from the list', game: 'CoD2x'}},
  ]);
  assert.deepEqual(JSON.parse(values.get(`${scope}usage`)).events, []);
  run();
  await pause();
  assert.equal(requests.length, 1);
  assert.deepEqual(Object.keys(JSON.parse(usage.example())), Object.keys(batch[1]), 'the example is a real event');
});

test('a withdrawn yes stops what is on its way and forgets everything, from another tab too', async () => {
  for (const other of [false, true]) {
    requests = [];
    reply = 'stall';
    const {values, tab, scope} = browser();
    const here = tab(), there = other ? tab() : here;
    here.usage.start();
    here.usage.answer(true, 'sheet');
    const arrived = nextRequest();
    here.run();
    await arrived;
    there.settings.reload();
    assert(there.usage.answer(false, 'settings'));
    // The browser tells the other tabs that the storage changed.
    here.settings.reload();
    await pause(60);
    assert.equal(requests[1], 'closed', 'the request was cut off');
    here.usage.record('screen opened', {screen: 'Home'});
    here.run();
    await pause();
    assert.equal(requests.length, 2);
    assert(!values.has(`${scope}usage`));
    assert.equal(here.usage.state.visitor, null);
  }
});

test('an answer changed in another tab counts even before this tab hears of it', async () => {
  const {tab} = browser();
  const here = tab(), there = tab();
  here.usage.start();
  here.usage.answer(true, 'sheet');
  there.settings.reload();
  there.usage.answer(false, 'settings');
  here.run();
  await pause();
  assert.deepEqual(requests, []);
});

test('nothing leaves during setup, a failed sending waits longer each time, and old events are dropped', async () => {
  const {tab, values, scope, later} = browser();
  const {usage, run, timers} = tab();
  usage.start();
  usage.hold(true);
  usage.answer(true, 'setup');
  assert.equal(timers.size, 0);
  reply = 503;
  usage.hold(false);
  const delays = [];
  for (let tries = 0; tries < 4; tries++) {
    const arrived = nextRequest();
    delays.push([...timers.values()][0].delay);
    run();
    await arrived;
    await pause();
  }
  assert.deepEqual(delays, [2000, 5000, 10000, 20000]);
  assert.equal(JSON.parse(values.get(`${scope}usage`)).events.length, 1);
  later(8 * 24 * 60);
  run();
  await pause();
  assert.equal(requests.length, 4, 'a week later the event is too old to send');
});

test('only a yes during this setup includes its earlier steps', () => {
  for (const answer of ['setup', 'no', 'leave']) {
    const {tab, values, scope} = browser();
    const {usage} = tab();
    usage.start();
    usage.hold(true);
    usage.record('setup step reached', {step: 'Welcome'});
    usage.record('setup step skipped', {step: 'CD key'});
    assert.equal(values.has(`${scope}usage`), false);
    if (answer === 'no') usage.answer(false, 'setup');
    if (answer === 'leave') usage.hold(false);
    usage.answer(true, answer === 'setup' ? 'setup' : 'settings');
    const names = JSON.parse(values.get(`${scope}usage`)).events.map(event => event.name);
    assert.deepEqual(names, answer === 'setup'
      ? ['usage data turned on', 'setup step reached', 'setup step skipped'] : ['usage data turned on']);
  }
});

test('opening the page counts once a day, a new version once, and a game with its minutes', () => {
  const {tab, values, scope, later} = browser();
  const names = () => JSON.parse(values.get(`${scope}usage`)).events.map(({name, fields}) => [name, ...Object.values(fields)]);
  const first = tab();
  first.usage.start();
  first.usage.answer(true, 'setup');
  tab().usage.start();
  tab().usage.start();
  assert.deepEqual(names(), [['usage data turned on', 'setup'], ['app opened']]);
  const stored = JSON.parse(values.get(`${scope}usage`));
  values.set(`${scope}usage`, JSON.stringify({...stored, version: '0.5.9', events: []}));
  const {usage} = tab();
  usage.start();
  assert.deepEqual(names(), [['update installed', '0.5.9', '0.6.0']]);
  recordStart(usage, {extended: true, preferences: {renderer: 'dx7', display: 'window'}, join: {how: 'from a typed address', extended: null}});
  later(42);
  const session = new Map([['cod2:/:ended', JSON.stringify({how: 'closed normally', at: Date.parse('2026-12-23T19:12:59Z')})]]);
  const storage = {getItem: key => session.get(key) ?? null, removeItem: key => session.delete(key)};
  recordEnd(usage, 'cod2:/:', storage);
  recordEnd(usage, 'cod2:/:', storage);
  assert.deepEqual(names().slice(1), [['server joined', 'from a typed address'], ['game started', 'CoD2x', 'DirectX 7', 'in the tab'], ['game ended', 'closed normally', 42]]);
});

test('a lost record turns the answer back to no, and Reset Number starts afresh', () => {
  const {tab, values, scope} = browser();
  const {usage, settings} = tab();
  usage.start();
  usage.answer(true, 'setup');
  const {visitor} = usage.state;
  assert(usage.resetNumber());
  assert.notEqual(usage.state.visitor, visitor);
  assert.deepEqual(JSON.parse(values.get(`${scope}usage`)).events, []);
  values.delete(`${scope}usage`);
  const again = tab();
  again.usage.start();
  assert.equal(again.settings.page.usageData, 'no');
  settings.reload();
  assert.equal(usage.state.visitor, null);
});

test('settings are named, and only a choice from a set list goes with them', () => {
  const {settings} = browser().tab();
  const {preferences, page} = settings;
  const change = (patch, pagePatch = {}) => settingChanges({preferences, page}, {preferences: {...preferences, ...patch}, page: {...page, ...pagePatch}});
  assert.deepEqual(change({}), []);
  assert.deepEqual(change({name: 'Sgt. Morrow'}), []);
  assert.deepEqual(change({extraOptions: '+set rcon_password hunter2'}), [{setting: 'Extra launch options'}]);
  assert.deepEqual(change({renderer: 'dx7'}, {appearance: 'dark', crashReports: 'yes'}),
    [{setting: 'Graphics', value: 'DirectX 7'}, {setting: 'Appearance', value: 'dark'}, {setting: 'Send crash reports to CoD2 Unbound', value: true}]);
  assert.deepEqual(change({renderScale: 67}), [{setting: 'Render scale', value: 67}]);
  assert(isUsageEvent('setting changed', {setting: 'Render scale', value: 67}));
  for (const value of [60, '67', true, null]) assert(!isUsageEvent('setting changed', {setting: 'Render scale', value}), String(value));
  for (const event of [...change({display: 'window', preferExtended: false, matchSummaries: false}, {autoRefresh: false, newerNotice: false})]) assert(isUsageEvent('setting changed', event), JSON.stringify(event));
  assert.equal(configsScreen('#configs/loadout/Sgt_Morrow/binds'), 'Configs › Binds');
  assert.equal(configsScreen('#configs/loadout/Sgt_Morrow'), 'Configs › Loadout settings');
  assert.equal(configsScreen('#home'), null);
});

test('a build without addresses, or with wrong ones, has no service', () => {
  for (const text of [undefined, '', '@WEB_CRASH_REPORTS@', 'http://abc@reports.example/1', 'https://reports.example/1', 'https://abc:secret@reports.example/1', 'https://abc@reports.example/one'])
    assert.equal(crashService(text), null, text);
  assert.equal(crashService('https://abc@reports.example/42').endpoint,
    'https://reports.example/api/42/envelope/?sentry_version=7&sentry_client=cod2-unbound-browser&sentry_key=abc');
  for (const [key, standIn] of [['', ''], ['@WEB_USAGE_KEY@', ''], ['phc_a', 'https://elsewhere.example/'], ['phc_a', 'http://10.0.0.1:80/']]) assert.equal(usageService(key, standIn), null);
  assert.equal(new URL(usageService('phc_a').endpoint).hostname, 'eu.i.posthog.com');
  const {tab} = browser();
  const {settings, env} = tab();
  const usage = new UsageData({service: null, settings, facts: () => facts}, env);
  usage.start();
  assert.equal(usage.answer(true, 'setup'), false);
  assert.equal(settings.page.usageData, '');
});

const at = new Date('2026-12-23T18:30:40.250Z');
const text = 'Reason: memory access out of bounds\nGame version: CoD2x\nTime: 2026-12-23T18:30:40.250Z\nStack:\nwasm-function[812]:0x1f3a2\n';
async function crashed({answer = 'yes', report = text, browser: name = 'Chrome 156', fetch: reach = fetch, words = async () => ({names: ['Vargr'], passwords: ['hunter2']})} = {}) {
  const {values, tab, scope} = browser();
  const {settings, env} = tab();
  settings.save(settings.preferences, undefined, {...settings.page, crashReports: answer});
  const home = new PrivateFolder('home');
  const file = await (await home.getDirectoryHandle('logs', {create: true})).getFileHandle(crashName(at), {create: true});
  file.data = new TextEncoder().encode(report);
  values.set(`${scope}crash`, JSON.stringify({name: crashName(at), at: at.getTime(), extended: true}));
  const sender = new CrashSender({
    service: crashService(`${base.replace('//', '//abc@')}/42`), settings, facts: () => ({release: '0.6.0', browser: name, system: 'macOS'}),
    privateWords: words,
  }, {...env, fetch: reach, Cod2Fs: {opfsHomeDir: async () => home}});
  return {sender, settings, values, scope};
}

test('a crash report goes out once, after a yes, with exactly these parts', async () => {
  const {sender, values, scope} = await crashed({report: `${text}Vargr said hunter2 on 203.0.113.9:28960\n`});
  await sender.send();
  assert.equal(sender.state.status, 'Report sent.');
  assert.equal(requests.length, 1);
  const [{url, headers, body}] = requests;
  assert.equal(url, '/api/42/envelope/?sentry_version=7&sentry_client=cod2-unbound-browser&sentry_key=abc');
  assert(!headers.cookie && !headers.referer);
  const [head, eventHead, event, attachmentHead, ...attachment] = body.split('\n');
  const {event_id: id, sent_at: sent, ...rest} = JSON.parse(head);
  assert.match(id, /^[0-9a-f]{32}$/);
  assert(Date.parse(sent) > at.getTime() || Number.isFinite(Date.parse(sent)));
  assert.deepEqual(rest, {dsn: `${base.replace('//', '//abc@')}/42`});
  assert.deepEqual(JSON.parse(eventHead), {type: 'event', length: event.length});
  assert.deepEqual(JSON.parse(event), {
    event_id: id, timestamp: Math.floor(at.getTime() / 1000), platform: 'native', level: 'fatal', logentry: JSON.parse(event).logentry, release: '0.6.0',
    tags: {engine: 'cod2x', browser: 'Chrome 156', system: 'macOS'},
    contexts: {os: {type: 'os', name: 'macOS'}, browser: {type: 'browser', name: 'Chrome', version: '156'}},
    sdk: {name: 'cod2-unbound.browser', version: '0.6.0', settings: {infer_ip: 'never'}},
  });
  assert.match(JSON.parse(event).logentry.formatted, /memory access out of bounds/);
  const kept = attachment.join('\n');
  assert.equal(JSON.parse(attachmentHead).filename, crashName(at));
  assert.match(kept, /wasm-function\[812\]:0x1f3a2/);
  assert.doesNotMatch(body, /Vargr|hunter2|203\.0\.113\.9/);
  assert(!values.has(`${scope}crash`));
  await sender.send();
  assert.equal(requests.length, 1);
});

test('no crash report without a yes, with a key in it, or after a yes was withdrawn', async () => {
  for (const answer of ['', 'no']) await (await crashed({answer})).sender.send();
  const key = await crashed({report: `${text}cdkey D4KT-9MLE-2XQP-7HRW-8B18\n`});
  await key.sender.send();
  assert.match(key.sender.state.status, /might contain your CD key, so it stayed in this browser/);
  assert.deepEqual(requests, []);
  assert.equal(sendable('D4KT9MLE2XQP7HRW8B18', {names: [], passwords: []}), null);

  reply = 'stall';
  const {sender, settings} = await crashed();
  const arrived = nextRequest(), sending = sender.send();
  await arrived;
  settings.save(settings.preferences, undefined, {...settings.page, crashReports: 'no'});
  await sending;
  await pause(60);
  assert.equal(requests[1], 'closed');
  assert.equal(sender.state.status, '');
});

test('a report that didn’t go out says what stopped it, as far as the page can know', async () => {
  const outcome = async ({site = true, error = new TypeError('Failed to fetch'), ...rest} = {}) => {
    const asked = [];
    const {sender} = await crashed({...rest, fetch: async (url, {method}) => {
      asked.push(`${method} ${new URL(url, 'https://site.test/').pathname}`);
      if (method === 'POST' || !site) throw error;
      return new Response(null, {status: 200});
    }});
    await sender.send();
    return [sender.state.stopper, sender.state.status, asked.slice(1)];
  };
  assert.deepEqual(await outcome({browser: 'Brave 156'}), ['brave', 'Brave blocked the crash report, so it wasn’t sent.', ['HEAD /launcher-revision.txt']]);
  assert.deepEqual(await outcome(), ['browser', 'The crash report wasn’t sent. Most likely something in this browser blocked it.', ['HEAD /launcher-revision.txt']]);
  assert.deepEqual(await outcome({site: false, browser: 'Brave 156'}), ['offline', 'The crash report wasn’t sent: this page is offline.', ['HEAD /launcher-revision.txt']]);
  // A service that is only slow was not blocked by anybody.
  assert.deepEqual(await outcome({browser: 'Brave 156', error: new DOMException('', 'TimeoutError')}), [null, 'Report not sent: the report service didn’t answer.', []]);
  assert.deepEqual(await outcome({words: async () => { throw Error('not loaded'); }}),
    [null, 'Report not sent: it couldn’t be checked for private details, so it stayed in this browser.', []]);
  assert.deepEqual(requests, []);
});

test('the report of a crash holds places in the program and no address of a page', () => {
  const error = Object.assign(new Error('memory access out of bounds\nsecond line'), {stack: [
    'RuntimeError: memory access out of bounds', '    at https://play.example/stock/cod2.wasm:wasm-function[812]:0x1f3a2', '    at dynCall (blob:https://play.example/9d1c:12:345)',
    '    at frame (https://play.example/stock/index.html?name=Vargr:90:12)', 'wasm-function[7]@https://play.example/cod2.wasm:wasm-function[7]:0x12'].join('\n')});
  assert.equal(crashText(error, false, at), ['Reason: memory access out of bounds', 'Game version: Original 1.3', 'Time: 2026-12-23T18:30:40.250Z', 'Stack:',
    'wasm-function[812]:0x1f3a2', 'cod2.js:12:345', 'index.html:90:12', 'wasm-function[7]:0x12', ''].join('\n'));
  assert.match(crashText(undefined, true, at), /^Reason: The game stopped\nGame version: CoD2x\n/);
});

test('the contact list says what this build does, and what the relay really keeps', () => {
  const who = sends => contacts(sends).map(({who: name}) => name);
  assert.deepEqual(who({crash: true, usage: true}).filter(name => !who({crash: false, usage: false}).includes(name)), ['Crash reports', 'PostHog, in the EU']);
  // What Configs asks for has its lines too.
  const all = contacts({crash: true, usage: true}).map(({who: name, when}) => name + ' ' + when).join('\n');
  for (const name of ['player setups', 'share a loadout', 'Report a Problem', 'An address you type', 'Servers you host']) assert(all.includes(name), name);
  const relay = source('tools/web/game_relay.py');
  const seconds = name => Number(new RegExp(`^${name} = (\\d+)$`, 'm').exec(relay)[1]);
  assert.match(relay, /^KEY_MEMORY = KEYS \* KEY_RENEWAL$/m);
  const hours = seconds('KEYS') * seconds('KEY_RENEWAL') / 3600;
  assert.match(all, /cod2unbound\.com, for reports .*keeps a checksum of the text, so that the same report isn’t posted twice\. Both go a day after the last report\./);
  assert(contacts({crash: false, usage: false}).some(({when}) => when.includes(`never keeps your CD key itself. It works out an ID and a hash from the key, to check what your game tells a server, and keeps both in memory for up to ${hours} hours after you last play.`)));
  // A match has the hash and the number for as long as it runs, whatever the 12 hours say.
  assert.equal(relay.match(/self\.numbers = /g).length, 1);
  assert.match(all, /The match keeps that number and the hash until it ends\./);
  assert.match(relay, /^GOODBYE_KEEPER = /m);
  assert(contacts({crash: false, usage: false}).some(({when}) => when.includes('While you play, it also holds your game’s goodbye in memory, and sends it to the server if this page closes.')));
});

test('a tip page is named only when there is one, and only on Ko-fi', () => {
  assert.equal(tipPage(''), null);
  assert.equal(tipPage('https://ko-fi.com/example'), 'https://ko-fi.com/example');
  for (const wrong of ['example', 'http://ko-fi.com/example', 'https://ko-fi.com/', 'https://ko-fi.com.example.org/a', 'https://ko-fi.com/a?b', 'https://ko-fi.com/a\n'])
    assert.equal(tipPage(wrong), null, wrong);
  assert.equal(contacts({crash: false, usage: false}).some(({who}) => who === 'Ko-fi'), tips.page !== null);
});

test('one event of each kind reads as the service expects', () => {
  const event = usageCapture({id: 'a', minute: 29_000_000, name: 'app opened', fields: {}, facts}, 'v');
  assert.deepEqual(Object.keys(event), ['event', 'distinct_id', 'uuid', 'timestamp', 'properties']);
  assert.match(event.timestamp, /^\d{4}-\d\d-\d\dT\d\d:\d\d:00Z$/);
});
