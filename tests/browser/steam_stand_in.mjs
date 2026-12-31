// A stand-in for Steam on this computer: a connection server that speaks the sealed protocol, its two public lists,
// and a file server. Everything in it is made up: the key, the account, the token and the game's files. It has its
// own encryption (node:crypto), so the page's code is checked against another one and not against itself.
import crypto from 'node:crypto';
import http from 'node:http';
import net from 'node:net';
import zlib from 'node:zlib';

export const {publicKey, privateKey} = crypto.generateKeyPairSync('rsa', {modulusLength: 1024, publicExponent: 17});
export const publicBytes = new Uint8Array(publicKey.export({type: 'spki', format: 'der'}));
export const account = 'made_up_player', token = 'made.up.token-of-the-stand-in';
const steamId = 0x0110000100000007n, magic = Buffer.from('VT01'), app = 2630;

const block = (key, bytes, open) => {
  const cipher = (open ? crypto.createDecipheriv : crypto.createCipheriv)('aes-256-ecb', key, null).setAutoPadding(false);
  return Buffer.concat([cipher.update(bytes), cipher.final()]);
};
export function seal(key, plain, iv = crypto.randomBytes(16)) {
  const cipher = crypto.createCipheriv('aes-256-cbc', key, iv);
  return Buffer.concat([block(key, iv), cipher.update(plain), cipher.final()]);
}
function unseal(key, sealed) {
  const iv = block(key, sealed.subarray(0, 16), true), cipher = crypto.createDecipheriv('aes-256-cbc', key, iv);
  return {iv, plain: Buffer.concat([cipher.update(sealed.subarray(16)), cipher.final()])};
}
const proof = (key, random, plain) => crypto.createHmac('sha1', key.subarray(0, 16)).update(random).update(plain).digest().subarray(0, 13);

function varint(value) {
  const bytes = [];
  for (let rest = BigInt(value); ; rest >>= 7n) {
    if (rest < 128n) return Buffer.from([...bytes, Number(rest)]);
    bytes.push(Number(rest & 127n) | 128);
  }
}
const word = (value, size = 4) => { const bytes = Buffer.alloc(size); bytes.writeUIntLE(value, 0, size); return bytes; };
const fixed = value => { const bytes = Buffer.alloc(8); bytes.writeBigUInt64LE(BigInt(value)); return bytes; };
/** A message from rows of [field, value]: a number, bytes, a text, {fixed64} or {float32}. */
export const message = rows => Buffer.concat(rows.flatMap(([field, value]) => {
  const tag = kind => varint(field * 8 + kind);
  if (typeof value === 'number' || typeof value === 'bigint') return [tag(0), varint(value)];
  if (value.fixed64 !== undefined) return [tag(1), fixed(value.fixed64)];
  if (value.float32 !== undefined) { const bytes = Buffer.alloc(4); bytes.writeFloatLE(value.float32); return [tag(5), bytes]; }
  const bytes = Buffer.from(value);
  return [tag(2), varint(bytes.length), bytes];
}));
export function fields(bytes) {
  const found = {};
  let at = 0;
  const read = () => { let value = 0n; for (let shift = 0n; ; shift += 7n) { const byte = bytes[at++]; value |= BigInt(byte & 127) << shift; if (byte < 128) return value; } };
  while (at < bytes.length) {
    const key = Number(read()), kind = key & 7;
    if (kind === 0) found[key >> 3] = read();
    else if (kind === 1) { found[key >> 3] = bytes.readBigUInt64LE(at); at += 8; }
    else if (kind === 5) { found[key >> 3] = BigInt(bytes.readUInt32LE(at)); at += 4; }
    else { const length = Number(read()); found[key >> 3] = bytes.subarray(at, at += length); }
  }
  return found;
}

/** A ZIP with one file in it, as Steam wraps a list and its oldest pieces. */
export function zip(name, data) {
  const packed = zlib.deflateRawSync(data), title = Buffer.from(name);
  const facts = Buffer.concat([word(20, 2), word(0, 2), word(8, 2), word(0), word(zlib.crc32(data)), word(packed.length), word(data.length), word(title.length, 2), word(0, 2)]);
  const entry = Buffer.concat([Buffer.from('PK\x03\x04'), facts, title, packed]);
  const listed = Buffer.concat([Buffer.from('PK\x01\x02'), word(20, 2), facts, Buffer.alloc(14), title]);
  return Buffer.concat([entry, listed, Buffer.from('PK\x05\x06'), word(0), word(1, 2), word(1, 2), word(listed.length), word(entry.length), word(0, 2)]);
}
const zstd = data => Buffer.concat([Buffer.from('VSZa'), word(zlib.crc32(data)), zlib.zstdCompressSync(data), word(zlib.crc32(data)), word(data.length), word(0), Buffer.from('zsv')]);
const sha1 = data => crypto.createHash('sha1').update(data).digest();

