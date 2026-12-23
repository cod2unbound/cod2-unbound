import assert from 'node:assert/strict';
import {base64, bytes, cases, core, fixture, resource} from './core_cases.mjs';

const {ConfigDocument, keySpelling} = await core('config-document');
const {ConfigBindings, keyFromSdl} = await core('bindings');
const {ConfigCatalog} = await core('config-catalog');
const {ConfigRules} = await core('config-rules');
const {ConfigCheckup} = await core('checkup');
const checker = await core('checker');
const {ServerConnection, checkReady} = await core('ready-check');
const {encodeMetadata, newMetadata} = await core('profile');
const catalog = new ConfigCatalog(resource('ConfigCatalog'));
const rules = new ConfigRules(resource('ConfigRulesets'));

function loadout(id, input, dialect, locks = []) {
  const metadata = newMetadata(id, {locks});
  const document = new ConfigDocument(input, dialect);
  return {
    profile: {id, displayName: id, isActive: true}, document, metadata,
    version: {config: document.bytes, metadata: encodeMetadata(metadata), chain: null},
  };
}

// studio.json
{
  fixture('studio');
  cases('studio', 'bindings', row => {
    const document = new ConfigDocument(bytes(row.input), row.mode);
    const binds = new ConfigBindings(document, catalog);
    assert.deepEqual(binds.entries.map(({key, text, action, hasReleaseTail}) =>
      ({key: keySpelling(key), binding: text, action, hasReleaseTail})), row.entries.map(({key, binding, action, hasReleaseTail}) =>
      ({key, binding, action, hasReleaseTail})));
    assert.deepEqual(binds.actions.map(({name, title, group}) => ({name, title, group})),
      row.actions.map(({name, title, group}) => ({name, title, group})));
  });
  cases('studio', 'keyboard', row => assert.equal(keyFromSdl(row.sdl), row.number));
}

cases('studio', 'rules', row => {
  const result = rules.evaluate(row.setting, row.value, [row.ruleset], row.mode);
  assert.deepEqual({status: result.status, reason: result.reason, owned: result.serverOwned, sources: result.sources.map(source => source.sourceURL)},
    {status: row.status, reason: row.reason, owned: row.owned, sources: row.sources});
});

fixture('checker');
cases('checker', 'cases', row => {
  const report = checker.checkConfig(bytes(row.input), row.cod2x ? 'cod2x' : 'stock', row.policy ?? null, catalog, rules);
  assert.equal(report.commands, row.commands);
  assert.deepEqual(report.lines.map(line => line.text), row.lines);
  assert.deepEqual(report.findings.map(({id, range, line, kind, title, detail, note, fix}) => ({
    id, end: range.end, line, kind: checker.checkSeverities.indexOf(kind), title, detail, note, fixLabel: fix?.label ?? null,
  })), row.findings);
  const ids = new Set(checker.fixableFindings(report).map(finding => finding.id));
  assert.equal(base64(checker.applyFixes(report, ids)), row.fixed);
  assert.deepEqual(checker.shownLines(report, ids).map(({text, note}) => ({text, note})), row.shown.map(({text, note}) => ({text, note})));
});

const checkup = new ConfigCheckup(catalog, rules, resource('ConfigOptimizer'));
fixture('checkup');
cases('checkup', 'cases', row => {
  const profile = loadout('Checkup', bytes(row.input), 'cod2x', row.locks);
  const options = {
    dialect: row.mode, dismissed: new Set(row.dismissed),
    measurements: {frameTimeP99: 8, mousePollingHz: -1, ping: 42, source: 'synthetic'},
  };
  const report = checkup.evaluate(profile, row.ids, row.tune, options);
  assert.equal(report.unresolvedScripts, row.unresolved);
  assert.deepEqual(report.limitations, row.limitations);
  assert.deepEqual(report.policy.map(({setting, status, reason}) => ({name: setting, status, reason})), row.policy);
  assert.deepEqual(report.suggestions.map(({id, area, title, why, notice, changes}) => ({
    id, area, title, why, notice, changes: changes.map(({setting, oldValue, newValue}) => ({name: setting, old: oldValue, new: newValue})),
  })), row.suggestions);
  assert.deepEqual(report.dials.map(({area, value, unit}) => ({area, value, unit})), row.dials);
  if (row.applied === null) return;
  const edit = checkup.prepare(report, new Set(report.suggestions.map(item => item.id)), profile);
  assert.equal(base64(edit.document.bytes), row.applied);
  const changed = {...profile, document: edit.document, version: {...profile.version, config: edit.document.bytes}};
  checkup.checkUndo(edit.changes, changed.version, changed, row.ids, row.mode);
  assert.throws(() => checkup.checkUndo(edit.changes, profile.version, changed, row.ids, row.mode), {failure: 'conflict'});
  assert.equal(base64(profile.version.config), row.undone);
});

const now = Date.UTC(2026, 11, 23);
fixture('ready');
cases('ready', 'cases', row => {
  const profile = loadout('Fixture', bytes(row.input), row.mode, row.locks);
  const server = {
    address: 'localhost', fields: row.fields, conflicts: row.conflicts, observedAt: row.age === null ? null : now - row.age * 1000,
  };
  const report = checkReady(server, profile, row.mode, catalog, rules, now, {requireFresh: row.requireFresh});
  assert.deepEqual({
    status: report.status, summary: report.summary, ids: report.rulesetIds, limitations: report.limitations,
    fixes: Object.fromEntries(report.fixes), facts: Object.fromEntries(report.facts),
    details: report.details.map(({setting, status, reason}) => ({setting, status, reason})),
  }, {
    status: row.status, summary: row.summary, ids: row.ids, limitations: row.limitations, fixes: row.fixes, facts: row.facts, details: row.details,
  });
  const connection = new ServerConnection();
  connection.select('LOCALHOST');
  if (report.fixes.size === 0) return assert.throws(() => connection.fix(report));
  connection.fix(report);
  assert.equal(connection.address, 'localhost:28960');
  assert.equal(connection.launch('localhost:28961', profile, report), null);
  assert.deepEqual(connection.launch('localhost', profile, report), report.fixes);
  const changed = {...profile, version: {...profile.version, config: Uint8Array.of(1)}};
  assert.throws(() => connection.launch('localhost', changed, report), {message: 'The server rules or loadout changed. Review this connection again.'});
  connection.select('localhost:28961');
  assert.equal(connection.overrides.size, 0);
});
