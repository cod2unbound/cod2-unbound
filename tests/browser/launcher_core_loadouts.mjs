import assert from 'node:assert/strict';
import {base64, bytes, cases, core, fixture, single, text} from './core_cases.mjs';

const {ConfigDocument} = await core('config-document');
const {ConfigChainMachine} = await core('chain-machine');
const chainRules = await core('chains');
const profileRules = await core('profile');

// chains.json
{
  const {traces, compiled} = fixture('chains');
  cases('chains', 'traces', traces, row => {
    const trace = new ConfigChainMachine(row.cod2x ? 'cod2x' : 'stock').execute(bytes(row.input));
    assert.equal(trace.complete, row.trace.complete);
    assert.deepEqual(trace.issues.map(issue => issue.problem), row.trace.issues);
    assert.deepEqual(trace.commands.map(tokens => tokens.map(token => token.text)), row.trace.commands);
  });
  single('chains', 'managed binds, conflicts and the Windows export', () => {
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
