import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
import {test} from 'node:test';

// Server addresses and join links (src/web/launcher/src/core/server-address.ts) against the cases the Mac launcher
// writes for all the launchers. The number of cases comes from the files.
const root = new URL('../../', import.meta.url);
const folder = process.env.CORE_PARITY_FIXTURES
  ? new URL('file://' + process.env.CORE_PARITY_FIXTURES.replace(/\/?$/, '/'))
  : new URL('tests/launcher/fixtures/core-parity/', root);
const fixture = name => JSON.parse(readFileSync(new URL(name + '.json', folder), 'utf8'));
const {canonicalAddress, joinLink, parseServer, passwordProblem} =
  await import(new URL('src/web/launcher/src/core/server-address.ts', root));

// Where a page differs from the desktop, with its reason.
const zero = 'A port is a number in a page: the relay and the saved lists know one spelling of a server.';
const differs = new Map([
  ['cod2x://password%20%22%22%20%2Bconnect%20.a..-:00001', {address: '.a..-:1', reason: zero}],
]);

const {joinCode, readJoinCode, isPrivateAddress} = await import(new URL('src/web/launcher/src/core/join-code.ts', root));
const {addresses, joinCodes, joinTyped} = fixture('extras'), {links} = fixture('wire');
test(`the desktop's ${addresses.length} addresses`, async t => {
  assert(addresses.length > 0);
  for (const row of addresses) await t.test(JSON.stringify(row.input), () => {
    const read = parseServer(row.input);
    assert.equal(read?.address ?? null, row.address);
    assert.equal(read?.password || null, row.password);
    assert.equal(joinLink(row.input), row.link);
    assert.equal(passwordProblem(row.input), row.problem);
  });
});

test(`the desktop's ${links.length} links, ${differs.size} of them read differently on purpose`, async t => {
  assert(links.length > 0);
  const met = new Set();
  for (const row of links) await t.test(JSON.stringify(row.input), () => {
    const read = parseServer(row.input), other = differs.get(row.input);
    if (other) met.add(row.input);
    assert.equal(read?.address, other?.address ?? row.canonical, other?.reason);
    assert.equal(read?.password, row.password);
    if (read) assert.equal(read.link, true);
  });
  assert.deepEqual([...met], [...differs.keys()]);
});

test('one server has one spelling', () => {
  for (const text of ['Host.example:028960', ' host.example ', 'HOST.EXAMPLE:28960'])
    assert.equal(canonicalAddress(text), 'host.example:28960');
  for (const text of ['', 'host:', 'host:0', 'host:65536', 'host:-1', 'ho st', 'host/x', 'host:1:2']) assert.equal(canonicalAddress(text), null);
  assert.equal(parseServer('cod2x://connect%20%22host%20%22'), null);
});

test(`the desktop's ${joinCodes.length} join codes and ${joinTyped.length} typed ones`, async t => {
  assert(joinCodes.length > 0 && joinTyped.length > 0);
  for (const row of joinCodes) await t.test(JSON.stringify(row.address), () => {
    assert.equal(joinCode(row.address), row.code);
    assert.equal(isPrivateAddress(row.address), row.private);
  });
  for (const row of joinTyped) await t.test(JSON.stringify(row.input), () =>
    assert.deepEqual(readJoinCode(row.input), row.code ? {address: row.address ?? ''} : null));
});

test('every wrong character and every two swapped ones of a join code are caught', () => {
  const wrong = {address: ''};
  for (const {address} of joinCodes.filter(row => row.code)) {
    const code = joinCode(address).replaceAll('-', '');
    assert.equal(code.length, address.endsWith(':28960') ? 8 : 12);
    for (let place = 0; place < code.length; place++) {
      const [before, letter, next = '', after] = [code.slice(0, place), code[place], code[place + 1], code.slice(place + 2)];
      for (const other of '0123456789ABCDEFGHJKMNPQRSTVWXYZ') if (other !== letter) assert.deepEqual(readJoinCode(before + other + next + after), wrong);
      if (next && next !== letter) assert.deepEqual(readJoinCode(before + next + letter + after), wrong);
    }
  }
});
