// Run the browser worker's real fetch loop against deterministic streams.
import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
import {test} from 'node:test';
import {runInNewContext} from 'node:vm';

const source = readFileSync(new URL('../../src/web/web_download.c',import.meta.url),'utf8');
const body = source.slice(source.indexOf('    const controller ='),source.indexOf('\n});',source.indexOf('EM_JS(void, Web_FetchArchive')));

async function transfer(responses, quota=100, prefix='', wrote=true, reclaim=()=>0, advertised=0, url='https://game.example/map.iwd', usage=0) {
  const calls = [], writes = [...Buffer.from(prefix)], progress = [];
  const heap = new Uint8Array(2);
  let finish, watchdog, now = 0, expectedIwd;
  const done = new Promise(resolve => {finish=resolve;});
  runInNewContext(body,{
    advertised, saved:prefix.length, expected:prefix ? 4 : 0, etag:prefix ? '"one"' : '', stringToUTF8() {},
    AbortController, Module:{}, UTF8ToString:name=>name, URL, location:{origin:'https://game.example'}, url, buffer:0, capacity:heap.length,
    HEAPU8:heap, navigator:{storage:{estimate:async()=>({quota,usage})}}, performance:{now:()=>now},
    setTimeout(fn,delay) {
      if (delay === 30000) watchdog = fn;
      return setTimeout(fn,delay===500?0:delay);
    },clearTimeout,
    fetch:async (url,{headers,signal}) => {
      calls.push({...headers});
      const response = responses.shift();
      if (response === 'offline') throw new TypeError('Fetch failed');
      if (response === 'stalled') {
        now += 30000;
        watchdog();
        signal.throwIfAborted();
      }
      expectedIwd = response.expectedIwd;
      const {status=200,tag='"one"',data='',length=4,range=''}=response;
      const fields = {ETag:tag,'Content-Range':range};
      if (length !== null) fields['Content-Length'] = length;
      if (response.encoding) fields['Content-Encoding'] = response.encoding;
      const reply = new Response(data,{status,headers:fields});
      if (response.cors) Object.defineProperty(reply,'type',{value:'cors'});
      return reply;
    },
    _Web_CompleteIwd() { return expectedIwd === String.fromCharCode(...writes); },
    _Web_ReclaimDownloadSpace:reclaim,
    _Web_ResetArchive() { writes.length=0; return 1; },
    _Web_WriteArchiveChunk(n) { if (wrote <= 0) return wrote; writes.push(...heap.slice(0,n)); return 1; },
    _Web_ReportArchiveProgress(n) { progress.push(n); },
    _Web_FinishArchive(result) { finish(result); },
  });
  return {result:await done, calls, bytes:String.fromCharCode(...writes), progress};
}

test('only a limit that means something stops a download', async () => {
  const file = {data:'PKab',length:4};
  // 2 GiB is what Brave tells every site, also one that keeps more than that already.
  for (const [quota, usage, result] of [[2 ** 31,0,1], [2 ** 31,2 ** 32,1], [2 ** 32,2 ** 32,-2]])
    assert.equal((await transfer([{...file}],quota,'',true,undefined,4,undefined,usage)).result,result);
});

test('a compressed IWD is written in decoded bytes, never resumed at an encoded offset', async () => {
  for (const metadata of [{encoding:'gzip'}, {cors:true}]) {
    // Fetch decodes both bodies. A separate mirror need not expose Content-Encoding.
    for (const length of [2,24]) {
      const file = {data:'PKab',length,...metadata};
      const full = await transfer([file],4,'',true,undefined,4);
      assert.equal(full.result,1);
      assert.equal(full.bytes,'PKab');
      assert.deepEqual(full.calls,[{}]);
    }
  }
  const coded = {encoding:'gzip',length:24,data:'PKab'};
  const slice = {status:206,encoding:'gzip',length:2,data:'xx',range:'bytes 2-3/4'};
  const retry = await transfer([slice,coded],4,'PK',true,undefined,4);
  assert.deepEqual(retry.calls,[{Range:'bytes=2-', 'If-Range':'"one"'},{}]);
  assert.equal(retry.result,1);
  assert.equal(retry.bytes,'PKab');
});

