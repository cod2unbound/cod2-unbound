import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
import {test} from 'node:test';
import {runInNewContext} from 'node:vm';
import {browser, fillDisk} from './configs_files.mjs';
import {core, repository, resource, text} from './core_cases.mjs';

const lib = name => import(new URL('../../src/web/launcher/src/lib/' + name + '.ts', import.meta.url));
const {ProfileFiles} = await lib('configs-files');
const {Library, stamp, totalSize} = await lib('library');
const {ReaderUnavailable, RecordingReader} = await lib('recording-reader');
const {MapPlans, planCache} = await lib('map-plans');
const {MapClock} = await lib('map-clock');
const {readPlan} = await core('recording-places');
const {isLibraryHash} = await lib('library-door');
const {libraryRoute, recordingHash, tabHash} = await lib('library-route');
const {settleJoin} = await lib('join-choice');
const {Cod2Fs} = (() => {
  const window = {};
  runInNewContext(readFileSync(new URL('../../src/web/cod2_fs.js', import.meta.url), 'utf8'), {window, navigator: {}, document: {currentScript: {src: 'cod2_fs.js'}}});
  return window;
})();
const {weaponNames} = await core('recording-page');

const sample = name => readFileSync(new URL('tests/launcher/fixtures/recordings/' + name, repository));
const weapons = weaponNames(resource('WeaponNames'));
const settled = () => new Promise(resolve => setTimeout(resolve, 20));

// A home with what the game left in it. A recording's content is the answer the reader gives about it.
async function home(saved, storage) {
  const page = browser();
  const files = new ProfileFiles(page.env);
  await files.exclusive(async () => { for (const [path, content] of Object.entries(saved)) await files.write(path, content); });
  const folder = async path => {
    let at = await page.root.getDirectoryHandle('home');
    for (const name of path.split('/')) at = await at.getDirectoryHandle(name);
    return at;
  };
  for (const [index, path] of Object.keys(saved).entries()) {
    const at = path.lastIndexOf('/');
    (await (await folder(path.slice(0, at))).getFileHandle(path.slice(at + 1))).lastModified = Date.UTC(2026, 10, 1 + index, 12);
  }
  const asked = [];
  const newReader = () => ({
    async read(file, headerOnly = false) {
      asked.push([file.name, headerOnly]);
      return {output: new Uint8Array(await file.arrayBuffer()), status: 0};
    },
    close() {},
  });
  return {page, files, folder, asked, library: new Library({files, newReader, weapons, storage}), newReader};
}

const header = text('{"format":1,"readable":true,"stopped":"header","map":"mp_carentan","mode":"tdm","server":"^2Sunday^7 Rifles"}');

test('the lists hold what the game saved, newest first, and nothing else', async () => {
  const {library} = await home({
    'main/demos/toujane_old.dm_1': header, 'main/demos/notes.txt': text(''), 'main/demos/friday.dm_1': header,
    'main/screenshots/shot0001.jpg': text('1'), 'main/screenshots/shot0002.jpg': text('22'), 'main/screenshots/readme.md': text(''),
  });
  await library.load();
  assert.equal(library.state.status, 'ready');
  assert.deepEqual(library.state.demos.map(demo => [demo.name, demo.mapHint]), [['friday.dm_1', null], ['toujane_old.dm_1', 'toujane']]);
  assert.deepEqual(library.state.screenshots.map(shot => [shot.name, shot.size]), [['shot0002.jpg', '2 B'], ['shot0001.jpg', '1 B']]);
  assert.equal(totalSize(library.state.screenshots), '3 B');
  assert.deepEqual(library.state.matches, []);
  assert.match(stamp(new Date(2026, 10, 3, 9, 5).getTime()), /^03 Nov 09:05$/);
});

