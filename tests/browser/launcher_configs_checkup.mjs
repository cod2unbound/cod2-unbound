import assert from 'node:assert/strict';
import {test} from 'node:test';
import {browser} from './configs_files.mjs';
import {core, resource, text} from './core_cases.mjs';

const lib = name => import(new URL('../../src/web/launcher/src/lib/' + name + '.ts', import.meta.url));
const {Checkup, changeText, chosenMatch, evidenceOf, matchWhen, plain, standing} = await lib('configs-checkup');
const {ProfileFiles} = await lib('configs-files');
const {Configs} = await lib('configs');
const {configsRoute} = await lib('configs-route');
const {checkupHash} = await lib('configs-door');
const {configsScreen} = await lib('usage-watch');
const {ConfigCatalog} = await core('config-catalog');
const {ConfigDocument} = await core('config-document');
const {ConfigRules} = await core('config-rules');
const {readMatches} = await core('matches');

const data = {catalog: new ConfigCatalog(resource('ConfigCatalog')), rules: new ConfigRules(resource('ConfigRulesets')), optimizer: resource('ConfigOptimizer')};
const rules = 'public-cod2x';
const filled = 'bind w "+forward"\nseta sensitivity "3"\nseta com_maxfps "333"\nseta rate "5000"\nseta m_filter "1"\nseta cl_mouseAccel "0"\nseta r_picmip "3"\nseta r_picmip_manual "1"\n';

async function start(content = filled, matches = async () => []) {
  const configs = new Configs(new ProfileFiles(browser().env), 'cod2x');
  await configs.open(null, data.catalog);
  await configs.create('Main');
  await configs.edit('Filled', () => ({document: new ConfigDocument(text(content), 'cod2x')}));
  const checkup = new Checkup(data, configs, matches);
  const now = () => configs.state.current;
  return {
    configs, checkup, now,
    report: (match = null) => checkup.report(now(), rules, match),
    dials: (match = null, on = true) => Object.fromEntries(checkup.dials(checkup.report(now(), rules, match), now(), match, on).map(dial => [dial.area, dial])),
    value: name => now().document.effectiveSetting(name),
  };
}

const match = (more = {}) => ({
  schemaVersion: 1, endedAt: '2026-12-22T20:40:00Z', endReason: 'exitlevel', map: 'mp_carentan', mode: 'sd', durationSeconds: 1260, serverAddress: '203.0.113.41:28960',
  frameCount: 1000, frameTimeP50MS: 4, frameTimeP99MS: 7, frameTimeMaxMS: 41, frameTimeHistogramLimitMS: 100, framesUnderCap: 1000, capSampleFrames: 1000, capFPS: 250,
  pingAverageMS: 38.4, pingMaximumMS: 71, pingSamples: 100, packetsReceived: 1000, packetsLost: 0, packetLossPercent: 0, snapshotsReceived: 1000,
  hitchCount: 0, hitchesOmitted: 0, hitches: [], ruleHints: {}, ...more,
});
/** As the game writes them, so an impossible one can't stand for a real one. */
const read = async (...list) => {
  const found = await readMatches(new Blob(list.map(item => JSON.stringify(item) + '\n')));
  assert.equal(found.length, list.length);
  return found;
};

test('a suggestion is applied as one step of History and taken back', async () => {
  const {checkup, configs, report, now, value} = await start();
  const [first] = report().suggestions;
  assert.equal(first.id, 'unfiltered-aim');
  assert.equal(changeText(first.changes[0], data, now()), 'Smooth mouse movement: On → Off');
  assert.equal(evidenceOf(first), 'Based on how the game processes mouse movement');
  await checkup.apply(report(), first);
  assert.equal(configs.state.failure, null);
  assert.equal(value('m_filter'), '0');
  assert.deepEqual([configs.state.history[0].source, configs.state.history[0].summary], ['checkup', 'Turn off mouse smoothing']);
  assert.deepEqual(checkup.appliedTo(now()).map(({suggestion, canUndo}) => [suggestion.id, canUndo]), [['unfiltered-aim', true]]);
  await checkup.undo('unfiltered-aim');
  assert.equal(value('m_filter'), '1');
  assert.deepEqual(checkup.appliedTo(now()), []);
});

