import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
import {test} from 'node:test';
import {ConfigsMemory, browser, fillDisk} from './configs_files.mjs';
import {core, resource, text} from './core_cases.mjs';

const lib = name => import(new URL('../../src/web/launcher/src/lib/' + name + '.ts', import.meta.url));
const {ProfileFiles} = await lib('configs-files');
const {Configs} = await lib('configs');
const {forBrowser, loadConfigsData} = await lib('configs-data');
const {settingSpec} = await core('config-values');
const route = await lib('configs-route');
const door = await lib('configs-door');
const {ConfigCatalog} = await core('config-catalog');
const {ConfigDocument} = await core('config-document');
const {ConfigProfileStore} = await core('profile-store');

const catalog = new ConfigCatalog(resource('ConfigCatalog'));
const words = bytes => new TextDecoder().decode(bytes);
const set = (name, value) => ({document}) => ({document: document.setSetting(name, value)});
const setting = (configs, name) => configs.state.current.document.effectiveSetting(name);

test('the frame rate cap starts as the game in a browser starts it', () => {
  const engine = readFileSync(new URL('../../src/PC/qcommon/common.c', import.meta.url), 'utf8');
  const starts = /#if COD2_HOSTED\n\s*com_maxfps = Dvar_RegisterInt\("com_maxfps", (\d+),/.exec(engine)[1];
  const cap = data => ['stock', 'cod2x'].map(dialect => settingSpec(new ConfigCatalog(data).setting('com_maxfps'), dialect).defaultText);
  const data = resource('ConfigCatalog');
  assert.deepEqual(cap(forBrowser(data)), [starts, starts]);
  assert.deepEqual(cap(data), ['85', '85'], 'the list itself stays the desktop game’s');
  assert.match(new ConfigCatalog(forBrowser(data)).setting('com_maxfps').summary, / 0 follows your display\.$/);
});

test('loadouts live in the folder the game reads', async () => {
  const page = browser();
  const configs = new Configs(new ProfileFiles(page.env), 'cod2x');
  await configs.open(null);
  assert.equal(configs.state.status, 'ready');
  assert.deepEqual(configs.state.loadouts, []);

  assert.equal(await configs.create('Scrim nights'), 'Scrim_nights');
  const home = await page.root.getDirectoryHandle('home');
  const folder = await (await home.getDirectoryHandle('main')).getDirectoryHandle('players');
  assert.equal(words((await folder.getFileHandle('active.txt').then(file => file.data))), 'Scrim_nights', 'the only loadout is the one in use');
  assert.deepEqual([...folder.children.keys()].sort(), ['Scrim_nights', 'active.txt']);
  assert.deepEqual([...folder.children.get('Scrim_nights').children.keys()].sort(), ['config_mp.cfg', 'history', 'studio.json']);

  await configs.edit('Changed Mouse speed', set('sensitivity', '2.6'));
  assert.match(words(folder.children.get('Scrim_nights').children.get('config_mp.cfg').data), /seta sensitivity "2\.6"/);
  assert.equal(configs.state.history[0].summary, 'Changed Mouse speed');
  assert.equal(configs.state.failure, null);
});

test('a running game keeps the loadouts read-only, and a short holder of its lock does not', async () => {
  const page = browser();
  const files = new ProfileFiles(page.env);
  const configs = new Configs(files, 'cod2x');
  await configs.open(null);
  await configs.create('Main');

  const quit = await page.play();
  await configs.refresh();
  assert.equal(configs.state.running, true);
  assert.equal(configs.state.current.profile.displayName, 'Main', 'reading still works');
  await configs.edit('Changed Mouse speed', set('sensitivity', '9'));
  assert.match(configs.state.failure.message, /read-only while Call of Duty 2 is running/);
  assert.equal(setting(configs, 'sensitivity'), null, 'a refused change is not shown');
  await assert.rejects(files.exclusive(() => files.write('main/players/Main/config_mp.cfg', text('x'))), {failure: 'gameRunning'});

  await quit();
  await configs.refresh();
  assert.equal(configs.state.running, false);

  const done = await page.play();
  setTimeout(done, 30);
  await configs.edit('Changed Mouse speed', set('sensitivity', '3'));
  assert.equal(configs.state.running, false);
  assert.equal(setting(configs, 'sensitivity'), '3');
});

