'use strict';

// Parse the same private file in the page and the Node integration check.
// Keep the original map bytes intact. The binary data after them is the
// input stream used by the offline campaign workers.
async function openCampaignStage(factory, bytes) {
    const end = bytes.subarray(0,80).indexOf(10);
    const header = new TextDecoder().decode(bytes.subarray(0,Math.max(0,end)));
    const match = /^SP2 ([0-9]{3,9}) ([a-z0-9_-]{1,47})$/.exec(header);
    if (!match || +match[1] < 320 || +match[1] > 192*1024*1024 ||
        +match[1]+end+72 >= bytes.length || bytes.length > 320*1024*1024)
        throw Error('Open a stage prepared from your game files.');
    const view = new DataView(bytes.buffer,bytes.byteOffset+end+1,+match[1]);
    if (view.getUint32(0,false) !== 0x49425350 || view.getUint32(4,true) !== 4)
        throw Error('Unrecognized stage data.');
    for (let i=0; i<39; ++i) {
        const size = view.getUint32(8+i*8,true), offset = view.getUint32(12+i*8,true);
        if (size && (offset < 320 || offset+size > view.byteLength)) throw Error('Incomplete stage data.');
    }
    const start = end+1+view.byteLength;
    const metadata = new TextDecoder().decode(bytes.subarray(start,start+match[2].length+3));
    if (!metadata.startsWith(match[2]+' ') || !/ [0-3]\n$/.test(metadata))
        throw Error('Invalid stage name or difficulty.');
    const materials = view.getUint32(8,true)/72;
    const tail = bytes.length - materials*64*64*4;
    if (!Number.isInteger(materials) || materials < 1 || materials > 1024 || tail <= start+72)
        throw Error('Incomplete stage colors.');
    const length = view.getUint32(8+37*8,true), offset = view.getUint32(12+37*8,true);
    const world = new TextDecoder().decode(bytes.subarray(end+1+offset,end+1+offset+Math.min(length,8192))).split('}')[0];
    const fields = Object.fromEntries([...world.matchAll(/"([^"]+)"\s*"([^"]*)"/g)].map(m => [m[1].toLowerCase(),m[2]]));
    const color = (fields.suncolor || '0 0 0').trim().split(/\s+/).map(Number);
    const ambient = Number(fields.ambient || 0);
    const intensity = (Number(fields.sunlight || 0)-(ambient > 2 ? ambient*4/255 : ambient)) *
                      (1-Number(fields.diffusefraction || .5));
    const sun = color.map(c => intensity*c/(Math.max(...color) || 1));
    if (sun.length !== 3 || !sun.every(Number.isFinite)) throw Error('Invalid map lighting.');
    const wasm = await factory({print() {}, printErr: console.warn});
    wasm.FS.writeFile('/stage',bytes.subarray(end+1,tail));
    try {
        if (wasm.callMain([match[1],'0','0','0','0','stage']))
            throw Error('The campaign could not load this stage.');
    } finally {
        wasm.FS.unlink('/stage');
    }
    return {wasm, name: match[2], sun, colors: bytes.slice(tail)};
}

if (typeof module !== 'undefined') module.exports = openCampaignStage;
