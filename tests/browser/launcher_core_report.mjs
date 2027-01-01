import assert from 'node:assert/strict';
import {cases, check, core, fixture, leaveOut, record, text} from './core_cases.mjs';

const words = await core('problem-report-words');
const {ReportBlanker} = await core('problem-report-blanker');
const {problemReport} = await core('problem-report');
const {IwdDirectory} = await core('iwd-directory');

const reference = fixture('problem-report');
const pairs = rows => rows.map(({title, detail}) => [title, detail]);

// The page has no Finder and no account name, keeps one log, and has other graphics than a Mac.
const page = words.reportRows(reference.release, 'Safari 27 on macOS');
const own = {
  Logs: 'The last game’s log, what led up to the game’s last 5 errors or crashes, your hosted servers’ last sessions, and any crash reports.',
  Settings: 'The settings of this page, each loadout’s game config, and the settings of servers you host.',
  Graphics: 'Direct3D 9 or DirectX 7, render scale, the size of your display, how the game is opened, and what the browser says about your graphics.',
  'Game files': 'Checked as you save: which of the 16 game archives are in this browser, and their sizes.',
  'Your name': 'Your name in the game is blanked. A web page never learns the name you sign in to your computer with.',
};
const desktop = ([title, detail]) => [title, own[title] ?? detail
  .replace('both game versions, macOS 27.0 and your Mac’s model.', 'both game versions and Safari 27 on macOS.')];
record('problem-report', 'words', () => {
  const {show, checkFailed, ...shared} = reference.words;
  assert.equal(show, 'Show in Finder');
  assert.match(checkFailed, /^The saved file didn’t read back correctly/);
  assert.deepEqual(words.reportWords, shared);
});
record('problem-report', ['fileName'], () => assert.equal(words.reportFileName('2026-12-19 14.02'), reference.fileName));
cases('problem-report', 'inRows', row => assert.deepEqual(pairs(page.goesIn).find(([title]) => title === row[0]), desktop(row)), row => row[0]);
cases('problem-report', 'outRows', row => assert.deepEqual(pairs(page.staysOut).find(([title]) => title === row[0]), desktop(row)), row => row[0]);
cases('problem-report', 'steps', row => assert.ok(words.reportSteps.includes(row)), row => row);
cases('problem-report', 'stamps', row => assert.equal(words.reportStamp(new Date(row.seconds * 1000), 0), row.stamp), row => row.stamp);
cases('problem-report', 'abouts', row => {
  // The text around the rows is the same everywhere; the rows here are the Mac's.
  const macRows = list => list.map(([title, detail]) => ({title, detail: detail.replace(reference.release, row.release).replace(reference.system, row.system)}));
  const [leftOut, passwords, names, accounts, addresses] = row.blanked;
  const {files, shortened, unread, withheld} = row;
  assert.equal(words.aboutReport(row.stamp, {goesIn: macRows(reference.inRows), staysOut: macRows(reference.outRows)},
    {blanked: {leftOut, passwords, names, accounts, addresses}, files, shortened, unread, withheld}), row.text);
}, row => row.stamp);
leaveOut('problem-report', ['saved', 'noSpace', 'cannotWrite'], 'the browser saves the file: it chooses the folder and tells the player when it cannot');
leaveOut('problem-report', ['release', 'system'], 'values for the other cases');