test('a loadout is there whole or not at all', async () => {
  const page = browser();
  const files = new ProfileFiles(page.env);
  const configs = new Configs(files, 'cod2x');
  await configs.open(null);
  const players = await files.exclusive(async () => {
    await files.write('main/players/Half/.moving', new Uint8Array());
    await files.write('main/players/Half/config_mp.cfg', text('seta name "Half"\n'));
    await files.write('main/players/.studio-create-1/config_mp.cfg', text(''));
    return files.folders('main/players');
  });
  assert.deepEqual([...players], ['.studio-create-1'], 'a folder that is still being copied does not count');
  await configs.open(null);
  assert.deepEqual(configs.state.loadouts, []);
  assert.deepEqual([...await files.folders('main/players')], []);

  fillDisk(true);
  assert.equal(await configs.create('Main'), null);
  fillDisk(false);
  assert.equal(configs.state.failure.title, 'Couldn’t create this loadout');
  assert.deepEqual(configs.state.loadouts, []);
  assert.equal(await configs.create('Main'), 'Main', 'the same name works once there is room');

  await files.exclusive(() => files.write('main/players/Other/config_mp.cfg', text('')));
  await assert.rejects(files.exclusive(() => files.moveFolder('main/players/Main', 'main/players/Other')), {failure: 'alreadyExists'});
});

test('changes show at once, are saved in order and can be taken back one by one', async () => {
  const files = new ConfigsMemory();
  const configs = new Configs(files, 'cod2x');
  await configs.open(null);
  await configs.create('Main');
  const shown = [];
  configs.subscribe(() => shown.push(setting(configs, 'sensitivity')));
  const first = configs.edit('Changed Mouse speed', set('sensitivity', '2'));
  const second = configs.edit('Changed Mouse speed', set('sensitivity', '3'));
  const third = configs.edit('Changed Brightness', set('r_gamma', '1.4'));
  assert.equal(setting(configs, 'sensitivity'), '3');
  assert.equal(configs.state.saving, true);
  await Promise.all([first, second, third]);
  assert.equal(configs.state.saving, false);
  assert.ok(!shown.slice(1).includes('2') , 'the page never falls back to a value that was replaced');
  assert.deepEqual(configs.state.history.map(entry => entry.summary), ['Changed Brightness', 'Changed Mouse speed', 'Changed Mouse speed', 'Created loadout']);

  await configs.undo();
  assert.equal(setting(configs, 'r_gamma'), null);
  await configs.undo();
  assert.equal(setting(configs, 'sensitivity'), '2');
  await configs.undo();
  assert.equal(setting(configs, 'sensitivity'), null);
  assert.equal(configs.canUndo, false);
  assert.equal(configs.state.history.length, 7, 'an undo is a snapshot of its own');
});

test('undo leaves a loadout alone that changed since', async () => {
  const files = new ConfigsMemory();
  const configs = new Configs(files, 'cod2x');
  await configs.open(null);
  await configs.create('Main');
  await configs.edit('Changed Mouse speed', set('sensitivity', '2'));
  files.entries.set('main/players/Main/config_mp.cfg', text('seta sensitivity "7"\n'));
  await configs.undo();
  assert.match(configs.state.failure.message, /changed since/);
  assert.equal(words(files.entries.get('main/players/Main/config_mp.cfg')), 'seta sensitivity "7"\n');
});

test('names, copies, the one in use, and a deleted loadout that comes back', async () => {
  const configs = new Configs(new ConfigsMemory(), 'cod2x');
  await configs.open(null);
  await configs.create('Main');
  await configs.edit('Changed Mouse speed', set('sensitivity', '2'));
  assert.equal(await configs.create('main'), null);
  assert.equal(configs.state.failure.message, 'You already have a loadout called “main”.');
  configs.dismiss();

  const copy = await configs.duplicate('Main');
  assert.equal(configs.state.current.profile.displayName, 'Copy of Main');
  assert.equal(setting(configs, 'sensitivity'), '2');
  assert.equal(configs.state.current.profile.isActive, false);
  await configs.rename(copy, 'Scrim');
  assert.equal(configs.state.loadouts.find(({id}) => id === copy).displayName, 'Scrim');

  await configs.remove('Main');
  assert.match(configs.state.failure.message, /the one your next game uses/);
  configs.dismiss();
  await configs.use(copy);
  assert.equal(configs.state.current.profile.isActive, true);
  await configs.remove('Main');
  assert.deepEqual(configs.state.loadouts.map(({displayName}) => displayName), ['Scrim']);
  assert.deepEqual(configs.state.notice, {text: '“Main” was deleted.', undo: true});
  await configs.undo();
  assert.equal(configs.state.current.profile.displayName, 'Main');
  assert.equal(setting(configs, 'sensitivity'), '2');
});

test('what the game saved while it ran is a snapshot, and only once', async () => {
  const files = new ConfigsMemory();
  const configs = new Configs(files, 'cod2x');
  await configs.open(null, catalog);
  await configs.create('Main');
  await configs.edit('Changed Chat lines on screen', set('cg_chatHeight', '8'));
  // The game writes the same values in its own form, then a new one.
  files.entries.set('main/players/Main/config_mp.cfg', text('// generated\nseta cg_chatHeight "8"\n'));
  await configs.open('Main', catalog);
  assert.equal(configs.state.history.length, 2);
  files.entries.set('main/players/Main/config_mp.cfg', text('// generated\nseta cg_chatHeight "4"\n'));
  await configs.open('Main', catalog);
  await configs.open('Main', catalog);
  assert.deepEqual(configs.state.history.map(({source}) => source), ['gameSession', 'you', 'you']);
});

