import assert from 'node:assert/strict';
import {test} from 'node:test';
import {ConfigsMemory} from './configs_files.mjs';
import {core, resource, text} from './core_cases.mjs';

const lib = name => import(new URL('../../src/web/launcher/src/lib/' + name + '.ts', import.meta.url));
const {Configs} = await lib('configs');
const {Importer} = await lib('configs-import');
const {Checker} = await lib('configs-check');
const {ConfigCatalog} = await core('config-catalog');
const {ConfigRules} = await core('config-rules');

const catalog = new ConfigCatalog(resource('ConfigCatalog'));

test('usage data hears what was done in Configs, without a name or a value', async () => {
  const heard = [];
  const configs = new Configs(new ConfigsMemory(), 'cod2x');
  configs.count = (name, fields) => heard.push([name, fields]);
  const importer = new Importer(configs, catalog, () => Promise.reject(Error('No links here.')), false);
  const checker = new Checker({catalog, rules: new ConfigRules(resource('ConfigRulesets'))}, 'cod2x');
  checker.count = configs.count;
  await configs.open(null, catalog);
  const said = () => heard.splice(0);

  await configs.create('Morrow’s own');
  assert.deepEqual(said(), [['loadout made', {}]]);
  await configs.duplicate(configs.state.current.profile.id);
  assert.deepEqual(said(), [['loadout made', {}]]);
  await configs.create('Morrow’s own');
  assert.deepEqual(said(), [['error shown', {kind: 'a loadout could not be saved'}]]);

  await importer.text('sensitivity "3"\n');
  await importer.apply();
  assert.deepEqual(said(), [['loadout made', {}]]);
  await importer.text(' ');
  assert.deepEqual(said(), [['error shown', {kind: 'a config could not be imported'}]]);

  // A setup of the public list.
  const plan = {name: 'Vargr', from: {kind: 'setup', source: 'Player Setups'}, origin: {kind: 'imported'}, setup: 'vargr-2024'};
  await importer.begin({...plan, load: async () => { throw Error('offline'); }});
  assert.deepEqual(said(), [['player setup tried', {setup_id: 'vargr-2024'}], ['error shown', {kind: 'a config could not be imported'}]]);

  checker.check('match.cfg', 'file', text('sensitivity "3"\n'));
  checker.choose('stock');
  checker.checkText('  ');
  assert.deepEqual(said(), [['check run', {}], ['error shown', {kind: 'a config could not be checked'}]]);
});
