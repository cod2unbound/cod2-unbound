import assert from 'node:assert/strict';
import {createHash} from 'node:crypto';
import {test} from 'node:test';
import {BrowserStorage, iwd, mapPack} from './launcher_hosting_storage.mjs';

// Servers > Hosting in the browser launcher: the maps and mods of a server, zPAM, and what is handed out as a file.
const root = new URL('../../', import.meta.url);
const load = name => import(new URL('src/web/launcher/src/' + name, root));
const {Hosting} = await load('lib/hosting.ts');
const {folderFieldSource, folderSource, mapSources} = await load('lib/hosting-files.ts');
const {IwdDirectory} = await load('core/iwd-directory.ts');
const {zipFile} = await load('core/zip.ts');

const named = (name, blob, path) => Object.assign(blob, {name, ...path && {webkitRelativePath: path}});
const never = () => assert.fail('asked');
const until = async done => { for (let turn = 0; turn < 500 && !done(); turn++) await new Promise(next => setImmediate(next)); assert(done()); };

/* One browser with its tabs, and one server that is saved in it. */
function browser(where = new BrowserStorage()) {
  const plain = new Map(), handed = [], fetched = [], passwords = new Map();
  let answers = url => url.endsWith('/match') ? new Response(null, {status: 204, headers: {'X-CoD2-Matches': '1'}}) : new Response(null, {status: 404});
  const tab = () => {
    const notices = [];
    const hosting = new Hosting({
      env: {
        GameLaunch: {scope: 's:'}, location: {hash: '#hosting', href: 'https://game.example/index.html#hosting'}, ...where.tab(),
        localStorage: {getItem: key => plain.get(key) ?? null, setItem: (key, value) => plain.set(key, value)},
        sessionStorage: {getItem: () => null, removeItem() {}},
        HostedPasswords: class { load = async id => passwords.get(id) ?? null; save = async (id, value) => { passwords.set(id, value); }; forget = async id => { passwords.delete(id); }; },
        ServerPasswords: class { hand = async text => { handed.push(JSON.parse(text)); return 'start'; }; },
        fetch: async (url, options) => { fetched.push(String(url)); return answers(String(url), options); },
      },
      notify: message => notices.push(message), play() {},
    });
    hosting.navigate();
    return {hosting, notices};
  };
  return {where, plain, handed, fetched, tab, answer: next => { answers = next; }, list: () => JSON.parse(plain.get('s:hosting'))};
}
async function server(patch = {}) {
  const page = browser(), first = page.tab();
  first.hosting.create();
  first.hosting.update(first.hosting.state.draft.id, patch);
  const id = first.hosting.saveDraft();
  await until(() => !first.hosting.state.reading);
  return {...page, ...first, id};
}
const kept = where => [...where.files.values()].filter(file => file.size).length;
const shown = (hosting, id) => hosting.content(id).map(file => `${file.kind} ${file.name}: ${file.maps.join(' ')}`);
const mod = async (types = ['hold']) => iwd(Object.fromEntries([...types.map(type => [`maps/mp/gametypes/${type}.gsc`, 'x']), ['maps/mp/mp_keep.d3dbsp', 'x']]));
const folder = (name, files) => {
  const node = (name, entries) => ({kind: 'directory', name, async *values() {
    for (const [child, value] of Object.entries(entries))
      yield value instanceof Blob ? {kind: 'file', name: child, getFile: async () => value} : node(child, value);
  }});
  return node(name, files);
};

test('added maps and a mod are copied, survive a visit, and the first mod is chosen', async () => {
  const {hosting, id, where, tab, list} = await server();
  await hosting.addFiles(mapSources([named('old_mill.iwd', await mapPack('mp_old_mill')), named('coast.iwd', await mapPack('mp_ridge', 'mp_marsh'))]), never);
  await hosting.addFiles([folderSource(folder('northwind', {'nw.iwd': await mod(), 'server.cfg': new Blob(['set x "1"']), sub: {'a.txt': new Blob(['a'])}, '.DS_Store': new Blob(['x'])}))], never);
  assert.equal(hosting.state.filesProblem, null);
  const all = ['map old_mill.iwd: mp_old_mill', 'map coast.iwd: mp_marsh mp_ridge', 'mod northwind: mp_keep'];
  assert.deepEqual(shown(hosting, id), all);
  assert.equal(kept(where), 5);
  assert.equal(list()[0].mod, 'northwind');
  assert.equal(hosting.blocker(hosting.current()), null);
  const later = tab().hosting;
  assert.equal(later.state.reading, true);
  await until(() => !later.state.reading);
  assert.deepEqual(shown(later, id), all);
  assert.equal(later.blocker(later.current()), null);
});

