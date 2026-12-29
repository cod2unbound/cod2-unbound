import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
import {bytes, cases, check, core, fixture, leaveOut, record, rows, text} from './core_cases.mjs';

const {mapKey, mapName} = await core('maps');
const {newHostedServer, randomPassword, readHostedServers, writeHostedServers} = await core('hosted-server');
const content = await core('hosted-content');
const files = await core('hosting-files');
const config = await core('hosting-config');
const {hostedOverview, parseHostedStatus, playerName} = await core('hosted-status');
const {newestZpam} = await core('zpam-release');
const {downloadsSummary, serverDownloads} = await core('server-downloads');

const hosting = fixture('hosting', ['listing']);
const zpam3 = newestZpam(3, bytes(hosting.listing));
const server = row => {
  const [read] = readHostedServers(text(JSON.stringify([row.server])));
  assert.deepEqual(read, row.server);
  assert.deepEqual(readHostedServers(writeHostedServers([read])), [read]);
  return read;
};
const exported = (row, options) => Object.fromEntries(config.exportServer(server(row), {template: row.template, release: zpam3, ...options}));

// The game ends a command at a semicolon outside quotes, in a comment as well, and runs what follows.
const oneCommandALine = written => {
  for (const line of written.split('\n')) assert.doesNotMatch(line.replaceAll(/"[^"]*"/g, ''), /[";]/, line);
};

// The archives are read before the first test: the runner ends a file's tests at the first wait between them.
const {custom} = hosting;
const chosen = custom.archives.map(row => ({path: row.path, file: new Blob([bytes(row.bytes)])}));
const pack = await files.inspectArchive('unbound_pack.iwd', chosen.find(entry => entry.path === 'unbound_pack.iwd').file);
const mod = await files.inspectMod('unboundmod', chosen.filter(entry => entry.path.startsWith('unboundmod/'))
  .map(({path, file}) => ({path: path.slice('unboundmod/'.length), file})));
const both = [pack, mod];

check('a semicolon in a comment counts as a second command, a quoted one does not', () => {
  assert.throws(() => oneCommandALine('// Password; quit'));
  oneCommandALine('set a "b;c"  // d');
});

record('hosting', 'configName', () => assert.equal(config.serverConfigName, hosting.configName));
cases('hosting', 'configs', row => {
  assert.equal(config.exportName(server(row)), row.fileName);
  assert.equal(config.otherPort(server(row), port => port !== 28961), row.otherPort);
  assert.equal(config.serverConfig(server(row), {template: row.template}), row.config);
  assert.deepEqual(exported(row, {passwords: false, matchSettings: true}), row.export);
  assert.deepEqual(exported(row, {passwords: true, matchSettings: false}), row.publicExport);
  oneCommandALine(config.serverConfig(server(row), {template: row.template}));
  oneCommandALine(config.serverConfig(server(row), {template: row.template, passwords: false}));
}, row => row.server.name);
cases('hosting', 'releases', row => {
  const {line, ...release} = row;
  assert.deepEqual(newestZpam(line === 'three' ? 3 : 4, bytes(hosting.listing)), release);
}, row => row.asset);
// The site looks the release up for the page: tests/browser/release_files.py runs these too.
rows('zPAM releases', JSON.parse(readFileSync(new URL('release_listings.json', import.meta.url), 'utf8')), row => {
  assert.deepEqual([newestZpam(3, text(row.listing)), newestZpam(4, text(row.listing))], [row.three, row.four]);
}, row => row.name);
cases('hosting', 'status', row => assert.deepEqual(parseHostedStatus(row.input), row.status));

// Custom maps and mods, every part of the record for itself.
record('hosting', 'custom', () => {
  assert.deepEqual(both.map(file => ({...file, names: Object.fromEntries(file.names)})), custom.content);
  assert.deepEqual(files.readHostedContent(files.writeHostedContent(both)), both);
  assert.equal(content.contentSummary(both), custom.summary);
  assert.equal(content.contentFooter(both), custom.footer);
  const {downloads} = custom;
  const stored = downloads.files.map(({path, bytes}) => ({path, bytes}));
  assert.deepEqual(serverDownloads(bytes(downloads.record), stored).map(file => file.path), downloads.listed);
  assert.match(downloadsSummary(serverDownloads(bytes(downloads.record), stored)), /^3 files · \d+ bytes, from servers you joined$/);
});
// `arguments` is the command line of the desktop launchers' own server program. The game page starts the server itself.
rows('hosting: custom.cases', custom.cases, row => {
  const saved = server(row);
  assert.equal(config.serverConfig(saved, {template: row.template, content: both}), row.config);
  oneCommandALine(config.serverConfig(saved, {template: row.template, content: both}));
  assert.deepEqual(exported(row, {passwords: false, matchSettings: true, content: both}), row.export);
  assert.deepEqual(content.customMaps(saved, both), row.customMaps);
  assert.deepEqual(content.serverGameTypes(saved, both).map(type => type.id), row.gameTypes);
  assert.equal(content.checkDownloadAddress(saved.downloadAddress).problem, row.addressProblem);
  assert.equal(content.downloadsLine(saved, both), row.downloadsLine);
  assert.equal(content.runningLine(saved, both), row.runningLine);
}, row => `${row.server.name}, ${row.server.downloadAddress || 'no address'}`);
rows('hosting: custom.sizes', custom.sizes, row => assert.equal(content.fileSize(row.bytes), row.title), row => row.title);
rows('hosting: custom.names', custom.names, row => assert.equal(files.isArchiveName(row.name, row.folder), row.valid));
rows('hosting: custom.folders', custom.folders, row => assert.equal(files.isModFolder(row.name), row.valid));
rows('hosting: custom.serverLines', custom.serverLines,
  row => assert.equal(content.customServerLine(row.mod, row.map, row.allowsDownload), row.line), row => `${row.mod} ${row.map}`);