test('a direct CoD2x mod can expand past its CORS wire length without a size hint', async () => {
  for (const tag of ['', '"one"']) {
    const data = new ReadableStream({start(controller) {
      for (const chunk of ['PK','ab','cd']) controller.enqueue(Buffer.from(chunk));
      controller.close();
    }});
    const full = await transfer([{cors:true, data, tag}]);
    assert.equal(full.result,1);
    assert.equal(full.bytes,'PKabcd');
    assert.deepEqual(full.calls,[{}]);
  }
  // An explicit identity response or a partial reply must still respect its bounds.
  const plain = await transfer([{cors:true,encoding:'identity',data:'PKabc'}]);
  assert.equal(plain.result,-1);
  const part = await transfer([{cors:true,status:206,length:2,range:'bytes 2-3/4',data:'abc'}],4,'PK');
  assert.equal(part.result,-1);
  assert.equal(part.bytes,'PK');
});

test('a complete direct IWD can be shorter than its hidden gzip wire length', async () => {
  for (const tag of ['', '"one"']) {
    const file = {cors:true, data:'PKab', expectedIwd:'PKab', tag, length:24};
    const full = await transfer([file]);
    assert.equal(full.result,1);
    assert.deepEqual(full.calls,[{}]);
    assert.equal(full.bytes,'PKab');
    // Without a matching server checksum, a short reply still needs recovery.
    for (const expectedIwd of [undefined, 'PKxy']) {
      const wrong = await transfer([{...file,expectedIwd},{...file,expectedIwd}]);
      assert.equal(wrong.result,-7);
      assert.equal(wrong.calls.length,2);
    }
    const identity = {...file,encoding:'identity'};
    assert.equal((await transfer([identity,identity])).result,-7);
  }
});

test('a CoD2x mirror can resume a validated IWD without a game size hint', async () => {
  const full = {cors:true,data:'PK'};
  const rest = {cors:true,status:206,data:'ab',length:2,range:'bytes 2-3/4'};
  const resumed = await transfer([full,rest]);
  assert.deepEqual(resumed.calls,[{}, {Range:'bytes=2-', 'If-Range':'"one"'}]);
  assert.equal(resumed.result,1);
  assert.equal(resumed.bytes,'PKab');
});

test('a direct compressed mod can restart when the browser cannot decode its range', async () => {
  const request = {Range:'bytes=2-', 'If-Range':'"one"'};
  const first = {cors:true,data:'PK'};
  const rest = {cors:true,status:206,length:2,range:'bytes 2-3/4'};
  const unreadable = () => new ReadableStream({start(controller) {
    controller.error(new TypeError('Decoding failed'));
  }});
  for (const encoding of [undefined, 'gzip']) {
    const rerun = await transfer([first,{...rest,encoding,data:unreadable()},{cors:true,data:'PKabcd'}]);
    assert.deepEqual(rerun.calls,[{},request,{}]);
    assert.equal(rerun.result,1);
    assert.equal(rerun.bytes,'PKabcd');
  }
  const offline = await transfer([first,{...rest,data:unreadable()},'offline']);
  assert.deepEqual(offline.calls,[{},request,{}]);
  assert.equal(offline.bytes,'PK');
  assert.equal(offline.result,-4);
  const identity = await transfer([first,{...rest,encoding:'identity',data:unreadable()}]);
  assert.deepEqual(identity.calls,[{},request]);
  assert.equal(identity.result,-7);
});

test('resume appends only the exact range of the same archive', async () => {
  const first = {data:'PK'};
  const rest = {status:206, data:'ab', length:2, range:'bytes 2-3/4'};
  const ok = await transfer([first,rest]);
  assert.equal(ok.result,1);
  assert.deepEqual(ok.calls,[{}, {Range:'bytes=2-', 'If-Range':'"one"'}]);
  assert.equal(ok.bytes,'PKab');
  const updated = await transfer([first,{data:'PKxy',tag:'"two"'}]);
  assert.equal(updated.bytes,'PKxy');
  assert.equal(updated.result,1);
  const weak = await transfer([{...first,tag:'W/"one"'},{data:'PKxy'}]);
  assert.deepEqual(weak.calls,[{},{}]);
  assert.equal(weak.bytes,'PKxy');
});