// The report itself. The key passes the game's checksum; every name, password and address is made up.
const key = '0000-0000-0000-0000-86D3';
const at = new Date(2026, 11, 19, 14, 2);
const file = (name, content) => ({name, modified: at, data: typeof content === 'string' ? text(content) : content});
const bytesOf = content => new Uint8Array(Buffer.from(content, 'latin1'));
const input = {
  release: 'CoD2 Unbound 0.6.0', system: 'Safari 27 on macOS', details: 'CoD2 Unbound 0.6.0\nCoD2x 1.4.6.8 · Original 1.3\n', keyStored: true,
  archives: [{name: 'main/iw_00.iwd', bytes: 7}, {name: 'main/iw_01.iwd', bytes: null}],
  launchOptions: '+set password launchword',
  logs: [file('engine-1.log', 'older session\n'), file('engine-2.log', bytesOf([
    'CoD2 MP 1.3 build', 'IP: fe80::1c2b', `cdkey is ${key}`, 'broken 0000-0000-0000-0000-8^16d3', ']/password clientword', 'joined with clientword just now',
    'sniper.example:28960 resolved to 198.51.100.20:28960', 'Connected to 198.51.100.20:28960', 'Command line: +connect 198.51.100.20',
    'Loading C:\\Users\\alice\\CoD2\\main\\iw_00.iwd', 'Loading /home/bob/CoD2/main/iw_01.iwd', 'Loading /home/web_user/.cod2/main/iw_02.iwd',
    '^3Var^1gr^7: hello from me', 'vargrson joined the game', 'jörg^7 joined the game', 'Mako: nice shot, ^2rook', 'tried ^1launch^7word', 'said let me in', 'last whole line', ''].join('\n')))],
  lastMinutes: [file('last-minute-1.log', 'connection rate=20.0\n'), file('last-minute-2.log', 'joinword vargr clientword /Users/alice/x 198.51.100.20:28960\n')],
  crashes: [file('crash.txt', 'Reason: 11\nconsole: vargr dropped by 192.0.2.44:28960\n]set g_password word two; map mp_dawnville\n')],
  servers: [
    {name: 'Iron Larks', joinPassword: 'let me in', adminPassword: 'adminword', logs: [file('engine-1.log', 'Client 3 from 203.0.113.7:28960\nBad rcon: adminword\nsaid letmein aloud\nnyx: gg\n')],
      config: file('unbound_server.cfg', 'set g_password "letmein"\nset rcon_password "adminword"\n// set rcon_password "oldrcon"\nset sv_hostname "Iron Larks"\nseta sv_wwwBaseURL "https://host:hunter2@files.example/maps?token=hunter2"  // where from\n')},
    {name: 'Iron Larks', joinPassword: '', adminPassword: '', logs: [file('engine-1.log', 'second server\n')], config: null},
    {name: '../Vargr/room', joinPassword: '', adminPassword: '', logs: [file('engine-1.log', 'third server\n')], config: null},
  ],
  loadouts: [
    {name: 'Vargr', config: file('', `seta name "^3Var^7gr"\nseta password "clientword"\nseta sensitivity "2.35"\nbind F2 "rcon login bindword"\nbind F3 "set name kestrel"\n// ${key}\n`)},
    {name: 'scrim', config: file('', bytesOf('seta name "Jörg"\nseta r_mode "1280x720"\n'))},
  ],
  settings: [
    file('launcher-settings.json', JSON.stringify({advanced: '+set password launchword\ncl_maxpackets 100', fps: 125})),
    file('hosted-servers.json', JSON.stringify([{name: 'Iron Larks', joinPassword: 'let me in', port: 28960, downloadAddress: 'https://host:hunter2@files.example/maps?token=hunter2'}])),
  ],
};
async function unpacked({data, contents}) {
  const directory = await IwdDirectory.open(new Blob([data]));
  const files = new Map(await Promise.all(directory.names.map(async name => [name, await directory.text(name, 1e9)])));
  assert.deepEqual([...files.keys()], [...contents.files, 'about-this-report.txt']);
  return files;
}

