import assert from 'node:assert/strict';
import {test} from 'node:test';
import {setTimeout as delay} from 'node:timers/promises';

// The game files step for a player who owns the game on Steam, without a page and without Steam: what each answer leads
// to, what is kept for the next visit, and that nothing of it is there unless it is switched on.
const root = new URL('../../src/web/launcher/src/', import.meta.url);
const {SteamSetup, gameSize} = await import(new URL('lib/setup-steam.ts', root));
const {SteamDownloadError, steamPlace} = await import(new URL('lib/steam-offer.ts', root));
const {downloadFromSteam} = await import(new URL('lib/steam-download.ts', root));
const {filesStage, readyWords} = await import(new URL('lib/setup-files.ts', root));
const {contacts} = await import(new URL('lib/contacts.ts', root));
const {features} = await import(new URL('lib/features.ts', root));
const {Setup} = await import(new URL('lib/setup.ts', root));

const files = Array.from({length: 16}, (_, at) => ({path: `main/iw_${String(at).padStart(2, '0')}.iwd`, size: 1000}));
const settle = () => delay(5);

function steam({places = ['free'], note = null, left = 9e9, script = () => {}} = {}) {
  const seen = {places: 0, notes: [], discarded: 0, runs: []};
  const store = {
    note: async () => note,
    keepNote: async value => { seen.notes.push(value); },
    discard: async () => { seen.discarded++; },
  };
  const env = {Cod2Fs: {download: store}, navigator: {storage: {estimate: async () => ({quota: left, usage: 0})}}};
  const own = new SteamSetup({
    place: async () => places[Math.min(seen.places++, places.length - 1)],
    download: async () => (language, events, signal) => {
      let end;
      const run = {language, events, signal, done: new Promise((yes, no) => { end = {yes: () => yes({files, from: 'steam'}), no}; }), ...end};
      signal.addEventListener('abort', () => run.no(signal.reason));
      seen.runs.push(run);
      script(run);
      return run.done;
    },
  }, env);
  return {own, seen, env, s: () => own.state};
}

test('the launcher supports Steam and discloses it when configured', () => {
  assert.equal(features.steamDownload, true);
  const said = contacts({crash: false, usage: false, steam: features.steamDownload});
  assert(said.some(({who, when}) => /steam/i.test(who + when)));
  assert(contacts({crash: false, usage: false, steam: true}).some(({who, when}) =>
    who === 'Steam' && when.includes('sealed between this page and Steam; our server only passes it on and can’t read it')));
  assert.equal(filesStage({view: 'data', busy: false, inspected: true, files: null, missing: null, short: null, steam: null}), 'add');
});

test('a site offers it only with a clear answer', async () => {
  const ask = reply => steamPlace({site: 'https://site.test/steam/', fetch: async () => reply()});
  assert.equal(await ask(() => Response.json({free: true})), 'free');
  assert.equal(await ask(() => Response.json({free: false})), 'full');
  for (const reply of [() => new Response('', {status: 404}), () => new Response('<!doctype html>'), () => Response.json(null),
    () => Response.json({}), () => { throw TypeError('offline'); }])
    assert.equal(await ask(reply), null);
});

test('from the offer over the code to the files, with the sign-out before them', async () => {
  const {own, seen, s} = steam();
  const got = [];
  own.finished = found => got.push(found);
  await own.look();
  assert.deepEqual([s().offered, s().unfinished, s().stage], [true, null, null]);
  own.open();
  own.choose('german');
  const started = own.start();
  assert.equal(s().busy, true);
  await settle();
  assert.deepEqual([s().stage, s().code, s().busy], ['code', '', false]);
  const [{events, language, yes}] = seen.runs;
  assert.equal(language, 'german');
  events.code({address: 'https://s.team/q/1/1'});
  events.code({address: 'https://s.team/q/1/2'});
  assert.equal(s().code, 'https://s.team/q/1/2');
  events.approved();
  events.signedOut(true);
  assert.deepEqual([s().stage, s().approved, s().signedOut], ['code', true, true]);
  events.progress({done: 10, total: 100, fetched: 0, file: 'main/iw_00.iwd'});
  assert.equal(s().stage, 'downloading');
  own.leave();
  own.open();
  assert.equal(s().stage, 'downloading', 'nothing but Stop leaves a running download');
  yes();
  await started;
  assert.deepEqual(got, [files]);
  assert.deepEqual([s().stage, s().unfinished, s().signedOut, seen.discarded], [null, null, true, 1]);
});

