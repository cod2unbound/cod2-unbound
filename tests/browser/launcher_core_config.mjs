import assert from 'node:assert/strict';
import {createHash} from 'node:crypto';
import {test} from 'node:test';
import {base64, bytes, cases, core, count, fixture, resource, single, span} from './core_cases.mjs';

const {ConfigDocument, tokenize, keyNumber, keySpelling} = await core('config-document');
const catalogRules = await core('config-catalog');
const settingsRules = await core('game-settings');
const {sha256} = await core('sha256');
const catalogData = resource('ConfigCatalog');
const catalog = new catalogRules.ConfigCatalog(catalogData);

test('the digest is SHA-256 at every padding length', () => {
  for (let length = 0; length < 200; length++) {
    const input = Uint8Array.from({length}, (_, index) => (index * 7 + length) & 255);
    assert.equal(base64(sha256(input)), createHash('sha256').update(input).digest('base64'));
  }
});

// config.json
{
  const {documents, tokenizations, edits, keys, catalogue} = fixture('config');
  const tokens = ({tokens, comments, failure}) => ({
    tokens: tokens.map(token => ({bytes: base64(token.value), closed: token.closed, kind: token.kind, span: span(token.span)})),
    comments: comments.map(span), failure,
  });
  cases('config', 'documents', documents, row => {
    const document = new ConfigDocument(bytes(row.bytes), row.dialect);
    assert.equal(base64(document.bytes), row.serialized);
    assert.equal(document.isCanonical, row.canonical);
    assert.deepEqual(document.commands.map(command => ({
      ...tokens(command), kind: command.kind, limited: command.splitAtLimit, separator: span(command.separator), span: span(command.span),
    })), row.commands);
    assert.deepEqual(document.diagnostics.map(({kind, span: at, discarded, failure}) =>
      ({kind, ...at && {span: span(at)}, ...discarded && {discarded: span(discarded)}, ...failure && {failure}})), row.diagnostics);
  });
  cases('config', 'tokens', tokenizations, ({bytes: input, dialect, limit, offset, id, ...expected}) =>
    assert.deepEqual(tokens(tokenize(bytes(input), dialect, limit, offset)), expected));
  cases('config', 'edits', edits, row => {
    const original = new ConfigDocument(bytes(row.input), row.dialect);
    const value = row.textInput ?? bytes(row.value);
    const binding = row.action.endsWith('Bind');
    let result = original, failure;
    try {
      result = row.action.startsWith('set') ? original[row.action](row.name, value) : original[row.action](row.name);
    } catch (error) {
      failure = error.failure;
    }
    assert.equal(failure, row.error);
    assert.equal(base64(original.bytes), row.input);
    assert.equal(base64(result.bytes), row.serialized);
    assert.equal(base64(binding ? result.effectiveBindBytes(row.name) : result.effectiveSettingBytes(row.name)), row.effective);
    assert.equal(binding ? result.effectiveBind(row.name) : result.effectiveSetting(row.name), row.effectiveText);
    assert.deepEqual(result.unresolvedCommands.map(command => span(command.span)), row.unresolved);
  });
  cases('config', 'keys', keys, row => {
    const folded = keyNumber(row.name);
    assert.deepEqual({name: row.name, folded, exact: keyNumber(row.name, false), spelling: folded === null ? null : keySpelling(folded)}, row);
  });

  single('config', 'the catalogue is the one the cases were written from', () => {
    assert.equal(catalog.data.settings.length, catalogue.settingCount);
    assert.equal(catalog.data.commands.length, catalogue.commandCount);
    assert.equal(catalog.data.schemaVersion, catalogue.schemaVersion);
    assert.equal(catalog.data.sourceRevision, catalogue.revision);
    assert.deepEqual(catalog.data.groups.map(group => group.id), catalogue.groups.map(group => group.id));
  });
  cases('config', 'catalogue groups', catalogue.groups, group => {
    const names = entries => entries.map(entry => entry.name);
    assert.equal(catalog.data.groups.find(({id}) => id === group.id).title, group.title);
    assert.deepEqual(names(catalog.settingsIn(group.id)), group.settings);
    assert.deepEqual(names(catalog.commandsIn(group.id)), group.commands);
    for (const [mode, guided] of Object.entries(group.guided)) assert.deepEqual(names(catalog.guidedSettings(group.id, mode)), guided);
  });
  const fact = value => value && Object.fromEntries(Object.entries(value).filter(([, item]) => item !== null));
  cases('config', 'catalogue settings', catalogue.settings, row => {
    const setting = catalog.setting(row.query);
    assert.equal(setting?.name, row.name);
    if (!setting) return;
    assert.deepEqual([setting.group, setting.title, setting.availability], [row.group, row.title, row.availability]);
    assert.equal(Object.keys(setting.variants).length, row.variants.length);
    for (const {mode, ...expected} of row.variants) {
      const variant = setting.variants[mode];
      assert.deepEqual({
        flags: variant.flags, type: catalogRules.settingType(variant), editable: catalogRules.isEditable(setting, mode),
        default: fact(catalogRules.settingDefault(variant)), minimum: fact(catalogRules.settingMinimum(variant)),
        maximum: fact(catalogRules.settingMaximum(variant)), enumValues: fact(catalogRules.settingEnumValues(variant)),
      }, expected);
    }
  });
  cases('config', 'catalogue commands', catalogue.commands, row => {
    const command = catalog.command(row.query);
    assert.equal(command?.name, row.name);
    if (!command) return;
    assert.equal(command.bindable, row.bindable);
    assert.deepEqual(['stock', 'cod2x'].filter(mode => command.variants[mode]), row.modes);
  });
  const damaged = {
    unknownSchema: data => ({...data, schemaVersion: 999}),
    missingGroups: data => ({...data, groups: []}),
    duplicateSetting: data => ({...data, settings: [...data.settings, {...data.settings[0], name: data.settings[0].name.toUpperCase()}]}),
  };
  cases('config', 'catalogue refusals', Object.entries(catalogue.rejected).map(([name, rejected]) => ({name, rejected})), row => {
    const load = () => new catalogRules.ConfigCatalog(damaged[row.name](catalogData));
    if (row.rejected) assert.throws(load);
    else load();
  });
}