/** The parts of a made-up game: `files` is {part: {path: bytes}}. */
export function pack(files, pieceSize = 1024 * 1024) {
  const parts = new Map();
  for (const [part, own] of Object.entries(files)) {
    const key = crypto.randomBytes(32), list = BigInt('0x' + crypto.randomBytes(7).toString('hex')), pieces = new Map();
    const rows = Object.entries(own).map(([path, data]) => {
      const mapped = [];
      for (let offset = 0; offset < data.length; offset += pieceSize) {
        const plain = data.subarray(offset, offset + pieceSize), id = sha1(plain);
        const packed = seal(key, mapped.length % 3 === 1 ? zip('z', plain) : zstd(plain));
        pieces.set(id.toString('hex'), packed);
        mapped.push([6, message([[1, id], [3, offset], [4, plain.length], [5, packed.length]])]);
      }
      // Steam doesn't promise an order.
      mapped.reverse();
      const name = seal(key, Buffer.from(path.replaceAll('/', '\\') + '\0')).toString('base64').replace(/(.{60})/g, '$1\n');
      return [1, message([[1, name], [2, data.length], [3, 0], [5, sha1(data)], ...mapped])];
    });
    rows.unshift([1, message([[1, seal(key, Buffer.from('main\0')).toString('base64')], [2, 0], [3, 64]])]);
    const section = (kind, body) => Buffer.concat([word(kind), word(body.length), body]);
    const whole = Buffer.concat([section(0x71f617d0, message(rows)), section(0x1f4812be, message([[1, Number(part)], [2, list], [4, 1]])), section(0x1b81b817, Buffer.alloc(0)), word(0x32c415ab)]);
    parts.set(Number(part), {key, list, pieces, file: zip('z', whole)});
  }
  return parts;
}

export class SteamStandIn {
  owns = true;
  /** 'wait', 'approve' or 'refuse': what the phone does at the next question. */
  phone = 'wait';
  refusal = 9;
  /** Every message as it was after opening: [direction, type, body]. The proof that something readable was sent at all. */
  opened = [];
  revoked = [];
  signedIn = 0;
  leftProperly = 0;
  asked = [];
  /** Lets a test break an answer of the file server: (address) => a status, or nothing. */
  fault = () => undefined;
  #sockets = new Set();

  constructor(parts) { this.parts = parts; }

