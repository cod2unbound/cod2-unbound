import assert from 'node:assert/strict';
import {base64, bytes, cases, check, core, fixture, leaveOut, record, resource, text} from './core_cases.mjs';
import {MemoryFiles} from './core_files.mjs';

const {ConfigDocument} = await core('config-document');
const {ConfigChainMachine} = await core('chain-machine');
const chainRules = await core('chains');
const profileRules = await core('profile');
const {ConfigProfileStore} = await core('profile-store');
const names = await core('profile-names');
const matches = await core('matches');

// chains.json
{
  const {compiled} = fixture('chains');
  cases('chains', 'traces', row => {
    const trace = new ConfigChainMachine(row.cod2x ? 'cod2x' : 'stock').execute(bytes(row.input));
    assert.equal(trace.complete, row.trace.complete);
    assert.deepEqual(trace.issues.map(issue => issue.problem), row.trace.issues);
    assert.deepEqual(trace.commands.map(tokens => tokens.map(token => token.text)), row.trace.commands);
  });
  record('chains', 'compiled', () => {
    const document = new ConfigDocument(bytes(compiled.input), 'cod2x');
    const loadout = (version, metadata) => ({
      profile: {id: 'Chains', displayName: 'Chains', isActive: false},
      document: new ConfigDocument(version.config, 'cod2x'), metadata, version,
    });
    const metadata = profileRules.newMetadata('Chains');
    const read = loadout({config: document.bytes, metadata: profileRules.encodeMetadata(metadata), chain: null}, metadata);
    const edit = chainRules.prepareChains([
      {id: 'HUD', key: 'h', behavior: {kind: 'commandCycle', states: [['set cg_drawFPS Off'], ['set cg_drawFPS Simple']]}, name: 'HUD cycle'},
      {id: 'sens', key: 'k', behavior: {kind: 'settingCycle', setting: 'sensitivity', values: ['1.5', '2']}},
      {id: 'regular', key: 'l', behavior: {kind: 'commands', steps: ['+attack', 'wait', '-attack']}},
    ], read);
    assert.equal(base64(edit.document.bytes), compiled.config);
    assert.equal(base64(edit.script), compiled.script);
    assert.deepEqual(JSON.parse(Buffer.from(edit.metadata.chainDefinitions)), JSON.parse(Buffer.from(compiled.definitions, 'base64')));
    assert.deepEqual(edit.runtimeVariables, compiled.vars);
    assert.deepEqual(edit.conflictingKeys, compiled.conflicts);
    assert.throws(() => chainRules.confirmChains(edit, read), {failure: 'conflictNeedsReview'});
    const version = chainRules.chainEditVersion(chainRules.confirmChains(edit, read, true));
    const saved = loadout(version, profileRules.decodeMetadata(version.metadata, 'Chains'));
    assert.equal(base64(chainRules.windowsExport(saved)), compiled.portable);
    assert.equal(chainRules.ownedChains(saved)[0].name, 'HUD cycle');
    const substituted = {...saved, version: {...version, chain: text('echo substituted')}};
    assert.throws(() => chainRules.ownedChains(substituted), {failure: 'opaqueOwnedFile'});
  });
}