test('two incomplete bodies leave the validated prefix for game server recovery', async () => {
  const part = {status:206, range:'bytes 2-3/4', length:2};
  for (const data of ['a', new ReadableStream({start(controller) {
    controller.error(new TypeError('Connection closed'));
  }})]) {
    const short = await transfer([{data:'PK'}, {...part,data}]);
    assert.deepEqual(short.calls,[{}, {Range:'bytes=2-', 'If-Range':'"one"'}]);
    assert.equal(short.bytes,typeof data === 'string' ? 'PKa' : 'PK');
    assert.equal(short.result,-7);
  }
  const recovered = await transfer([{data:'PK'},{...part,data:'ab'}]);
  assert.equal(recovered.result,1);
  assert.equal(recovered.bytes,'PKab');
});

test('a cross-origin host can allow full downloads but reject If-Range', async () => {
  const request = {Range:'bytes=2-', 'If-Range':'"one"'};
  const direct = (responses, prefix='PK') =>
    transfer(responses, 100, prefix, true, undefined, 0, 'https://maps.example/map.iwd');
  const same = await direct(['offline', {data:'PKab'}]);
  assert.deepEqual(same.calls,[request,{}]);
  assert.equal(same.result,1);
  assert.equal(same.bytes,'PKab');
  const changed = await direct(['offline', {data:'NEW!',tag:'"two"'}]);
  assert.equal(changed.result,1);
  assert.equal(changed.bytes,'NEW!');
  const interrupted = await direct([{data:'PK'},'offline',{data:'PKab'}],'');
  assert.deepEqual(interrupted.calls,[{},request,{}]);
  assert.equal(interrupted.result,1);
  assert.equal(interrupted.bytes,'PKab');
  const failure = await direct(['offline','offline']);
  assert.deepEqual(failure.calls,[request,{}]);
  assert.equal(failure.result,-4);
  assert.equal(failure.bytes,'PK');
  const unsolicited = await direct(['offline',{status:206, data:'ab', length:2, range:'bytes 2-3/4'}]);
  assert.notEqual(unsolicited.result,1);
  assert.equal(unsolicited.bytes,'PK');
});

test('an interrupted download can fall back to one full GET if the range is unavailable or unverifiable', async () => {
  const request = {Range:'bytes=2-', 'If-Range':'"one"'};
  const partial = {status:206, data:'XX', length:2, range:'bytes 2-3/4'};
  const refused = {status:416, data:'range unavailable'};
  for (const reply of [
    {...partial,tag:''}, {...partial,range:''}, refused,
    {...partial,tag:'"two"'}, {...partial,range:'bytes 1-2/4'}, {...partial,length:3},
  ]) {
    const attempts = [{data:'PK'}, reply];
    const complete = await transfer([...attempts, {data:'PKab'}]);
    assert.deepEqual(complete.calls, [{}, request, {}]);
    assert.equal(complete.result, 1);
    assert.equal(complete.bytes, 'PKab');
    const changed = await transfer([...attempts, {data:'NEW!', tag:'"two"'}]);
    assert.equal(changed.bytes, 'NEW!');
    const failed = await transfer([...attempts, {status:503}, {data:'PKab'}]);
    assert.deepEqual(failed.calls, [{}, request, {}]);
    assert.equal(failed.result, -503);
    assert.equal(failed.bytes, 'PK');
    const repeated = await transfer([...attempts, refused, {data:'PKab'}]);
    assert.deepEqual(repeated.calls, [{}, request, {}]);
    assert.notEqual(repeated.result, 1);
    const unsolicited = await transfer([...attempts, partial]);
    assert.equal(unsolicited.result, -1);
    assert.equal(unsolicited.bytes, 'PK');
  }
});

