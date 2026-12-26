import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
import {cases, check, core, fixture, leaveOut, record, repository, resource, rows, text} from './core_cases.mjs';
import {MemoryFiles} from './core_files.mjs';

const maps = await core('maps');
const {isPlayableName, playableAlias} = await core('file-name');
const media = await core('media');
const log = await core('log-filter');
const words = await core('recording-text');
const {readRecording, readRecordingHeader} = await core('recording-facts');
const {killsTitle, recordingPage, recordingWords, weaponName, weaponNames} = await core('recording-page');
const numbers = await core('recording-statistics');
const {exportName, exportText, exportWords, tableCell} = await core('recording-export');
const {RecordingRows, watchArguments} = await core('recording-rows');
const matches = await core('matches');

// library.json
fixture('library');
cases('library', 'maps', row => assert.deepEqual(
  [maps.mapKey(row.map), maps.mapName(row.map), maps.mapRegion(row.map), ['desert', 'europe', 'winter'].indexOf(maps.mapScenery(row.map)), maps.modeName(row.map)],
  [row.key, row.display, row.region, row.scenery, row.mode]), row => row.map);
cases('library', 'demos', row => assert.deepEqual([isPlayableName(row.name), playableAlias(row.name)], [row.playable, row.alias]));
cases('library', 'media', row => assert.deepEqual([media.mapInName(row.name), media.mediaSize(row.bytes)], [row.map, row.size]));
cases('library', 'crashes', row => {
  assert.equal(log.containsKey(row.text), row.containsKey);
  assert.equal(log.redactReport(row.text, row.home), row.redacted);
  if (row.reason !== null) assert.equal(log.crashReason(row.text, row.name), row.reason);
  assert.equal(log.filterLogLine(row.text.split('\n')[0], ['synthetic-secret'], row.home), row.filtered);
}, () => null);
cases('library', 'filters', row => {
  const filler = 'x'.repeat(row.fill);
  const short = line => row.fill > 0 && line?.startsWith(filler) ? '…' + line.slice(row.fill) : line;
  assert.equal(short(log.filterLogLine(filler + row.text, ['synthetic-secret'], '/home/test')), row.filtered);
  assert.equal(short(log.redactReport(filler + row.text, '/home/test')), row.redacted);
}, row => (row.fill ? `${row.fill} letters, ` : '') + row.text);
leaveOut('library', ['authorization', 'endpoint', 'envelope'], 'how the desktop launchers send a crash report: the page has no such reports to send');
leaveOut('library', ['news'], 'the page brings its own news and fetches none');
leaveOut('library', ['savedServers'], 'the server list of the page has its own store and tests, launcher_servers.mjs');

// recordings.json
const recordings = fixture('recordings');
const weapons = weaponNames(resource('WeaponNames'));
const sample = name => readFileSync(new URL('tests/launcher/fixtures/recordings/' + name, repository));
cases('recordings', 'pages', row => {
  const reading = readRecording({output: row.file ? sample(row.file) : text(row.output), status: row.status});
  assert.deepEqual([reading.state, reading.version], [row.state, row.version ?? '']);
  assert.equal(reading.facts !== null, 'page' in row);
  if (reading.facts === null) return;
  const page = recordingPage(reading.facts, weapons, reading.state !== 'tooLong');
  const {parts, killCams, killsTitle: title, ...head} = row.page;
  assert.deepEqual({map: page.map, title: page.title, server: page.server, facts: page.facts, length: page.length}, head);
  assert.deepEqual([page.hasKillCams, killsTitle(page, null)], [killCams, title]);
  assert.deepEqual(page.parts.map(part => ({
    map: part.mapName, scoreboard: part.hasScoreboard,
    rounds: part.rounds.map(({part: _part, ...round}) => ({...round, title: killsTitle(page, {part: part.id, number: round.number})})),
    kills: part.kills.map(({part: _part, ...kill}) => kill),
    note: numbers.playersNote(part, recordingWords.noScoreboard),
    columns: numbers.playerColumns(part).map(({title: whole, short}) => [whole, short]),
    teams: part.teams.map(team => ({name: team.name, players: team.players.map(player => ({
      name: player.name, madeRecording: player.madeRecording, about: numbers.aboutPlayer(player), spoken: numbers.spokenPlayer(player),
      row: numbers.playerColumns(part).map(column => column.value(player)), figures: numbers.playerFigures(player),
      rounds: player.numbers.rounds.map(numbers.spokenRound), weapons: player.numbers.weapons,
      weaponsNote: numbers.weaponsNote(player), shotsTitle: numbers.shotsTitle(player), shotsNote: numbers.shotsNote(player, part),
    }))})),
  })), parts);
  for (const [kind, saved] of Object.entries(row.saved ?? {})) assert.equal(exportText(kind, reading, page, 'round "one".dm_1'), saved, kind);
}, row => row.file ?? row.id);
cases('recordings', 'headers', row => {
  const header = readRecordingHeader({output: text(row.output), status: row.status});
  assert.equal(header && words.recordingPlace(header.map, header.mode), row.place);
  assert.deepEqual(header && words.nameRuns(header.server), row.server);
}, row => row.place);
cases('recordings', 'texts', row => assert.deepEqual(words.nameRuns(row.text), row.runs), () => null);
cases('recordings', 'times', row => assert.deepEqual([words.recordingTime(row.milliseconds), words.spokenTime(row.milliseconds)], [row.shown, row.spoken]), row => row.milliseconds);
cases('recordings', 'weapons', row => assert.equal(weaponName(weapons, row.file), row.shown), row => row.file);
cases('recordings', 'launches', row => assert.deepEqual(watchArguments('round.one-2', row.time), row.arguments), row => String(row.time));
record('recordings', 'save', () => assert.deepEqual({title: exportWords.title, message: exportWords.message('Toujane · Search & Destroy'), note: exportWords.note,
  kinds: ['table', 'json'].map(kind => ({detail: exportWords.detail[kind], name: exportName('toujane.sd_1110.dm_1', kind)})),
  cells: recordings.save.cells.map(({text: cell}) => ({text: cell, cell: tableCell(cell)}))}, recordings.save));
