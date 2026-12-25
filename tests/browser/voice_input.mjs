/* Exercise the production worklet and page with synthetic samples and fake devices only. */
import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
import {test} from 'node:test';
import {runInNewContext} from 'node:vm';

const source = readFileSync(new URL('../../src/web/voice_input.js', import.meta.url), 'utf8');
function worklet(sampleRate, acknowledge = true) {
  let Processor;
  const packets = [];
  const sandbox = {sampleRate, currentTime:0, registerProcessor(name, ctor) {
    assert.equal(name, 'cod2-voice');
    Processor = ctor;
  }, AudioWorkletProcessor:class {
    port = {postMessage:(data, transfer) => packets.push(structuredClone(data,{transfer}))};
  }};
  runInNewContext(source,sandbox);
  const processor = new Processor();
  function feed(count, signal) {
    for (let i=0; i<count; i+=128) {
      const samples = Float32Array.from({length:Math.min(count-i,128)},(_,j) => signal((i+j)/sampleRate));
      const output = new Float32Array(samples.length);
      sandbox.currentTime = i/sampleRate;
      const before = packets.length;
      assert(processor.process([[samples]],[[output]]));
      assert(!output.some(Boolean));
      if (acknowledge) for (let j=before; j<packets.length; ++j) processor.port.onmessage();
    }
    assert(packets.every(({pcm}) => pcm instanceof Int16Array && pcm.length === 160));
    return packets.flatMap(({pcm}) => [...pcm]);
  }
  return {feed,packets,processor};
}

for (const hz of [44100,48000,96000]) {
  test('mono conversion at '+hz+' Hz preserves pitch, gain and duration and rejects aliasing', () => {
    const tone = frequency => worklet(hz).feed(hz*1.25,t => .5*Math.sin(2*Math.PI*frequency*t));
    const pcm = tone(512);
    assert.equal(pcm.length,64*160);
    const settled = pcm.slice(160);
    const crossings = settled.filter((v,i) => v>=0 && settled[i-1]<0).length;
    assert(Math.abs(crossings-630)<=1);
    const rms = values => Math.sqrt(values.reduce((sum,v) => sum+v*v,0)/values.length);
    assert(Math.abs(rms(settled)-16384/Math.sqrt(2))<30);
    assert(rms(tone(6000).slice(160)) < 10);
    for (const sign of [-1,1]) {
      const loud = worklet(hz).feed(hz/10,() => sign*2);
      assert(loud.slice(160).every(x=>x===(sign>0 ? 32767 : -32768)));
    }
  });
}

test('backpressure limits messages in flight while the page is stalled', () => {
  const {feed,processor,packets} = worklet(48000,false);
  feed(48000,()=>0);
  assert.equal(packets.length,10);
  processor.port.onmessage();
  feed(48000,()=>0);
  assert.equal(packets.length,11);
});

function devices() {
  const requests=[],contexts=[],timers=new Set();
  let active=true;
  class AudioContext {
    constructor() { contexts.push(this); }
    currentTime = 1;
    destination = {};
    audioWorklet = {addModule:async path => assert.equal(path,'voice_input.js')};
    async resume() {}
    async close() {this.closed=true;}
    createMediaStreamSource() {
      return this.source={connect:node=>assert.equal(node,this.node),disconnect:()=>{this.disconnected=true;}};
    }
  }
  class AudioWorkletNode {
    constructor(ctx,name,options) {
      assert.equal(name,'cod2-voice');
      assert.equal(options.channelCount,1);
      ctx.node=this;
    }
    connect() {}
    disconnect() {this.disconnected=true;}
    port = {postMessage() {}, close() {this.closed=true;}};
    send(value,time=1) {
      this.port.onmessage({data:{pcm:new Int16Array(160).fill(value),time}});
    }
  }
  const navigator={mediaDevices:{getUserMedia(options) {
    assert.equal(options.audio.channelCount,1);
    assert.equal(options.video,undefined);
    return new Promise((resolve,reject) => {
      const track={stop() {this.stopped=true;}};
      requests.push({track,reject,grant:()=>resolve({getTracks:()=>[track],getAudioTracks:()=>[track]})});
    });
  }}};
  const page={AudioContext,AudioWorkletNode,navigator,setTimeout:fn=>{timers.add(fn);return fn;},
    clearTimeout:fn=>timers.delete(fn)};
  runInNewContext(source,page);
  const input=new page.CoD2VoiceInput(()=>active);
  const press=(down=true,event={code:'KeyR'})=>input.input({isTrusted:true,...event},down);
  return {input,requests,contexts,timers,press,leave(){active=false;}};
}
function receiver() {
  return {frames:[],stops:0,ms:1500,
    push(pcm,age) { this.frames.push([pcm[0],age]); },
    stop() { ++this.stops; },
    remaining() { return this.ms; }};
}
const tick=()=>new Promise(resolve=>setImmediate(resolve));