test('rows learn what a recording says about itself, and remember it for the next visit', async () => {
  const {library, asked, files, newReader, folder} = await home({'main/demos/a.dm_1': header, 'main/demos/b.dm_1': text('damaged')});
  const heard = [];
  library.subscribe(() => heard.push(library.state));
  await library.load();
  const [damaged, whole] = library.state.demos;
  await settled();
  assert.deepEqual(library.header(whole), {map: 'mp_carentan', mode: 'tdm', server: '^2Sunday^7 Rifles'});
  assert.equal(library.header(damaged), null);
  assert.deepEqual(asked, [['b.dm_1', true], ['a.dm_1', true]]);
  assert.notEqual(heard.at(-1), heard[0], 'the page is told');

  const again = new Library({files, newReader, weapons});
  await again.load();
  await settled();
  assert.equal(again.header(again.state.demos[1]).map, 'mp_carentan');
  assert.equal(asked.length, 2, 'nothing is read twice');
  assert.equal(again.state.demos[0].file.name, 'b.dm_1');
  await again.load();
  const kept = again.state.demos;
  (await (await folder('main/demos')).getFileHandle('a.dm_1')).lastModified += 1000;
  await again.load();
  assert.equal(again.state.demos.find(demo => demo.name === 'b.dm_1'), kept[0], 'an unchanged file keeps its picture on the page');
  await settled();
  assert.equal(asked.length, 3, 'a file that changed is read again');
});

test('the Library can be read while the game runs', async () => {
  const {library, page, files} = await home({'main/demos/a.dm_1': header});
  const quit = await page.play();
  await library.load();
  await settled();
  assert.equal(files.gameIsRunning, true);
  assert.equal(library.header(library.state.demos[0]).mode, 'tdm', 'though nothing can be remembered now');
  await quit();
});

test('match summaries come from the game’s own file', async () => {
  const line = JSON.stringify({
    schemaVersion: 1, endedAt: '2026-11-08T20:10:00Z', endReason: 'mapChange', map: 'mp_carentan', mode: 'tdm', serverAddress: '192.0.2.1:28960',
    durationSeconds: 2040, frameCount: 0, capSampleFrames: 0, capFPS: 0, pingAverageMS: 31, pingMaximumMS: 60, pingSamples: 5,
    packetsReceived: 100, packetsLost: 0, packetLossPercent: 0, snapshotsReceived: 100, ruleHints: {},
  });
  const {library} = await home({'main/stats/matches.jsonl': text(line + '\n{"cut')});
  await library.load();
  assert.deepEqual(library.state.matches.map(match => match.map), ['mp_carentan']);
});

test('a recording’s page is read once, and one that was left is not shown', async () => {
  const {library, asked} = await home({'main/demos/two.dm_1': header, 'main/demos/one.dm_1': sample('original-sd.json')});
  await library.load();
  await settled();
  asked.length = 0;
  const reading = library.openRecording('one.dm_1');
  assert.equal(library.state.recording.reading.state, 'loading');
  await reading;
  assert.equal(library.state.recording.reading.state, 'facts');
  assert.ok(library.state.recording.page.parts[0].rounds.length > 0);
  assert.match(library.state.recording.saved('table'), /^\uFEFF"Map","Player"/);
  await library.load();
  await library.openRecording('one.dm_1');
  assert.deepEqual(asked, [['one.dm_1', false]]);

  const left = library.openRecording('two.dm_1');
  library.closeRecording();
  await left;
  assert.equal(library.state.recording, null);
  await library.openRecording('gone.dm_1');
  assert.equal(library.state.recording, null);
});

test('a reader that is not there is not taken for a damaged recording', async () => {
  const {files} = await home({'main/demos/a.dm_1': sample('original-sd.json')});
  let works = false;
  const library = new Library({files, weapons, newReader: () => ({
    async read(file) {
      if (!works) throw new ReaderUnavailable('notLoaded');
      return {output: new Uint8Array(await file.arrayBuffer()), status: 0};
    },
    close() {},
  })});
  await library.load();
  await library.openRecording('a.dm_1');
  assert.deepEqual(library.state.recording.reading, {state: 'notLoaded', version: ''});
  works = true;
  await library.openRecording('a.dm_1');
  assert.equal(library.state.recording.reading.state, 'facts');
});

