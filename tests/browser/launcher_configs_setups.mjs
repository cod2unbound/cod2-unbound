import assert from 'node:assert/strict';
import {test} from 'node:test';
import {ConfigsMemory, browser} from './configs_files.mjs';
import {core, resource, text} from './core_cases.mjs';
import {answering, catalogue, trust} from './setups_catalogue.mjs';

const lib = name => import(new URL('../../src/web/launcher/src/lib/' + name + '.ts', import.meta.url));
const {Configs} = await lib('configs');
const {RecordFiles} = await lib('configs-files');
const {Importer} = await lib('configs-import');
const {textFetcher} = await lib('configs-fetch');
const setupsLib = await lib('configs-setups');
const {Setups, setupsList, setupsStatus, cardNote, staleWords, initials, provenanceWords} = setupsLib;
const {theirs, settingState} = await lib('configs-settings');
const route = await lib('configs-route');
const {ConfigCatalog} = await core('config-catalog');
const {settingSpec} = await core('config-values');

const catalog = new ConfigCatalog(resource('ConfigCatalog'));

async function start({files = catalogue(), page = browser()} = {}) {
  const {asked, fetch} = answering(files);
  const configs = new Configs(new ConfigsMemory(), 'cod2x');
  await configs.open(null);
  const fetcher = textFetcher({fetch});
  const setups = new Setups(configs, catalog, new RecordFiles(page.env), fetcher, false, trust);
  return {asked, configs, page, setups, importer: new Importer(configs, catalog, fetcher, false)};
}

test('the list is asked for only when it is wanted, and only from where it is published', async () => {
  const {asked, setups, page} = await start();
  await setups.remember();
  assert.equal(asked.length, 0);
  assert.equal(setupsStatus(setups.state), 'Getting the catalogue…');
  await setups.open();
  assert.equal(setups.state.phase, 'ready');
  assert.equal(setupsStatus(setups.state), '9 setups · updated today');
  await setups.open();
  assert.deepEqual(asked.map(({url}) => url).sort(), ['index.json', 'index.sig', 'popularity.json', 'popularity.sig'].map(name => 'https://setups.example/list/' + name));
  // Another visit has the copy at once and asks nobody for it.
  const next = await start({page});
  await next.setups.remember();
  assert.equal(next.setups.entries.length, 9);
  assert.equal(next.asked.length, 0);
});

test('without an answer the saved copy counts, and without one it says so', async () => {
  const {page, setups} = await start();
  await setups.open();
  const offline = await start({files: null, page});
  await offline.setups.open();
  assert.equal(offline.setups.state.phase, 'ready');
  assert.equal(offline.setups.state.stale, true);
  assert.match(setupsStatus(offline.setups.state), /^9 setups · saved \d+ \w+$/);
  assert.match(staleWords(offline.setups.state), /^Couldn’t reach the catalogue just now\. Showing the copy saved on \d+ \w+\.$/);
  const never = await start({files: null});
  await never.setups.open();
  assert.equal(never.setups.state.phase, 'failed');
  assert.equal(never.setups.state.problem.title, 'The catalogue couldn’t be reached');
  assert.equal(setupsStatus(never.setups.state), 'Catalogue not loaded');
});

test('a list that somebody changed is not shown', async () => {
  const files = catalogue();
  const index = [...files.keys()].find(name => name.endsWith('index.json'));
  files.set(index, text(Buffer.from(files.get(index)).toString().replace('steady rifle', 'steady rifles')));
  const {setups} = await start({files});
  await setups.open();
  assert.equal(setups.state.phase, 'failed');
  assert.equal(setups.entries.length, 0);
  assert.match(setups.state.problem.text, /signature could not be verified/);
});

test('groups, search and order in words', async () => {
  const {setups} = await start();
  await setups.open();
  await new Promise(resolve => setTimeout(resolve));
  assert.equal(setupsList(setups.state, 'classic').detail, '5 of 9 setups');
  assert.equal(setupsList(setups.state, 'all').detail, 'All 9 setups');
  setups.sort('mostImported');
  assert.equal(setupsList(setups.state, 'all').detail, '9 setups, the most imported in the last 30 days first');
  assert.deepEqual(setupsList(setups.state, 'all').entries.slice(0, 3).map(({player}) => player), ['nyx', 'vargr', 'Mako']);
  assert.equal(cardNote(setups.state, setups.entry('vargr')), 'Imported 64 times in the last 30 days');
  assert.equal(cardNote(setups.state, setups.entry('rook')), 'As published by configs.example');
  setups.search('northwind');
  assert.deepEqual([setupsList(setups.state, 'all').title, setupsList(setups.state, 'all').detail], ['Results', '2 of 9 setups match “northwind”']);
  setups.search('quake');
  assert.equal(setupsList(setups.state, 'all').detail, 'None of 9 setups');
  assert.deepEqual(['Iron Larks 2', '[NW] vargr', 'nyx', '!!'].map(initials), ['IL', 'NV', 'N', '?']);
  assert.match(provenanceWords(setups.entry('vargr')), /^Copied on 12 November 2026\. .*can’t confirm who made it\. Passwords were removed\. The signature/);
});

