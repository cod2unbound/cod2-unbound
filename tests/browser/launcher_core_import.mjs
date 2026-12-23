import assert from 'node:assert/strict';
import {base64, bytes, cases, check, core, fixture, resource, text} from './core_cases.mjs';
import {MemoryFiles} from './core_files.mjs';

const {ConfigDocument} = await core('config-document');
const {ConfigCatalog} = await core('config-catalog');
const {catalogNames} = await core('config-script');
const {reviewImport} = await core('import-safety');
const {cleanConfig} = await core('config-clean');
const {ConfigImportSession} = await core('import-session');
const {encodeMetadata, newMetadata} = await core('profile');
const {ConfigProfileStore} = await core('profile-store');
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

// import-session.json
{
  fixture('import-session');
  const sessionNames = smallCatalog({
    sensitivity: {archived: true}, name: {archived: true}, r_mode: {archived: true}, r_fullscreen: {archived: true},
  }, ['+attack', '+forward']);
  const session = (input, sourcePlatform) => new ConfigImportSession({
    source: {kind: 'paste'}, entryPath: 'config.cfg', files: [{path: 'config.cfg', document: new ConfigDocument(text(input), 'cod2x')}], unresolved: [],
  }, 'cod2x', sessionNames, 'Imported', {sourcePlatform});
  const loadout = (input, locks = []) => {
    const metadata = newMetadata('Main', {locks});
    const document = new ConfigDocument(text(input), 'cod2x');
    const version = {config: document.bytes, metadata: encodeMetadata(metadata), chain: null};
    return {kind: 'existing', read: {profile: {id: 'Main', displayName: 'Main', isActive: true}, document, metadata, version}};
  };
  // The page has its own words for what belongs to this device, so the Mac's sentences are matched by their beginning.
  const notes = {display: 'Resolution and display modes', launcher: 'This value belongs to this Mac', device: 'This Windows input', key: 'This key has no', commandKey: 'Command is a Mac key'};
  const noteKey = note => note && Object.keys(notes).find(key => note.startsWith(notes[key]));
  cases('import-session', 'cases', row => {
    const review = session(row.input, row.platform);
    if (row.prior !== null) review.setTarget(loadout(row.prior, row.locks));
    if (row.everything) review.setMode('everything');
    if (row.id === 'omitted-helper') review.select(review.rows[0].id, false);
    assert.deepEqual([...review.selected].sort(), row.selected);
    assert.deepEqual(review.rows.map(item => ({
      id: item.id, eligible: item.canSelect, old: item.oldValue, new: item.newValue, platformNote: item.platformNote, locks: item.lockedNames,
    })), row.rows.map(item => ({...item, platformNote: noteKey(item.platformNote)})));
    if (row.preview !== 'accepted') return assert.throws(() => review.preview(), {message: row.preview});
    const {document, metadata} = review.preview();
    assert.equal(base64(document.bytes), row.document);
    assert.deepEqual(Object.fromEntries(metadata.lastImportedValues), row.lastImportedValues);
  });

  check('an import is saved once, and a stopped one can be tried again', async () => {
    const files = new MemoryFiles();
    const store = new ConfigProfileStore(files, 'cod2x');
    const main = await store.create('Main', 'Main', new ConfigDocument(text('seta sensitivity 2\n'), 'cod2x'));
    const review = session('seta sensitivity 4\nseta password sample-secret\nexec absent.cfg\n');
    review.setTarget({kind: 'existing', read: main});
    files.failAt = 'main/players/Main/studio.json';
    await assert.rejects(review.apply(store));
    assert.equal(review.receipt, null);
    const pending = review.apply(store);
    assert.throws(() => review.setMode('everything'), {failure: 'applyInProgress'});
    const {entry} = await pending;
    await assert.rejects(review.apply(store), {failure: 'alreadyApplied'});
    assert.deepEqual((await store.history('Main')).filter(({source}) => source === 'import'), [entry]);
    assert.equal(Buffer.from(entry.after.config).toString(), 'seta sensitivity 2\n\nseta sensitivity 4\n');

    const added = session('seta sensitivity 9\n');
    const {profileId} = await added.apply(store);
    assert.equal((await store.read(profileId)).metadata.origin.kind, 'imported');
    await assert.rejects(session('seta sensitivity 9\n').apply(new ConfigProfileStore(files, 'stock')), {failure: 'invalidBundle'});
  });
}