test('the match from above is read when it is asked for, once, and its maps are drawn one after the other', async () => {
  const facts = sample('made-up-map.json'), places = sample('made-up-map.places.json'), plan = readPlan({output: sample('made-up-map.plan.json'), status: 0});
  const {files} = await home({'main/demos/a.dm_1': facts, 'main/demos/b.dm_1': facts});
  const asked = [], drawn = [];
  let answers = [];
  const library = new Library({files, weapons, newReader: () => ({
    async read(file) { return {output: new Uint8Array(await file.arrayBuffer()), status: 0}; },
    async places(file) { asked.push(file.name); return answers.shift() ?? null; },
    close() {},
  }), planOf: async map => { drawn.push(map); return map === 'mp_toujane' ? plan : null; }});
  await library.load();
  await library.openRecording('a.dm_1');
  assert.deepEqual([asked, library.state.recording.map], [[], null], 'the page and the list ask for no places');
  await library.openMap();
  assert.equal(library.state.recording.map.state, 'failed');
  answers = [{output: places, status: 0}];
  await library.openMap();
  const {map, facts: read} = library.state.recording;
  assert.equal(map.state, 'ready');
  assert.deepEqual([map.parts.length, map.plans.size, drawn], [read.parts.length, read.parts.length, read.parts.map(part => part.map)]);
  await library.openMap();
  assert.equal(asked.length, 2, 'once it is there it stays');
  // Another recording was opened meanwhile: the answer about the first one goes nowhere.
  answers = [{output: places, status: 0}];
  await library.openRecording('b.dm_1');
  const reading = library.openMap();
  await library.openRecording('a.dm_1');
  await reading;
  assert.equal(library.state.recording.map, null);
});

test('a map is drawn from the player\'s own files once, and again when they change', async () => {
  const answer = {output: sample('made-up-map.plan.json'), status: 0};
  const page = browser();
  const kept = new Map();
  const caches = {open: async name => {
    assert.equal(name, planCache);
    return {match: async key => kept.get(key)?.clone(), put: async (key, response) => { kept.set(key, response); }, keys: async () => [...kept.keys()], delete: async key => kept.delete(key)};
  }};
  const archive = (path, text = 'x') => ({path, size: text.length, file: new File([text], path.split('/').at(-1), {lastModified: 5})});
  let own = ['main/iw_07.iwd', 'main/iw_15.iwd', 'main/localized_english_iw01.iwd', 'main/localized_german_iw01.iwd', 'other/z.iwd'].map(path => archive(path));
  const main = await (await page.root.getDirectoryHandle('home', {create: true})).getDirectoryHandle('main', {create: true});
  const sent = await (await main.getFileHandle('server_map.iwd', {create: true})).createWritable();
  await sent.write(text('sent'));
  await sent.close();
  const env = {document: {body: {dataset: {}}}, caches, Cod2Fs: {hasOpfs: () => true, getCacheMeta: async () => ({files: own}), readCached: async entry => entry.file,
    opfsHomeDir: () => page.root.getDirectoryHandle('home')}};
  const asked = [];
  const plans = result => new MapPlans({plan: async (map, archives) => { asked.push([map, archives.map(({name}) => name)]); return result; }}, env);
  const first = plans(answer);
  const [one, other] = await Promise.all([first.of('mp_Toujane'), first.of('mp_toujane')]);
  assert.ok(one && one === other);
  assert.deepEqual(asked, [['maps/mp/mp_toujane.d3dbsp', ['iw_15.iwd', 'iw_07.iwd', 'localized_english_iw01.iwd', 'server_map.iwd']]]);
  assert.ok(await plans(null).of('mp_toujane'), 'kept for the next visit');
  assert.equal(asked.length, 1);
  own = [...own, archive('main/zz_more.iwd')];
  assert.ok(await plans(answer).of('mp_toujane'));
  assert.equal(asked.length, 2);
  const none = plans({output: text(''), status: 1});
  assert.deepEqual([await none.of('mp_nowhere'), await none.of('mp_nowhere')], [null, null]);
  assert.equal(asked.length, 4, 'one that is not there is looked for again');
  for (const name of ['../mp_toujane', 'a b', '', 'x'.repeat(80)]) assert.equal(await none.of(name), null);
  assert.equal(asked.length, 4);
  env.Cod2Fs.getCacheMeta = async () => { throw Error('no storage'); };
  assert.equal(await plans(answer).of('mp_toujane'), null);
});