// profiles.json
{
  const data = fixture('profiles');
  const folder = 'main/players/Main';
  const interrupted = () => {
    const files = new MemoryFiles();
    const put = (path, value) => files.entries.set(path, bytes(value));
    put(`${folder}/config_mp.cfg`, data.observedConfig);
    put(`${folder}/studio.json`, data.beforeMetadata);
    put(`${folder}/.studio-transaction.json`, data.journal);
    put(`${folder}/history/${data.id}.json`, data.history);
    put('main/' + chainRules.chainFileName('Main'), data.afterChain);
    files.entries.set('main/players/active.txt', text('Main'));
    return files;
  };
  const json = value => JSON.parse(Buffer.from(value).toString());
  const scalars = Object.keys(data).filter(key => typeof data[key] === 'string' && key !== 'swiftRevision');
  record('profiles', scalars, async () => {
    const files = interrupted();
    const store = new ConfigProfileStore(files, 'cod2x');
    const read = await store.read(data.profileId);
    assert.deepEqual(read.profile, {id: 'Main', displayName: 'Changed', isActive: true});
    assert.equal(base64(read.version.config), data.afterConfig);
    assert.equal(base64(read.version.metadata), data.afterMetadata);
    assert.equal(base64(read.version.chain), data.afterChain);
    assert.deepEqual(json(profileRules.encodeMetadata(read.metadata)), json(bytes(data.afterMetadata)));
    assert.equal(files.entries.has(`${folder}/.studio-transaction.json`), false);
    const [entry, ...others] = await store.history('Main');
    assert.deepEqual([entry.id, profileRules.historyDate(entry).toISOString(), others.length], [data.id, '2001-01-01T00:02:03.250Z', 0]);
    assert.deepEqual(json(profileRules.encodeHistory(entry)), json(bytes(data.history)));
    assert.deepEqual(json(profileRules.encodeTransaction({before: entry.before, after: entry.after, entry})), json(bytes(data.journal)));
    const {after} = await store.restore('Main', entry.id, read.version, 'before');
    assert.deepEqual([base64(after.config), base64(after.metadata), after.chain], [data.restoredConfig, data.restoredMetadata, null]);
    assert.deepEqual([base64(entry.before.config), base64(entry.before.metadata)], [data.beforeConfig, data.beforeMetadata]);
    assert.equal((await store.history('Main')).length, 2);
  });
  // The cases also hold the backup and the receipt that keep an older launcher's settings from being taken over twice.
  // A page has no older launcher, so it writes only the choice.
  cases('profiles', 'withoutSelection', async row => {
    const files = new MemoryFiles();
    for (const [name, config] of Object.entries(row.loadouts)) files.entries.set(`main/players/${name}/config_mp.cfg`, bytes(config));
    const before = new Map(files.entries);
    const result = await new ConfigProfileStore(files, 'cod2x').adopt(row.choice).catch(error => ({problem: error.message}));
    assert.equal(result?.problem ?? null, row.problem);
    assert.equal(result?.problem ? null : result, row.adopted);
    assert.equal(base64(files.entries.get('main/players/active.txt')) ?? null, row.active);
    files.entries.delete('main/players/active.txt');
    assert.deepEqual(files.entries, before);
  }, row => Object.keys(row.loadouts).join(' and ') + (row.choice ? ', chosen ' + row.choice : ''));

  check('files that changed during a stopped save stay, and the save is kept beside them', async () => {
    const files = interrupted();
    const store = new ConfigProfileStore(files, 'cod2x');
    files.entries.set(`${folder}/config_mp.cfg`, text('seta sensitivity 100\n'));
    await assert.rejects(store.read('Main'), {failure: 'conflict'});
    assert.match((await store.list())[0].problem, /changed on disk/);
    await store.keepDiskVersion(await store.inspectRecovery('Main'));
    assert.equal((await store.read('Main')).document.effectiveSetting('sensitivity'), '100');
    assert.equal((await store.history('Main')).length, 0);
    assert.equal(base64(files.entries.get(`${folder}/recovery/${data.id}.json`)), data.journal);
  });
  check('a save or a copy that stops anywhere is finished or undone', async () => {
    const chain = text('set helper +attack\n');
    const prepare = async () => {
      const files = new MemoryFiles();
      const store = new ConfigProfileStore(files, 'cod2x');
      const {document, version} = await store.create('Main', 'Main', new ConfigDocument(text('seta sensitivity 1\n'), 'cod2x'));
      await store.updateVersion('Main', {...version, chain}, version, 'Chain');
      return {files, store, document, main: await store.read('Main')};
    };
    const {files: sample, main: made} = await prepare();
    assert.deepEqual([...sample.entries.keys()].filter(path => path.includes('.studio-')), []);
    for (const path of ['.studio-transaction.json', 'studio.json', 'config_mp.cfg']) {
      const {files, store, document, main} = await prepare();
      files.failAt = `${folder}/${path}`;
      const edited = document.setSetting('sensitivity', '7');
      await assert.rejects(store.update('Main', edited, main.version, {...main.metadata, displayName: 'New'}, 'Change'));
      const {metadata, document: after} = await store.read('Main');
      const saved = path !== '.studio-transaction.json';
      assert.deepEqual([after.effectiveSetting('sensitivity'), metadata.displayName], saved ? ['7', 'New'] : ['1', 'Main']);
    }
    const copyChain = 'main/' + chainRules.chainFileName('Copy');
    const {files, store, main} = await prepare();
    files.failAt = copyChain;
    await assert.rejects(store.duplicate('Main', 'Copy', 'Copy', main.version));
    assert.deepEqual((await store.list()).map(item => item.id), ['Main']);
    const copy = await store.duplicate('Main', 'Copy', 'Copy', main.version);
    assert.deepEqual([copy.version.chain, copy.metadata.origin], [chain, {kind: 'copied', source: 'Main'}]);
    await assert.rejects(store.create('copy', 'Other', made.document), {failure: 'alreadyExists'});
    const removed = await store.remove('Copy', copy.version);
    assert.equal([...files.entries.keys()].some(path => path === copyChain || path.includes('/Copy/')), false);
    const {version} = await store.restoreRemoved(removed);
    assert.deepEqual(version, copy.version);
    assert.equal((await store.history('Copy')).length, 2);
    await store.select('Copy', null);
    await assert.rejects(store.remove('Copy', version), {failure: 'inUse'});
    const playing = new ConfigProfileStore(files, 'cod2x', {gameIsRunning: () => true});
    await assert.rejects(playing.select('Main', text('Copy')), {failure: 'gameRunning'});
  });
  check('loadout names', () => {
    assert.equal(names.profileIdentifier('  Été - 5v5! ', ['ete_-5v5']), 'Ete_5v5');
    assert.equal(names.profileIdentifier('Main', ['MAIN', 'main_2']), 'Main_3');
    assert.equal(names.profileIdentifier('東京', []), 'Loadout');
    assert.equal(names.profileIdentifier('con', []), 'con_2');
    assert.equal(names.copyName('Main', ['copy of main']), 'Copy of Main 2');
    assert.equal(names.profileNameProblem(' copy ', ['Copy']), 'You already have a loadout called “copy”.');
  });
}

