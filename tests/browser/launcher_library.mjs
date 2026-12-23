import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
import {test} from 'node:test';
import {browser} from './configs_files.mjs';
import {core, repository, resource, text} from './core_cases.mjs';

const lib = name => import(new URL('../../src/web/launcher/src/lib/' + name + '.ts', import.meta.url));
const {ProfileFiles} = await lib('configs-files');
const {Library, stamp, totalSize} = await lib('library');
const {ReaderUnavailable, RecordingReader} = await lib('recording-reader');
const {isLibraryHash} = await lib('library-door');
const {libraryRoute, recordingHash, tabHash} = await lib('library-route');
const {weaponNames} = await core('recording-page');

const sample = name => readFileSync(new URL('tests/launcher/fixtures/recordings/' + name, repository));
const weapons = weaponNames(resource('WeaponNames'));
const settled = () => new Promise(resolve => setTimeout(resolve, 20));

// A home with what the game left in it. A recording's content is the answer the reader gives about it.
async function home(saved) {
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
  return {page, files, folder, asked, library: new Library({files, newReader, weapons}), newReader};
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

test('a reader that did not load is not taken for a damaged recording', async () => {
  const {files} = await home({'main/demos/a.dm_1': sample('original-sd.json')});
  let works = false;
  const library = new Library({files, weapons, newReader: () => ({
    async read(file) {
      if (!works) throw new ReaderUnavailable();
      return {output: new Uint8Array(await file.arrayBuffer()), status: 0};
    },
    close() {},
  })});
  await library.load();
  await library.openRecording('a.dm_1');
  assert.deepEqual(library.state.recording.reading, {state: 'unavailable', version: ''});
  works = true;
  await library.openRecording('a.dm_1');
  assert.equal(library.state.recording.reading.state, 'facts');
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
  assert.deepEqual(FakeWorker.started.map(worker => worker.asked.map(({headerOnly}) => headerOnly)), [[true, false]]);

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

  const missing = workers(() => null);
  await assert.rejects(missing.read(file), ReaderUnavailable);
  await assert.rejects(missing.read(file), ReaderUnavailable);
  assert.equal(FakeWorker.started.length, 1, 'a list of a hundred recordings asks for it once');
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