test('undo is offered only while nothing else has changed since', async () => {
  const {checkup, report, now, configs, value} = await start();
  await checkup.apply(report(), report().suggestions[0]);
  await configs.edit('Something else', ({document}) => ({document: document.setSetting('sensitivity', '4')}));
  assert.equal(checkup.appliedTo(now())[0].canUndo, false);
  await checkup.undo('unfiltered-aim');
  assert.notEqual(configs.state.failure, null);
  assert.equal(value('sensitivity'), '4');
  assert.equal(value('m_filter'), '0');
});

test('advice from an older look at the loadout is refused', async () => {
  const {checkup, report, configs, value} = await start();
  const old = report();
  await configs.edit('Something else', ({document}) => ({document: document.setSetting('sensitivity', '4')}));
  await checkup.apply(old, old.suggestions[0]);
  assert.notEqual(configs.state.failure, null);
  assert.equal(value('m_filter'), '1');
  assert.deepEqual(checkup.state.applied, []);
});

test('what is set aside stays away for this loadout, these rules and this purpose only', async () => {
  const {checkup, report, now} = await start();
  const ids = () => report().suggestions.map(({id}) => id);
  checkup.hide('unfiltered-aim', now(), rules);
  assert(!ids().includes('unfiltered-aim'));
  checkup.tuneFor('bestLooking');
  assert(ids().includes('unfiltered-aim'));
  assert(ids().includes('full-texture-detail'));
  checkup.tuneFor('competitive');
  checkup.showAgain(now(), rules);
  assert(ids().includes('unfiltered-aim'));
});

test('a locked setting is never suggested', async () => {
  const {configs, report} = await start();
  await configs.edit('Locked', ({metadata}) => ({metadata: {...metadata, locks: ['m_filter']}}));
  assert(!report().suggestions.some(({id}) => id === 'unfiltered-aim'));
});

test('without a match nothing is said to be measured', async () => {
  const {dials} = await start();
  for (const area of ['movement', 'connection']) {
    assert.deepEqual([dials()[area].value, dials()[area].status, dials()[area].share], ['—', 'Not measured', null]);
    assert.equal(dials(null, false)[area].text, 'Needs match summaries');
  }
  assert.equal(dials().aim.value, '—');
  assert.equal(dials().visibility.value, 'Within rules');
});

test('the dials say what the match recorded', async () => {
  const {dials, configs} = await start();
  const seen = async (area, more) => { const [one] = await read(match(more)); const {value, status} = dials(one)[area]; return [value, status]; };
  assert.deepEqual(await seen('movement', {}), ['Steady', 'Smooth']);
  assert.deepEqual(await seen('movement', {framesUnderCap: 970}), ['Some dips', 'Watch']);
  assert.deepEqual(await seen('movement', {framesUnderCap: 800}), ['Uneven', 'Could be better']);
  assert.deepEqual(await seen('movement', {framesUnderCap: null, capSampleFrames: 0, capFPS: 0}), ['—', 'No cap']);
  assert.deepEqual(await seen('movement', {frameTimeP99MS: 100, frameTimeMaxMS: 400}), ['Pauses', 'Long pauses']);
  assert.deepEqual(await seen('movement', {frameCount: 0, frameTimeP50MS: null, frameTimeP99MS: null, frameTimeMaxMS: null, framesUnderCap: null, capSampleFrames: 0}), ['—', 'Not measured']);
  assert.deepEqual(await seen('connection', {}), ['38 ms', 'Steady']);
  assert.deepEqual(await seen('connection', {packetsReceived: 980, packetsLost: 20, packetLossPercent: 2}), ['38 ms', 'Watch']);
  assert.deepEqual(await seen('connection', {packetsReceived: 900, packetsLost: 100, packetLossPercent: 10}), ['38 ms', 'Could be better']);
  assert.deepEqual(await seen('connection', {packetsReceived: 0, packetLossPercent: null}), ['38 ms', 'Not measured']);
  assert.deepEqual(await seen('connection', {pingAverageMS: null, pingMaximumMS: null, pingSamples: 0, packetsReceived: 0, packetLossPercent: null}), ['—', 'Not measured']);
  const [slow] = await read(match({framesUnderCap: 800}));
  assert.equal(dials(slow).movement.text, 'Your computer often fell below your frame rate cap, about 20 in every 100 frames, so jumps and aim felt less even.');
  assert.equal(dials(slow).movement.share, 80);
  assert.equal(dials(slow).aim.text, 'Enter your mouse’s DPI in Binds, under Visual, to see how far you move it for a full turn.');
  await configs.edit('DPI', ({metadata}) => ({metadata: {...metadata, dpi: 800}}));
  assert.deepEqual([dials().aim.value, dials().aim.status], ['17.3 cm', 'From your settings']);
});

