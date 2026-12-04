// Click through the retail menu on a provisioned site using an isolated Chrome profile.
import assert from 'node:assert/strict';
import {parseArgs} from 'node:util';
import {setTimeout as delay} from 'node:timers/promises';

const {values} = parseArgs({options: {site: {type: 'string'}, port: {type: 'string'}, edition: {type:'string', default:'stock'}}});
assert(['stock','cod2x'].includes(values.edition));
const expectedVersion = values.edition === 'cod2x' ? '1.4.6.8' : '1.3';
const site = new URL(values.site);
assert(['127.0.0.1', 'localhost', '[::1]'].includes(site.hostname));
const debug = new URL('http://127.0.0.1');
debug.port = values.port;
const tab = await (await fetch(new URL('/json/new?about:blank', debug), {method:'PUT'})).json();
const socket = new WebSocket(tab.webSocketDebuggerUrl);
let sequence = 0, exception, reportedVersion;
const pending = new Map();
socket.onmessage = ({data}) => {
  const event = JSON.parse(data);
  if (event.method === 'Runtime.exceptionThrown')
    exception = Error(event.params.exceptionDetails.exception?.description || 'Browser exception');
  if (event.method === 'Runtime.consoleAPICalled') {
    const line = String(event.params.args[0]?.value);
    const match = line.match(/"shortversion" is: "([\d.]+)\^7"/);
    if (match) reportedVersion = match[1];
  }
  pending.get(event.id)?.(event);
};
function call(method, params = {}) {
  if (exception) throw exception;
  const id = ++sequence;
  return new Promise((resolve, reject) => {
    const timeout = setTimeout(() => { pending.delete(id); reject(Error(method + ' timed out')); }, 60000);
    pending.set(id, event => {
      clearTimeout(timeout);
      pending.delete(id);
      event.error ? reject(Error(event.error.message)) : resolve(event.result);
    });
    socket.send(JSON.stringify({id, method, params}));
  });
}
async function evaluate(expression) {
  const reply = await call('Runtime.evaluate', {expression, awaitPromise:true, returnByValue:true});
  if (reply.exceptionDetails) throw Error(reply.exceptionDetails.exception?.description);
  return reply.result.value;
}
async function capture() {
  const {data} = await call('Page.captureScreenshot');
  return evaluate(`(async () => {
    const image = new Image();
    image.src = 'data:image/png;base64,${data}';
    await image.decode();
    const ctx = new OffscreenCanvas(256,128).getContext('2d');
    ctx.drawImage(image,0,0,256,128);
    return Array.from(ctx.getImageData(0,0,256,128).data);
  })()`);
}
function difference(a, b) {
  let total = 0;
  for (let i=0; i<a.length; ++i) if (i%4 !== 3) total += Math.abs(a[i]-b[i]);
  return total / (a.length * .75);
}
async function click(x,y) {
  // Menu capture coordinates are measured on an 800 x 396 viewport.
  const point = {x:x*1.6, y:y*1.6};
  await call('Input.dispatchMouseEvent', {type:'mouseMoved', ...point});
  await delay(80);
  for (const type of ['mousePressed','mouseReleased'])
    await call('Input.dispatchMouseEvent', {type, button:'left', clickCount:1, ...point});
  await delay(180);
}
async function key(key,code,vk,text) {
  const event={key,code,windowsVirtualKeyCode:vk};
  await call('Input.dispatchKeyEvent',{type:'keyDown',...event,text});
  await call('Input.dispatchKeyEvent',{type:'keyUp',...event});
}
async function verifyScreen(label, baseline, same) {
  let diff;
  for (let i=0; i<10; ++i) {
    const pixels = await capture();
    const brightness = pixels.reduce((sum,c,i) => sum+(i%4===3 ? 0 : c),0)/(pixels.length*.75);
    diff = difference(baseline,pixels);
    if (brightness>10 && (same ? diff<.9 : diff>1)) return pixels;
    await delay(150);
  }
  throw Error(label + ' failed, mean pixel difference ' + diff.toFixed(2));
}
try {
  await new Promise((resolve,reject) => { socket.onopen=resolve; socket.onerror=reject; });
  await call('Runtime.enable');
  await call('Emulation.setDeviceMetricsOverride', {width:1280,height:634,deviceScaleFactor:1,mobile:false});
  await call('Page.navigate',{url:site.href});
  const deadline=Date.now()+180000;
  while (!await evaluate("document.querySelector('#overlay')?.style.display === 'none'")) {
    if (Date.now()>deadline) throw Error('Multiplayer menu startup timed out');
    await delay(200);
  }
  await delay(1500);
  const main=await capture();
  await key('`','Backquote',192);
  await verifyScreen('Console',main,false);
  for (const c of 'shortversion') await key(c,'Key'+c.toUpperCase(),c.toUpperCase().charCodeAt(0),c);
  await key('Enter','Enter',13,'\r');
  for (let i=0; i<30 && !reportedVersion && !exception; ++i) await delay(100);
  if (exception) throw exception;
  assert.equal(reportedVersion,expectedVersion);
  await key('`','Backquote',192);
  await verifyScreen('Close console',main,true);
  console.log('Console opened, reported '+reportedVersion+' and closed');
  for (const [label,x,y,backX,backY] of [
    ['Join Game',480,165,198,350], ['Start New Server',480,190,182,350],
    ['Select Profile',480,215,519,350], ['Options',480,264,466,300],
  ]) {
    await click(x,y);
    await verifyScreen(label,main,false);
    await click(backX,backY);
    await verifyScreen(label+' return',main,true);
    console.log(label+' returned to main');
  }
  await click(490,240);
  await verifyScreen('Multiplayer Options',main,false);
  await click(480,264);
  const options=await verifyScreen('Options',main,false);
  for (const [label,y] of [['Look',123],['Move',136],['Shoot',148],['Interact',160],
                            ['Graphics',215],['Sound',227],['Voice Chat',240],['Game Options',252]]) {
    await click(483,y);
    await verifyScreen(label,options,false);
    await click(466,300);
    await verifyScreen(label+' return',main,true);
    await click(480,264);
    await verifyScreen('Reopen Options',main,false);
    console.log(label+' returned to main');
  }
} finally {
  socket.close();
  await fetch(new URL('/json/close/'+tab.id,debug));
}