test('a folder field gives the same as a folder picker', async () => {
  const {hosting, id} = await server();
  assert.equal(folderFieldSource([]), null);
  await hosting.addFiles([folderFieldSource([named('nw.iwd', await mod(), 'northwind/nw.iwd'), named('a.txt', new Blob(['a']), 'northwind/sub/a.txt')])], never);
  assert.deepEqual(hosting.content(id)[0].copied, ['nw.iwd', 'sub/a.txt']);
});

test('a problem stops there, says which file, and leaves what was there', async () => {
  const {hosting, id, where} = await server();
  const good = named('one.iwd', await mapPack('mp_one'));
  await hosting.addFiles(mapSources([good, named('two.zip', new Blob(['x'])), named('three.iwd', await mapPack('mp_three'))]), never);
  assert.match(hosting.state.filesProblem.title, /“two\.zip” isn’t a game archive/);
  assert.deepEqual(shown(hosting, id), ['map one.iwd: mp_one']);
  assert.equal(hosting.state.copying, false);
  hosting.clearFilesProblem();
  assert.equal(hosting.state.filesProblem, null);

  where.quota = 1;
  await hosting.addFiles(mapSources([named('big.iwd', await mapPack('mp_big'))]), never);
  assert.match(hosting.state.filesProblem.title, /isn’t room in this browser for “big\.iwd”/);
  assert.match(hosting.state.filesProblem.detail, /this browser has no room left for this site\. Nothing was copied\.$/);
  where.quota = 1e9;
  // The browser promised more room than there is: its figure would explain nothing.
  where.copying = async () => { throw new DOMException('full', 'QuotaExceededError'); };
  await hosting.addFiles(mapSources([named('big.iwd', await mapPack('mp_big'))]), never);
  assert.match(hosting.state.filesProblem.title, /isn’t room in this browser/);
  assert.match(hosting.state.filesProblem.detail, /ran out during the copy\. Nothing of it was kept/);
  assert.doesNotMatch(hosting.state.filesProblem.detail, /left for this site/);
  where.copying = async () => { throw new DOMException('gone', 'NotReadableError'); };
  await hosting.addFiles(mapSources([named('big.iwd', await mapPack('mp_big'))]), never);
  assert.match(hosting.state.filesProblem.title, /“big\.iwd” changed while it was being copied/);
  where.copying = async () => { throw Error('blocked'); };
  await hosting.addFiles(mapSources([named('big.iwd', await mapPack('mp_big'))]), never);
  assert.match(hosting.state.filesProblem.title, /“big\.iwd” couldn’t be copied/);
  where.copying = async () => {};
  assert.deepEqual(shown(hosting, id), ['map one.iwd: mp_one']);
  assert.equal(where.files.size, 1, 'nothing half copied stays');
  // A file changed on the disk after it was chosen can't be read at all.
  await hosting.addFiles([{kind: 'map', name: 'late.iwd', file: {size: 100, slice() { throw new DOMException('gone', 'NotReadableError'); }}}], never);
  assert.match(hosting.state.filesProblem.title, /“late\.iwd” changed/);
});

test('a name that is there already is asked about, and No goes on with the next', async () => {
  const {hosting, id, where} = await server();
  await hosting.addFiles(mapSources([named('one.iwd', await mapPack('mp_one'))]), never);
  const questions = [], answer = value => async question => { questions.push(question.title); return value; };
  await hosting.addFiles(mapSources([named('ONE.iwd', await mapPack('mp_new')), named('two.iwd', await mapPack('mp_two'))]), answer(false));
  assert.deepEqual(shown(hosting, id), ['map one.iwd: mp_one', 'map two.iwd: mp_two']);
  await hosting.addFiles(mapSources([named('ONE.iwd', await mapPack('mp_new'))]), answer(true));
  assert.deepEqual(shown(hosting, id), ['map two.iwd: mp_two', 'map ONE.iwd: mp_new']);
  assert.deepEqual(questions, Array(2).fill('Replace “ONE.iwd” on this server?'));
  assert.equal(where.files.size, 2);
});

