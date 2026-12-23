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
export const fixture = name => JSON.parse(readFileSync(new URL(name + '.json', folder), 'utf8'));
export const bytes = text => new Uint8Array(Buffer.from(text, 'base64'));
export const text = value => new TextEncoder().encode(value);
export const base64 = value => value && Buffer.from(value).toString('base64');
export const span = value => value && [value.start, value.end];

// Every list of cases in a file is either run or named here with the reason. The count is printed at the end.
const counts = new Map();
export function count(file, ran, leftOut = 0, reason = '') {
  const entry = counts.get(file) ?? {ran: 0, leftOut: 0, reasons: []};
  entry.ran += ran;
  entry.leftOut += leftOut;
  if (leftOut) entry.reasons.push(`${leftOut} ${reason}`);
  counts.set(file, entry);
}

export function cases(file, name, rows, run) {
  test(`${file}: ${name}`, async t => {
    for (const [index, row] of rows.entries())
      await t.test(String(row.id ?? row.name ?? row.query ?? row.setting ?? index), () => run(row));
  });
  count(file, rows.length);
}

export function single(file, name, run) {
  test(`${file}: ${name}`, run);
  count(file, 1);
}

after(() => {
  for (const [file, {ran, leftOut, reasons}] of counts)
    console.log(`${file}: ${ran} of ${ran + leftOut} cases${reasons.length ? '; left out: ' + reasons.join('; ') : ''}`);
});