test('the clock of the map runs only while it plays, and goes on where it was', () => {
  let next = null, now = 0;
  const step = by => { const run = next; next = null; now += by; run(now); };
  const clock = new MapClock(1000, 11000, 0, {requestAnimationFrame: run => { next = run; return 1; }, cancelAnimationFrame: () => { next = null; }});
  const drawn = [], told = [];
  clock.onFrame(time => drawn.push(time));
  const quiet = clock.subscribe(() => told.push(clock.state.time));
  assert.deepEqual([clock.time, next], [1000, null]);
  clock.play();
  step(16); step(16); step(16);
  assert.equal(clock.time, 1032, 'the first picture only says when it was');
  step(60000);
  assert.equal(clock.time, 1282, 'a tab that was not seen does not jump ahead');
  clock.setSpeed(8);
  step(100);
  assert.equal(clock.time, 2082);
  assert.ok(told.length < drawn.length, 'the lists follow in steps');
  clock.pause();
  assert.equal(next, null);
  quiet();
  clock.seek(99999);
  assert.equal(clock.time, 11000);
  clock.play();
  assert.equal(clock.time, 1000, 'from the start again after the end');
  clock.seek(10990);
  step(16); step(16);
  assert.deepEqual([clock.time, clock.state.isPlaying, next], [11000, false, null]);
});

// A worker that answers with what `reply` returns, or stays silent.
class FakeWorker extends EventTarget {
  static started = [];
  ended = false;
  asked = [];
  constructor(reply) { super(); this.reply = reply; FakeWorker.started.push(this); }
  terminate() { this.ended = true; }
  postMessage(request) {
    this.asked.push(request);
    const data = this.reply(request);
    if (data !== undefined) queueMicrotask(() => this.dispatchEvent(data === 'broken' ? new Event('error', {cancelable: true}) : new MessageEvent('message', {data})));
  }
}
const workers = (reply, seconds) => {
  FakeWorker.started = [];
  return new RecordingReader(() => new FakeWorker(reply), seconds);
};

test('the reader answers one file after the other, and is ended when it hangs or breaks down', async () => {
  const file = new File(['x'], 'a.dm_1');
  const answer = {output: text('{}'), status: 0};
  const well = workers(() => answer);
  assert.equal(await well.read(file, true), answer);
  assert.equal(await well.read(file), answer);
  assert.equal(await well.places(file), answer);
  assert.equal(await well.plan('maps/mp/mp_toujane.d3dbsp', [new File(['x'], 'iw_15.iwd'), new File(['x'], 'my map.iwd')]), answer);
  assert.deepEqual(FakeWorker.started.map(worker => worker.asked.map(({program, files, words}) => [program, files.map(({name}) => name), words])), [[
    ['demofacts', ['recording.dm_1'], ['--header', '/files/recording.dm_1']], ['demofacts', ['recording.dm_1'], ['/files/recording.dm_1']],
    ['demofacts', ['recording.dm_1'], ['--places', '/files/recording.dm_1']], ['mapplan', ['0.iwd', '1.iwd'], ['maps/mp/mp_toujane.d3dbsp', '/files/0.iwd', '/files/1.iwd']],
  ]]);

  let calls = 0;
  const hanging = workers(() => calls++ === 0 ? undefined : answer, 0.02);
  assert.equal(await hanging.read(file), null);
  assert.equal(await hanging.read(file), answer, 'the next one gets a new worker');
  assert.deepEqual(FakeWorker.started.map(worker => worker.ended), [true, false]);

  const broken = workers(() => 'broken');
  assert.equal(await broken.read(file), null);

  const stopped = workers(() => undefined);
  const reading = stopped.read(file);
  stopped.close();
  assert.equal(await reading, null);

  const missing = workers(() => 'missing');
  await assert.rejects(missing.read(file), {reason: 'missing'});
  await assert.rejects(missing.read(file), ReaderUnavailable);
  assert.equal(FakeWorker.started.length, 1, 'a list of a hundred recordings asks for it once');
});