test('no startup, synthetic key, repeat or inactive-game prompt',async () => {
  const {input,press,contexts,leave}=devices();
  await input.start(receiver());
  press(true,{code:'KeyR',isTrusted:false});
  await input.start(receiver());
  press(true,{code:'KeyR',repeat:true});
  await input.start(receiver());
  leave();
  press();
  await input.start(receiver());
  assert.equal(contexts.length,0);
});

test('release during permission and late device events cannot replace or stop a newer session',async () => {
  const {input,requests,contexts,press,timers}=devices();
  press();
  const old=input.start(receiver());
  await tick();
  await input.start(receiver());
  assert.equal(requests.length,1);
  press(false);
  assert(contexts[0].closed);
  press(true,{button:3});
  const sink=receiver();
  const current=input.start(sink);
  await tick();
  requests[1].grant();
  await current;
  requests[0].grant();
  await old;
  assert(requests[0].track.stopped && !requests[1].track.stopped);
  const node=contexts[1].node;
  node.send(123);
  assert.deepEqual(sink.frames,[[123,0]]);
  press(false,{button:3});
  assert(requests[1].track.stopped && contexts[1].closed && contexts[1].disconnected);
  assert(node.port.closed && node.disconnected);
  assert.equal(timers.size,0);
  node.send(42);
  assert.equal(sink.stops,1);
  assert.deepEqual(sink.frames,[[123,0]]);
});

test('push fresh frames with their age and stop when the game stops reading',async () => {
  const {input,requests,contexts,press,timers}=devices();
  const sink=receiver();
  await input.start(sink);
  assert.equal(sink.stops,1);
  press();
  const ready=input.start(sink);
  await tick();
  requests[0].grant();
  await ready;
  const node=contexts[0].node;
  node.send(56,.5);
  node.send(57,.875);
  node.send(58,1.005);
  assert.deepEqual(sink.frames,[[57,125],[58,0]]);
  const fire=()=>{
    assert.equal(timers.size,1);
    const [timer]=timers;
    timers.delete(timer);
    timer();
  };
  sink.ms=200;
  fire();
  assert(!requests[0].track.stopped);
  sink.ms=0;
  fire();
  assert(requests[0].track.stopped);
  assert.equal(sink.stops,2);
  assert.equal(timers.size,0);
});

for (const reason of ['denied','inactive','device','worklet','timeout']) {
  test('cleanup on '+reason,async () => {
    const {input,requests,contexts,timers,press,leave}=devices();
    press();
    const sink=receiver();
    const ready=input.start(sink);
    await tick();
    const request=requests[0];
    if (reason==='denied') request.reject(Error());
    else request.grant();
    await ready;
    if (reason==='inactive') {leave();contexts[0].node.send(0);}
    if (reason==='device') request.track.onended();
    if (reason==='worklet') contexts[0].node.onprocessorerror();
    if (reason==='timeout') {sink.ms=0;[...timers][0]();}
    assert.equal(sink.stops,1);
    assert(contexts[0].closed);
    assert(reason==='denied'||request.track.stopped);
    assert.equal(timers.size,0);
    assert.equal(input.session,null);
  });
}