test('removing a file takes its maps, its game type and the mod along, and its copy', async () => {
  const {hosting, id, where, list} = await server();
  await hosting.addFiles([...mapSources([named('one.iwd', await mapPack('mp_one'))]), folderSource(folder('northwind', {'nw.iwd': await mod()}))], never);
  hosting.addMap('mp_one');
  hosting.addMap('mp_keep');
  hosting.update(id, {gameType: 'hold'});
  await hosting.removeFile(hosting.content(id)[1]);
  assert.deepEqual([list()[0].mod, list()[0].gameType, list()[0].maps.at(-1)], ['', 'tdm', 'mp_one']);
  await hosting.removeFile(hosting.content(id)[0]);
  assert.equal(list()[0].maps.length, 3);
  assert.equal(where.files.size, 0);
  assert.deepEqual(shown(hosting, id), []);
});

test('a running server keeps the files it uses, and one deleted during a copy keeps none', async () => {
  const {hosting, id, where} = await server();
  await hosting.addFiles(mapSources([named('one.iwd', await mapPack('mp_one'))]), never);
  hosting.state = {...hosting.state, phases: {[id]: {at: 'running'}}};
  await hosting.removeFile(hosting.content(id)[0]);
  await hosting.addFiles(mapSources([named('two.iwd', await mapPack('mp_two')), named('one.iwd', await mapPack('mp_new'))]), never);
  assert.match(hosting.state.filesProblem.title, /“one\.iwd” is in use/);
  assert.deepEqual(shown(hosting, id), ['map one.iwd: mp_one', 'map two.iwd: mp_two']);
  hosting.create();
  let go;
  where.copying = () => new Promise(done => { go = done; });
  const adding = hosting.addFiles(mapSources([named('late.iwd', await mapPack('mp_late'))]), never);
  await until(() => go);
  hosting.cancelDraft();
  go();
  await adding;
  await until(() => where.files.size === 2);
  assert.deepEqual([...where.values.keys()], ['hosted:' + id]);
});

test('after everything was removed nothing of a server comes back from memory', async () => {
  const {hosting, id, where, plain} = await server({joinPassword: 'mapletree7'});
  await hosting.addFiles(mapSources([named('one.iwd', await mapPack('mp_one'))]), never);
  await hosting.saving;
  hosting.create();
  hosting.state = {...hosting.state, zpam: {3: {at: 'ready', version: '3.36'}}};
  // As lib/remove-all.ts leaves the browser.
  plain.clear(); where.values.clear(); where.files.clear();
  hosting.startOver();
  await until(() => !hosting.state.reading);
  assert.deepEqual([hosting.state.servers, hosting.state.draft, hosting.state.contents], [[], null, {}]);
  assert.notEqual(hosting.state.zpam[3]?.at, 'ready');
  assert.equal(hosting.current(), null);
  await hosting.saving;
  assert.equal(plain.size, 0);
  assert(!JSON.stringify([...hosting.passwords.values()]).includes('mapletree7'));
  assert.deepEqual(hosting.content(id), []);
});

test('a copied server has the same files without a second copy, and deletes only its own', async () => {
  const {hosting, id, where, tab} = await server({name: 'One'});
  await hosting.addFiles(mapSources([named('one.iwd', await mapPack('mp_one'))]), never);
  where.values.set('hosted-log:' + id, 'x');
  const copy = hosting.duplicate(id);
  assert.deepEqual(shown(hosting, copy), ['map one.iwd: mp_one']);
  await until(() => !hosting.state.copying);
  assert.equal(where.files.size, 1);
  assert.equal(await hosting.remove(id), true);
  assert.equal(where.files.size, 1);
  assert.equal(where.values.has('hosted-log:' + id), false);
  const later = tab().hosting;
  await until(() => !later.state.reading);
  assert.deepEqual(shown(later, copy), ['map one.iwd: mp_one']);
  await hosting.remove(copy);
  assert.equal(where.files.size, 0);
  assert.equal(where.values.size, 0);
});