test('the match in the address counts, or the last one when it is gone', async () => {
  const matches = await read(match({endedAt: '2026-12-20T19:14:00Z', map: 'mp_toujane'}), match());
  assert.equal(chosenMatch(matches, null).match.map, 'mp_carentan');
  const route = configsRoute(checkupHash('2026-12-20T19:14:00Z'));
  assert.deepEqual(route, {place: 'loadout', id: null, tab: 'checkup', match: '2026-12-20T19:14:00Z'});
  assert.deepEqual([chosenMatch(matches, route.match).match.map, chosenMatch(matches, route.match).missing], ['mp_toujane', false]);
  assert.deepEqual([chosenMatch(matches, 'gone').match.map, chosenMatch(matches, 'gone').missing], ['mp_carentan', true]);
  assert.deepEqual(chosenMatch(null, 'gone'), {match: null, missing: false});
  assert.equal(configsRoute('#configs/loadout//checkup/%E0%A4%A').match, null);
  assert.equal(configsScreen(checkupHash('2026-12-20T19:14:00Z')), 'Configs › Check-up');
  const now = new Date(2026, 11, 23, 12);
  assert.equal(matchWhen(matches[0], now), 'yesterday');
  assert.equal(matchWhen(matches[1], now), 'on 20 Dec');
});

test('summaries that can’t be read are not taken for none', async () => {
  const {checkup} = await start(filled, async () => { throw Error('Broken.'); });
  await checkup.readMatches();
  assert.deepEqual([checkup.state.matches, checkup.state.unread], [[], true]);
});

test('a loadout that runs other files gets no advice, and the rules never claim more than they checked', async () => {
  const {report} = await start(filled + 'exec other.cfg\n');
  assert.equal(report().unresolvedScripts, true);
  assert.equal(report().suggestions.length, 0);
  const {status, more, empty} = standing(report(), 'Public CoD2x');
  assert.match(status.title, /not assessed/i);
  assert.equal(more, true);
  assert.match(empty.text, /doesn’t claim they all match/);
  const row = (state, count = 1) => Array.from({length: count}, () => ({status: state}));
  const of = policy => standing({policy, rulesetIds: ['x'], tuneFor: 'balanced'}, 'League').status?.title;
  assert.equal(of([...row('ok'), ...row('violation', 2), ...row('conflict')]), '2 settings break these rules');
  assert.equal(of([...row('ok'), ...row('unknown')]), '1 of 2 settings not assessed');
  assert.equal(of([...row('ok'), ...row('warning')]), 'Within the limits, 1 advisory');
  assert.equal(of(row('ok', 3)), 'Follows League');
  assert.equal(of([]), 'Not assessed');
  assert.equal(standing({policy: [], rulesetIds: [], tuneFor: 'balanced'}, '').status, null);
});

test('the key that the game itself writes for Pause leaves the advice as it is', async () => {
  const saved = async lines => (await start(`unbindall\nbind W "+forward"\n${lines}${filled}`)).report();
  const [plain, paused] = [await saved(''), await saved('bind PAUSE "toggle cl_paused"\n')];
  assert.equal(paused.unresolvedScripts, false);
  assert.ok(paused.suggestions.length > 0);
  assert.deepEqual(paused.suggestions.map(({id}) => id), plain.suggestions.map(({id}) => id));
  assert.equal((await saved('toggle cl_paused\n')).unresolvedScripts, true, 'run while the file is read, its value depends on the game');
});

test('the advice speaks of any computer', () => {
  for (const {why, notice, evidence} of data.optimizer.rules) for (const words of [why, notice, evidence]) assert.doesNotMatch(plain(words), /\bMac\b/);
});