const names = library => library.state.demos.map(demo => demo.name).sort();
const notes = library => library.state.notes.map(({tone, text}) => tone + ': ' + text);

test('a recording of the player’s own is copied in under a name the game can play', async () => {
  const {library} = await home({'main/demos/cup.dm_1': text('one')});
  await library.load();
  const own = (name, content) => new File([content], name);
  await library.add([own('round (1).dm_1', 'x'), own('Cup.dm_1', 'other'), own('cup.DM_1', 'one'), own('training.mp4', 'film')]);
  assert.deepEqual(names(library), ['Cup-2.dm_1', 'cup.dm_1', 'round__1_.dm_1']);
  assert.deepEqual(notes(library), [
    'bad: training.mp4 isn’t a Call of Duty 2 recording. A recording’s name ends in .dm_1.',
    'ok: Added round__1_.dm_1, Cup-2.dm_1 and cup.dm_1. Your own files stay where they are.',
  ]);
  assert.equal(await library.state.demos.find(demo => demo.name === 'Cup-2.dm_1').file.text(), 'other');
  library.dismiss();
  assert.deepEqual(library.state.notes, []);
});

test('a recording that has no room is not added, and leaves nothing behind', async () => {
  const space = {quota: 1000, usage: 997};
  const {library, folder} = await home({'main/demos/a.dm_1': header}, {estimate: async () => space});
  await library.load();
  assert.equal(library.state.room, 3);
  await library.add([new File(['four'], 'b.dm_1')]);
  assert.deepEqual(notes(library), ['bad: b.dm_1 wasn’t added. It needs 4 B, and this browser has 3 B left for this site.']);
  space.usage = 1000;
  await library.add([new File(['four'], 'b.dm_1')]);
  assert.deepEqual(notes(library), ['bad: b.dm_1 wasn’t added. It needs 4 B, and this browser has no room left for this site.']);
  // The browser counted wrong, or something else took the room.
  space.usage = 0;
  fillDisk(true);
  await library.add([new File(['four'], 'b.dm_1')]);
  fillDisk(false);
  assert.deepEqual(notes(library), ['bad: b.dm_1 wasn’t added. This browser has no room left for CoD2 Unbound. Free some space on this computer, then try again.']);
  assert.deepEqual([...(await folder('main/demos')).children.keys()], ['a.dm_1']);
});

test('renaming keeps the game’s rules, takes no other recording’s name, and works without a browser that can move files', async () => {
  const {library, page, folder} = await home({'main/demos/one.dm_1': text('1'), 'main/demos/two.dm_1': text('2')});
  await library.load();
  const one = () => library.state.demos.find(demo => demo.name.toLowerCase() === 'one.dm_1');
  assert.match((await library.rename(one(), 'my match')).problem, /^Use only letters/);
  assert.equal((await library.rename(one(), 'TWO')).problem, 'You already have a recording with this name. Choose another.');
  assert.deepEqual(await library.rename(one(), 'One'), {name: 'One.dm_1', problem: null}, 'only the letters’ case');
  const moved = [];
  (await (await folder('main/demos')).getFileHandle('two.dm_1')).move = async name => { moved.push(name); };
  await library.rename(library.state.demos.find(demo => demo.name === 'two.dm_1'), 'final');
  assert.deepEqual(moved, ['final.dm_1'], 'a browser that can move a file does');
  library.moved('final.dm_1');
  assert.deepEqual(notes(library), ['ok: Renamed to “final.dm_1”.'], 'its page opens with the message');
  library.moved(null);
  assert.deepEqual(notes(library), [], 'and it stays behind there');
  assert.equal(await one().file.text(), '1');

  assert.equal(await library.gameRuns(), false);
  const quit = await page.play();
  assert.equal(await library.gameRuns(), true, 'asked anew, not taken from the last reading');
  assert.equal((await library.rename(one(), 'three')).problem, 'This recording couldn’t be renamed. Close the game in the other tab, then try again.');
  assert.equal(await library.remove([one()]), false);
  assert.deepEqual(notes(library), ['bad: It wasn’t deleted. Close the game in the other tab, then try again.']);
  await library.add([new File(['x'], 'new.dm_1')]);
  assert.deepEqual(notes(library), ['bad: new.dm_1 wasn’t added. Close the game in the other tab, then try again.']);
  await quit();
  assert.equal(await library.remove([one(), ...library.state.screenshots]), true);
  assert.deepEqual(names(library), ['two.dm_1']);
});