test('Saved outlives the visit, and a setup that left the list can only be removed', async () => {
  const {setups, page} = await start();
  await setups.open();
  await setups.save('vargr', true);
  await setups.save('mako', true);
  assert.equal(setups.isSaved('vargr'), true);
  const later = await start({files: catalogue({revision: 4, without: ['mako']}), page});
  await later.setups.open();
  assert.deepEqual(later.setups.state.saved.map(({id, entry}) => [id, entry?.player ?? null]), [['mako', null], ['vargr', 'vargr']]);
  await later.setups.save('mako', false);
  assert.deepEqual(later.setups.state.saved.map(({id}) => id), ['vargr']);
});

test('a setup is compared with the loadout in use and written nowhere', async () => {
  const {setups, configs, asked, importer} = await start();
  await configs.create('Main');
  await configs.edit('Changed', ({document, metadata}) => ({document: document.setSetting('sensitivity', '2.6').setSetting('r_gamma', '1.4'), metadata: {...metadata, locks: ['r_gamma']}}));
  const history = configs.state.history.length;
  const heard = [];
  configs.count = (name, fields) => heard.push([name, fields.setup_id]);
  await setups.open();
  await setups.look('vargr');
  await setups.look('vargr');
  const {summary, phase} = setups.state.detail;
  assert.equal(phase, 'ready');
  assert.equal(summary.comparedWith, 'Main');
  assert.equal(summary.keys, 3);
  assert.equal(summary.changes[0].title.startsWith('Mouse speed: '), true);
  assert(summary.changes.some(({kept, detail}) => kept && detail.includes('you locked yours')));
  assert.equal(summary.changes.at(-1).title, '3 key bindings change');
  await setups.look('mako');
  assert.equal(setups.state.detail.summary.changes.at(-1).title, 'Your binds stay yours');

  await setups.look('vargr');
  const other = setups.comparison('vargr');
  const spec = name => settingSpec(catalog.setting(name), 'cod2x');
  const mine = name => settingState(spec(name), configs.state.current);
  assert.equal(theirs(spec('sensitivity'), mine('sensitivity'), other), '1.4');
  assert.equal(theirs(spec('cg_fov') ?? spec('rate'), mine('rate'), other), null, 'what a setup leaves out is not their value');
  assert.equal(configs.state.history.length, history);

  const before = asked.length;
  setups.try('vargr', importer);
  await new Promise(resolve => setTimeout(resolve, 5));
  assert.equal(importer.state.review.phase, 'ready');
  assert.equal(importer.state.review.from.signed, true);
  assert.equal(asked.length, before, 'the checked download is used again');
  assert.equal(await importer.apply(), 'vargr');
  assert.deepEqual(heard, [...['vargr', 'mako', 'vargr'].map(id => ['player setup viewed', id]),
    ['player setup tried', 'vargr'], ['player setup imported', 'vargr'], ['loadout made', undefined]]);
  assert.deepEqual(configs.state.current.metadata.origin, {kind: 'imported', source: 'https://configs.example/vargr', credit: 'vargr'});
});

test('a config that is not the one in the list is refused', async () => {
  const files = catalogue();
  files.set('https://setups.example/list/configs/vargr.cfg', text('quit\n'));
  const {setups} = await start({files});
  await setups.open();
  await setups.look('vargr');
  assert.equal(setups.state.detail.phase, 'failed');
  assert.match(setups.state.detail.problem, /doesn’t match its signed catalogue entry/);
});

test('the pages of Player Setups have addresses', () => {
  assert.deepEqual(route.configsRoute('#configs'), {place: 'setups', filter: null});
  assert.deepEqual(route.configsRoute(route.setupsHash('classic')), {place: 'setups', filter: 'classic'});
  assert.deepEqual(route.configsRoute('#configs/setups/<b>'), {place: 'setups', filter: null});
  assert.deepEqual(route.configsRoute(route.setupHash('vargr')), {place: 'setup', id: 'vargr'});
  assert.deepEqual(route.configsRoute('#configs/setup/..%2f'), {place: 'setups', filter: null});
  assert.deepEqual(route.configsRoute(route.savedHash), {place: 'saved'});
  assert.deepEqual(route.configsRoute(route.loadoutsHash), {place: 'loadout', id: null, tab: 'settings', match: null});
});