leaveOut('hosting', ['updateHosting', 'updateInstalled'],
  'the desktop launchers stop servers to install an update of themselves; the page is always the newest one');

leaveOut('hosting', ['joinAgain'], 'the page says the same sentence for both editions');
leaveOut('hosting', ['kicks'], 'the desktop launchers find a player by two answers of the server side by side; the page kicks through its own engine');
leaveOut('hosting', ['publicList'], 'the desktop launchers look their public server up in the list; a match hosted here has its address and its place in the list from the relay');

const refused = async (run, failure) => assert.rejects(run, error => error.failure === failure && error.message === `${error.title} ${error.detail}`);
check('Files that a server cannot take are refused before they are copied', async () => {
  const good = chosen[0].file;
  await refused(() => files.inspectArchive('quarry.zip', good), 'notArchive');
  await refused(() => files.inspectArchive('broken.iwd', new Blob([new Uint8Array(100)])), 'notArchive');
  await refused(() => files.inspectArchive('my map.iwd', good), 'badName');
  await refused(() => files.inspectArchive('iw_07.iwd', good), 'stock');
  await refused(() => files.inspectMod('main', []), 'badFolder');
  await refused(() => files.inspectMod('realism', [{path: 'read.txt', file: good}]), 'noArchives');
  await refused(() => files.inspectMod('realism', [{path: 'a.iwd', file: good}, {path: 'A.iwd', file: good}]), 'nameClash');
  await refused(() => files.inspectMod('realism', [{path: `${'a'.repeat(200)}/${'b'.repeat(60)}`, file: good}]), 'longPath');
  await refused(() => files.inspectMod('realism', Array.from({length: 2001}, (_, id) => ({path: `${id}`, file: good}))), 'tooMuch');
  // A name in an archive that promises more than it holds, or less, gives no title.
  const archive = bytes(custom.archives.find(row => row.path === 'unbound_pack.iwd').bytes);
  for (const size of [89, 91]) {
    const changed = archive.slice();
    const entry = Buffer.from(changed.buffer).lastIndexOf('mp/unbound_yard.arena') - 46;
    new DataView(changed.buffer).setUint32(entry + 24, size, true);
    assert.equal((await files.inspectArchive('pack.iwd', new Blob([changed]))).names.size, 0);
  }
});
check('Older servers keep voice off and only Original can enable it', () => {
  const {voiceChat, ...old} = newHostedServer('voice', 'original');
  assert.equal(voiceChat, false);
  const [restored] = readHostedServers(text(JSON.stringify([old])));
  assert.equal(restored.voiceChat, false);
  assert.throws(() => readHostedServers(text(JSON.stringify([{...old, voiceChat: '1'}]))), SyntaxError);
  const enabled = {...restored, voiceChat: true};
  assert.match(config.serverConfig(enabled), /^set sv_voice "1"/m);
  assert.match(config.serverConfig({...enabled, engine: 'cod2x'}), /^set sv_voice "0"/m);
});

check('A server follows its files when they come and go', () => {
  const plain = {...newHostedServer('one'), gameType: 'unbtdm', maps: ['mp_unbound_yard', 'mp_decoy']};
  assert.match(plain.adminPassword, /^[a-z2-9]{16}$/);
  assert.notEqual(randomPassword(), randomPassword());
  const added = files.withFile(files.withFile(plain, [], pack).server, [pack], mod);
  assert.equal(added.server.mod, 'unboundmod');
  assert.equal(files.isReadyToStart(added.server, [pack]), false);
  assert.match(content.missingModMessage(added.server, [pack]), /^Unboundmod isn’t in this server’s folder any more\./);
  const without = files.withoutFile(added.server, added.content, mod);
  assert.deepEqual([without.server.mod, without.server.gameType, without.server.maps], ['', 'tdm', ['mp_unbound_yard', 'mp_decoy']]);
  assert.deepEqual(files.withoutFile(without.server, without.content, pack).server.maps, ['mp_decoy']);
  assert.throws(() => readHostedServers(text('[{"id":"one"}]')), SyntaxError);
  assert.deepEqual(files.readHostedContent(text('{"version":1,"files":[{"kind":"mod","name":"../x","copied":[],"archives":[]}]}')), []);
});
check('The running server says what it shows', () => {
  const status = parseHostedStatus('statusResponse\n\\mapname\\mp_toujane_fix\\g_gametype\\sd\\sv_maxclients\\2\\_match_info\\Round 1\n0 12 "^2Rifle"\n0 15 ""Zo\u00c3\u00ab""\n');
  assert.deepEqual(hostedOverview(newHostedServer(), status), {playerCount: '2 / 2', map: 'Toujane', gameType: 'Search & Destroy · Round 1', full: true});
  assert.equal(hostedOverview(newHostedServer(), null).playerCount, '— / 12');
  assert.deepEqual(status.players.map(playerName), ['Rifle', '"Zoë"']);
  assert.equal(mapName(`mp_${mapKey('MP_old_mill')}`), 'Old Mill');
});