check('A problem report holds no key, password, address or name of the player, and keeps the rest', async () => {
  const steps = [];
  const report = await problemReport(input, {now: at, progress: step => steps.push(step)});
  assert.deepEqual(steps, [0, 1, 2, 3, 4]);
  const files = await unpacked(report);
  for (const word of ['86d3', '8^16d3', 'clientword', 'launchword', 'adminword', 'oldrcon', 'letmein', 'let me in', 'bindword', 'word two', 'alice', 'bob', 'vargr', 'jörg',
    'j\ufffdrg', 'kestrel', '203.0.113.7', '198.51.100.20', '192.0.2.44', 'fe80::1c2b', 'sniper.example', 'hunter2'])
    for (const [name, content] of files)
      assert.equal((name + '\n' + content.replace('vargrson joined the game', '')).toLowerCase().includes(word), false, `${word} in ${name}`);
  const log = files.get('logs/game/engine-2.log').split('\n');
  for (const line of ['CoD2 MP 1.3 build', 'IP: [address omitted]', '[address omitted] resolved to [address omitted]', 'Loading ~\\CoD2\\main\\iw_00.iwd', 'Loading ~/CoD2/main/iw_01.iwd',
    'Loading /home/web_user/.cod2/main/iw_02.iwd', '[name omitted]: hello from me', 'vargrson joined the game', 'Mako: nice shot, ^2rook', 'last whole line'])
    assert.ok(log.includes(line), line);
  assert.equal(files.get('logs/last-minute/last-minute-1.log'), 'connection rate=20.0\n');
  assert.ok(files.has('logs/last-minute/last-minute-2.log'));
  assert.match(files.get('logs/servers/Iron Larks/engine-1.log'), /^Client 3 from \[address omitted\]\n.*\n.*\nnyx: gg\n$/);
  assert.equal(files.get('logs/servers/Iron Larks 2/engine-1.log'), 'second server\n');
  assert.ok([...files].some(([name, content]) => content === 'third server\n' && !name.includes('..') && name.split('/').length === 4));
  assert.match(files.get('settings/loadouts/[name omitted]/config_mp.cfg'), /seta name "\[name omitted\]"[^]*seta sensitivity "2.35"/);
  assert.match(files.get('settings/hosting/Iron Larks/unbound_server.cfg'), /set g_password "\[password omitted\]"[^]*set sv_hostname "Iron Larks"\nseta sv_wwwBaseURL "https:\/\/files.example\/maps"  \/\/ where from/);
  assert.deepEqual(JSON.parse(files.get('settings/hosted-servers.json')), [{name: 'Iron Larks', joinPassword: '[password omitted]', port: 28960, downloadAddress: 'https://files.example/maps'}]);
  assert.deepEqual(JSON.parse(files.get('settings/launcher-settings.json')), {advanced: '[Private connection or key details omitted]\ncl_maxpackets 100', fps: 125});
  assert.match(files.get('facts.txt'), /CD key stored: yes\n\nGame archives: 1 of 2\nmain\/iw_00.iwd: 7 bytes\nmain\/iw_01.iwd: missing\n/);
  assert.ok(Object.values(report.contents.blanked).every(count => count > 0));
});
check('A file that cannot go in is listed, a long log keeps its end, and Cancel ends the work', async () => {
  const long = 'x'.repeat(99) + '\n' + ('y'.repeat(99) + '\n').repeat(42_000);
  const files = await unpacked(await problemReport({...input, details: key, settings: [file('launcher-settings.json', '{not json')],
    logs: [{name: 'engine-3.log', modified: at, data: null}, file('engine-4.log', long)]}, {now: at}));
  const about = files.get('about-this-report.txt');
  assert.ok(about.includes('still looked like a CD key\nfacts.txt'));
  assert.ok(about.includes('Couldn’t be read\nsettings/launcher-settings.json\nlogs/game/engine-3.log'));
  assert.ok(about.includes('Only the end of these logs is in this report\nlogs/game/engine-4.log'));
  assert.equal(files.get('logs/game/engine-4.log').includes('x'), false);
  for (let last = 0; last < 5; last++) {
    const cancel = new AbortController();
    await assert.rejects(problemReport(input, {signal: cancel.signal, progress: step => step === last && cancel.abort()}), {name: 'AbortError'});
  }
});
check('Short passwords and names count as whole words, and a password far along a line is found', () => {
  const blanker = new ReportBlanker(['let me in', 'Xy9', 'ab'], ['^3Var^7gr', '[TNW] Pike', 'Al']);
  const mark = '[Private connection or key details omitted]';
  assert.equal(blanker.log('x '.repeat(700) + 'password hidden'), mark);
  assert.equal(blanker.log('l^1et me in'), mark);
  assert.equal(blanker.log('say xy9.'), mark);
  for (const line of ['proxy99 and the Allies', 'about', 'Sound file not found: weapons/kar98k_fire_01.wav']) assert.equal(blanker.log(line), line);
  assert.equal(blanker.log('[tnw] pike left, al too'), '[name omitted] left, [name omitted] too');
});

check('report blobs take exactly the bytes of a view and copy shared memory only', async () => {
  const {blobBytes} = await core('bytes');
  const bytes = Uint8Array.of(9, 2, 3, 9);
  const own = bytes.subarray(1, 3);
  assert.equal(blobBytes(own), own);
  const shared = new Uint8Array(new SharedArrayBuffer(bytes.length));
  shared.set(bytes);
  const copy = blobBytes(shared.subarray(1, 3));
  shared.fill(0);
  assert.deepEqual(new Uint8Array(await new Blob([copy]).arrayBuffer()), Uint8Array.of(2, 3));
});
