import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
import {test} from 'node:test';
import {zipSync} from './zip_files.mjs';
import {ConfigsMemory} from './configs_files.mjs';
import {core, repository, resource, text} from './core_cases.mjs';

const lib = name => import(new URL('../../src/web/launcher/src/lib/' + name + '.ts', import.meta.url));
const {ConfigBindings, confirmBinding, parseKey} = await core('bindings');
const {gameKeys} = await core('game-keys');
const {ConfigCatalog} = await core('config-catalog');
const {keySpelling} = await core('config-document');
const {Configs} = await lib('configs');
const {GameKeys, searched} = await lib('configs-game-keys');
const {bindingsOf, changeKey, giveAction} = await lib('configs-binds');

const catalog = new ConfigCatalog(resource('ConfigCatalog'));
const cases = JSON.parse(readFileSync(new URL('tests/launcher/fixtures/game-keys.json', repository), 'utf8'));
const mapOf = files => new Map(Object.entries(files).map(([name, content]) => [name, text(content)]));
const listed = bindings => bindings.entries.map(({key, text: runs, fromGame}) => [keySpelling(key), runs, fromGame]);

async function loadout(config) {
  const files = new ConfigsMemory();
  const configs = new Configs(files, 'cod2x');
  await configs.open(null);
  await configs.create('Main');
  files.entries.set('main/players/Main/config_mp.cfg', text(config));
  await configs.refresh();
  return configs;
}

for (const {name, files, config, expected, edit, conflict, text: whole} of [...cases.keys, ...cases.edits]) {
  test(name, async () => {
    const {current} = (await loadout(config)).state;
    const keys = gameKeys(mapOf(files), 'cod2x');
    const before = new ConfigBindings(current.document, catalog, 'cod2x', undefined, keys);
    if (!edit) return assert.deepEqual(listed(before), expected);
    const change = before.prepare(current, edit.action, edit.slot, edit.key === null ? null : parseKey(edit.key));
    assert.equal(change.conflict?.text ?? null, conflict);
    const document = confirmBinding(change, current, true);
    assert.deepEqual(listed(new ConfigBindings(document, catalog, 'cod2x', undefined, keys)), expected);
    if (whole !== undefined) assert.equal(new TextDecoder().decode(document.bytes), whole);
  });
}
for (const {name, dialect, names, expected} of cases.archives)
  test(name, () => assert.deepEqual(searched(names.map(item => ({name: item})), dialect).map(item => item.name), expected));

test('changing keys goes by the game’s own ones', async () => {
  const configs = await loadout('');
  const rules = {catalog, gameKeys: gameKeys(mapOf({'default_mp.cfg': 'bind g "+frag"\nbind 1 "weapnext"\nbind 2 "weapprev"\n'}), 'cod2x')};
  const next = changeKey(configs.state.current, rules, {kind: 'slot', action: 'weapnext', slot: 'secondary'}, parseKey('2'));
  assert.equal(next.conflict.text, 'weapprev');
  assert.equal(next.conflict.fromGame, true);
  assert.equal(next.canShare, true);
  const both = changeKey(configs.state.current, rules, {kind: 'slot', action: 'weapnext', slot: 'secondary'}, parseKey('2'), true);
  await configs.edit(both.summary, both.editor);
  assert.equal(configs.state.current.document.effectiveBind('2'), 'weapprev; weapnext');
  const move = changeKey(configs.state.current, rules, {kind: 'move', key: parseKey('g')}, parseKey('h'));
  await configs.edit(move.summary, move.editor);
  const given = giveAction(rules, parseKey('j'), '+melee');
  await configs.edit(given.summary, given.editor);
  assert.deepEqual(listed(bindingsOf(configs.state.current.document, rules)).filter(([key]) => 'ghj1'.includes(key)),
    [['1', 'weapnext', true], ['h', '+frag', false], ['j', '+melee', false]]);
});

const archive = (name, files) => [name, new File([zipSync(files)], name)];
function game(archives, options = {}) {
  const files = new Map(archives);
  let reads = 0;
  return {
    get reads() { return reads; },
    document: {body: {dataset: {storage: options.direct ? 'direct' : 'cache'}}},
    Cod2Fs: {
      hasOpfs: () => true,
      getCacheMeta: async () => options.direct || files.size === 0 ? null : {files: [...files].map(([name, {size}]) => ({path: `main/${name}`, size}))},
      readCached: async ({path}) => { reads++; return files.get(path.slice(5)); },
      getSavedHandle: async () => options.direct ? {} : undefined,
      queryHandlePermission: async () => options.permission ?? 'granted',
      inspectInstall: async () => ({files: [...files].map(([name, file]) => ({path: `main/${name}`, size: file.size, file}))}),
    },
  };
}

test('they are read from the player’s own archives, once', async () => {
  const archives = [
    archive('iw_00.iwd', {'default_mp.cfg': 'bind w "+forward"\n', 'language.cfg': ''}),
    archive('iw_01.iwd', {'weapons/x': 'y'}),
    archive('z_mod.iwd', {'default_mp.cfg': 'bind w "+back"\n'}),
  ];
  const env = game(archives);
  const keys = new GameKeys(env);
  await keys.look('cod2x');
  assert.equal(keys.state.phase, 'found');
  assert.equal(new TextDecoder().decode(keys.state.keys.get(parseKey('w'))), '+forward');
  const {reads} = env;
  await keys.look('cod2x');
  assert.equal(env.reads, reads);
  await keys.look('stock');
  assert.equal(new TextDecoder().decode(keys.state.keys.get(parseKey('w'))), '+back', 'the original opens every archive');
  const direct = new GameKeys(game(archives, {direct: true}));
  await direct.look('cod2x');
  assert.equal(direct.state.phase, 'found');
});

test('without the files, or with damaged ones, it says so', async () => {
  for (const env of [game([]), game([['iw_00.iwd', new File(['no archive'], 'iw_00.iwd')]]), game([], {direct: true, permission: 'prompt'})]) {
    const keys = new GameKeys(env);
    await keys.look('cod2x');
    assert.deepEqual([keys.state.phase, keys.state.keys.size], ['missing', 0]);
  }
});
