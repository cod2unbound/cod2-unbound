import assert from 'node:assert/strict';
import {test} from 'node:test';
import {browser} from './configs_files.mjs';
import {core, resource, text} from './core_cases.mjs';

const lib = name => import(new URL('../../src/web/launcher/src/lib/' + name + '.ts', import.meta.url));
const chains = await lib('configs-chains');
const {bindingsOf} = await lib('configs-binds');
const {ProfileFiles} = await lib('configs-files');
const {Configs} = await lib('configs');
const {ConfigCatalog} = await core('config-catalog');
const {ConfigDocument} = await core('config-document');
const {ConfigSettingsList} = await core('settings-list');
const {ownedChains, chainFileName} = await core('chains');
const {chainDraft} = await core('chain-draft');

const catalog = new ConfigCatalog(resource('ConfigCatalog'));
const settings = new ConfigSettingsList(catalog, 'cod2x');
const action = name => ({kind: 'action', text: name});

async function loadout(content = '', gameKeys = new Map()) {
  const page = browser();
  const configs = new Configs(new ProfileFiles(page.env), 'cod2x');
  await configs.open(null, catalog);
  await configs.create('Main');
  if (content) await configs.edit('Filled', () => ({document: new ConfigDocument(text(content), 'cod2x')}));
  const words = () => ({bindings: bindingsOf(configs.state.current.document, {catalog, gameKeys}), settings});
  return {
    configs, words,
    draft: (patch = {}) => ({...chains.newDraft(chains.readChains(configs.state.current).chains, chains.toggleSettings(settings)), ...patch}),
    standing: (draft, accepted = []) => chains.chainStanding(draft, {read: configs.state.current, catalog, bindings: words().bindings, mac: false, accepted: new Set(accepted)}),
    async save(draft) {
      const {summary, editor} = chains.saveChain(draft, chains.chainTitle(draft, words()), catalog);
      await configs.edit(summary, editor);
      assert.equal(configs.state.failure, null);
    },
    async helper() {
      let folder = await page.env.Cod2Fs.opfsHomeDir(false);
      folder = await folder.getDirectoryHandle('main');
      return folder.getFileHandle(chainFileName(configs.state.current.profile.id)).then(async file => (await file.getFile()).text(), () => null);
    },
  };
}
const content = ({configs}) => new TextDecoder().decode(configs.state.current.document.bytes);

test('several actions on one press are saved once the bind has a key', async () => {
  const page = await loadout();
  const draft = page.draft({name: 'Jump and crouch', several: [action('+gostand'), action('gocrouch')]});
  assert.deepEqual(page.standing(draft), {phase: 'missing', reason: 'Choose a key for this bind.'});
  const whole = {...draft, key: 120};
  assert.equal(page.standing(whole).phase, 'ready');
  await page.save(whole);
  assert.equal(page.standing(whole).phase, 'saved');
  assert.match(content(page), /bind x "\+gostand; gocrouch"/);
  assert.equal(await page.helper(), null);
  assert.equal(page.configs.state.history[0].summary, 'Changed the advanced bind Jump and crouch');
  assert.equal(chains.chainOn(120, chains.readChains(page.configs.state.current), page.configs.state.current).name, 'Jump and crouch');
  assert.equal(chains.chainSummary(whole, page.words()), 'Jump or stand, then Crouch');
});