test('each answer has its own screen, and none of them says that something was kept', async () => {
  for (const trouble of ['full', 'another', 'cancelled', 'expired', 'notOwned', 'unreachable', 'stopped', 'storage', 'room']) {
    const {own, seen, s} = steam({script: run => setImmediate(() => run.no(new SteamDownloadError(trouble)))});
    await own.look();
    own.open();
    await own.start();
    assert.equal(s().stage, ['stopped', 'storage', 'room'].includes(trouble) ? 'unreachable' : trouble);
    assert.deepEqual([seen.notes, s().unfinished, s().code], [[], null, '']);
  }
});

test('no sign-in starts without a place or without room', async () => {
  const full = steam({places: ['free', 'full', null, 'free']});
  await full.own.look();
  full.own.open();
  await full.own.start();
  assert.equal(full.s().stage, 'full');
  await full.own.start();
  assert.equal(full.s().stage, 'unreachable');
  assert.equal(full.seen.runs.length, 0);
  const tight = steam({left: 2.1e9});
  await tight.own.look();
  tight.own.open();
  await tight.own.start();
  assert.deepEqual([tight.s().stage, tight.s().short, tight.seen.runs.length], ['offer', {need: gameSize, room: 2.1e9}, 0]);
  // What is here already needs no room again.
  const rest = steam({left: 2.4e9, note: {language: 'english', done: 1.42e9, total: 3.7e9}});
  await rest.own.look();
  rest.own.open();
  void rest.own.start();
  await settle();
  assert.equal(rest.s().stage, 'code');
});

test('a stop keeps what is there and says how much, and a later visit offers the rest in the same language', async () => {
  const {own, seen, s} = steam();
  await own.look();
  own.open();
  own.choose('french');
  const started = own.start();
  await settle();
  seen.runs[0].events.progress({done: 400, total: 1000, fetched: 400, file: 'main/iw_00.iwd'});
  own.stop();
  await started;
  const left = {language: 'french', done: 400, total: 1000};
  assert.deepEqual([s().stage, s().unfinished, s().reason], ['stopped', left, null]);
  assert.deepEqual(seen.notes.at(-1), left);
  assert.equal(seen.discarded, 0);
  // While the next try still looks through what is here, the count doesn't fall back.
  void own.start();
  await settle();
  seen.runs[1].events.progress({done: 50, total: 1000, fetched: 0, file: 'main/iw_00.iwd'});
  assert.equal(s().progress.done, 400);

  const later = steam({note: left});
  await later.own.look();
  assert.deepEqual([later.s().unfinished, later.s().language, later.s().stage], [left, 'french', null]);
  for (const note of [{language: 'klingon', done: 1, total: 2}, {language: 'french', done: 3, total: 2}, {language: 'french', done: 0, total: 2}, 'x', []]) {
    const odd = steam({note});
    await odd.own.look();
    assert.equal(odd.s().unfinished, null);
  }
});

test('a full disk and a browser that keeps nothing are named', async () => {
  for (const reason of ['room', 'storage']) {
    const {own, seen, s} = steam();
    await own.look();
    own.open();
    const started = own.start();
    await settle();
    seen.runs[0].events.progress({done: 5, total: 10, fetched: 5, file: 'main/iw_00.iwd'});
    seen.runs[0].no(new SteamDownloadError(reason));
    await started;
    assert.deepEqual([s().stage, s().reason], ['stopped', reason]);
  }
});

test('going back ends a sign-in, the next one waits for it, and a sign-out that Steam didn’t confirm is told', async () => {
  const {own, seen, s} = steam();
  await own.look();
  own.open();
  const first = own.start();
  await settle();
  const [{events, signal}] = seen.runs;
  seen.runs[0].done.catch(() => {});
  events.code({address: 'https://s.team/q/1/1'});
  own.open();
  assert.deepEqual([signal.aborted, s().stage, s().code], [true, 'offer', '']);
  events.code({address: 'https://s.team/q/1/2'});
  events.approved();
  assert.deepEqual([s().code, s().approved], ['', false], 'an ended try says nothing more');
  events.signedOut(true);
  assert.equal(s().signedOut, null);
  events.signedOut(false);
  assert.equal(s().signedOut, false);
  const second = own.start();
  await first;
  await settle();
  assert.deepEqual([s().stage, s().signedOut, seen.runs.length], ['code', null, 2]);
  own.leave();
  await second;
  assert.equal(s().stage, null);
});