// extras.json
{
  const {diff, existing, history} = fixture('extras', ['existing']);
  const {ConfigCatalog} = await core('config-catalog');
  const values = await core('config-values');
  const catalog = new ConfigCatalog(resource('ConfigCatalog'));
  record('extras', 'diff', async () => {
    const {changeSentence, configChanges} = await core('config-diff');
    const version = (config, chain) => ({config: bytes(config), metadata: null, chain});
    const changes = configChanges(version(diff.original, null), version(diff.modified, text('echo hello')), 'cod2x', catalog);
    assert.deepEqual(changes.map(({id, label, before, after}) => ({id, label, before, after})), diff.changes);
    assert.equal(changeSentence(changes), diff.summary);
  });
  check('what the game writes out as it already was is no change', async () => {
    const {changeSentence, configChanges} = await core('config-diff');
    const {gameKeys} = await core('game-keys');
    const version = config => ({config: text(config), metadata: null, chain: null});
    const between = (before, after, keys) =>
      configChanges(version(before), version(after), 'cod2x', catalog, keys).map(({id, before: from, after: to}) => [id, from, to]);
    const own = gameKeys(new Map([['default_mp.cfg', text('bind w "+forward"\nbind t "chatmodepublic"\nbind v "mp_QuickMessage"\n')]]), 'cod2x');
    const made = 'seta m_filter "1"\nbind t ""\n';
    const saved = 'unbindall\nbind W "+forward"\nbind V "mp_QuickMessage"\nseta cg_blood "1"\nseta m_filter "1"\nseta sensitivity "5"\n';
    assert.deepEqual(between(made, saved, own), []);
    assert.deepEqual(between(made, saved), [['binds', '', '2 keys changed']], 'the game files are not in this browser');
    assert.deepEqual(between(made, saved.replace('bind V', 'bind K').replace('"5"', '"3.5"'), own),
      [['sensitivity', '5', '3.5'], ['binds', '', '2 keys changed']]);
    assert.deepEqual(between(made, 'bind t ""\n', own), [['m_filter', 'On', 'Off']]);
    assert.deepEqual(between('seta m_filter "0"\n', '', own), []);
    const mixed = configChanges(version(''), version('seta cg_crosshairAlpha "1"\nseta sensitivity "3.5"\n'), 'cod2x', catalog, own);
    assert.equal(changeSentence(mixed), 'Mouse speed 5 → 3.5. Crosshair opacity Not set → 1.');
  });
  // `games` is how the desktop launchers find the game's keys. The page has a rule of its own, tested by
  // launcher_game_keys.mjs: the game in a browser is in English and opens only its own archives.
  record('extras', 'history', async () => {
    const {changeSentence, configChanges} = await core('config-diff');
    const {gameKeys} = await core('game-keys');
    const own = gameKeys(new Map([['default_mp.cfg', text(history.own)]]), 'cod2x');
    const version = config => ({config: text(config), metadata: null, chain: null});
    for (const row of history.changes) {
      const changes = configChanges(version(row.from), version(row.to), 'cod2x', catalog, row.keys ? own : new Map());
      assert.deepEqual(changes.map(({id, label, before, after}) => ({id, label, before, after})), row.changes);
      assert.equal(changeSentence(changes), row.summary);
    }
  });
  const {checkConfigText} = await core('text-check');
  cases('extras', 'config', row => {
    const {document, issues} = checkConfigText(row.text, 'cod2x', catalog);
    assert.equal(base64(document?.bytes) ?? null, row.bytes);
    assert.deepEqual(issues.map(({range, ...issue}) => ({...issue, start: range.start, length: range.end - range.start})), row.issues);
  });
  cases('extras', 'values', row => {
    const spec = values.settingSpec(catalog.setting(row.setting), 'cod2x');
    assert.deepEqual([spec.defaultText, spec.choices], [row.default, row.choices]);
    for (const {raw, ...expected} of row.values) assert.deepEqual({
      text: values.displaySetting(spec, raw), same: values.sameSetting(spec, raw, '5'), typed: values.typedNumber(raw, spec.type),
    }, expected, JSON.stringify(raw));
  });
  cases('extras', 'loadouts', row => assert.equal(names.profileIdentifier(row.input, existing), row.id), row => row.input);
  cases('extras', 'duration', row => assert.equal(matches.matchDuration(row.seconds), row.result), row => row.seconds);
  leaveOut('extras', ['addresses', 'joinCodes', 'joinTyped'], 'run by launcher_core_address.mjs');
  leaveOut('extras', ['cod2x'], 'run by launcher_core_cod2x.mjs');
  leaveOut('extras', ['artwork', 'contrast', 'input', 'library', 'preferences', 'session'],
    'saved servers, pictures, mouse setup and start of the desktop launchers: not part of these rules');

  check('an advanced bind is shown before it is saved, and settings are listed', async () => {
    const {newChainDraft} = await core('chain-draft');
    const {previewChain} = await core('chain-preview');
    const {ConfigSettingsList} = await core('settings-list');
    const store = new ConfigProfileStore(new MemoryFiles(), 'stock');
    const read = await store.create('Main', 'Main', new ConfigDocument(text('bind n "+talk"\nseta sensitivity 2\n'), 'stock'));
    const draft = {...newChainDraft([]), key: 110, name: 'Jump'};
    const preview = previewChain(draft, read, catalog);
    assert.deepEqual([preview.lines, preview.blocked, preview.needsApproval], ['bind n "+gostand"', false, true]);
    const steps = ['weapnext', 'say hello'].map(command => ({kind: 'console', text: command}));
    const cycle = previewChain({...draft, kind: 'cycle', cycle: steps}, read, catalog);
    assert.match(cycle.lines, /^bind n "vstr .*\n\nset/);
    assert.ok(cycle.risks.includes('Sends chat or a response to other players'));

    const list = new ConfigSettingsList(catalog, 'stock');
    assert.deepEqual(list.expert('', 'changed', '', read.document, read.metadata).flatMap(({specs}) => specs.map(({setting}) => setting.name)), ['sensitivity']);
    assert.equal(list.search('com_maxfps')[0].setting.name, 'com_maxfps');
    assert.ok(catalog.data.groups.every(({id}) => list.guided(id).every(({launcherOwned}) => !launcherOwned)));
  });
}