test('files of a new server stay with it, and go when it is given up', async () => {
  const {hosting, where, tab} = await server();
  hosting.create();
  const {id} = hosting.state.draft;
  await hosting.addFiles([folderSource(folder('northwind', {'nw.iwd': await mod()}))], never);
  assert.equal(hosting.state.draft.mod, 'northwind');
  hosting.saveDraft();
  const later = tab().hosting;
  await until(() => !later.state.reading);
  assert.equal(later.content(id).length, 1);
  hosting.create();
  await hosting.addFiles(mapSources([named('one.iwd', await mapPack('mp_one'))]), never);
  assert.equal(where.files.size, 2);
  hosting.cancelDraft();
  await until(() => where.files.size === 1);
  // A page that was closed with an unsaved server leaves its files. They go a day later.
  hosting.create();
  const lost = hosting.state.draft.id;
  await hosting.addFiles(mapSources([named('one.iwd', await mapPack('mp_one'))]), never);
  tab();
  await new Promise(done => setTimeout(done, 20));
  assert(where.values.has('hosted:' + lost));
  where.values.get('hosted:' + lost).saved -= 25 * 60 * 60 * 1000;
  tab();
  await until(() => !where.values.has('hosted:' + lost) && where.files.size === 1);
});

test('two tabs add to one server, and each sees the other’s files', async context => {
  // Even within the same thousandth of a second.
  context.mock.method(Date, 'now', () => 1_800_000_000_000);
  const {hosting, id, tab} = await server();
  const second = tab().hosting;
  await until(() => !second.state.reading);
  await Promise.all([hosting.addFiles(mapSources([named('one.iwd', await mapPack('mp_one'))]), never),
    second.addFiles(mapSources([named('two.iwd', await mapPack('mp_two'))]), never)]);
  for (const page of [hosting, second]) {
    page.reload('s:hosting');
    await until(() => !page.state.reading);
    assert.deepEqual(shown(page, id).toSorted(), ['map one.iwd: mp_one', 'map two.iwd: mp_two']);
  }
});

test('a file whose copy is gone is not one of the server’s', async () => {
  const {hosting, id, where, tab} = await server();
  await hosting.addFiles([...mapSources([named('one.iwd', await mapPack('mp_one'))]), folderSource(folder('northwind', {'nw.iwd': await mod()}))], never);
  delete where.values.get('hosted:' + id).stored['northwind/nw.iwd'];
  const later = tab().hosting;
  await until(() => !later.state.reading);
  assert.deepEqual(shown(later, id), ['map one.iwd: mp_one']);
  assert.equal(later.blocker(later.current()), 'mod');
});

