import assert from 'node:assert/strict';
import crypto from 'node:crypto';
import {readFileSync} from 'node:fs';
import net from 'node:net';
import {test} from 'node:test';
import zlib from 'node:zlib';

import {account, message, pack, publicBytes, seal, SteamStandIn, token, zip} from './steam_stand_in.mjs';
import {unpackLzma} from '../../src/web/launcher/src/core/lzma.ts';
import {qrCode} from '../../src/web/launcher/src/core/qr-code.ts';
import {aesKey, ChannelError, crc32, SteamChannel, steamPublicKey} from '../../src/web/launcher/src/core/steam-channel.ts';
import {newestLists, openPiece, readList, sha1} from '../../src/web/launcher/src/core/steam-content.ts';
import {steamParts, wantedFiles} from '../../src/web/launcher/src/core/steam-game.ts';
import {SteamSession} from '../../src/web/launcher/src/core/steam-session.ts';
import {WireError, WireMessage, WireWriter} from '../../src/web/launcher/src/core/steam-wire.ts';
import {unpackZstd} from '../../src/web/launcher/src/core/zstd.ts';

const files = {2631: {'CoD2MP_s.exe': crypto.randomBytes(3000)}, 2632: {'main/iw_00.iwd': crypto.randomBytes(90_000), 'main/empty.cfg': Buffer.alloc(0)}};

/** What the relay is to the page: it sees and could change every byte. `change` gets (way, bytes) and answers what goes on. */
function carrier(port, change = (_, bytes) => bytes) {
  const socket = net.connect(port, '127.0.0.1'), seen = [];
  const pipe = {received: null, closed: null, close: () => socket.end(), send(bytes) {
    seen.push(Buffer.from(bytes));
    socket.write(change('page', Buffer.from(bytes)));
  }};
  socket.on('data', bytes => { seen.push(bytes); pipe.received?.(new Uint8Array(change('steam', bytes))); });
  socket.on('close', () => pipe.closed?.()).on('error', () => {});
  return {pipe, seen: () => Buffer.concat(seen)};
}
async function until(check) {
  for (let tries = 0; !check(); tries++) {
    assert.ok(tries < 200, 'waited in vain');
    await new Promise(resolve => setTimeout(resolve, 10));
  }
}
async function standIn(t) {
  const steam = await new SteamStandIn(pack(files, 40_000)).start();
  t.after(() => steam.stop());
  return steam;
}
async function session(steam, relay = carrier(steam.port)) {
  const own = new SteamSession(await SteamChannel.open(relay.pipe, publicBytes), 2000);
  await own.start();
  return own;
}

test('whoever carries the connection learns nothing, and Steam got it all', async t => {
  const steam = await standIn(t), relay = carrier(steam.port), own = await session(steam, relay);
  const codes = [];
  const signedIn = own.signInByCode('A test', ({address}) => { codes.push(address); steam.phone = 'approve'; }, new AbortController().signal);
  await signedIn;
  const key = await own.depotKey(2630, 2632);
  assert.deepEqual(Buffer.from(key), steam.parts.get(2632).key);
  assert.equal(await own.signOut(), 'confirmed');
  assert.equal(await own.signOut(), 'confirmed');
  assert.deepEqual([codes, steam.revoked, steam.signedIn], [['https://s.team/q/1/1234567890123456789'], [token], 1]);
  await assert.rejects(own.depotKey(2630, 2632), /closed/);
  // The same search finds each of them in what Steam opened, so it would find them in the carrier's copy.
  const opened = Buffer.concat(steam.opened.map(([, , bytes]) => bytes));
  for (const secret of [account, token, codes[0], '1234567890123456789', 'A test', 'Authentication.', steam.parts.get(2632).key]) {
    assert.ok(opened.includes(secret), 'sent');
    assert.ok(!relay.seen().includes(secret), 'seen by the carrier');
  }
});

test('a carrier that changes, repeats or weakens something is found out', async t => {
  const steam = await standIn(t);
  await assert.rejects(SteamChannel.open(carrier(steam.port).pipe), ChannelError, 'a stand-in without Steam’s own key');
  // Without the challenge Steam's protocol would go on without checksums.
  const without = (way, bytes) => way === 'steam' && bytes.readUInt32LE(8) === 1303 ? Buffer.concat([Buffer.from([28, 0, 0, 0]), bytes.subarray(4, 36)]) : bytes;
  await assert.rejects(SteamChannel.open(carrier(steam.port, without).pipe, publicBytes), /didn’t offer/);
  let count = 0;
  const flipped = (way, bytes) => { if (way === 'steam' && ++count > 2) bytes[bytes.length - 20] ^= 1; return bytes; };
  const own = await session(steam, carrier(steam.port, flipped));
  await assert.rejects(own.signInByCode('A test', () => {}, new AbortController().signal));
  // An answer that is sent again belongs to no question, so nobody takes it.
  let last = null, repeats = 0;
  const repeated = (way, bytes) => { if (way !== 'steam') return bytes; const both = last && ++repeats ? Buffer.concat([last, bytes]) : bytes; last = bytes.length > 60 ? bytes : last; return both; };
  const other = await session(steam, carrier(steam.port, repeated));
  steam.phone = 'approve';
  await other.signInByCode('A test', () => {}, new AbortController().signal);
  assert.ok(repeats > 0 && other.signedIn);
  other.close();
});

