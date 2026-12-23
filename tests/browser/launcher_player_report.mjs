import assert from 'node:assert/strict';
import {createHash} from 'node:crypto';
import {readFileSync} from 'node:fs';
import {test} from 'node:test';

const lib = name => import(`../../src/web/launcher/src/lib/${name}.ts`);
const core = name => import(`../../src/web/launcher/src/core/${name}.ts`);

const {cleanWords, issueBody, publicIssue, reportSchema, requestSchema, searchWords, wordLimits} = await core('player-report');
const {ReportSender, issueLink, similarIssues} = await lib('report-send');
const {formFacts, issueAddress, writtenIssueAddress} = await lib('report');
const read = path => readFileSync(new URL(path, import.meta.url));
const {cleaned, random} = JSON.parse(read('player_report_cases.json'));

const facts = {app: '0.6.0, in the browser', games: 'CoD2x 1.4.6.8 · Original 1.3', browser: 'Chrome 156', system: 'macOS', graphics: 'Direct3D 9', window: '1440 × 900'};
const typed = {what: 'The map stops loading.', before: 'I joined from Favorites.', expected: '', place: 'joining', often: 'sometimes', facts};

// The service on cod2unbound.com runs copies of these. A new checksum belongs in both repositories, with the copies.
test('the service has the same rules', () => {
  const sums = {
    'src/core/player-report.ts': 'f45f6426bc9f00081d8e5da7b32c2d74476cde57e756c1705b412b431a7f2030', 'src/core/log-filter.ts': '358157d437937bf0342bee2fbda146d1523f4f251109788a7afa3bd3adff8eaa', 'src/core/text.ts': '9ec5dee281038928e5c1f81a6490517f05238bede0218c2fe0c558a03d74ebd6', 'src/lib/key.ts': 'cbadd473714effb8f98a74370db5086a5e3588ffd07bc90408a0a70e9efb8745',
  };
  const sum = path => createHash('sha256').update(read(path)).digest('hex');
  for (const [path, want] of Object.entries(sums)) assert.equal(sum(`../../src/web/launcher/${path}`), want, path);
  assert.equal(sum('player_report_cases.json'), 'fd145f2cf8af0acb64d2196d482233cad81054a53e4741e9038b12be17c7c563');
});

for (const [name, text, want] of cleaned) test(`cleaning: ${name}`, () => {
  assert.equal(cleanWords(text), want);
  assert.equal(cleanWords(want), want);
});

