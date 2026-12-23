import assert from 'node:assert/strict';
import {base64, bytes, cases, check, core, fixture, resource, text} from './core_cases.mjs';

const {ConfigDocument} = await core('config-document');
const {ConfigCatalog} = await core('config-catalog');
const {catalogNames} = await core('config-script');
const {reviewImport} = await core('import-safety');
const {cleanConfig} = await core('config-clean');
const {importLevels} = await core('import-review');
const names = catalogNames(new ConfigCatalog(resource('ConfigCatalog')));

// The two small catalogues the review cases were written with.
const smallCatalog = (settings, bindable) => ({
  setting: name => settings[name] ?? null,
  command: name => bindable.includes(name) ? {bindable: true} : null,
});
const catalogs = {
  import: smallCatalog({
    sensitivity: {archived: true}, com_maxfps: {archived: true}, cg_fov: {cheatProtected: true}, r_fullbright: {cheatProtected: true},
    name: {archived: true}, cl_allowdownload: {archived: true}, foreign_fixture_setting: {inert: true},
    protected_foreign_fixture: {cheatProtected: true, inert: true},
  }, ['+attack', '-attack', '+forward', 'weapnext']),
  persistence: smallCatalog({motd: {archived: true}}, ['+attack']),
};

// import.json
{
  fixture('import');
  const place = location => ({file: location.file, start: location.span.start, end: location.span.end, context: location.context});
  const verdict = ({classification, reasons, details, location}) =>
    ({classification: importLevels.indexOf(classification), reasons, details, location: place(location)});
  cases('import', 'review', row => {
    const files = row.files.map(file => ({path: file.path, document: new ConfigDocument(bytes(file.bytes), row.dialect)}));
    const bundle = {source: {kind: 'paste'}, entryPath: row.entry, files, unresolved: []};
    const {candidates} = reviewImport(bundle, catalogs[row.catalog === 'import' ? 'import' : 'persistence']);
    assert.deepEqual(candidates.map(candidate => ({
      ...verdict(candidate), importable: candidate.importable, default: candidate.selectedByDefault,
      effects: candidate.effects.map(verdict),
      dependencies: candidate.dependencies.map(({kind, name, resolved, locations}) => ({kind, name, resolved, locations: locations.map(place)})),
    })), row.candidates);
  });
  const lines = left => left.map(line => ({start: line.span.start, end: line.span.end, text: base64(line.text), reasons: line.reasons, tokens: line.tokens}));
  cases('import', 'clean', row => {
    const result = cleanConfig(bytes(row.input), names);
    assert.deepEqual({
      ...result, bytes: base64(result.bytes), leftOut: lines(result.leftOut), shortened: lines(result.shortened),
      settings: Object.fromEntries(result.settings), reasons: Object.fromEntries(result.reasons), id: row.id, input: row.input,
    }, row);
  });
  check('a line left out does not keep its value in the cleaned settings', () => {
    const config = text('seta sensitivity 2\nseta sensitivity "https://example.invalid/a?token=sample-secret"\n');
    const result = cleanConfig(config, catalogs.import);
    assert.equal(result.settings.get('sensitivity'), '2');
    assert.ok(result.leftOut[0].reasons.includes('credential'));
  });
}