  async start() {
    this.connection = net.createServer(socket => this.#serve(socket));
    this.http = http.createServer((request, response) => this.#answer(request, response));
    const listen = server => new Promise(done => server.listen(0, '127.0.0.1', () => done(server.address().port)));
    [this.port, this.httpPort] = [await listen(this.connection), await listen(this.http)];
    return this;
  }

  async stop() {
    for (const socket of this.#sockets) socket.destroy();
    this.http.closeAllConnections();
    await Promise.all([this.connection, this.http].map(server => new Promise(done => server.close(done))));
  }

  #answer(request, response) {
    const address = request.url.split('?')[0];
    this.asked.push(address);
    const wrong = this.fault(address);
    if (wrong) { response.statusCode = wrong; return response.end(); }
    if (address === '/ISteamDirectory/GetCMList/v1/') return response.end(JSON.stringify({response: {serverlist: ['127.0.0.1:' + this.port]}}));
    if (address.startsWith('/IContentServerDirectoryService/')) return response.end(JSON.stringify({response: {servers: [{host: '127.0.0.1:' + this.httpPort}]}}));
    const list = address.match(/^\/depot\/(\d+)\/manifest\/(\d+)\/5\/(\d+)$/), piece = address.match(/^\/depot\/(\d+)\/chunk\/([0-9a-f]{40})$/);
    const part = this.parts.get(Number((list ?? piece)?.[1]));
    const body = list ? part?.list === BigInt(list[2]) && this.codes.has(list[3]) && part.file : piece && part?.pieces.get(piece[2]);
    if (!body) { response.statusCode = 404; return response.end('no'); }
    response.setHeader('Content-Length', body.length);
    response.end(body);
  }

  codes = new Set();

  #serve(socket) {
    this.#sockets.add(socket);
    socket.on('close', () => this.#sockets.delete(socket)).on('error', () => {});
    const frame = payload => socket.write(Buffer.concat([word(payload.length), magic, payload]));
    const old = (type, body) => frame(Buffer.concat([word(type), Buffer.alloc(16, 255), body]));
    const challenge = crypto.randomBytes(16);
    let key = null, held = Buffer.alloc(0);
    old(1303, Buffer.concat([word(1), word(1), challenge]));
    const send = (type, header, body) => {
      const head = message([[1, {fixed64: this.on ? steamId : 0n}], [2, 5], ...header]);
      const plain = Buffer.concat([word((type | 0x80000000) >>> 0), word(head.length), head, body]);
      this.opened.push(['out', type, Buffer.from(plain)]);
      const random = crypto.randomBytes(3);
      frame(seal(key, plain, Buffer.concat([proof(key, random, plain), random])));
    };
    socket.on('data', data => {
      held = Buffer.concat([held, data]);
      while (held.length >= 8 && held.length >= 8 + held.readUInt32LE(0)) {
        const payload = held.subarray(8, 8 + held.readUInt32LE(0));
        held = held.subarray(8 + payload.length);
        if (!key) {
          let secret;
          try { secret = crypto.privateDecrypt({key: privateKey, oaepHash: 'sha1'}, payload.subarray(28, 156)); }
          catch { return socket.destroy(); }
          if (!secret.subarray(32).equals(challenge) || payload.readUInt32LE(156) !== zlib.crc32(payload.subarray(28, 156))) return socket.destroy();
          key = secret.subarray(0, 32);
          old(1305, word(1));
          continue;
        }
        const {iv, plain} = unseal(key, payload);
        if (!proof(key, iv.subarray(13), plain).equals(iv.subarray(0, 13))) return socket.destroy();
        const type = plain.readUInt32LE(0) & 0x7fffffff, size = plain.readUInt32LE(4);
        this.opened.push(['in', type, Buffer.from(plain)]);
        this.#take(type, fields(plain.subarray(8, 8 + size)), fields(plain.subarray(8 + size)), send, socket);
      }
    });
  }

  #take(type, header, body, send, socket) {
    const job = [11, {fixed64: header[10] ?? 0n}];
    const reply = (rows, result = 1) => send(147, [job, [13, result]], message(rows));
    if (type === 5514) {
      const good = String(body[108]) === token && String(body[50]) === account && !this.revoked.includes(token);
      this.on = good;
      send(751, [], message([[1, good ? 1 : 5], [3, 9]]));
      if (good) {
        this.signedIn++;
        // Packed together, as Steam sends what follows a sign-in.
        const head = message([[1, {fixed64: steamId}]]), inner = Buffer.concat([word((780 | 0x80000000) >>> 0), word(head.length), head, message([[1, 1]])]);
        const both = Buffer.concat([word(inner.length), inner, word(inner.length), inner]);
        send(1, [], message([[1, both.length], [2, zlib.gzipSync(both)]]));
      }
    } else if (type === 706) { this.on = false; this.leftProperly++; socket.end(); }
    else if (type === 5438) {
      const part = this.parts.get(Number(body[1]));
      const given = this.on && this.owns && Number(body[2]) === app && part;
      send(5439, [job], message(given ? [[1, 1], [2, body[1]], [3, part.key]] : [[1, 15], [2, body[1]]]));
    } else if (type === 8903) {
      const rows = [...this.parts].map(([part, {list}]) => `\t\t"${part}"\n\t\t{\n\t\t\t"manifests"\n\t\t\t{\n\t\t\t\t"public"\n\t\t\t\t{\n\t\t\t\t\t"gid"\t\t"${list}"\n\t\t\t\t}\n\t\t\t}\n\t\t}\n`);
      send(8904, [job], message([[1, message([[1, app], [5, `"appinfo"\n{\n\t"appid"\t\t"2630"\n\t"depots"\n\t{\n${rows.join('')}\t}\n}\n\0`]])]]));
    } else if (type === 151 || type === 9804) this.#call(String(header[12]), body, reply);
  }

  #call(method, body, reply) {
    if (method === 'Authentication.BeginAuthSessionViaQR#1')
      return reply([[1, 77], [2, 'https://s.team/q/1/1234567890123456789'], [3, 'request'], [4, {float32: 1}], [6, 1]]);
    if (method === 'Authentication.PollAuthSessionStatus#1') {
      if (this.phone === 'approve') return reply([[3, token], [4, 'another.made.up'], [6, account]]);
      if (this.phone === 'refuse') return reply([], this.refusal);
      return reply([]);
    }
    if (method === 'Authentication.RevokeToken#1') { this.revoked.push(String(body[1])); return reply([]); }
    if (method === 'ContentServerDirectory.GetManifestRequestCode#1') {
      const code = String(crypto.randomInt(1, 2 ** 40));
      this.codes.add(code);
      return reply(this.on && this.owns ? [[1, BigInt(code)]] : []);
    }
    return reply([], 8);
  }
}
