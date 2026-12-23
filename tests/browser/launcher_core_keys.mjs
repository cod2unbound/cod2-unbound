import assert from 'node:assert/strict';
import {existsSync, readFileSync} from 'node:fs';
import {check, core, repository} from './core_cases.mjs';

// A key set in Configs has to be the key the game hears. The game's table is read from its own sources, SDL's from the
// port that the browser build uses when SDL2_SOURCE names its folder.
const {keyFromEvent} = await core('page-keys');
const {keyFromSdl} = await core('bindings');
const read = path => readFileSync(new URL(path, repository), 'utf8');
const input = read('src/unix/linux_input.c');
const scancodes = new Map([...read('src/win32/sdl2/include/SDL2/SDL_scancode.h').matchAll(/^ *(SDL_SCANCODE_\w+) = (\d+)/gm)]
  .map(([, name, value]) => [name, Number(value)]));
const literal = text => text === "'\\\\'" ? 92 : text === "'\\''" ? 39 : /^'.'$/.test(text) ? text.charCodeAt(1)
  : {"'\\r'": 13, "'\\b'": 8, "'\\t'": 9, "'\\x1B'": 27, "'\\x7F'": 127}[text];
const sdlSymbols = new Map([...read('src/win32/sdl2/include/SDL2/SDL_keycode.h')
  .matchAll(/^ *(SDLK_\w+) = (?:('(?:\\'|.)+?')|SDL_SCANCODE_TO_KEYCODE\((\w+)\))(?:,|$)/gm)]
  .map(([, name, letter, scancode]) => [name, letter ? literal(letter) : (1 << 30) + scancodes.get(scancode)]));
const symbol = text => sdlSymbols.get(text) ?? literal(text);

const keyNames = new Map([...input.matchAll(/^#define (K_\w+) +(0x\w+)/gm)].map(([, name, value]) => [name, Number(value)]));
const translation = input.slice(input.indexOf('static int sdl_to_keynum(SDL_Keycode sym)\n{'), input.indexOf('static int sdl_event_keynum'));
const engineKeys = new Map([...translation.matchAll(/((?:case SDLK_\w+: *\s*)+)return ([^;]+);/g)].flatMap(([, labels, value]) => {
  const [, name, offset = '0'] = /^(K_\w+)(?: \+ (\d+))?$/.exec(value) ?? [];
  const key = name ? keyNames.get(name) + Number(offset) : value === "'`'" ? 96 : Number(value);
  return [...labels.matchAll(/SDLK_\w+/g)].map(([label]) => [sdlSymbols.get(label), key]);
}));
const heard = value => engineKeys.get(value) ?? (value >= 32 && value < 127 ? value : null);
const press = (keyCode, code = 'Anything', location = 0) => keyFromEvent({code, keyCode, location});

check('The page translates SDL keys as the game does', () => {
  assert.ok(sdlSymbols.size > 200);
  assert.equal(engineKeys.size, translation.match(/case SDLK_/g).length);
  assert.ok([...sdlSymbols.values(), ...engineKeys.values()].every(Number.isInteger));
  for (const [name, value] of sdlSymbols) assert.equal(keyFromSdl(value), heard(value), name);
});
check('The page and the game agree on the numbers of the keys', () => {
  const seam = read('src/web/seams/linux_input/01.inc');
  const table = seam.slice(seam.indexOf('symbols[256] = {'), seam.indexOf('memset(movement'));
  const entries = [...table.matchAll(/\[(\d+)\] = (SDLK_\w+|'\\?.')/g)].filter(([, code]) => code !== '255');
  assert.equal(entries.length, 42);
  for (const [, keyCode, name] of entries) assert.equal(press(Number(keyCode)), heard(symbol(name)), name);
  assert.equal(press(87), 119);
  assert.equal(press(103), press(55, 'Numpad7', 3));
  assert.equal(press(13, 'NumpadEnter', 3), heard(sdlSymbols.get('SDLK_KP_ENTER')));
  assert.equal(press(0, ''), null);
});

const source = process.env.SDL2_SOURCE;
check('The page has the table of the SDL that the browser build uses', {skip: !(source && existsSync(source)) && 'SDL2_SOURCE is not set'}, () => {
  const events = readFileSync(source + '/src/video/emscripten/SDL_emscriptenevents.c', 'utf8');
  const keyboard = readFileSync(source + '/src/events/SDL_keyboard.c', 'utf8');
  const part = (text, start, end) => text.slice(text.indexOf(start), text.indexOf(end, text.indexOf(start)));
  const numbers = [...part(events, 'emscripten_keycode_table[] = {', '};').matchAll(/\/\* +(\d+) \*\/ (SDLK_\w+)/g)]
    .map(([, keyCode, name]) => [Number(keyCode), name === 'SDLK_UNKNOWN' ? 0 : sdlSymbols.get(name)]);
  assert.equal(numbers.length, 223);
  const mapping = part(events, 'static SDL_Keycode Emscripten_MapKeyCode', 'return keycode;');
  const onKeypad = new Map([...mapping.slice(mapping.indexOf('LOCATION_NUMPAD')).matchAll(/((?:case SDLK_\w+:\s*)+)keycode = (SDLK_\w+)/g)]
    .flatMap(([, labels, name]) => [...labels.matchAll(/SDLK_\w+/g)].map(([label]) => [sdlSymbols.get(label), sdlSymbols.get(name)])));
  assert.equal(onKeypad.size, 21);
  const keymap = new Map([...part(keyboard, 'SDL_default_keymap[SDL_NUM_SCANCODES] = {', '};').matchAll(/\/\* (\d+) \*\/ ('(?:\\.|[^'\\])+'|\w+)/g)]
    .map(([, scancode, name]) => [Number(scancode), symbol(name) ?? 0]));
  const places = [...part(events, 'emscripten_scancode_table[] = {', '};').matchAll(/"(\w+)" +\*\/ (SDL_SCANCODE_\w+)/g)]
    .map(([, code, name]) => [code, scancodes.get(name) ?? 0]);
  assert.ok(places.length > 90);
  for (const [keyCode, value] of numbers) {
    if (value === 0) continue;
    assert.equal(press(keyCode), heard(value), `number ${keyCode}`);
    assert.equal(press(keyCode, 'Anything', 2), heard(value), `number ${keyCode} on the right`);
    assert.equal(press(keyCode, 'Anything', 3), heard(onKeypad.get(value) ?? value), `number ${keyCode} on the keypad`);
  }
  for (const keyCode of [0, 224, 229, 255, ...numbers.filter(([, value]) => value === 0).map(([number]) => number)])
    for (const [code, place] of places) assert.equal(press(keyCode, code), heard(keymap.get(place) ?? 0), `${code} without a number`);
});
