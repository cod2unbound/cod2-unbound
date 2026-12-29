'use strict';

// Optional integration check. Run against a private Moscow pack prepared
// from the local installation. No game files are part of the test suite.
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const build = path.resolve(process.argv[2]);
const factory = require(path.join(build,'campaign_browser.js'));
const load = require(path.join(build,'stage.js'));

async function check() {
    const bytes = fs.readFileSync(process.argv[3]);
    await assert.rejects(load(factory,bytes.subarray(0,128)), /prepared/);
    const bad = Buffer.from(bytes);
    bad.writeUInt32LE(0xffffffff,bad.indexOf(10)+9);
    await assert.rejects(load(factory,bad), /Incomplete/);
    const {wasm, name} = await load(factory,bytes);
    assert.equal(name,'moscow');
    const mesh = wasm._SpBrowserMesh();
    assert.ok(mesh);
    const [v,nv,i,ni,l,nl] = new Uint32Array(wasm.HEAPU8.buffer,mesh,6);
    assert.ok(v && nv && i && ni && l && nl && !(ni%3));
    assert.ok(new Uint32Array(wasm.HEAPU8.buffer,i,ni).every(index => index < nv));
    console.log(name,nv,'vertices',ni,'indices',nl,'lightmaps');
    for (let n=0; n<600; n++) {
        const result = wasm._SpBrowserStep(n>250 ? 1 : 0,n===250 ? 20 : 0,0,0);
        assert.equal(result,0,wasm.UTF8ToString(wasm._SpBrowserMessage()));
        const camera = new Float32Array(wasm.HEAPU8.buffer,wasm._SpBrowserCamera(),6);
        assert.ok(camera.every(Number.isFinite));
        assert.equal(camera[5],n+1);
        if (n===0 || n===249 || n===599) console.log('camera',...camera);
    }
    console.log('PASS');
}
check().catch(error => { console.error(error); process.exitCode = 1; });
