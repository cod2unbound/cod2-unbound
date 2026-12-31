import assert from 'node:assert/strict';
import {generateKeyPairSync, sign} from 'node:crypto';
import {base64, bytes, cases, check, core, fixture, record, resource, text} from './core_cases.mjs';
import {MemoryFiles} from './core_files.mjs';

const {ConfigCatalog} = await core('config-catalog');
const {catalogNames} = await core('config-script');
const {ConfigImportError} = await core('import-review');
const {ConfigDirectory, productionDirectory} = await core('directory');
const lists = await core('setup-lists');
const share = await core('share');
const {ConfigShareRecords} = await core('share-records');
const {ConfigShareSession, shareCredit, shareStatus, withdrawalNotice} = await core('share-session');
const names = catalogNames(new ConfigCatalog(resource('ConfigCatalog')));

// directory.json
const directory = fixture('directory');
const trust = {indexUrl: directory.indexURL, signatureUrl: directory.signatureURL, publicKey: bytes(directory.publicKey)};
const rows = new Map(directory.cases.map(row => [row.id, row]));
const cachePath = 'player-setups.json';

// A server that answers from a table: bytes, a status, or no answer at all.
function network(replies) {
  const asked = [];
  const fetcher = async ({url, maximumBytes, allows}) => {
    asked.push(url);
    assert.equal(allows(url), true);
    assert.equal(allows('https://elsewhere.invalid/index.json'), false);
    const reply = replies[url];
    if (reply === undefined) throw new TypeError('Failed to fetch');
    if (typeof reply === 'number') throw new ConfigImportError('httpStatus', reply);
    const {data, finalUrl = url} = reply instanceof Uint8Array ? {data: reply} : reply;
    if (data.length > maximumBytes) throw new ConfigImportError('tooLarge');
    return {data, finalUrl, contentType: null};
  };
  return {asked, fetcher};
}
const published = (row, index = directory.indexURL, signature = directory.signatureURL) =>
  ({[index]: {data: bytes(row.index), finalUrl: row.finalURL.replace(directory.indexURL, index)}, [signature]: bytes(row.signature)});
const signed = published(rows.get('signed'));

cases('directory', 'cases', async row => {
  const outcome = await new ConfigDirectory(trust, new MemoryFiles(), network(published(row)).fetcher).load()
    .then(({snapshot}) => snapshot ? 'verified' : 'unavailable', error => error.message);
  assert.equal(outcome, row.outcome);
});

cases('directory', 'mirrorCases', async row => {
  const files = new MemoryFiles();
  if (row.cached) await new ConfigDirectory(trust, files, network(published(rows.get(row.cached))).fetcher).load();
  const before = files.entries.get(cachePath);
  const mirror = [directory.mirrorRoot + 'index.json', directory.mirrorRoot + 'index.sig'];
  const replies = {
    ...row.primary && published(rows.get(row.primary)), ...row.mirror && published(rows.get(row.mirror), ...mirror),
    ...row.primarySignatureStatus && {[trust.signatureUrl]: row.primarySignatureStatus},
    ...row.mirrorIndexStatus && {[mirror[0]]: row.mirrorIndexStatus},
  };
  const {asked, fetcher} = network(replies);
  const outcome = await new ConfigDirectory({...trust, mirrorRoot: directory.mirrorRoot}, files, fetcher).load().then(load => {
    assert.equal(load.refreshError === null, load.snapshot?.origin === 'network');
    return load.snapshot?.origin ?? load.unavailableReason;
  }, error => error.message);
  assert.equal(outcome, row.outcome);
  if (outcome === 'network') assert.equal(JSON.parse(Buffer.from(files.entries.get(cachePath))).index, rows.get(row.mirror).index);
  else assert.equal(files.entries.get(cachePath), before);
  const expected = [trust.indexUrl, ...replies[trust.indexUrl] ? [trust.signatureUrl] : []];
  if (row.id !== 'primary-bad-signature') expected.push(mirror[0], ...replies[mirror[0]] instanceof Object ? [mirror[1]] : []);
  assert.deepEqual(asked, expected);
});