test('a range-limited file host can finish a map without using the one retry', async () => {
  const byte = (offset, data) => ({status:206, range:'bytes '+offset+'-'+offset+'/4', length:1, data});
  const request = n => ({Range:'bytes='+n+'-', 'If-Range':'"one"'});
  const tail = [byte(1,'K'),byte(2,'a'),byte(3,'b')];
  for (const at of [0,1,2]) {
    const replies = [...tail], calls = [request(1),request(2),request(3)];
    replies.splice(at,0,{status:503});
    calls.splice(at,0,request(at+1));
    const map = await transfer(replies,3,'P');
    assert.deepEqual(map.calls,calls);
    assert.equal(map.result,1);
    assert.equal(map.bytes,'PKab');
    assert.deepEqual(map.progress,[50,75,99]);
  }
  const short = await transfer([{status:503},tail[0],{status:503},...tail.slice(1)],3,'P');
  assert.equal(short.result,-503);
  assert.equal(short.bytes,'PK');
  assert.deepEqual(short.calls,[request(1),request(1),request(2)]);

  const oversized = await transfer([byte(2,'ab')],2,'PK');
  assert.equal(oversized.result,-1);
  assert.equal(oversized.bytes,'PK');
  const changed = await transfer([tail[0],{...tail[1],tag:'"two"'},{data:'PKcd'}],4,'P');
  assert.deepEqual(changed.calls,[request(1),request(2),{}]);
  assert.equal(changed.bytes,'PKcd');
  assert.equal(changed.result,1);
});

test('a failed error body does not cancel the one retry for a map or a saved prefix', async () => {
  const outage = () => ({status:503, data:new ReadableStream({start(controller) {
    controller.error(new TypeError('Connection closed after response headers'));
  }})});
  const fresh = await transfer([outage(),{data:'PKab'}]);
  assert.deepEqual(fresh.calls,[{},{}]);
  assert.equal(fresh.result,1);
  assert.equal(fresh.bytes,'PKab');

  const request = {Range:'bytes=2-', 'If-Range':'"one"'};
  const rest = {status:206,range:'bytes 2-3/4',length:2,data:'ab'};
  const resumed = await transfer([outage(),rest],2,'PK');
  assert.deepEqual(resumed.calls,[request,request]);
  assert.equal(resumed.result,1);
  assert.equal(resumed.bytes,'PKab');

  const failed = await transfer([outage(),outage(),rest],2,'PK');
  assert.deepEqual(failed.calls,[request,request]);
  assert.equal(failed.result,-503);
  assert.equal(failed.bytes,'PK');
});

test('one retry for a temporary outage, no retry for a missing file or full storage', async () => {
  for (const status of [408,500,502,503,504]) {
    const ok = await transfer([{status},{data:'PKab'}]);
    assert.equal(ok.result,1);
    assert.equal(ok.calls.length,2);
    const failed = await transfer([{status},{status},{data:'PKab'}]);
    assert.equal(failed.result,-status);
    assert.equal(failed.calls.length,2);
  }
  for (const status of [403,404,413,429]) {
    const refused = await transfer([{status},{data:'PKab'}]);
    assert.equal(refused.result,-status);
    assert.equal(refused.calls.length,1);
  }
  const full = await transfer([{data:'PKab'}],3);
  assert.equal(full.result,-2);
  assert.equal(full.bytes,'');
});

test('a streamed map uses the game size for space only, and a known HTTP size takes precedence', async () => {
  const stream = {length:null,data:'PKab'};
  const refused = await transfer([stream],3,'',true,()=>0,4);
  assert.equal(refused.result,-2);
  assert.equal(refused.bytes,'');
  const shortfalls = [];
  const ok = await transfer([stream],3,'',true,n=>shortfalls.push(n),4);
  assert.equal(ok.result,1);
  assert.deepEqual(shortfalls,[1]);
  assert.equal(ok.bytes,'PKab');
  // A file host can repack an archive, so a redirect size cannot set its byte boundary.
  for (const hint of [0,3,5]) {
    assert.equal((await transfer([stream],6,'',true,undefined,hint)).result,1);
    assert.equal((await transfer([{...stream,length:4}],4,'',true,undefined,hint)).result,1);
  }
});

