import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
import {setTimeout as wait} from 'node:timers/promises';
import {test} from 'node:test';
import {browser} from './configs_files.mjs';
import {core, resource, text} from './core_cases.mjs';

const lib = name => import(new URL('../../src/web/launcher/src/lib/' + name + '.ts', import.meta.url));
const settings = await lib('configs-settings');
const binds = await lib('configs-binds');
const keyboard = await lib('configs-keyboard');
const {KeyboardStore} = await lib('configs-keyboard-store');
const {listenForKeys} = await lib('configs-capture');
const check = await lib('configs-check');
const {fileName} = await lib('configs-save');
const {ProfileFiles} = await lib('configs-files');
const {Configs} = await lib('configs');
const {ConfigBindings} = await core('bindings');
const {settingSpec} = await core('config-values');
const {ConfigCatalog} = await core('config-catalog');
const {ConfigDocument} = await core('config-document');
const {ConfigRules} = await core('config-rules');
const {applyFixes} = await core('checker');

const catalog = new ConfigCatalog(resource('ConfigCatalog'));
const bindRules = {catalog, gameKeys: new Map()};
const rules = new ConfigRules(resource('ConfigRulesets'));
const data = {catalog, rules};
const words = bytes => new TextDecoder().decode(bytes);

async function loadout(content = '') {
  const configs = new Configs(new ProfileFiles(browser().env), 'cod2x');
  await configs.open(null, catalog);
  await configs.create('Main');
  if (content) await configs.edit('Filled', () => ({document: new ConfigDocument(text(content), 'cod2x')}));
  return configs;
}
const save = (configs, {summary, editor}) => configs.edit(summary, editor);
const content = configs => words(configs.state.current.document.bytes);
const slot = (action, place = 'primary') => ({kind: 'slot', action, slot: place});