record('directory', ['indexURL', 'signatureURL', 'mirrorRoot', 'publicKey', 'productionPublicKey', 'productionMirrorRoot', 'profile'], async () => {
  assert.equal(base64(productionDirectory.publicKey), directory.productionPublicKey);
  assert.equal(productionDirectory.mirrorRoot, directory.productionMirrorRoot);
  const files = new MemoryFiles();
  const replies = {...signed};
  const setups = new ConfigDirectory(trust, files, network(replies).fetcher);
  const {snapshot} = await setups.load();
  const [entry] = snapshot.index.entries;
  replies[entry.configUrl] = bytes(directory.profile);
  const bundle = await setups.loadProfile(entry.id, snapshot, 'stock', names);
  assert.equal(base64(bundle.files[0].document.bytes), directory.profile);
  assert.deepEqual(bundle.unresolved.map(item => item.requestedName), ['extra.cfg']);
  replies[entry.configUrl] = bytes(directory.profile).with(0, 1);
  await assert.rejects(setups.loadProfile(entry.id, snapshot, 'stock', names), {failure: 'profileMismatch'});
  replies[entry.configUrl] = {data: bytes(directory.profile), finalUrl: 'https://fixtures.invalid/setups/other.cfg'};
  await assert.rejects(setups.loadProfile(entry.id, snapshot, 'stock', names), {failure: 'identityMismatch'});

  await setups.setSaved(entry.id, true, snapshot);
  assert.throws(() => setups.setSaved('absent', true, snapshot), {failure: 'missingEntry'});
  assert.throws(() => setups.saved({...snapshot}), {failure: 'invalidConfiguration'});
  Object.assign(replies, published(rows.get('newer')));
  const {snapshot: newer} = await setups.load();
  assert.deepEqual(await setups.saved(newer), [{id: entry.id, entry: null}]);
  Object.assign(replies, signed);
  await assert.rejects(setups.load(), {failure: 'rollback'});

  const cache = JSON.parse(Buffer.from(files.entries.get(cachePath)));
  files.entries.set(cachePath, text(JSON.stringify({...cache, signature: base64(new Uint8Array(64))})));
  assert.equal(await setups.cachedSnapshot(), null);
  assert.equal(files.entries.has(cachePath), false);
});

check('figures and lists of Player Setups', async () => {
  const {publicKey, privateKey} = generateKeyPairSync('ed25519');
  const key = new Uint8Array(publicKey.export({type: 'spki', format: 'der'}).subarray(-32));
  const pair = (name, value) => ({
    [`https://fixtures.invalid/setups/${name}.json`]: text(JSON.stringify(value)),
    [`https://fixtures.invalid/setups/${name}.sig`]: new Uint8Array(sign(null, text(JSON.stringify(value)), privateKey)),
  });
  const figures = {schemaVersion: 1, periodDays: 30, generatedDate: '2026-12-01', setups: {wren: {imports: 9, views: 4}, morrow: {imports: 12}, quiet: {views: 1}}};
  const files = new MemoryFiles();
  const popularity = await new ConfigDirectory({...trust, publicKey: key}, files, network(pair('popularity', figures)).fetcher).popularity();
  assert.deepEqual([...popularity.setups], [['wren', {imports: 9, views: 4}], ['morrow', {imports: 12, views: null}], ['quiet', {imports: null, views: 1}]]);
  assert.deepEqual(await new ConfigDirectory({...trust, publicKey: key}, files, network({}).fetcher).popularity(), popularity);
  assert.equal(await new ConfigDirectory(trust, new MemoryFiles(), network(pair('popularity', figures)).fetcher).popularity(), null);

  const entry = (id, values) => ({id, player: id, team: null, role: null, era: '2010', feel: 'Calm', styleTags: [], featured: false, provenance: {publishedBy: 'Fixture'}, ...values});
  const entries = [entry('wren', {styleTags: ['Modern'], team: 'Reds'}), entry('morrow', {team: 'Reds'}), entry('Ash', {featured: true, era: '2007'})];
  const ids = list => list.map(item => item.id);
  assert.deepEqual(lists.setupFilters(entries), ['featured', 'modern', 'all']);
  assert.deepEqual(ids(lists.findSetups(entries, 'classic', '')), ['Ash', 'morrow', 'wren']);
  assert.deepEqual(ids(lists.findSetups(entries, 'featured', ' REDS')), ['morrow', 'wren']);
  assert.deepEqual(lists.setupOrders(popularity), ['featuredFirst', 'mostImported', 'mostViewed']);
  assert.deepEqual(ids(lists.orderSetups(entries, 'mostImported', popularity)), ['morrow', 'wren', 'Ash']);
  assert.deepEqual(ids(lists.heroSetups(entries)), ['Ash']);
  assert.deepEqual(lists.styleShelves(entries).map(shelf => [shelf.filter, shelf.total]), [['modern', 1]]);
  assert.deepEqual(lists.eraShelves(entries).map(shelf => shelf.era), ['2010', '2007']);
  assert.deepEqual(lists.setupTeams(entries), [{name: 'Reds', count: 2}]);
});