test('a full streamed reply with the same strong validator can keep the saved prefix', async () => {
  const stream = {length:null,data:'PKab'};
  const ok = await transfer([stream],2,'PK',true,undefined,4);
  assert.equal(ok.result,1);
  assert.equal(ok.bytes,'PKab');
  assert.deepEqual(ok.progress,[99]);
  const changed = await transfer([{...stream,tag:'"two"'}],2,'PK',true,undefined,4);
  assert.equal(changed.result,-2);
});

test('a resumed map can reclaim just its missing space from other partials', async () => {
  const calls = [];
  const reclaim = shortage => { calls.push(shortage); return 1; };
  const first = {status:206, data:'a', length:1, range:'bytes 2-2/4'};
  const last = {status:206, data:'b', length:1, range:'bytes 3-3/4'};
  const ok = await transfer([first,last],0,'PK',true,reclaim);
  assert.equal(ok.result,1);
  assert.equal(ok.bytes,'PKab');
  assert.deepEqual(calls,[2]);
});

test('low space ends a resumed transfer before it writes, a full disk while it writes', async () => {
  const part = {status:206, data:'ab', length:2, range:'bytes 2-3/4'};
  const refused = await transfer([part],1,'PK');
  assert.equal(refused.result,-2);
  assert.equal(refused.bytes,'PK');
  const failed = await transfer([part],2,'PK',0);
  assert.equal(failed.result,-2);
  // Older partial files that could not be tidied are no sign of a full computer.
  const untidy = await transfer([part],2,'PK',-1);
  assert.equal(untidy.result,-1);
  const resumed = await transfer([part],2,refused.bytes);
  assert.deepEqual(resumed.calls,[{Range:'bytes=2-', 'If-Range':'"one"'}]);
  assert.equal(resumed.bytes,'PKab');
});

test('a host ignoring Range cannot erase a matching partial map or charge for its bytes twice', async () => {
  const full = {data:'PKab'};
  const refused = await transfer([full], 1, 'PK');
  assert.equal(refused.result, -2);
  assert.equal(refused.bytes, 'PK');

  const request = {Range:'bytes=2-', 'If-Range':'"one"'};
  // The repeated prefix can span chunks, even ending mid-chunk.
  const data = new ReadableStream({start(controller) {
    for (const chunk of ['P','Ka','b']) controller.enqueue(Buffer.from(chunk));
    controller.close();
  }});
  const resumed = await transfer([{data}], 2, refused.bytes);
  assert.equal(resumed.result, 1);
  assert.deepEqual(resumed.calls, [request]);
  assert.equal(resumed.bytes, 'PKab');
  assert.deepEqual(resumed.progress, [75,99]);

  const retry = await transfer([{data:'P'},full], 2, 'PK');
  assert.deepEqual(retry.calls, [request,request]);
  assert.equal(retry.bytes, 'PKab');
  assert.equal(retry.result, 1);
  for (const replacement of [{tag:'"two"'},{tag:'W/"one"'},{length:5,data:'XYabc'}]) {
    const changed = await transfer([{data:'XYab',...replacement}], 8, 'PK');
    assert.equal(changed.result, 1);
    assert.equal(changed.bytes, replacement.data || 'XYab');
  }
});

test('a reopened transfer starts with its validator and recovers from a stale range', async () => {
  const request = {Range:'bytes=2-', 'If-Range':'"one"'};
  const resumed = await transfer([{status:206, data:'ab', length:2, range:'bytes 2-3/4'}],2,'PK');
  assert.deepEqual(resumed.calls,[request]);
  assert.equal(resumed.result,1);
  assert.equal(resumed.bytes,'PKab');
  const stale = await transfer([{status:416}, {data:'PKcd'}],4,'PK');
  assert.deepEqual(stale.calls,[request,{}]);
  assert.equal(stale.bytes,'PKcd');
  assert.equal(stale.result,1);
});