test('a cycle keeps its steps in the helper file, and undo takes both back', async () => {
  const page = await loadout();
  const say = words => ({kind: 'say', text: words});
  const draft = page.draft({kind: 'cycle', key: 110, name: 'Calls', cycle: [say('Left'), say('Right')]});
  await page.save(draft);
  assert.match(await page.helper(), /say Left[\s\S]*say Right/);
  const {chains: [saved]} = chains.readChains(page.configs.state.current);
  await page.save({...chainDraft(saved), cycle: [say('Left'), say('Right'), say('Hold on')]});
  assert.match(await page.helper(), /Hold on/);
  await page.configs.undo();
  assert.doesNotMatch(await page.helper(), /Hold on/);
  assert.equal(ownedChains(page.configs.state.current)[0].behavior.states.length, 2);
  const gone = chains.deleteChain(saved.id, 'Calls');
  await page.configs.edit(gone.summary, gone.editor);
  assert.equal(await page.helper(), null);
  assert.doesNotMatch(content(page), /bind n "/);
  await page.configs.undo();
  assert.match(await page.helper(), /say Left/);
});

test('a toggle says what it turns on and off', async () => {
  const page = await loadout();
  const draft = page.draft({kind: 'toggle', key: 109});
  await page.save(draft);
  assert.match(content(page), /bind m "toggle cg_drawLagometer 1 0"/);
  assert.equal(chains.chainTitle(draft, page.words()), 'Connection graph');
  assert.equal(chains.chainSummary(draft, page.words()), 'Connection graph on or off');
  assert.deepEqual(chains.presses(draft, page.words()), {lead: 'Each press:', parts: ['Connection graph on', 'off'], joiner: '↔'});
});

test('a key in use, the game’s own too, is asked about first', async () => {
  const page = await loadout('bind x "+reload"\n', new Map([[102, text('+activate')]]));
  const draft = page.draft({several: [action('gocrouch')]});
  assert.deepEqual(page.standing({...draft, key: 120}).reasons, ['X already does “Reload”. Saving replaces it.']);
  assert.deepEqual(page.standing({...draft, key: 102}).reasons, ['F already does “Use”, which the game set by itself. Saving replaces it.']);
  await page.save({...draft, key: 120});
  assert.match(content(page), /bind x "gocrouch"/);
});

test('a typed command that does more than it seems needs a yes once', async () => {
  const page = await loadout();
  const draft = page.draft({key: 120, several: [{kind: 'console', text: 'quit'}]});
  const asked = page.standing(draft);
  assert.equal(asked.phase, 'ask');
  assert.deepEqual(asked.reasons, ['Closes the game.']);
  assert.equal(page.standing(draft, asked.preview.risks).phase, 'ready');
  // A name to take was asked for by choosing that step.
  assert.equal(page.standing(page.draft({kind: 'cycle', key: 110, cycle: [{kind: 'name', text: 'Morrow'}, {kind: 'name', text: 'Vargr'}]})).phase, 'ready');
});

test('what the game can’t do is said in plain words', async () => {
  const page = await loadout();
  const cycle = steps => page.standing(page.draft({kind: 'cycle', key: 110, cycle: steps})).reason;
  assert.match(cycle([action('+attack'), action('gocrouch')]), /can’t hold an action down/);
  assert.match(cycle([{kind: 'say', text: 'one "two"'}, action('gocrouch')]), /quote marks/);
  assert.equal(cycle([action('gocrouch')]), 'A cycle needs at least two steps.');
  await page.save(page.draft({key: 120, several: [action('gocrouch')]}));
  assert.match(page.standing(page.draft({key: 120, several: [action('goprone')]})).reason, /Another advanced bind already uses this key/);
});

test('a bind whose key was given away is shown as such', async () => {
  const page = await loadout();
  await page.save(page.draft({key: 120, several: [action('gocrouch')]}));
  await page.configs.edit('Took the key', ({document}) => ({document: document.setBind('x', text('+reload'))}));
  const {current} = page.configs.state;
  const read = chains.readChains(current);
  assert.equal(chains.isBound(read.chains[0], current), false);
  assert.equal(chains.chainOn(120, read, current), null);
  assert.equal(page.standing(chainDraft(read.chains[0])).phase, 'ask');
});

test('notes and lines are about the one bind', async () => {
  const page = await loadout();
  await page.save(page.draft({key: 120, several: [action('+gostand'), action('gocrouch')]}));
  const toggle = page.draft({kind: 'toggle', key: 109});
  const part = chains.ownPart(toggle, page.configs.state.current);
  assert.deepEqual(chains.chainNotes(part.issues, 'cod2x'), []);
  assert.equal(part.lines, 'bind m "toggle cg_drawLagometer 1 0"');
});