test('thirty random reports become the issues the service posts', () => {
  assert.equal(random.length, 30);
  for (const {sent, title, body} of random) {
    const report = reportSchema.parse(sent);
    const issue = publicIssue(report);
    assert.deepEqual({title: issue.title, body: issueBody(issue)}, {title, body});
    // What the page sends is already clean, and the service gets the same out of it.
    assert.deepEqual(reportSchema.parse(report), report);
    // Each block opens and closes once, and nothing of the text is outside.
    const outside = body.split(/^```(?:text)?$/m).filter((_, index) => index % 2 === 0).join('');
    assert.equal(body.match(/^`{3,}/gm).length, 2 * issue.parts.length);
    assert.match(outside, /^Sent by a player[^\n]+\n\n(?:### (?:What happened|Just before|What the player expected|Details)\s+)+$/);
    assert.doesNotMatch(title, /[@#<>[\]`*_~|\\\n]/);
  }
});

test('what a report may hold', () => {
  const ok = patch => reportSchema.safeParse({...typed, ...patch}).success;
  assert.ok(ok({}));
  assert.ok(ok({place: null, often: null, facts: Object.fromEntries(Object.keys(facts).map(name => [name, null]))}));
  assert.ok(ok({what: 'x'.repeat(wordLimits.what)}));
  for (const patch of [
    {what: ''}, {what: ' \u200b\n.'}, {what: 'x'.repeat(wordLimits.what + 1)}, {expected: 'x'.repeat(wordLimits.expected + 1)}, {place: 'elsewhere'}, {often: ''},
    {more: 1}, {facts: {...facts, more: 'x'}}, {facts: {...facts, browser: 'a\nb'}}, {facts: {...facts, browser: '[x](y)'}}, {facts: {...facts, browser: '203.0.113.9'}}, {facts: {...facts, browser: 'x'.repeat(81)}},
  ]) assert.ok(!ok(patch), JSON.stringify(patch).slice(0, 80));
  assert.ok(!requestSchema.safeParse({...typed, v: 1, ticket: 'a.b', subject: 'filled in'}).success);
  // Blanking makes a text longer; it still has to fit.
  assert.ok(!ok({what: 'a@b.co '.repeat(250)}));
});

test('the issue leaves out what the player left out', () => {
  const issue = publicIssue(reportSchema.parse({...typed, place: 'other', often: null, facts: {...facts, browser: null, window: null}}));
  assert.equal(issue.title, 'From a player: The map stops loading.');
  assert.deepEqual(issue.parts.map(({title}) => title), ['What happened', 'Just before', 'Details']);
  assert.equal(issue.parts[2].text, 'Where: Something else\nCoD2 Unbound: 0.6.0, in the browser\nGame versions: CoD2x 1.4.6.8 · Original 1.3\nSystem: macOS\nGraphics: Direct3D 9');
});

const json = (status, body) => new Response(JSON.stringify(body), {status});
function service(...answers) {
  const asked = [];
  const waits = [];
  let time = 0;
  const env = {fetch: async (address, init) => {
    asked.push({address: String(address), ...init, body: init.body && JSON.parse(init.body)});
    const answer = answers.shift();
    if (answer instanceof Error) throw answer;
    return answer;
  }};
  const clock = {now: () => time, wait: async milliseconds => { waits.push(milliseconds); time += milliseconds; }};
  return {asked, waits, env, sender: new ReportSender(env, clock)};
}
const ticket = () => json(200, {open: true, ticket: 't.1'});
const report = reportSchema.parse(typed);

test('a report is sent once the shortest time is over, and its link is built here', async () => {
  const {asked, waits, sender} = service(ticket(), json(201, {number: 1234, url: 'https://other.example/'}));
  assert.equal(await sender.open(), null);
  assert.deepEqual(await sender.send(report), {sent: true, address: 'https://github.com/cod2unbound/cod2-unbound/issues/1234'});
  assert.deepEqual(waits, [5250]);
  assert.deepEqual(asked.map(({address, method}) => [method, address]), [['GET', 'https://cod2unbound.com/api/reports'], ['POST', 'https://cod2unbound.com/api/reports']]);
  assert.deepEqual(asked[1].body, {v: 1, ticket: 't.1', subject: '', ...report});
  for (const {credentials, redirect, referrerPolicy} of asked) assert.deepEqual([credentials, redirect, referrerPolicy], ['omit', 'error', 'no-referrer']);
  assert.ok(requestSchema.safeParse(asked[1].body).success);
});

test('each refusal has its own words', async () => {
  for (const [answer, why] of [
    [json(429, {error: 'limit', scope: 'hour'}), 'hour'], [json(429, {error: 'limit', scope: 'network'}), 'network'], [json(429, {error: 'limit', scope: 'day'}), 'day'],
    [json(503, {error: 'off'}), 'off'], [json(503, {error: 'unavailable'}), 'busy'], [new Response('<html>', {status: 502}), 'busy'], [json(400, {error: 'invalid'}), 'refused'],
    [json(403, {error: 'forbidden'}), 'refused'], [json(201, {number: 'x'}), 'refused'], [Error('offline'), 'offline'],
  ]) assert.deepEqual(await service(ticket(), answer).sender.send(report), {sent: false, why});
  assert.equal(await service(json(503, {error: 'off'})).sender.open(), 'off');
  assert.deepEqual(await service(Error('offline')).sender.send(report), {sent: false, why: 'offline'});
});

test('a form that was open for a day asks for a new ticket, once', async () => {
  const {asked, sender} = service(ticket(), json(400, {error: 'ticket'}), json(200, {open: true, ticket: 't.2'}), json(201, {number: 7}));
  assert.deepEqual(await sender.send(report), {sent: true, address: issueLink(7)});
  assert.equal(asked[3].body.ticket, 't.2');
  assert.deepEqual(await service(ticket(), json(400, {error: 'ticket'}), ticket(), json(400, {error: 'ticket'})).sender.send(report), {sent: false, why: 'refused'});
});

test('GitHub is asked for a few cleaned words only', async () => {
  const {asked, env} = service(json(200, {items: [{number: 5, title: 'Loading stops', html_url: 'https://other.example/'}, {number: 6, title: 'b'}, {number: 7, title: 'c'}, {number: 8, title: 'd'}]}), json(403, {}));
  const text = 'The loading stops when I join 203.0.113.9 with password hunter22, always black screen forever';
  assert.deepEqual(searchWords(text), ['loading', 'stops', 'join', 'password', 'always']);
  assert.deepEqual(await similarIssues(text, env), [{title: 'Loading stops', address: issueLink(5)}, {title: 'b', address: issueLink(6)}, {title: 'c', address: issueLink(7)}]);
  assert.equal(new URL(asked[0].address).searchParams.get('q'), 'repo:cod2unbound/cod2-unbound is:issue is:open in:title (loading OR stops OR join OR password OR always)');
  assert.equal(await similarIssues(text, env), null);
  assert.deepEqual(await similarIssues('it is', env), []);
  assert.equal(asked.length, 2);
});

test('GitHub’s own form gets the same fields, and the text when it fits', () => {
  const form = read('../../.github/ISSUE_TEMPLATE/browser_bug_report.yml').toString();
  const ids = [...form.matchAll(/^ {4}id: (\w+)$/gm)].map(([, id]) => id);
  const said = {version: '0.6.0', editions: ['CoD2x 1.4.6.8', 'Original 1.3'], browser: 'Chrome 156', system: 'macOS', graphics: 'Direct3D 9', window: '1440 × 900', display: '2880 × 1800'};
  assert.deepEqual(formFacts(said), facts);
  for (const address of [issueAddress(said), writtenIssueAddress(report).address]) {
    const fields = [...new URL(address).searchParams.keys()];
    assert.equal(fields.shift(), 'template');
    for (const name of fields) assert.ok(ids.includes(name), name);
  }
  const {address, whole} = writtenIssueAddress(report);
  assert.ok(whole);
  assert.equal(new URL(address).searchParams.get('expected'), 'The map stops loading.');
  const long = writtenIssueAddress({...report, what: 'я'.repeat(2000)});
  assert.equal(long.whole, false);
  assert.equal(new URL(long.address).searchParams.get('expected'), null);
});