test('no from the phone, no from Steam, and a stop while a code is shown', async t => {
  const steam = await standIn(t);
  let own = await session(steam);
  steam.phone = 'refuse';
  await assert.rejects(own.signInByCode('A test', () => {}, new AbortController().signal), {name: 'SteamRefusal', result: 9});
  assert.equal(await own.signOut(), 'none');
  own = await session(steam);
  Object.assign(steam, {phone: 'approve', owns: false});
  await own.signInByCode('A test', () => {}, new AbortController().signal);
  await assert.rejects(own.depotKey(2630, 2632), {name: 'SteamRefusal', result: 15});
  await assert.rejects(own.listCode(2630, 2632, 1n), {name: 'SteamRefusal'});
  assert.equal(await own.signOut(), 'confirmed');
  await until(() => steam.leftProperly === 1);
  Object.assign(steam, {phone: 'wait', revoked: []});
  own = await session(steam);
  const stop = new AbortController();
  await assert.rejects(own.signInByCode('A test', () => stop.abort(Error('enough')), stop.signal), /enough/);
  assert.equal(steam.signedIn, 1);
});

test('a list and its pieces open with the part’s key only, and each piece is checked', async t => {
  const steam = await standIn(t), part = steam.parts.get(2632), key = await aesKey(new Uint8Array(part.key));
  const read = (data = part.file, number = 2632, list = part.list, own = key) => readList(new Blob([data]), number, list, own);
  const [file, empty] = await read();
  assert.deepEqual([file.path, file.size, file.pieces.map(({offset, size}) => [offset, size])], ['main/iw_00.iwd', 90_000, [[0, 40_000], [40_000, 40_000], [80_000, 10_000]]]);
  assert.equal(empty.size, 0);
  const pieces = await Promise.all(file.pieces.map(piece => openPiece(part.pieces.get(piece.id), piece, key)));
  assert.deepEqual(Buffer.concat(pieces), files[2632]['main/iw_00.iwd']);
  await assert.rejects(read(part.file, 2633), /asked for/);
  await assert.rejects(read(part.file, 2632, part.list + 1n), /asked for/);
  const stranger = await aesKey(crypto.getRandomValues(new Uint8Array(32)));
  await assert.rejects(read(part.file, 2632, part.list, stranger));
  await assert.rejects(openPiece(part.pieces.get(file.pieces[0].id), file.pieces[0], stranger));
  await assert.rejects(openPiece(part.pieces.get(file.pieces[1].id), file.pieces[0], key), /asked for/);
  await assert.rejects(read(part.file.subarray(0, 200)), /can’t be opened/);
});

test('no name in a list leads out of the game’s folder', async () => {
  for (const path of ['../a.iwd', 'main/../../a', '/etc/a', 'C:/a', 'main//a', 'main/./a', 'a\nb', '...']) {
    const parts = pack({2632: {[path]: Buffer.from('x')}}), {file, list, key} = parts.get(2632);
    await assert.rejects(aesKey(new Uint8Array(key)).then(own => readList(new Blob([file]), 2632, list, own)), /outside/, path);
  }
});

test('the newest list of each part, in both forms Steam has used', () => {
  const text = '"appinfo"\n{\n "common" { "name" "A \\"game\\"" }\n "depots"\n {\n  "2631" { "manifests" { "public" "12" "beta" "9" } }\n' +
    '  "2632" { "manifests" { "public" { "gid" "18446744073709551615" "size" "5" } "beta" { "gid" "7" } } }\n  "branches" { "public" { "buildid" "3" } }\n }\n}\n';
  assert.deepEqual([...newestLists(text)], [[2631, 12n], [2632, 18446744073709551615n]]);
  assert.deepEqual([...newestLists('"depots" { "1" "2" }')], []);
});