test('a start hands over what the server loads, and only that', async () => {
  const {hosting, handed, where} = await server();
  await hosting.addFiles([...mapSources([named('one.iwd', await mapPack('mp_one'))]), folderSource(folder('northwind', {'nw.iwd': await mod()})),
    folderSource(folder('other', {'o.iwd': await mod(['zom'])}))], never);
  hosting.addMap('mp_one');
  await hosting.start();
  const [{mod: chosen, files, config}] = handed;
  assert.equal(chosen, 'northwind');
  assert.deepEqual(Object.keys(files).toSorted(), ['main/one.iwd', 'northwind/nw.iwd']);
  for (const stored of Object.values(files)) assert(where.files.has(stored));
  assert.match(config, /map mp_one"/);
  assert.match(config, /sets sv_allowDownload "1"/);
});

test('with player downloads off a start sends the files to nobody, as Settings › Privacy says', async () => {
  for (const downloadAddress of ['', 'https://files.example.net/cod2']) {
    const {hosting, handed} = await server({allowDownload: false, downloadAddress});
    await hosting.addFiles(mapSources([named('one.iwd', await mapPack('mp_one'))]), never);
    hosting.addMap('mp_one');
    await hosting.start();
    assert.match(handed[0].config, /sets sv_allowDownload "0"/);
    assert.match(handed[0].config, /sv_wwwDownload "0"/);
    assert.doesNotMatch(handed[0].config, /sv_wwwBaseURL/);
  }
});

test('the files come back in one .zip, a mod’s own settings only for the host', async () => {
  const {hosting, id, notices} = await server({name: 'LAN night'});
  const pack = await mapPack('mp_one');
  await hosting.addFiles([...mapSources([named('one.iwd', pack)]), folderSource(folder('northwind', {'nw.iwd': await mod(), 'server.cfg': new Blob(['rcon'])}))], never);
  const read = async forPlayers => {
    const {name, data} = await hosting.downloadFiles(id, forPlayers), zip = await IwdDirectory.open(data);
    assert.equal(name, 'lan-night-files.zip');
    return zip;
  };
  const mine = await read(false);
  assert.deepEqual(mine.names, ['main/one.iwd', 'northwind/nw.iwd', 'northwind/server.cfg']);
  assert.deepEqual(new Uint8Array(await (await mine.file('main/one.iwd', 1e6)).arrayBuffer()), new Uint8Array(await pack.arrayBuffer()));
  assert.deepEqual((await read(true)).names, ['main/one.iwd', 'northwind/nw.iwd']);
  assert.deepEqual(notices, []);
});

test('the export is one folder, and has the passwords only when asked', async () => {
  const {hosting} = await server({name: 'LAN night', joinPassword: 'mapletree7', adminPassword: 'adminkey99'});
  const read = async passwords => {
    const {name, data} = await hosting.export(hosting.current(), {passwords, matchSettings: true});
    assert.equal(name, 'lan-night-server.zip');
    const zip = await IwdDirectory.open(data);
    assert.deepEqual(zip.names.toSorted(), ['README.txt', 'start-linux.sh', 'start-windows.bat', 'unbound_server.cfg'].map(file => 'lan-night-server/' + file));
    return (await Promise.all(zip.names.map(file => zip.text(file)))).join('\n');
  };
  const without = await read(false);
  assert(!without.includes('mapletree7') && !without.includes('adminkey99') && without.includes('set g_password "CHANGE_ME"'));
  const all = await read(true);
  assert(all.includes('set g_password "mapletree7"') && all.includes('set rcon_password "adminkey99"'));
});

/* What the site says about zPAM's newest release, with an archive of the version's own. */
async function zpamProject(version, files = {}) {
  const asset = `zpam${version.replace('.', '')}.zip`;
  const data = await zipFile(Object.entries({['main/' + asset.replace('zip', 'iwd')]: 'rules ' + version, 'main/zpam_maps_v5.iwd': 'maps', 'main/server.cfg': 'set g_password "sample"\nmap mp_toujane\n', 'read.txt': 'x', ...files})
    .filter(([, text]) => text !== null).map(([name, text]) => ({name, data: new TextEncoder().encode(text), modified: new Date()})));
  const release = {name: asset, version, size: data.length, sha256: createHash('sha256').update(data).digest('hex'),
    url: `https://github.com/eyza-cod2/zpam3/releases/download/v${version}/${asset}`};
  return {data, release, listing: () => Response.json(release)};
}

test('zPAM is looked up when a server has its rules, passed on by this site, checked and kept', async () => {
  const {hosting, id, answer, fetched, where, tab, handed} = await server({rules: 'zpam', joinPassword: 'mapletree7'});
  assert.deepEqual(fetched, []);
  const {data, listing} = await zpamProject('3.36');
  answer(url => url.endsWith('/release/zpam3') ? listing() : url.endsWith('/match') ? new Response(null, {status: 204, headers: {'X-CoD2-Matches': '1'}}) : new Response(data));
  const current = () => hosting.current();
  await hosting.lookUpZpam(current());
  await hosting.lookUpZpam(current());
  assert.deepEqual(hosting.zpam(current()), {at: 'missing', version: '3.36', bytes: data.length});
  assert.equal(hosting.blocker(current()), 'zpam');
  assert.equal(fetched.length, 1);
  await hosting.getZpam(current());
  assert.deepEqual(fetched, ['https://game.example/release/zpam3', 'https://game.example/release/zpam3/3.36']);
  assert.deepEqual(hosting.zpam(current()), {at: 'ready', version: '3.36'});
  assert.equal(where.files.size, 2);
  // The host's own copy of a file goes before zPAM's.
  await hosting.addFiles(mapSources([named('ZPAM_maps_v5.iwd', await mapPack('mp_x'))]), never);
  await hosting.start();
  const [{files, config}] = handed;
  assert.deepEqual(Object.keys(files).toSorted(), ['main/ZPAM_maps_v5.iwd', 'main/zpam336.iwd']);
  assert(config.includes('set g_password "mapletree7"') && !config.includes('sample') && config.includes('map_rotate'));

  // A later visit finds it, and hears of a newer one.
  const next = await zpamProject('3.37');
  answer(url => url.endsWith('/release/zpam3') ? next.listing() : new Response(next.data));
  const later = tab().hosting;
  await until(() => !later.state.reading);
  assert.equal(later.content(id).length, 1);
  await later.lookUpZpam(later.current());
  assert.deepEqual(later.zpam(later.current()), {at: 'ready', version: '3.36', newer: '3.37'});
  assert.equal(later.blocker(later.current()), null);
  await later.getZpam(later.current());
  assert.deepEqual(later.zpam(later.current()), {at: 'ready', version: '3.37'});
  assert.equal(where.files.size, 3, 'the old version is gone');
  const exported = await later.export(later.current(), {passwords: false, matchSettings: true});
  assert.match(await (await IwdDirectory.open(exported.data)).text('my-server-server/README.txt'), /zPAM 3\.37/);
});

test('a zPAM download that is wrong, refused or stopped is not kept', async () => {
  const {hosting, answer, where} = await server({rules: 'zpam'});
  const good = await zpamProject('3.36'), current = () => hosting.current();
  const listed = project => url => url.endsWith('/release/zpam3') && project.listing();
  answer(() => { throw TypeError('offline'); });
  await hosting.lookUpZpam(current());
  assert.match(hosting.zpam(current()).problem, /couldn’t be reached/);
  answer(() => new Response(null, {status: 404}));
  await hosting.lookUpZpam(current());
  assert.match(hosting.zpam(current()).problem, /This site can’t pass on/);
  // The site's word is held to the project's own rule.
  for (const change of [{url: 'https://files.example/zpam336.zip'}, {sha256: 'x'}, {size: '1'}, {name: 'zpam412.zip'}, {name: undefined}]) {
    answer(() => Response.json({...good.release, ...change}));
    await hosting.lookUpZpam(current());
    assert.match(hosting.zpam(current()).problem, /don’t list a download/);
  }
  const noConfig = await zpamProject('3.36', {'main/server.cfg': null});
  const changed = good.data.slice();
  changed[40] ^= 1;
  for (const [project, reply, problem] of [
    [good, () => new Response(null, {status: 404}), /can’t pass on/], [good, () => new Response(null, {status: 502}), /on GitHub couldn’t be reached/],
    [good, () => new Response(null, {status: 429}), /already downloading/], [good, () => new Response(null, {status: 503}), /Four downloads/],
    [good, () => new Response(changed), /didn’t match zPAM 3\.36/], [good, () => new Response(good.data.slice(1)), /didn’t match zPAM 3\.36/],
    [good, () => new Response(new Blob([good.data, 'x'])), /larger than zPAM 3\.36/], [noConfig, () => new Response(noConfig.data), /doesn’t hold the files/],
    [good, () => { throw TypeError('Failed to fetch'); }, /broke off\. Check your connection/],
  ]) {
    hosting.releases.clear();
    hosting.asked.clear();
    answer(url => listed(project)(url) || reply());
    await hosting.getZpam(current());
    const {at, version, problem: said} = hosting.zpam(current());
    assert.deepEqual([at, version], ['missing', '3.36']);
    assert.match(said, problem);
    assert.equal(where.files.size, 0);
  }
  // Another version came out since the page asked.
  const next = await zpamProject('3.37');
  answer(url => url.endsWith('/release/zpam3') ? next.listing() : url.endsWith('/3.37') ? new Response(null, {status: 502}) : new Response(null, {status: 410}));
  await hosting.getZpam(current());
  assert.match(hosting.zpam(current()).problem, /3\.36 isn’t offered any more/);
  await hosting.getZpam(current());
  assert.equal(hosting.zpam(current()).version, '3.37');
  hosting.releases.clear();
  hosting.asked.clear();
  answer(url => listed(good)(url) || new Response(null, {status: 502}));
  where.quota = 10;
  await hosting.getZpam(current());
  assert.match(hosting.zpam(current()).problem, /isn’t room/);
  where.quota = 1e9;
  answer((url, {signal}) => listed(good)(url) || new Promise((_, reject) => signal.aborted ? reject(signal.reason) : signal.addEventListener('abort', () => reject(signal.reason))));
  const waiting = hosting.getZpam(current());
  await until(() => hosting.zpam(current()).at === 'getting');
  hosting.cancelZpam();
  await waiting;
  assert.deepEqual(hosting.zpam(current()), {at: 'missing', version: '3.36', bytes: good.data.length});
});