// settings.json
{
  const data = fixture('settings');
  const settled = settings => ({...settings, dismissedWarnings: [...settings.dismissedWarnings].sort()});
  single('settings', 'a fresh install', () => assert.deepEqual(settled(settingsRules.defaultGameSettings), data.fresh));
  cases('settings', 'files', data.settings, row => {
    if (!row.decoded) return assert.throws(() => settingsRules.decodeGameSettings(row.json));
    const settings = settingsRules.decodeGameSettings(row.json);
    assert.deepEqual(settled(settings), row.decoded);
    assert.deepEqual(settled(settingsRules.resetGameSettings(settings)), row.reset);
    assert.equal(settingsRules.centimetresPer360(settings.dpi, settings.sensitivity), row.centimetres);
  });
  const isCod2x = fields => fields && ((fields.shortversion ?? '').startsWith('1.4') || fields.protocol === '120');
  cases('settings', 'joins', data.joins, row =>
    assert.equal(settingsRules.checkJoin(row.engine, isCod2x(row.fields), row.lookedUp), row.result));
  cases('settings', 'displays', data.displays, row => {
    const native = settingsRules.parseDisplaySize(row.native);
    const sizes = settingsRules.offeredDisplaySizes(native, row.modes.map(text => {
      const [width, height] = text.split('x').map(Number);
      return {width, height};
    }));
    const text = settingsRules.displaySizeText;
    assert.deepEqual(sizes.map(text), row.offered);
    assert.equal(text(settingsRules.initialDisplaySize(native)), row.initial);
    assert.equal(text(settingsRules.fittingDisplaySize('3024x1964', sizes)), row.fitting);
    assert.equal(text(settingsRules.fittingDisplaySize('wide', sizes)), row.invalid);
  });
  const updates = ['tags', 'versions', 'release', 'offers', 'checksums'].flatMap(name => data[name] ?? []);
  count('settings', 0, updates.length, 'of the app updater (release lists, versions, archives): a page has no installed app to update');
}
// studio.json
const {ConfigBindings, keyFromSdl} = await core('bindings');
{
  const {bindings, keyboard} = fixture('studio');
  cases('studio', 'bindings', bindings.map(row => ({...row, name: row.mode})), row => {
    const document = new ConfigDocument(bytes(row.input), row.mode);
    const binds = new ConfigBindings(document, catalog);
    assert.deepEqual(binds.entries.map(({key, text, action, hasReleaseTail}) =>
      ({key: keySpelling(key), binding: text, action, hasReleaseTail})), row.entries.map(({key, binding, action, hasReleaseTail}) =>
      ({key, binding, action, hasReleaseTail})));
    assert.deepEqual(binds.actions.map(({name, title, group}) => ({name, title, group})),
      row.actions.map(({name, title, group}) => ({name, title, group})));
  });
  cases('studio', 'keyboard', keyboard, row => assert.equal(keyFromSdl(row.sdl), row.number));
}