test('the parts are the Mac launcher’s, and a later part’s file stands', t => {
  assert.deepEqual(steamParts('german'), [2631, 2632, 2633, 2636]);
  let source;
  // export-begin: app
  source = readFileSync(new URL('../../launcher/SteamDownload.swift', import.meta.url), 'utf8');
  // export-end
  if (source) {
    for (const [, language, depot] of source.matchAll(/case \.(\w+): (26\d\d)/g)) assert.equal(steamParts(language).at(-1), Number(depot), language);
    assert.deepEqual([...source.matchAll(/Depot\(id: (26\d\d)/g)].map(([, id]) => Number(id)), steamParts('english').slice(0, 3));
  }
  const file = (path, size = 1) => ({path, size, pieces: []});
  const wanted = wantedFiles(new Map([[2631, [file('Main/b.iwd'), file('a.exe')]], [2632, [file('main/B.iwd', 2), file('main/a.iwd', 0), file('main/a.cfg')]]]), path => path.startsWith('main/'));
  assert.deepEqual(wanted.map(({part, file: {path, size}}) => [part, path, size]), [[2632, 'main/B.iwd', 2], [2632, 'main/a.cfg', 1]]);
});

test('Zstandard and LZMA give back what was packed, and damage ends in an error', async () => {
  const mixed = Buffer.concat([Buffer.from(readFileSync(new URL(import.meta.url))), crypto.randomBytes(5000), Buffer.alloc(9000, 7), Buffer.from('abcabcabcabd'.repeat(400))]);
  for (const level of [-5, 1, 3, 9, 19]) {
    const packed = zlib.zstdCompressSync(mixed, {params: {[zlib.constants.ZSTD_c_compressionLevel]: level}});
    assert.deepEqual(Buffer.from(unpackZstd(packed, mixed.length)), mixed, `level ${level}`);
    assert.throws(() => unpackZstd(packed, mixed.length - 1), {name: 'PackedError'});
    assert.throws(() => unpackZstd(packed.subarray(0, packed.length - 9), mixed.length), {name: 'PackedError'});
    for (let at = 0; at < packed.length; at += 97) {
      const damaged = Buffer.from(packed);
      damaged[at] ^= 16;
      try { unpackZstd(damaged, mixed.length); } catch (error) { assert.equal(error.name, 'PackedError', String(error)); }
    }
  }
  // "one two three " forty times, packed by another program: the properties, then the packed bytes.
  const lzma = Buffer.from('XQAAgAD//////////wA3m4jOduL042Xe/SFUeTmtHGHvHNhh//w35QA=', 'base64'), text = 'one two three '.repeat(40);
  assert.equal(Buffer.from(unpackLzma(lzma.subarray(0, 5), lzma.subarray(13), text.length)).toString(), text);
  assert.throws(() => unpackLzma(lzma.subarray(0, 5), lzma.subarray(13, 25), text.length), {name: 'PackedError'});
  // The three wrappings of a piece.
  const secret = crypto.randomBytes(32), key = await aesKey(new Uint8Array(secret)), plain = Buffer.from(text);
  const wrapped = [Buffer.concat([Buffer.from('VZa1234'), lzma.subarray(0, 5), lzma.subarray(13), Buffer.alloc(8), Buffer.from('zv')]), zip('z', plain), plain];
  for (const bytes of wrapped) {
    const piece = {id: await sha1(new Uint8Array(plain)), offset: 0, size: plain.length, packed: 0};
    assert.equal(Buffer.from(await openPiece(seal(secret, bytes), piece, key)).toString(), text);
  }
});

test('messages are read as Steam writes them, and a damaged one is an error', () => {
  const written = new WireWriter().number(1, 300).number(2, -1).fixed64(3, 2n ** 63n).text(4, 'ü').message(5, new WireWriter().number(1, true)).finish();
  assert.deepEqual(Buffer.from(written), message([[1, 300], [2, 2n ** 64n - 1n], [3, {fixed64: 2n ** 63n}], [4, 'ü'], [5, message([[1, 1]])]]));
  const read = new WireMessage(written);
  assert.deepEqual([read.number(1), read.result(2, 0), read.big(3), read.text(4), read.messages(5)[0].number(1), read.number(9), read.text(9)], [300, -1, 2n ** 63n, 'ü', 1, 0, '']);
  for (const bytes of [[8], [0x12, 5, 1], [0x11, 1], [0x0b], [8, ...Array(11).fill(255)]]) assert.throws(() => new WireMessage(Uint8Array.from(bytes)), WireError);
  assert.equal(crc32(Buffer.from('123456789')), 0xcbf43926);
  assert.equal(steamPublicKey.length, 160);
});

test('a code to scan has the standard’s own form', () => {
  // The checksum is of a picture that another program (Core Image) read back, as it did 44 others of every size.
  const {size, dark} = qrCode('https://s.team/q/1/18446744073709551615');
  assert.equal(size, 29);
  const row = at => dark.slice(at * size, (at + 1) * size).map(square => square ? '#' : '.').join('');
  assert.equal(row(0).slice(0, 8), '#######.');
  assert.equal(row(6), '#######.#.#.#.#.#.#.#.#######');
  assert.deepEqual([[1, 21], [14, 21], [15, 25], [42, 29], [43, 33], [106, 41]].map(([length, wide]) => qrCode('x'.repeat(length)).size === wide), Array(6).fill(true));
  assert.equal(crypto.createHash('sha256').update(dark.map(Number).join('')).digest('hex'), '648b3a6c0ba4891f80c734d2d3b24ae6e1f065b64c9ddf5d8b2c16a151f67e0f');
  assert.throws(() => qrCode('x'.repeat(107)), RangeError);
});