test('the picture sizes are the ones the game knows', () => {
  const source = readFileSync(new URL('../../src/PC/gfx_d3d/r_dvars.c', import.meta.url), 'utf8');
  const list = /s_displayModeNames\[\] = \{([\s\S]*?)\n\};/.exec(source)[1];
  assert.deepEqual([...settings.pictureSizes], [...list.matchAll(/"([^"]+)"/g)].map(([, size]) => size));
});

const specs = catalog.data.settings.flatMap(setting => settingSpec(setting, 'cod2x') ?? []);
const spec = name => specs.find(({setting}) => setting.name === name);

test('a typed number is saved as the game reads it, or refused', () => {
  const speed = spec('sensitivity');
  assert.equal(settings.numberText(speed, ' 2,6 '), '2.6');
  for (const bad of ['', 'fast', '1e9', '-5', '999999']) assert.equal(settings.numberText(speed, bad), null, bad);
  assert.equal(settings.wordText('say "x"'), null);
  assert.equal(settings.wordText('two\nlines'), null);
  assert.equal(settings.wordText('plain'), 'plain');
});

test('the picture switch is an optional, reversible change to just three effects', async () => {
  const before = 'seta r_Glow "1"\r\nseta r_distortion "1"\r\nseta r_mode "1600x900"\r\n// keep this\r\n';
  const configs = await loadout(before);
  const choice = () => settings.pictureEffects(configs.state.current);
  const steps = configs.state.history.length;
  assert.deepEqual(choice(), {on:true, mixed:false, locked:false});
  assert.equal(content(configs), before);
  await save(configs, settings.setPictureEffects(false));
  assert.equal(choice().on, false);
  for (const name of ['r_glow','r_distortion','r_zfeather'])
    assert.equal(configs.state.current.document.effectiveSetting(name), '0');
  assert.match(content(configs), /r_mode "1600x900"\r\n\/\/ keep this/);
  await save(configs, settings.setPictureEffects(false));
  assert.equal(configs.state.history.length, steps + 1);
  await save(configs, settings.setPictureEffects(true));
  for (const name of ['r_glow','r_distortion','r_zfeather'])
    assert.equal(configs.state.current.document.effectiveSetting(name), '1');
  assert.equal(configs.state.history.length, steps + 2);
  await configs.undo();
  assert.equal(choice().on, false);
  await configs.undo();
  assert.equal(content(configs), before);

  await save(configs, settings.setLock(spec('r_zFeather'), true));
  assert.equal(choice().locked, true);
  const locked = configs.state.history.length;
  await save(configs, settings.setPictureEffects(false));
  assert.equal(content(configs), before);
  assert.equal(configs.state.history.length, locked);
  await save(configs, settings.setSetting(spec('r_zFeather'), '0'));
  assert.deepEqual(choice(), {on:true, mixed:true, locked:true});
  await save(configs, settings.setLock(spec('r_zFeather'), false));
  assert.deepEqual(choice(), {on:true, mixed:true, locked:false});
  await save(configs, settings.setPictureEffects(false));
  assert.equal(choice().on, false);
});

test('a setting is changed, locked, noted and reset, each as its own step', async () => {
  const configs = await loadout();
  const speed = spec('sensitivity');
  const state = () => settings.settingState(speed, configs.state.current);
  await save(configs, settings.setSetting(speed, '2.6'));
  await save(configs, settings.setLock(speed, true));
  await save(configs, settings.setNote(speed, 'for the small mouse'));
  assert.equal(configs.state.failure, null);
  assert.equal(state().locked, true);
  assert.match(content(configs), /sensitivity "2\.6"/);
  assert.equal(configs.state.history.length, 4);
  await configs.undo();
  await configs.undo();
  assert.equal(state().locked, false);
  await save(configs, settings.setDpi(800));
  assert.equal(configs.state.current.metadata.dpi, 800);
});

test('the raw mouse switch says and does the same in both versions', async () => {
  const raw = spec('in_rawmouse');
  for (const [dialect, before, shown, turned, after] of [
    ['cod2x', '', '1', '0', 'seta in_rawmouse "0"'],
    ['cod2x', 'seta in_rawmouse "1"\nseta m_rinput "0"\n', '0', '1', 'seta in_rawmouse "1"\nseta m_rinput "1"'],
    ['cod2x', 'seta m_rinput "0"\n', '0', '1', 'seta m_rinput "1"\nseta in_rawmouse "1"'],
    ['cod2x', 'seta in_rawmouse "0"\nseta m_rinput "0"\n', '0', '1', 'seta in_rawmouse "1"\nseta m_rinput "1"'],
    ['cod2x', 'seta in_rawmouse "1"\nseta m_rinput "2"\n', '1', '0', 'seta in_rawmouse "0"\nseta m_rinput "2"'],
    ['cod2x', 'seta in_rawmouse "0"\nseta m_rinput "2"\n', '0', '1', 'seta in_rawmouse "1"\nseta m_rinput "2"'],
    ['stock', 'seta in_rawmouse "1"\nseta m_rinput "0"\n', '1', '0', 'seta in_rawmouse "0"\nseta m_rinput "0"'],
    // The same loadout may be played in CoD2x next.
    ['stock', 'seta in_rawmouse "0"\nseta m_rinput "0"\n', '0', '1', 'seta in_rawmouse "1"\nseta m_rinput "1"'],
    // The Windows spelling, which the game takes over its own when a file has it.
    ['cod2x', 'seta in_rawmouse "1"\nseta m_rawinput "0"\nseta m_rinput "1"\n', '0', '1', 'seta in_rawmouse "1"\nseta m_rawinput "1"\nseta m_rinput "1"'],
    ['stock', 'seta in_rawmouse "0"\nseta m_rawinput "1"\n', '1', '0', 'seta in_rawmouse "0"\nseta m_rawinput "0"'],
  ]) {
    const read = {document: new ConfigDocument(text(before), dialect), metadata: {locks: [], notes: new Map()}};
    assert.equal(settings.settingState(raw, read).value, shown, `${dialect} ${before}`);
    const next = settings.setSetting(raw, turned).editor(read).document;
    assert.equal(words(next.bytes).trim(), after, `${dialect} ${before}`);
    assert.equal(settings.settingState(raw, {...read, document: next}).value, turned);
    assert.equal(settings.setSetting(raw, turned).editor({...read, document: next}), null, 'nothing left to change');
  }
});

test('rules say what they limit and what fits', () => {
  const book = data.rules.data.rulesets.filter(({mode}) => mode === 'cod2x').map(({id}) => new settings.RuleBook(rules, catalog, 'cod2x', id));
  let broken = 0;
  for (const one of book) for (const known of specs) {
    const view = one.view(known, known.setting.name === 'com_maxfps' ? '1000' : null);
    if (!view?.issue) continue;
    broken++;
    assert.doesNotMatch(view.issue, /com_maxfps/, 'the page uses the title of the setting');
    assert.equal(view.tone, 'negative');
  }
  assert.ok(broken > 0, 'some rules limit the frame cap');
});

test('a key goes to an action, and a key in use asks first', async () => {
  const configs = await loadout('bind f "+smoke"\n');
  const {current} = configs.state;
  const free = binds.changeKey(current, bindRules, slot('+forward'), 119);
  assert.equal(free.conflict, null);
  await save(configs, free);
  assert.match(content(configs), /bind w "\+forward"/);

  const taken = binds.changeKey(configs.state.current, bindRules, slot('+activate'), 102);
  assert.equal(taken.conflict.text, '+smoke');
  await save(configs, taken);
  assert.match(content(configs), /bind f "\+activate"/);
  assert.doesNotMatch(content(configs), /smoke/);
  assert.equal(configs.state.failure, null);

  await configs.undo();
  assert.equal(taken.canShare, false, 'the game would never let go of the second held action');
  await save(configs, binds.changeKey(configs.state.current, bindRules, slot('+activate'), 102, true));
  assert.match(content(configs), /bind f "\+activate"/);
});

test('actions done at once can share a key', async () => {
  const configs = await loadout('bind f "weapnext"\n');
  const change = binds.changeKey(configs.state.current, bindRules, slot('gocrouch'), 102, true);
  assert.equal(change.canShare, true);
  await save(configs, change);
  assert.match(content(configs), /bind f "weapnext; gocrouch"/);
  const both = new ConfigBindings(configs.state.current.document, catalog);
  assert.deepEqual(binds.sharedKeys(both, 'weapnext'), [102]);
  assert.deepEqual(binds.sharedKeys(both, 'gocrouch'), [102]);
  assert.deepEqual(binds.otherEntries(both, '', true).map(({key}) => key), [102], 'a key with two actions is listed with the others');
  assert.equal(binds.changeKey(configs.state.current, bindRules, slot('+attack'), 102).canShare, false);
});

test('two quick changes both stay', async () => {
  const configs = await loadout();
  const first = save(configs, binds.changeKey(configs.state.current, bindRules, slot('+forward'), 119));
  const second = save(configs, binds.changeKey(configs.state.current, bindRules, slot('+back'), 115));
  await Promise.all([first, second]);
  await configs.settled();
  assert.equal(configs.state.failure, null);
  assert.match(content(configs), /bind w "\+forward"/);
  assert.match(content(configs), /bind s "\+back"/);
});

test('keys move, clear and take an action', async () => {
  const configs = await loadout('bind x "say hello"\n');
  await save(configs, binds.changeKey(configs.state.current, bindRules, {kind: 'move', key: 120}, 122));
  assert.match(content(configs), /bind z "say hello"/);
  assert.equal(new ConfigBindings(configs.state.current.document, catalog).entry(120), null);
  await save(configs, binds.changeKey(configs.state.current, bindRules, {kind: 'move', key: 122}, null));
  assert.equal(new ConfigBindings(configs.state.current.document, catalog).entry(122), null);
  await save(configs, binds.giveAction(bindRules, 206, 'weapnext'));
  assert.match(content(configs), /bind mwheelup "weapnext"/i);
});

test('keys are called what the player reads on them', () => {
  assert.equal(binds.keyName(119, true), 'W');
  assert.equal(binds.keyName(158, true), 'Option');
  assert.equal(binds.keyName(158, false), 'Alt');
  assert.equal(binds.keyName(127, true), 'Delete');
  assert.equal(binds.keyName(127, false), 'Backspace');
  assert.equal(binds.keyName(200, true), 'Mouse 1');
  assert.equal(binds.keyName(205, true), 'Wheel down');
  assert.equal(binds.keyName(167, true), 'F1');
  assert.match(binds.refusal(96, true), /console/);
  assert.match(binds.refusal(150, true), /Command/);
  assert.match(binds.refusal(null, true), /can’t hear/);
  assert.equal(binds.refusal(119, true), null);
});

const event = (type, fields = {}) => Object.assign(new Event(type, {cancelable: true, bubbles: true}), fields);
const press = (code, keyCode, key) => event('keydown', {code, keyCode, key, location: 0, repeat: false});

test('a pressed key is heard once and reaches nothing else', () => {
  const target = new EventTarget();
  const heard = [];
  let ended = 0;
  listenForKeys(target, ({key}) => { heard.push(key); return true; }, () => ended++);
  const others = [];
  for (const type of ['keydown', 'keyup', 'click']) target.addEventListener(type, () => others.push(type));
  const down = press('KeyW', 87, 'w');
  target.dispatchEvent(down);
  assert.equal(down.defaultPrevented, true);
  target.dispatchEvent(event('keyup'));
  assert.deepEqual([heard, others, ended], [[119], [], 0]);
  target.dispatchEvent(press('KeyS', 83, 's'));
  target.dispatchEvent(event('keyup'));
  target.dispatchEvent(event('click'));
  assert.deepEqual([heard, others], [[119], ['keydown', 'keyup', 'click']], 'after the release the page has its keys back');
});

test('mouse buttons and the wheel are heard, and their click does nothing', async () => {
  const target = new EventTarget();
  const heard = [];
  const others = [];
  const listen = () => listenForKeys(target, ({key}) => { heard.push(key); return true; }, () => {});
  listen();
  target.addEventListener('click', () => others.push('click'));
  const pointer = event('pointerdown', {button: 2});
  target.dispatchEvent(pointer);
  assert.equal(pointer.defaultPrevented, false, 'a browser sends no mouse event after a refused pointer event');
  for (const type of ['mousedown', 'pointerup', 'mouseup', 'click']) target.dispatchEvent(event(type, {button: 2}));
  await wait(120);
  target.dispatchEvent(event('click', {button: 0}));
  listen();
  target.dispatchEvent(event('wheel', {deltaY: -4}));
  assert.deepEqual([heard, others], [[201, 206], ['click']]);
  await wait(500);
});

test('Escape and a lost window end the wait', () => {
  for (const make of [() => press('Escape', 27, 'Escape'), () => event('blur')]) {
    const target = new EventTarget();
    let ended = 0;
    listenForKeys(target, () => assert.fail('nothing was pressed'), () => ended++);
    target.dispatchEvent(make());
    target.dispatchEvent(event('keyup'));
    assert.equal(ended, 1);
  }
});

const board = {shape: 'ansi', size: '75', layout: 'ABC', mac: true, pressed: {}};

test('every row of every keyboard is as wide as its board', () => {
  const widths = {full: 88, tkl: 71, 75: 58, 65: 58, 60: 58};
  for (const shape of keyboard.shapes) for (const size of keyboard.sizes) for (const mac of [true, false]) {
    const rows = keyboard.keyboardRows({...board, shape, size, mac});
    const tall = new Set(rows.flatMap(({caps}, row) => caps.flat().some(cap => cap.shape === 'return' || cap.shape === 'tall') ? [row + 1] : []));
    rows.forEach((row, index) => {
      const width = keyboard.rowWidth(row);
      if (tall.has(index)) assert.ok(width <= widths[size] && width >= widths[size] - 4, `${shape} ${size} row ${index} is ${width}`);
      else assert.equal(width, widths[size], `${shape} ${size} row ${index}`);
    });
    const codes = rows.flatMap(({caps}) => caps.flat().map(({code}) => code));
    assert.equal(new Set(codes).size, codes.length, `${shape} ${size} names a key twice`);
  }
});

test('a drawing knows other layouts and learns from pressed keys', () => {
  const find = (drawn, code) => keyboard.keyboardRows(drawn).flatMap(({caps}) => caps.flat()).find(cap => cap.code === code);
  assert.deepEqual([find(board, 'KeyW').key, find(board, 'MetaLeft').key, find(board, 'Fn').key], [119, null, null]);
  const french = {...board, shape: 'iso', layout: 'French'};
  assert.deepEqual([find(french, 'KeyQ').label, find(french, 'KeyQ').key], ['A', 97]);
  assert.equal(find(french, 'Quote').unsure, true);
  const seen = keyboard.withPress(french, 'Quote', 249, 'Ù');
  assert.deepEqual([find(seen, 'Quote').unsure, find(seen, 'Quote').key], [false, 249]);
  assert.equal(keyboard.withPress(board, 'IntlBackslash', null, null).shape, 'iso');
  assert.equal(keyboard.withPress(board, 'IntlRo', null, null).shape, 'jis');
});

test('the keyboard is guessed, kept, and read back with care', async () => {
  assert.equal(keyboard.guessKeyboard(null, 'de-DE', true).layout, 'German');
  assert.deepEqual([keyboard.guessKeyboard(null, 'en-US', false).shape, keyboard.guessKeyboard(null, 'en-US', false).size], ['ansi', 'full']);
  assert.equal(keyboard.guessKeyboard(new Map([['KeyQ', 'a']]), 'en-US', true).layout, 'French');
  const kept = keyboard.withPress(board, 'KeyQ', 97, 'A');
  assert.deepEqual(keyboard.readKeyboard(JSON.stringify(kept)), kept);
  for (const bad of [null, '', '{', '[]', '{"shape":"round"}']) assert.equal(keyboard.readKeyboard(bad), null);
  assert.deepEqual(keyboard.readKeyboard(JSON.stringify({...board, pressed: {'<b>': {key: 1}, KeyA: {key: 900, label: 'long text'}}})).pressed, {KeyA: {key: null, label: 'lo'}});

  const saved = new Map();
  const env = {
    localStorage: {getItem: name => saved.get(name) ?? null, setItem: (name, value) => saved.set(name, value)},
    navigator: {language: 'en-US', userAgent: 'Mac', keyboard: {getLayoutMap: async () => new Map([['KeyY', 'z'], ['KeyQ', 'q']])}},
    GameLaunch: {scope: 'cod2:/:'},
  };
  const store = new KeyboardStore(env);
  await store.ask();
  assert.equal(store.state.layout, 'German');
  store.set({...store.state, layout: 'British'});
  assert.deepEqual([...saved.keys()], ['cod2:/:keyboard']);
  const next = new KeyboardStore(env);
  await next.ask();
  assert.equal(next.state.layout, 'British', 'the choice of the player stays');
});

test('a checked config is fixed on a copy and steps back', () => {
  const checker = new check.Checker(data, 'cod2x');
  checker.check('scrim.cfg', 'file', text('seta cg_fov "90"\nseta m_pitch "0.022"\nseta m_pitch "0.022"\n'));
  assert.equal(checker.problem, null);
  const [first, second] = checker.state.report.findings;
  assert.equal(check.summaryOf(checker.state.report.findings), '2 won’t do what they say.');
  checker.fix([first.id]);
  checker.fix([second.id]);
  assert.equal(check.fixedIds(checker.state).size, 2);
  assert.equal(words(applyFixes(checker.state.report, check.fixedIds(checker.state))).trim(), 'seta m_pitch "0.022"');
  assert.match(words(checker.state.bytes), /cg_fov/);
  checker.undo();
  assert.deepEqual([...check.fixedIds(checker.state)], [first.id]);
  checker.choose('stock');
  assert.equal(checker.state.dialect, 'stock');
  assert.equal(check.fixedIds(checker.state).size, 0, 'other rules start afresh');
  checker.close();
  assert.equal(checker.state, null);
});

test('what is no config is refused with a reason', async () => {
  const checker = new check.Checker(data, 'cod2x');
  checker.checkText('  \n');
  assert.match(checker.problem, /no text/);
  checker.check('picture.cfg', 'file', Uint8Array.of(0x89, 0x50, 0, 0, 1));
  assert.notEqual(checker.problem, null);
  assert.equal(checker.state, null);
  await checker.checkFile({name: 'big.cfg', size: 10_000_000, arrayBuffer: () => assert.fail('a file this big is not read')});
  assert.notEqual(checker.problem, null);
  checker.checkText('seta sensitivity "3"');
  assert.equal(checker.problem, null);
  assert.equal(checker.state.name, 'Pasted config');
});

test('a saved file has a name every system takes', () => {
  assert.equal(fileName('scrim.cfg', '.cfg'), 'scrim.cfg');
  assert.equal(fileName('../a:b/c', '.cfg'), '_a_b_c.cfg');
  assert.equal(fileName('..', '.cfg'), 'config.cfg');
});

async function twoTabs() {
  const page = browser();
  const tabs = [0,1].map(() => new Configs(new ProfileFiles(page.env), 'cod2x'));
  await tabs[0].open(null);
  await tabs[0].create('Main');
  await save(tabs[0], settings.setSetting(spec('sensitivity'), '2'));
  await tabs[1].open('Main');
  return tabs;
}

for (const first of [0,1]) {
  test('a refused text draft cannot overwrite a refreshed loadout, first writer tab ' + first, async () => {
    const tabs = await twoTabs();
    const writer = tabs[first], stale = tabs[1-first];
    const base = stale.state.current.document;
    const draft = base.setSetting('sensitivity','4');
    const change = settings.setText(draft,base,'Main');
    await save(writer,settings.setSetting(spec('m_pitch'),'0.03'));
    assert.equal(await save(stale,change),null,'first attempt refused on disk');
    const refresh = stale.refresh();
    const retry = save(stale,change);
    await refresh;
    assert.equal(await retry,null,'refresh ahead of a queued retry');
    assert.equal(await save(stale,change),null,'blur or unmount after refresh');
    await writer.refresh();
    assert.equal(content(writer),content(stale));
    assert.match(content(writer),/m_pitch "0.03"/);
    const replace = settings.setText(draft,stale.state.current.document,'Main');
    await save(writer,settings.setSetting(spec('m_pitch'),'0.04'));
    assert.equal(await save(stale,replace),null,'replace is only for the version shown');
    await stale.refresh();
    assert.equal(await save(stale,settings.setText(draft,stale.state.current.document,'Main')),undefined);
    await writer.refresh();
    assert.equal(content(writer),words(draft.bytes));
  });
}

test('retries of individual settings, notes and binds keep the other tab’s changes', async () => {
  for (const kind of ['setting','note','binding']) {
    const [left,right] = await twoTabs();
    const speed = spec('sensitivity'), pitch = spec('m_pitch');
    const change = {
      setting:settings.setSetting(speed,'3'),
      note:settings.setNote(speed,'my note'),
      binding:binds.changeKey(left.state.current,bindRules,slot('+forward'),119),
    }[kind];
    await save(right,settings.setSetting(pitch,'0.04'));
    await save(right,settings.setNote(pitch,'other note'));
    await save(right,binds.changeKey(right.state.current,bindRules,slot('+back'),115));
    assert.equal(await save(left,change),null);
    await left.refresh();
    assert.equal(await save(left,change),undefined);
    await right.refresh();
    assert.match(content(right),/m_pitch "0.04"/);
    assert.match(content(right),/bind s "\+back"/);
    assert.equal(settings.settingState(pitch,right.state.current).note,'other note');
    if (kind==='binding') assert.match(content(right),/bind w "\+forward"/);
    if (kind==='note') assert.equal(settings.settingState(speed,right.state.current).note,'my note');
    if (kind==='setting') assert.match(content(right),/sensitivity "3"/);
  }
});