test('a reopened map retries from zero when the host cannot validate the partial response', async () => {
  const request = {Range:'bytes=2-', 'If-Range':'"one"'};
  const rest = {status:206, data:'ab', length:2, range:'bytes 2-3/4'};
  for (const change of [{tag:''}, {tag:'"two"'}, {range:'bytes 1-2/4'}, {length:3}]) {
    const result = await transfer([{...rest,...change}, {data:'PKcd'}],4,'PK');
    assert.deepEqual(result.calls,[request,{}]);
    assert.equal(result.result,1);
    assert.equal(result.bytes,'PKcd');
  }
  const rejected = await transfer([{...rest,tag:''}, rest],4,'PK');
  assert.equal(rejected.result,-1);
  assert.equal(rejected.bytes,'');
  assert.deepEqual(rejected.calls,[request,{}]);
});

test('a direct join shows the game once its download screen is ready', () => {
  const shell = readFileSync(new URL('../../src/web/shell.html', import.meta.url), 'utf8');
  const overlay = {style:{display:'grid'}};
  let focused = false, refreshes = 0;
  const state = shell.slice(shell.indexOf('clientState: function'),shell.indexOf('onAbort: startupError'));
  const client = runInNewContext('({' + state + '})', {
    input:{refreshHiddenCursor() {
      assert.equal(overlay.style.display,'none');
      assert.equal(focused,true);
      refreshes++;
    }},
    overlay, canvas:{focus() { focused = true; }}, Module:{}, failed:false, gameLaunch:{}, joinedServer:null,
    transport:{workerRoute:{}}, voiceInput:{reset() {}}, enableBackgroundHost() {}, setMsg() {},
  });
  for (const phase of [3,4,5]) client.clientState(phase,null,false);
  assert.equal(overlay.style.display,'grid');
  assert.equal(focused,false);
  assert.equal(refreshes,0);
  client.clientState(5,null,true);
  assert.equal(overlay.style.display,'none');
  assert.equal(focused,true);
  assert.equal(refreshes,1);
  client.clientState(5,null,false);
  assert.equal(overlay.style.display,'grid');
  client.clientState(7,null,false);
  assert.equal(overlay.style.display,'grid');
  client.clientState(8,null,false);
  assert.equal(overlay.style.display,'none');
  assert.equal(refreshes,2);
  // A later join from the game never used the launcher panel.
  client.clientState(5,null,true);
  client.clientState(5,null,false);
  assert.equal(overlay.style.display,'none');
  assert.equal(refreshes,2);
});

