import {createHash, generateKeyPairSync, sign} from 'node:crypto';

// A made-up list of Player Setups, signed with a key of its own. Every player, team and address is invented.
const root = 'https://setups.example/list/';
const configs = {
  vargr: `unbindall
bind MOUSE1 "+attack"
bind SPACE "+gostand"
bind MOUSE4 "+smoke"
seta sensitivity "1.4"
seta com_maxfps "250"
seta cl_maxpackets "100"
seta snaps "30"
seta cg_drawFPS "Simple"
seta r_picmip "1"
seta r_gamma "1.5"
seta cg_chatHeight "2"
seta r_mode "1024x768"
connect 203.0.113.90:28960
name "vargr"
exec practice.cfg
seta rcon_password "secret"
`,
  mako: 'seta sensitivity "5"\nseta com_maxfps "125"\n',
};
const people = [
  ['vargr', 'Team Northwind', 'Classic era', 'Low sensitivity, steady rifle', '1.4', '1024x768', ['Classic era', 'Slow aim'], true],
  ['Mako', 'Iron Larks', 'Classic era', 'Fast turns, clean screen', '5', '800x600', ['Classic era'], true],
  ['nyx', 'Sunday Rifles', '2025 · CoD2x', 'Modern display, competitive rules', '2.1', '1920x1080', ['CoD2x era', 'Modern'], true],
  ['PIKE', 'Team Northwind', 'Classic era', 'Scoped rifle, quiet HUD', '0.8', '1024x768', ['Classic era'], false],
  ['Halden', 'Great North Road', '2026 · CoD2x', 'Bright picture, loud footsteps', '2.7', '1920x1080', ['CoD2x era', 'Modern'], true],
  ['rook', 'Iron Larks', 'Classic era', 'Submachine gun, wide view', '3.1', '1280x1024', ['Classic era'], false],
  ['Tamsin', null, '2023 · Original 1.3', 'Everything on, for the look', '4', '2560x1440', ['Modern'], false],
  ['kestrel', 'Sunday Rifles', 'Classic era', 'Low sensitivity, large crosshair', '1.1', '1024x768', ['Classic era'], false],
  ['Orrin', 'Great North Road', '2025 · CoD2x', 'Sharp textures, quiet HUD', '1.8', '1920x1080', ['CoD2x era', 'Modern'], true],
];

export const {publicKey, privateKey} = generateKeyPairSync('ed25519');
export const rawKey = new Uint8Array(publicKey.export({format: 'der', type: 'spki'}).subarray(-32));
const bytes = value => new Uint8Array(Buffer.from(value));
const signed = data => new Uint8Array(sign(null, data, privateKey));

/** The files of the list by address, as its server would send them. */
export function catalogue({revision = 3, at = root, without = []} = {}) {
  const files = new Map();
  const put = (name, data) => files.set(at + name, bytes(data));
  const entries = people.filter(([player]) => !without.includes(player.toLowerCase())).map(([player, team, era, feel, sensitivity, resolution, styleTags, featured]) => {
    const id = player.toLowerCase();
    const config = configs[id] ?? configs.mako.replace('"5"', `"${sensitivity}"`);
    put(`configs/${id}.cfg`, config);
    return {
      id, player, ...team && {team}, era, feel, styleTags, featured, credit: player, platform: id === 'mako' ? 'native' : 'windows',
      story: `${player} played for years and wrote this setup down. It is slow and quiet on purpose, with only the HUD that a round needs.`,
      sourceURL: `https://configs.example/${id}`, configURL: `${at}configs/${id}.cfg`,
      sha256: createHash('sha256').update(config).digest('hex'), byteCount: Buffer.byteLength(config),
      provenance: {publishedBy: 'configs.example', retrievedAt: '2026-11-12', attribution: 'listed', changes: 'Passwords were removed.'},
      facts: {sensitivity, resolution},
    };
  });
  put('index.json', JSON.stringify({schemaVersion: 1, revision, entries}));
  put('popularity.json', JSON.stringify({
    schemaVersion: 1, periodDays: 30, generatedDate: '2026-12-20',
    setups: {nyx: {imports: 71, views: 200}, vargr: {imports: 64, views: 310}, mako: {imports: 38}},
  }));
  for (const name of ['index', 'popularity']) files.set(`${at}${name}.sig`, signed(files.get(`${at}${name}.json`)));
  return files;
}
export const trust = {indexUrl: `${root}index.json`, signatureUrl: `${root}index.sig`, publicKey: rawKey};

/** A fetch that answers from such files. An address that is not there answers 404; with no files there is no answer. */
export function answering(files) {
  const asked = [];
  const fetch = async (url, options) => {
    asked.push({url: String(url), ...options});
    if (!files) throw new TypeError('Failed to fetch');
    const data = files.get(String(url));
    return data ? new Response(data, {headers: {'Content-Type': 'text/plain'}}) : new Response('', {status: 404});
  };
  return {asked, fetch};
}