record('recordings', 'words', () => assert.deepEqual({...recordingWords, stopsEarly: recordingWords.stopsEarly('13:44'),
  tooLong: recordingWords.tooLong('13:44'), otherVersion: recordingWords.otherVersion('1.0')}, recordings.words));

check('An answer with holes is no answer, and a name cannot start a command', () => {
  const whole = sample('cod2x-sd.json').toString();
  for (const list of ['rounds', 'kills', 'players', 'rows', 'parts']) {
    assert.ok(whole.includes(`"${list}":[`));
    assert.equal(readRecording({output: text(whole.replace(`"${list}":[`, `"${list}":[null,`)), status: 0}).state, 'cannotBeRead', list);
  }
  for (const output of [whole + 'x', whole.replace('"map":"', '"map":null,"other":"')])
    assert.equal(readRecording({output: text(output), status: 0}).state, 'cannotBeRead');
  assert.equal(readRecording(null).state, 'cannotBeRead');
  for (const name of ['a +quit', 'a;quit', 'a\nquit', 'a"b', '']) assert.equal(watchArguments(name, 1000), null);
});
check('Rows of recordings are read once, one at a time, and remembered', async () => {
  const files = new MemoryFiles();
  const asked = [];
  let running = 0;
  const read = async name => {
    asked.push(name);
    assert.equal(++running, 1);
    await null;
    running--;
    if (name === 'silent.dm_1') return null;
    return name === 'bad.dm_1' ? {output: text('{"format":1,"readable":false,"stopped":"notARecording"}'), status: 1}
      : {output: text('{"format":1,"readable":true,"stopped":"header","map":"mp_toujane","mode":"sd","server":"^1Harbour"}'), status: 0};
  };
  const list = [...Array.from({length: 60}, (_, id) => `match${id}.dm_1`), 'bad.dm_1', 'silent.dm_1'].map((name, id) => ({name, modified: 1000 - id, bytes: id}));
  let changes = 0;
  const open = () => new RecordingRows({files, read, changed: () => changes++});
  const first = open();
  await first.update(list);
  await first.update(list);
  assert.deepEqual([asked.length, asked[0], changes], [62, 'match0.dm_1', 1]);
  assert.deepEqual([first.of(list[7]).server, first.of(list[60]), first.of(list[61])], ['^1Harbour', null, null]);
  asked.length = 0;
  const changed = {...list[7], bytes: 5};
  const next = open();
  await next.update(list);
  assert.deepEqual(asked, ['silent.dm_1']);
  assert.equal(next.of(changed), null);
  await next.update([changed]);
  asked.length = 0;
  await open().update([changed, list[8]]);
  assert.deepEqual(asked, ['match8.dm_1']);
});
check('Recordings, pictures and configs keep to their lists and names', () => {
  assert.deepEqual(['a.DM_1', '.dm_1', 'a.dm_1.txt'].map(name => media.isMedia(name, 'demo')), [true, false, false]);
  assert.deepEqual(['mine.cfg', 'launcher.cfg', `join_${'0'.repeat(32)}.cfg`].map(name => media.isMedia(name, 'config')), [true, false, false]);
  assert.deepEqual(media.renamedMedia('first.DM_1', ' last-round '), {name: 'last-round.DM_1', problem: null});
  for (const name of ['.hidden', 'path/elsewhere', 'final round', 'NUL', '']) assert.equal(media.renamedMedia('first.dm_1', name).name, null);
  assert.equal(media.renamedMedia('old.cfg', 'config_mp').problem, 'Choose a name that isn’t used by the launcher.');
});
check('A match counts as slow only when all of it was, in view, and not by the player\u2019s own limit', async () => {
  const slow = {schemaVersion: 1, endedAt: '2026-11-10T21:14:00Z', endReason: 'map', map: 'mp_toujane', mode: 'tdm', durationSeconds: 900, serverAddress: '',
    ruleHints: {}, frameCount: 27_000, frameTimeP50MS: 33, frameTimeP99MS: 60, frameTimeMaxMS: 80, capSampleFrames: 27_000, framesUnderCap: 900, capFPS: 125,
    pingSamples: 0, snapshotsReceived: 1, packetsReceived: 0, packetsLost: 0, windowSamples: 844, windowHiddenSamples: 0};
  const without = ({windowSamples: _, windowHiddenSamples: __, ...rest}) => rest;
  const cases = [
    [slow, true], [{...slow, frameTimeP50MS: 25}, true], [{...slow, windowHiddenSamples: 42}, true], [{...slow, capFPS: 0, capSampleFrames: 0, framesUnderCap: null}, true],
    // Fast but for its first seconds and some freezes.
    [{...slow, frameTimeP50MS: 8, frameTimeP99MS: 400, frameTimeMaxMS: 9000}, false], [{...slow, frameTimeP50MS: 24}, false],
    // Left in a tab out of view, or a summary that doesn't say.
    [{...slow, windowHiddenSamples: 43}, false], [{...slow, windowHiddenSamples: 844}, false], [without(slow), false],
    // Short, limited by the player, or without a single frame.
    [{...slow, frameCount: 3600, capSampleFrames: 3600}, false], [{...slow, capFPS: 30}, false],
    // A tab out of view in which the game stood still: one endless frame and no look at the page during it.
    [{...slow, durationSeconds: 140, frameCount: 32, frameTimeP50MS: 155, frameTimeP99MS: 131_530, frameTimeMaxMS: 131_530, capSampleFrames: 32, framesUnderCap: 0, windowSamples: 1}, false],
    [{...slow, frameCount: 0, frameTimeP50MS: null, frameTimeP99MS: null, frameTimeMaxMS: null, capSampleFrames: 0, framesUnderCap: null}, false],
  ];
  for (const [row, expected] of cases) {
    const [match] = await matches.readMatches(new Blob([JSON.stringify(row) + '\n']));
    assert.equal(matches.ranSlowly(match), expected, JSON.stringify(row));
  }
});
check('Match summaries are read from the end and only when they can be true', async () => {
  const plain = {schemaVersion: 1, endedAt: '2026-11-10T21:14:00Z', endReason: '', map: 'mp_toujane', mode: 'tdm', durationSeconds: 90, serverAddress: '',
    ruleHints: {}, frameCount: 0, capSampleFrames: 0, capFPS: 0, pingSamples: 1, snapshotsReceived: 1, pingAverageMS: 38, pingMaximumMS: 38,
    packetsReceived: 0, packetsLost: 0};
  const frozen = {...plain, map: 'mp_carentan', frameCount: 900, frameTimeP50MS: 4, frameTimeP99MS: 9, frameTimeMaxMS: 250, hitchCount: 3, hitchesOmitted: 2,
    hitches: [{atMS: 61_000, frame: 12, msec: 250}], packetsReceived: 99, packetsLost: 1, packetLossPercent: 1};
  const broken = [{...plain, schemaVersion: 2}, {...plain, pingAverageMS: 39}, {...plain, packetsLost: 1}, {...frozen, hitchesOmitted: 1}, {...frozen, frameTimeP99MS: 300},
    {...plain, map: null}, {...plain, durationSeconds: '90'}].map(row => JSON.stringify(row));
  const read = await matches.readMatches(new Blob([[JSON.stringify(plain), ...broken, 'x', '', JSON.stringify(frozen), JSON.stringify(plain)].join('\n')]));
  assert.deepEqual(read.map(match => match.map), ['mp_carentan', 'mp_toujane']);
  const many = await matches.readMatches(new Blob([(JSON.stringify(plain) + '\n').repeat(5000)]));
  assert.equal(many.length, 200);
  assert.equal(matches.freezeSummary(read[0]), '3 freezes over 0.1 s, the longest 0.25 s at 1:01.');
  assert.equal(matches.freezeTimes(read[0]), 'Time into the match: 1:01 (0.25 s). 2 more not listed here. Check the game log for details.');
  assert.deepEqual([matches.freezeSummary(read[1]), matches.matchConnection(read[0]), matches.matchConnection(read[1])], [null, 'Some dips', 'Not measured']);
  const now = new Date(2026, 10, 12, 0, 30);
  assert.deepEqual([[2026, 10, 12, 0, 1], [2026, 10, 11, 23, 59], [2026, 10, 9, 12]].map(at => matches.matchDay(new Date(...at).toISOString(), now)), ['TODAY', 'YESTERDAY', '09 NOV']);
});
