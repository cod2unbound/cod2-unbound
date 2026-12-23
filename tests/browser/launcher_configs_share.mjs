import assert from 'node:assert/strict';
import {test} from 'node:test';
import {ConfigsMemory, browser} from './configs_files.mjs';
import {core, resource} from './core_cases.mjs';

const lib = name => import(new URL('../../src/web/launcher/src/lib/' + name + '.ts', import.meta.url));
const {Configs} = await lib('configs');
const {RecordFiles} = await lib('configs-files');
const {sharePost} = await lib('configs-fetch');
const {Sharing} = await lib('configs-share');
const {ConfigCatalog} = await core('config-catalog');

const catalog = new ConfigCatalog(resource('ConfigCatalog'));
const settings = ['sensitivity "2.6"', 'snaps "30"', 'rate "25000"', 'cl_maxpackets "100"', 'com_maxfps "250"', 'r_gamma "1.4"', 'cg_chatHeight "2"', 'cg_drawLagometer "1"', 'r_picmip "1"', 'cl_mouseAccel "0"', 'm_filter "0"'];
const receipt = {request: 128, url: 'https://github.com/cod2unbound/cod2-configs/pull/128', id: 'morrow', token: 'a'.repeat(64)};
const json = (value, status) => new Response(JSON.stringify(value), {status});

async function start(reply, {page = browser(), few = false} = {}) {
  const sent = [];
  const fetch = async (url, options) => {
    sent.push({url, ...options, body: JSON.parse(new TextDecoder().decode(options.body))});
    const answer = reply(sent.length);
    if (answer instanceof Error) throw answer;
    return answer;
  };
  const configs = new Configs(new ConfigsMemory(), 'cod2x');
  await configs.open(null);
  await configs.create('Main');
  if (!few) await configs.edit('Changed', ({document}) => ({document: [...settings, 'name "morrow"', 'rcon_password "secret"'].reduce((all, line) => {
    const [name, value] = line.split(' ');
    return all.setSetting(name, value.slice(1, -1));
  }, document)}));
  const sharing = new Sharing(configs, catalog, new RecordFiles(page.env), sharePost({fetch}), '0.6.0');
  return {sent, configs, page, sharing};
}

test('a setup is sent only on request, without the name and passwords, and can be taken back', async () => {
  const {sent, sharing, configs, page} = await start(count => count === 1 ? json(receipt, 201) : json({state: 'withdrawn'}, 200));
  const heard = [];
  configs.count = (...event) => heard.push(event);
  await sharing.open('Main');
  assert.equal(sent.length, 0);
  const {prepared, notice} = sharing.state.sheet;
  assert.equal(notice, null);
  assert.equal(prepared.settings, settings.length);
  assert.equal(prepared.leftOut.length, 2);
  assert(!JSON.stringify(prepared.leftOut).includes('secret'));
  await sharing.send();
  assert.equal(sent.length, 0, 'not without a name');
  sharing.rename('morrow');
  await sharing.send();
  assert.deepEqual(heard, [['setup shared', {}]]);
  const [{url, method, credentials, redirect, body}] = sent;
  assert.deepEqual([url, method, credentials, redirect], ['https://cod2unbound.com/api/configs/share', 'POST', 'omit', 'error']);
  assert.equal(body.app, '0.6.0');
  assert(!/secret|rcon/.test(JSON.stringify(body.config)));
  assert.equal(sharing.state.sheet.phase, 'sent');
  assert.equal(sharing.state.sheet.url, receipt.url);
  assert(!JSON.stringify(sharing.state).includes(receipt.token), 'the token stays out of what is drawn');
  assert.equal(sharing.status('Main', null).phase, 'waiting');

  // The record is there on the next visit, also while a game runs.
  const quit = await page.play();
  const again = await start(() => json({state: 'withdrawn'}, 200), {page});
  await again.sharing.remember();
  assert.equal(again.sharing.status('Main', null).phase, 'waiting');
  again.configs.count = configs.count;
  await again.sharing.stop('Main', 'Main');
  assert.deepEqual(heard.at(-1), ['setup withdrawn', {}]);
  assert.equal(again.sent[0].body.token, receipt.token);
  assert.equal(again.configs.state.notice.text, 'Main is no longer shared.');
  assert.equal(again.sharing.status('Main', null).phase, 'notShared');
  await quit();
  assert.equal(configs.state.failure, null);
});

test('a service that does not take pages is said plainly', async () => {
  const {sharing} = await start(() => new TypeError('Failed to fetch'));
  await sharing.open('Main');
  sharing.rename('morrow');
  await sharing.send();
  const {phase, notice} = sharing.state.sheet;
  assert.equal(phase, 'form');
  assert.equal(notice.level, 'error');
  assert.match(notice.message, /doesn’t answer this page, so nothing was sent\. It may not take setups from a web page yet\./);
  assert.equal(sharing.status('Main', null).phase, 'notShared');

  const limited = await start(() => json({error: 'limit', scope: 'network'}, 429));
  await limited.sharing.open('Main');
  limited.sharing.rename('morrow');
  await limited.sharing.send();
  assert.match(limited.sharing.state.sheet.notice.message, /^Three setups were shared from this network today/);
});

test('a loadout with nothing of its own has nothing to share', async () => {
  const {sharing, sent} = await start(() => json(receipt, 201), {few: true});
  await sharing.open('Main');
  assert.match(sharing.state.sheet.notice.message, /still has the game’s own settings/);
  sharing.rename('morrow');
  await sharing.send();
  assert.equal(sent.length, 0);
  sharing.close();
  assert.equal(sharing.state.sheet, null);
});

test('records that cannot be read are kept, and sharing says so', async () => {
  const page = browser();
  await new RecordFiles(page.env).write('shared-setups.json', new TextEncoder().encode('{broken'));
  const {sharing, configs} = await start(() => json(receipt, 201), {page});
  await sharing.open('Main');
  assert.equal(sharing.state.sheet, null);
  assert.match(configs.state.failure.message, /could not be read/);
  assert.equal(new TextDecoder().decode(await new RecordFiles(page.env).read('shared-setups.json')), '{broken');
});

test('what was shared is counted and taken back before its records are removed', async () => {
  const {sharedSetups, takeBackSetups} = await lib('shared-setups');
  const {sharing, page} = await start(() => json(receipt, 201));
  const files = new RecordFiles(page.env);
  assert.equal(await sharedSetups(files), 0);
  await sharing.open('Main');
  sharing.rename('morrow');
  await sharing.send();
  assert.equal(await sharedSetups(files), 1);
  const refused = await takeBackSetups(files, sharePost({fetch: async () => json({error: 'forbidden'}, 403)}));
  assert.equal(refused.left, 1);
  assert.match(refused.said[0], /^Couldn’t stop sharing “morrow”\. cod2unbound\.com doesn’t recognise/);
  assert.deepEqual(await takeBackSetups(files, sharePost({fetch: async () => json({state: 'withdrawn'}, 200)})), {left: 0, said: ['“morrow” is no longer shared.']});
  await files.write('shared-setups.json', new TextEncoder().encode('{broken'));
  assert.equal(await sharedSetups(files), null);
});