/** The whole of setup around it, on its files step. */
async function step(options = {}, fs = {}) {
  const {own, seen, env} = steam(options);
  const page = {
    GameLaunch: {scope: 'test:'}, HostedAssets: {manifest: async () => null}, location: {hash: ''},
    localStorage: {getItem: () => null, setItem() {}}, sessionStorage: {getItem: () => null},
    document: {body: {dataset: {storage: 'cache'}}, baseURI: 'https://site.test/'}, navigator: {storage: {...env.navigator.storage, persisted: async () => true}},
    Cod2Fs: {hasOpfs: () => true, getCacheMeta: async () => null, refusedStorage: () => false, tryStorage: async () => 'fine', ...fs},
  };
  const setup = new Setup({paired: false, settings: {preferences: {name: '', display: ''}, page: {}}, configs: async () => { throw Error('none'); }, steam: own}, page);
  setup.open();
  await setup.next();
  await settle();
  return {setup, own, seen, s: () => setup.state};
}

test('the bar’s buttons: Continue starts, Back goes one screen up, Stop stops, and Escape never ends a download', async () => {
  const {setup, own, seen, s} = await step();
  assert.deepEqual([filesStage(s()), s().steam.offered], ['add', true]);
  await setup.next();
  assert.equal(s().step, 1, 'no way on without files');
  own.open();
  assert.equal(filesStage(s()), 'steam-offer');
  void setup.next();
  await settle();
  assert.equal(filesStage(s()), 'steam-code');
  setup.back();
  assert.equal(filesStage(s()), 'steam-offer');
  setup.back();
  assert.equal(filesStage(s()), 'add');
  own.open();
  void setup.next();
  await settle();
  seen.runs[1].events.signedOut(true);
  seen.runs[1].events.progress({done: 5, total: 10, fetched: 5, file: 'main/iw_00.iwd'});
  assert.equal(setup.cancel(), false);
  setup.back();
  assert.equal(filesStage(s()), 'steam-downloading');
  setup.skip();
  await settle();
  assert.equal(filesStage(s()), 'steam-stopped');
  void own.start();
  await settle();
  seen.runs[2].events.signedOut(true);
  seen.runs[2].yes();
  await settle();
  assert.equal(filesStage(s()), 'doneSteam');
  const words = readyWords(s().files);
  assert.equal(words.card, 'All 16 game files are here');
  assert.match(words.note, /from Steam/);
  await setup.next();
  assert.equal(s().step, 2);
});

test('leaving setup while a code shows ends the sign-in', async () => {
  const {setup, own, seen, s} = await step();
  own.open();
  void setup.next();
  await settle();
  assert.equal(setup.cancel(), true);
  assert.deepEqual([seen.runs[0].signal.aborted, s().open], [true, false]);
});

test('files from an earlier visit are said to be from Steam only when they are', async () => {
  const known = async meta => filesStage((await step({}, {getCacheMeta: async () => meta, readCached: async file => file})).s());
  assert.equal(await known({files, from: 'steam'}), 'doneSteam');
  assert.equal(await known({files}), 'done');
});

test('a folder that brings the game takes the place of an unfinished download, and gets its room', async () => {
  const note = {language: 'english', done: 5, total: 10};
  let tries = 0;
  const lack = Object.assign(Error('full'), {name: 'InstallSpaceError', need: 9, room: 1});
  const {setup, seen, s} = await step({note}, {ingestHandle: async () => { if (!tries++) throw lack; return {files}; }});
  assert.deepEqual(s().steam.unfinished, note);
  await setup.selectFolder(async () => ({handle: {kind: 'directory', name: 'CoD2'}}));
  assert.deepEqual([tries, seen.discarded, filesStage(s()), s().steam.unfinished], [2, 1, 'done', null]);
  // Without one the folder is refused as always.
  tries = 0;
  const plain = await step({}, {ingestHandle: async () => { tries++; throw lack; }});
  await plain.setup.selectFolder(async () => ({handle: {kind: 'directory', name: 'CoD2'}}));
  assert.deepEqual([tries, plain.seen.discarded, filesStage(plain.s())], [1, 0, 'dataFull']);
});

test('a second tab is told that one download runs already', async () => {
  const locks = {request: async (name, options, task) => task(null)};
  await assert.rejects(downloadFromSteam('english', {}, {locks}, new AbortController().signal), {trouble: 'another'});
});