test('a loadout that cannot be read stays in the list and says why', async () => {
  const files = new ConfigsMemory();
  const store = new ConfigProfileStore(files, 'cod2x');
  await store.create('Main', 'Main', ConfigDocument.fromText('seta name "Sgt. Morrow"\n', 'cod2x'));
  files.entries.set('main/players/Broken/config_mp.cfg', text(''));
  files.entries.set('main/players/Broken/studio.json', text('{'));
  const configs = new Configs(files, 'cod2x');
  await configs.open('Main');
  assert.deepEqual(configs.state.loadouts.map(({id, problem}) => [id, problem !== null]), [['Broken', true], ['Main', false]]);
  await configs.show('Broken');
  assert.equal(configs.state.current, null);
  assert.match(configs.state.failure.message, /metadata is invalid/);
});

test('Configs discards a broken list so it can be fetched again', async () => {
  for (const [name, breakList] of [
    ['ConfigOptimizer', data => {data.rules = [null];}],
    ['ConfigRulesets', data => {data.rulesets[0].rules[0].constraint.kind = 'not-a-constraint';}],
    ['ConfigCatalog', data => {data.settings[0].control.kind = 'not-a-control';}],
  ]) {
    const fetch = async path => {
      const data = structuredClone(resource(path.replace('.json', '')));
      if (path === name + '.json') breakList(data);
      return Response.json(data);
    };
    await assert.rejects(loadConfigsData({fetch}), new RegExp(name + '.json'));
  }
});

test('the lists are asked for once, and again after a failure', async () => {
  const asked = [];
  let fail = true;
  const fetch = async name => {
    asked.push(name);
    if (fail) return new Response('', {status: 503});
    return new Response(JSON.stringify(resource(name.replace('.json', ''))));
  };
  await assert.rejects(loadConfigsData({fetch}), /503/);
  fail = false;
  const data = await loadConfigsData({fetch});
  assert.equal(await loadConfigsData({fetch}), data);
  assert.equal(data.catalog.setting('SENSITIVITY').title, 'Mouse speed');
  assert.deepEqual(asked, ['ConfigCatalog.json', 'ConfigRulesets.json', 'ConfigOptimizer.json', 'ConfigCatalog.json', 'ConfigRulesets.json', 'ConfigOptimizer.json']);
});

test('an address names a place in Configs and nothing else', () => {
  assert.equal(door.isConfigsHash('#configs'), true);
  assert.equal(door.isConfigsHash('#configsx'), false);
  assert.deepEqual(route.configsRoute('#configs/loadout'), {place: 'loadout', id: null, tab: 'settings', match: null});
  assert.deepEqual(route.configsRoute(route.loadoutHash('Scrim_nights', 'history')), {place: 'loadout', id: 'Scrim_nights', tab: 'history', match: null});
  assert.deepEqual(route.configsRoute('#configs/loadout/..%2f/binds'), {place: 'loadout', id: null, tab: 'binds', match: null});
  assert.deepEqual(route.configsRoute(route.checkerHash), {place: 'checker'});
});

test('the text editor keeps a refused draft and shares a save between blur and its timer', async () => {
  const {TextDraft} = await lib('configs-text');
  const base = ConfigDocument.fromText('seta sensitivity "2"','cod2x');
  const next = base.setSetting('sensitivity','4');
  const draft = new TextDraft('seta sensitivity "4"',base);
  let finish, calls = 0;
  const slow = () => { calls++; return new Promise(resolve => {finish = resolve;}); };
  const blur = draft.save(next,slow);
  const timer = draft.save(next,slow);
  assert.equal(calls, 1);
  finish(null);
  assert.deepEqual(await Promise.all([blur, timer]), [false, false]);
  assert.equal(draft.text, 'seta sensitivity "4"');
  const retry = draft.save(next,slow);
  await Promise.resolve();
  assert.equal(calls, 2);
  finish();
  assert.equal(await retry, true);
  assert.equal(await draft.save(next,slow), true);
  assert.equal(calls, 2);
});

test('typing during a save follows only successful writes from the same draft', async () => {
  const {TextDraft} = await lib('configs-text');
  for (const result of [null,undefined]) {
    const base = ConfigDocument.fromText('seta sensitivity "2"','cod2x');
    const first = base.setSetting('sensitivity','4');
    const last = first.setSetting('sensitivity','5');
    const before = new TextDraft(words(first.bytes),base);
    let finish;
    const pending = before.save(first,()=>new Promise(resolve=>{finish=resolve;}));
    const after = new TextDraft(words(last.bytes),before);
    const bases = [];
    const queued = after.save(last,async from=>{bases.push(from);});
    assert.equal(bases.length,0);
    finish(result);
    await pending;
    await queued;
    assert.equal(bases[0],result===null?base:first);
    assert(after.matches(last));
    assert(!after.matches(base));
  }
});
