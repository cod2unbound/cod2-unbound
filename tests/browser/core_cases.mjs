import {readFileSync} from 'node:fs';
import {after, test} from 'node:test';

// The launcher's rules in src/web/launcher/src/core against the cases the Mac launcher writes for all the launchers
// (tests/launcher/fixtures/core-parity). CORE_PARITY_FIXTURES names another folder with the same files.
export const repository = new URL('../../', import.meta.url);
const folder = process.env.CORE_PARITY_FIXTURES
  ? new URL('file://' + process.env.CORE_PARITY_FIXTURES.replace(/\/?$/, '/'))
  : new URL('tests/launcher/fixtures/core-parity/', repository);

export const core = name => import(new URL('src/web/launcher/src/core/' + name + '.ts', repository));
export const resource = name => JSON.parse(readFileSync(new URL('launcher/Resources/' + name + '.json', repository), 'utf8'));
const files = new Map();
export function fixture(name) {
  const data = JSON.parse(readFileSync(new URL(name + '.json', folder), 'utf8'));
  files.set(name, {data, ran: new Set(['swiftRevision']), leftOut: new Map()});
  return data;
}
export const bytes = text => new Uint8Array(Buffer.from(text, 'base64'));
export const text = value => new TextEncoder().encode(value);
export const base64 = value => value && Buffer.from(value).toString('base64');
export const span = value => value && [value.start, value.end];

// Runs every entry of one list of a file.
export function cases(file, key, run, name = row => row.id ?? row.name ?? row.query ?? row.setting) {
  const {data, ran} = files.get(file);
  ran.add(key);
  rows(`${file}: ${key}`, data[key], run, name);
}

// Runs one case that a file writes as an object, or as several entries next to each other.
export function record(file, keys, run) {
  for (const key of [keys].flat()) files.get(file).ran.add(key);
  test(`${file}: ${keys}`, run);
}

// Names the lists of a file that cannot hold in a page.
export function leaveOut(file, keys, reason) {
  const {data, leftOut} = files.get(file);
  for (const key of keys) if (key in data) leftOut.set(key, reason);
}

// Checks of our own, and the parts of a record. They are not in the count.
export function rows(title, list, run, name = row => row.id ?? row.name ?? row.query) {
  test(title, async t => {
    for (const [index, row] of list.entries()) await t.test(String(name(row) ?? index), () => run(row));
  });
}
export const check = test;

// The count comes from the file, not from the tests: an entry of a list is a case, and so is an object. An entry of
// the file that is neither run nor named above fails the test, so a newer file cannot bring cases that nobody sees.
after(() => {
  for (const [file, {data, ran, leftOut}] of files) {
    const size = key => Array.isArray(data[key]) ? data[key].length : typeof data[key] === 'object' ? 1 : 0;
    const sum = keys => keys.reduce((total, key) => total + size(key), 0);
    const keys = Object.keys(data);
    const reasons = Map.groupBy([...leftOut.keys()], key => leftOut.get(key));
    const named = [...reasons].map(([reason, list]) => `${sum(list)} (${list.join(', ')}): ${reason}`);
    console.log(`${file}: ${sum(keys.filter(key => ran.has(key)))} of ${sum(keys)} cases${named.length ? '; left out ' + named.join('; ') : ''}`);
    const missing = keys.filter(key => !ran.has(key) && !leftOut.has(key));
    if (missing.length === 0) continue;
    console.error(`${file}: nobody runs ${missing.join(', ')}`);
    process.exitCode = 1;
  }
});