test('download failures remain visible after joining from inside the game', async () => {
  const shell = readFileSync(new URL('../../src/web/shell.html', import.meta.url), 'utf8');
  const notice = {hidden:true}, overlay = {style:{display:'none'}}, timers = new Map();
  const messages = [];
  const Module = runInNewContext(readFileSync(new URL('../../src/web/game_start.js', import.meta.url), 'utf8') + `
    const Module = {
      ${shell.slice(shell.indexOf('clientState: function'),shell.indexOf('onAbort: startupError'))}
    };
    Module.archiveProgress=GameStart.downloadProgress({engine:Module,notice,overlay,failed,showLoading,setMsg,showBar,setProgress});
    Module`, {
    notice,
    document:{getElementById:id=>id==='downloadError' ? notice : null},
    overlay, showLoading() {}, canvas:{focus() {}}, failed:false, gameLaunch:null, joinedServer:null,
    transport:{workerRoute:{}}, voiceInput:{reset() {}}, enableBackgroundHost() {},
    setMsg:text=>messages.push(text), showBar() {}, setProgress() {},
    setTimeout(fn, ms) { timers.set(fn, ms); return fn; }, clearTimeout(fn) { timers.delete(fn); },
  });
  const report = status => Module.archiveProgress('/opfs/home/mod/map-test.iwd.tmp',status);
  function elapse(ms) {
    assert.equal(timers.size,1);
    const [[callback,delay]] = timers;
    assert.equal(delay,ms);
    timers.delete(callback);
    callback();
  }
  // The direct host failed, but the game server immediately supplied the file.
  report(-4);
  assert.equal(notice.hidden,true);
  report(0);
  assert.equal(timers.size,0);
  assert.equal(notice.hidden,true);
  report(-404);
  Module.clientState(5,null,true,true);
  assert.equal(timers.size,0);
  assert.equal(notice.hidden,true);
  report(-7);
  elapse(1000);
  assert.match(notice.textContent,/map-test.iwd.*interrupted/);
  Module.clientState(3);
  assert.equal(notice.hidden,true);
  // A large file is read for some seconds before it is kept. A small one shows nothing.
  report(101);
  Module.archiveProgress(null,0);
  assert.equal(timers.size,0);
  report(101);
  elapse(300);
  assert.equal(notice.textContent,'Checking map-test.iwd…');
  assert.equal(notice.hidden,false);
  report(-8);
  assert.equal(notice.hidden,true);
  elapse(1000);
  assert.match(notice.textContent,/map-test.iwd.*damaged. Join again/);
  Module.clientState(3);
  report(-503);
  Module.clientState(3);
  assert.equal(timers.size,0);
  report(-4);
  Module.clientState(8);
  assert.equal(timers.size,0);
  const resumed = await transfer(['offline',{status:206, data:'ab', length:2, range:'bytes 2-3/4'}],2,'PK');
  const request = {Range:'bytes=2-', 'If-Range':'"one"'};
  assert.deepEqual(resumed.calls,[request,request]);
  assert.equal(resumed.result,1);
  assert.equal(resumed.bytes,'PKab');
  const unavailable = await transfer(['offline','offline'],2,'PK');
  assert.deepEqual(unavailable.calls,[request,request]);
  assert.equal(unavailable.bytes,'PK');
  report(unavailable.result);
  elapse(1000);
  assert.match(notice.textContent,/map-test[.]iwd.*reach the file host/);
  const stalled = await transfer(['stalled'],2,'PK');
  assert.deepEqual(stalled.calls,[request]);
  assert.equal(stalled.bytes,'PK');
  report(stalled.result);
  elapse(1000);
  assert.match(notice.textContent,/map-test[.]iwd.*30 seconds/);
  const limited = await transfer([{status:429}]);
  assert.equal(limited.calls.length,1);
  report(limited.result);
  elapse(1000);
  assert.match(notice.textContent,/map-test[.]iwd.*too many requests/);
  report(-503);
  Module.clientState(5,null,true,false);
  elapse(1000);
  assert.equal(notice.hidden,false);
  assert.equal(notice.textContent,'Could not download map-test.iwd. HTTP 503');
  assert.equal(overlay.style.display,'none');
  // A requested file alone is no proof that the server took over.
  Module.clientState(5,null,true,false);
  assert.equal(notice.hidden,false);
  Module.clientState(5,null,true,true);
  assert.equal(notice.hidden,true);
  assert.equal(notice.textContent,'');
  assert.equal(timers.size,0);
  assert.equal(overlay.style.display,'none');
  report(-404);
  elapse(1000);
  assert.equal(notice.hidden,false);
  report(0);
  assert.equal(notice.hidden,true);
  // With no room the game's own message box says so. The page keeps the words for its log.
  report(-2);
  assert.equal(notice.hidden,true);
  assert.equal(timers.size,0);
  assert.equal(messages.at(-1),'Not enough room for map-test.iwd. Free some space on this computer, then join again.');
  report(-9);
  assert.equal(notice.hidden,true);
  assert.match(messages.at(-1),/^Could not save map-test.iwd.*or restart the browser/);
  report(-3);
  assert.match(notice.textContent,/install/);
  Module.clientState(3);
  assert.equal(notice.hidden,true);
  report(-1);
  elapse(1000);
  assert.equal(notice.hidden,false);
  elapse(8000);
  assert.equal(notice.hidden,true);
  overlay.style.display='grid';
  report(-1);
  assert.equal(notice.hidden,true);
  assert.equal(timers.size,0);
  assert.match(messages.at(-1),/map-test\.iwd.*interrupted/);
});