test('a recording the game can’t be given by name is watched from one copy that Library never shows', async () => {
  const odd = ['Scout_2v2_tj#69_r1.dm_1', 'sunday evening.dm_1', 'Überfall größer.dm_1'];
  const saved = Object.fromEntries([...odd, 'plain.dm_1'].map((name, index) => ['main/demos/' + name, text('x'.repeat(index + 1))]));
  let room = 1000;
  const {library, page, folder, asked} = await home(saved, {estimate: async () => ({quota: 5000, usage: 5000 - room})});
  Object.assign(page.env.Cod2Fs, {settleConnection: async () => false, settleWatched: Cod2Fs.settleWatched});
  const demo = name => library.state.demos.find(item => item.name === name);
  const copy = async () => (await (await (await folder('main/demos/.watching')).getFileHandle('recording.dm_1')).getFile()).text();
  const folders = async () => [...(await folder('main/demos')).children.keys()].filter(name => name.startsWith('.'));
  await library.load();
  assert.deepEqual(await library.prepare(demo('plain.dm_1'), 5), {name: 'plain.dm_1', time: 5, copied: false});
  assert.deepEqual(await folders(), [], 'a plain name needs no copy');
  for (const name of odd) {
    assert.equal(libraryRoute(recordingHash(name)).recording, name);
    assert.deepEqual(await library.prepare(demo(name), 92000), {name, time: 92000, copied: true});
    assert.equal(await copy(), await demo(name).file.text(), 'one copy, of the last one asked for');
  }
  const [before, size] = [library.state.demos.map(({name}) => name), totalSize(library.state.demos)];
  await library.load();
  await settled();
  assert.deepEqual(library.state.demos.map(({name}) => name), before);
  assert.equal(totalSize(library.state.demos), size);
  assert.ok(!asked.some(([name]) => name === 'recording.dm_1'), 'the rows don’t read it');

  const playing = await page.root.getDirectoryHandle('home');
  assert.equal(await Cod2Fs.settleWatched(playing, true), true, 'the game that starts with it keeps it');
  const quit = await page.play();
  await settleJoin(page.env);
  assert.equal((await folders()).length, 1, 'it stays while the game runs');
  assert.equal(await library.prepare(demo(odd[0]), 0), null);
  assert.deepEqual(notes(library), ['bad: This recording couldn’t be prepared for the game. Close the game in the other tab, then try again.']);
  await quit();
  await settleJoin(page.env);
  assert.deepEqual(await folders(), [], 'it goes when the game is over');
  assert.equal(await Cod2Fs.settleWatched(playing, true), false, 'a start without it is told so');

  room = 1;
  assert.equal(await library.prepare(demo(odd[1]), 0), null);
  assert.deepEqual(notes(library), ['bad: This recording can’t be watched. The game needs a copy of 2 B, and this browser has 1 B left for this site.']);
  room = 1000;
  fillDisk(true);
  try { assert.equal(await library.prepare(demo(odd[1]), 0), null); } finally { fillDisk(false); }
  assert.match(notes(library)[0], /^bad: This recording couldn’t be prepared for the game\. /);
  await library.prepare(demo(odd[1]), 0);
  (await folder('main/demos/.watching')).children.set('mine.txt', {kind: 'file'});
  await Cod2Fs.settleWatched(playing);
  assert.deepEqual([...(await folder('main/demos/.watching')).children.keys()], ['mine.txt'], 'nothing else in there is removed');
  assert.deepEqual(library.state.demos.map(({name}) => name), before, 'the recordings are untouched');
});