// share.json
const shared = fixture('share');
cases('share', 'prepared', row => {
  const {bytes: config, leftOut, ...prepared} = share.prepareShare(text(row.input), names);
  // The page names no computer: the Mac says "on your Mac".
  const lines = row.leftOut.map(line => ({...line, because: line.because.replace('on your Mac', 'on your computer')}));
  const {body, input, bytes: expected, ...rest} = row;
  assert.equal(base64(config), expected);
  assert.deepEqual({...prepared, leftOut}, {...rest, leftOut: lines});
  assert.deepEqual(share.shareRequest({...prepared, bytes: config, leftOut}, 'Fixture', 'cod2x', '0.4.1-dev'), body);
}, row => row.digest);
cases('share', 'names', row => assert.deepEqual({name: share.shareName(row.input), problem: share.shareNameProblem(row.input)}, {name: row.name, problem: row.problem}),
  row => JSON.stringify(row.input));
cases('share', 'shares', row => assert.equal(share.shareReply(row.status, text(row.body)).kind, row.outcome), row => `${row.status} ${row.body}`);
cases('share', 'withdrawals', row => assert.equal(share.withdrawReply(row.status, text(row.body)).kind, row.outcome), row => `${row.status} ${row.body}`);

record('share', 'records', async () => {
  const files = new MemoryFiles();
  files.entries.set('shared-setups.json', bytes(shared.records));
  const records = new ConfigShareRecords(files);
  const saved = await records.load();
  const main = saved.loadouts.get('main');
  assert.deepEqual([saved.name, main.request, main.sent], ['Wren', 128, '2026-11-21']);
  await records.remember('Alternate', {...main, name: 'Other'});
  assert.equal(await records.forget('Main', {...main, request: 1}), false);
  assert.equal(await records.forget('MAIN', main), true);
  const after = await records.load();
  assert.deepEqual([after.name, [...after.loadouts.keys()]], ['Other', ['alternate']]);

  const {snapshot} = await new ConfigDirectory(trust, new MemoryFiles(), network(signed).fetcher).load();
  const [entry] = snapshot.index.entries;
  const listed = {...snapshot, index: {...snapshot.index, entries: [{...entry, sha256: main.sha256, sourceUrl: main.url}]}};
  assert.equal(shareStatus(main, listed).phase, 'listed');
  assert.deepEqual(shareStatus(main, snapshot), {phase: 'waiting', detail: 'Sent 21 Nov 2026 as “Wren”.', requestUrl: main.url});
  assert.equal(shareCredit({...entry, sourceUrl: main.url, provenance: {...entry.provenance, publishedBy: 'CoD2 Unbound', attribution: 'self-published', retrievedAt: '2026-11-21'}}),
    'Shared by its player from CoD2 Unbound on 21 November 2026');
});

check('sharing keeps the way back, also when the record cannot be saved', async () => {
  const files = new MemoryFiles();
  const replies = [];
  const sent = [];
  const post = async (method, payload) => {
    sent.push([method, JSON.parse(Buffer.from(payload))]);
    const reply = replies.shift();
    if (!reply) throw new TypeError('Failed to fetch');
    return {status: reply.status, body: text(reply.body)};
  };
  const session = await ConfigShareSession.open(new ConfigShareRecords(files), post, () => new Date('2026-12-23T00:30:00+02:00'));
  const prepared = share.prepareShare(text(shared.prepared[0].input), names);
  const publish = (name = '  Wren   [1] ') => session.share('Main', prepared, name, 'stock', '0.6.0');
  assert.equal(await publish('bad/name'), null);
  assert.equal(await session.share('Main', {...prepared, problem: 'tooLarge'}, 'Wren', 'stock', '0.6.0'), null);
  assert.equal(sent.length, 0);
  assert.equal((await publish()).outcome, 'unreachable');
  replies.push(shared.shares[0]);
  files.failAt = 'shared-setups.json';
  const pending = publish();
  assert.equal(await publish(), null);
  assert.deepEqual(await pending, {outcome: 'sent', saved: false, url: JSON.parse(shared.shares[0].body).url});
  assert.equal(session.status('MAIN', null).detail, 'Sent 22 Dec 2026 as “Wren [1]”.');
  replies.push({status: 403, body: '{"error":"forbidden"}'}, shared.withdrawals[0]);
  assert.equal((await session.stop('Main', 'Main')).title, 'Couldn’t stop sharing Main');
  const stopping = session.stop('Main', 'Main');
  assert.equal(session.status('Main', null).phase, 'stopping');
  assert.deepEqual(await stopping, withdrawalNotice('Main', 'withdrawn', true));
  assert.deepEqual(sent.at(-1), ['withdraw', {v: 1, request: 128, token: 'a'.repeat(64)}]);
  assert.deepEqual([session.canShare('Main'), session.canStop('Main')], [true, false]);

  files.entries.set('shared-setups.json', text('{"version":1,"loadouts":null}'));
  await assert.rejects(ConfigShareSession.open(new ConfigShareRecords(files), post));
  await assert.rejects(new ConfigShareRecords(files).remember('Main', {}));
  assert.equal(Buffer.from(files.entries.get('shared-setups.json')).toString(), '{"version":1,"loadouts":null}');
});