test('every place in the Library has an address', () => {
  assert.deepEqual(libraryRoute('#library'), {tab: 'demos', recording: null});
  assert.deepEqual(libraryRoute(tabHash('screenshots')), {tab: 'screenshots', recording: null});
  const name = 'Iron Larks, semi-final 50%.dm_1';
  assert.deepEqual(libraryRoute(recordingHash(name)), {tab: 'demos', recording: name});
  for (const hash of ['#library/demos/%E0%A4%A.dm_1', '#library/demos/..%2Fconfig.dm_1', '#library/demos/a.txt', '#library/matches/a.dm_1'])
    assert.equal(libraryRoute(hash).recording, null, hash);
  assert.ok(isLibraryHash('#library/demos') && !isLibraryHash('#libraryx'));
});

test('recordings dropped on another page are handed over once, and nothing else is', async () => {
  const {sendToLibrary, takeSent} = await import(new URL('../../src/web/launcher/src/lib/library-door.ts', import.meta.url));
  const file = name => new File(['x'], name);
  globalThis.location = {hash: '#configs'};
  try {
    assert.equal(sendToLibrary([file('scrim.cfg')]), false);
    assert.equal(sendToLibrary([file('one.dm_1'), file('scrim.cfg')]), false);
    assert.equal(sendToLibrary([]), false);
    assert.equal(location.hash, '#configs');
    assert.equal(sendToLibrary([file('one.dm_1'), file('TWO.DM_1')]), true);
    assert.equal(location.hash, '#library/demos');
    assert.deepEqual(takeSent().map(({name}) => name), ['one.dm_1', 'TWO.DM_1']);
    assert.deepEqual(takeSent(), []);
  } finally {
    delete globalThis.location;
  }
});

test('recording links show the exact HTTPS host and reject local, hidden and ambiguous destinations before a request', async () => {
  const {watchPrefix, recordingLink, fetchRecording, recordingSites} = await lib('recording-link');
  const hash = address => watchPrefix + encodeURIComponent(address);
  const good = 'https://league.example/cup/final%201.dm_1';
  const signal = new AbortController().signal;
  assert.deepEqual(recordingLink(hash(good)), {address: good, name: 'final 1.dm_1', host: 'league.example'});
  const calls = [];
  const request = async (url, options) => { calls.push({url, options}); return new Response('demo'); };
  for (const address of ['http://league.example/a.dm_1', 'https://league.example/a.dm_1?x', 'https://league.example/a.dm_1#x',
    ...['127.0.0.1','[::1]','0x7f000001','localhost','foo.local','sub.localhost','foo.home.arpa','name@league.example',
      'league.example:8080', 'example.com/..', 'example.com/%2e%2e', 'example.com/%2f', 'example.com/%00'].map(host => 'https://' + host + '/a.dm_1'),
    'https://league.example/file.zip', 'https://league.example/a%ZZ.dm_1']) {
    assert.equal(recordingLink(hash(address)), null, address);
    await assert.rejects(fetchRecording(hash(address), signal, request));
  }
  assert.equal(recordingLink(watchPrefix+'%'),null);
  assert.deepEqual(calls, []);
  const file = await fetchRecording(hash(good), signal, request);
  assert.equal(file.name, 'final 1.dm_1');
  assert.equal(await file.text(), 'demo');
  assert.equal(calls[0].url, good);
  assert.equal(calls[0].options.mode, 'cors');
  assert.equal(calls[0].options.credentials, 'omit');
  assert.equal(calls[0].options.redirect, 'error');
  assert.equal(calls[0].options.referrerPolicy, 'no-referrer');
  assert.deepEqual(recordingSites(), ['league.example']);
  for (const response of [new Response(''), new Response('no',{status:404}), new Response('demo',{headers:{'content-length':2**30}})])
    await assert.rejects(fetchRecording(hash(good),signal,async()=>response));
  const chunk = new Uint8Array(1024*1024);
  let cancelled = false;
  await assert.rejects(fetchRecording(hash(good), signal, async()=>new Response(new ReadableStream({
    pull(controller) { controller.enqueue(chunk); }, cancel() { cancelled=true; },
  }))), /too large/);
  assert(cancelled);
});
