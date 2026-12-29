'use strict';

const canvas = document.querySelector('canvas');
const notice = document.querySelector('#notice');
const message = document.querySelector('#message');
const pause = document.querySelector('#pause');
const restart = document.querySelector('#restart');
const file = document.querySelector('#file');
const tick = document.querySelector('#tick');
const held = new Set();
const keys = ['KeyW','KeyS','KeyA','KeyD','KeyE','Space','KeyC','KeyZ','Mouse0'];
let game, draw, active, dx = 0, dy = 0, reply = 0, last = 0;

function renderer(wasm, colors, sun) {
    const gl = canvas.getContext('webgl2', {alpha: false});
    if (!gl) throw Error('This view needs WebGL 2.');
    const mesh = wasm._SpBrowserMesh();
    if (!mesh) throw Error('The map has no usable world geometry.');
    const memory = wasm.HEAPU8.buffer;
    const [vertices, nv, indices, ni, maps, nm] = new Uint32Array(memory,mesh,6);
    const program = gl.createProgram();
    function attach(type, source) {
        const shader = gl.createShader(type);
        gl.shaderSource(shader, '#version 300 es\n' + source);
        gl.compileShader(shader);
        if (!gl.getShaderParameter(shader,gl.COMPILE_STATUS)) throw Error(gl.getShaderInfoLog(shader));
        gl.attachShader(program,shader);
        gl.deleteShader(shader);
    }
    attach(gl.VERTEX_SHADER, `
        layout(location=0) in vec3 point;
        layout(location=1) in vec3 light;
        layout(location=2) in vec3 surface;
        uniform vec3 eye;
        uniform vec2 angles;
        out vec3 uv, detail;
        void main() {
            vec3 p = point-eye;
            vec2 c = cos(angles), s = sin(angles);
            float f = dot(p.xy,vec2(c.x,s.x));
            float z = f*c.y-p.z*s.y;
            gl_Position = vec4(p.x*s.x-p.y*c.x,(f*s.y+p.z*c.y)*1.77778,z*1.0001-4.0,z);
            uv = light;
            detail = surface;
        }`);
    attach(gl.FRAGMENT_SHADER, `
        precision highp float;
        uniform highp sampler2DArray pages;
        uniform float layers;
        uniform sampler2D tiles;
        uniform vec3 sunlight;
        in vec3 uv, detail;
        out vec4 pixel;
        void main() {
            float tile = floor(detail.z+.5);
            vec2 origin = vec2(mod(tile,32.0),floor(tile/32.0))*64.0;
            vec2 coord = (origin+fract(detail.xy)*63.0+.5)/vec2(textureSize(tiles,0));
            vec4 color = texture(tiles,coord);
            if (color.a < .5) discard;
            vec4 light = uv.z < layers ? texture(pages,uv) : vec4(.5,.5,.5,0);
            vec3 rgb = color.rgb * sqrt(max(vec3(.05),light.rgb+sunlight*light.a));
            float fog = smoothstep(450.0,6000.0,1.0/gl_FragCoord.w);
            pixel = vec4(mix(rgb,vec3(.59,.62,.62),fog),1);
        }`);
    gl.linkProgram(program);
    if (!gl.getProgramParameter(program,gl.LINK_STATUS)) throw Error(gl.getProgramInfoLog(program));
    gl.useProgram(program);
    const buffers = [];
    function bind(type,data) {
        const b = gl.createBuffer();
        buffers.push(b);
        gl.bindBuffer(type,b);
        gl.bufferData(type,data,gl.STATIC_DRAW);
    }
    bind(gl.ARRAY_BUFFER,new Float32Array(memory,vertices,nv*9));
    bind(gl.ELEMENT_ARRAY_BUFFER,new Uint32Array(memory,indices,ni));
    for (let i=0; i<3; ++i) {
        gl.enableVertexAttribArray(i);
        gl.vertexAttribPointer(i,3,gl.FLOAT,false,36,i*12);
    }
    const texture = gl.createTexture();
    const target = gl.TEXTURE_2D_ARRAY;
    gl.bindTexture(target,texture);
    gl.texParameteri(target,gl.TEXTURE_MIN_FILTER,gl.LINEAR);
    gl.texParameteri(target,gl.TEXTURE_WRAP_S,gl.CLAMP_TO_EDGE);
    gl.texParameteri(target,gl.TEXTURE_WRAP_T,gl.CLAMP_TO_EDGE);
    gl.texImage3D(target,0,gl.RGBA8,512,512,Math.max(1,nm),0,gl.RGBA,gl.UNSIGNED_BYTE,
                  nm ? new Uint8Array(memory,maps,nm*1048576) : null);
    gl.uniform1f(gl.getUniformLocation(program,'layers'),nm);
    gl.uniform3fv(gl.getUniformLocation(program,'sunlight'),sun);
    const tiles = gl.createTexture();
    gl.activeTexture(gl.TEXTURE1);
    gl.bindTexture(gl.TEXTURE_2D,tiles);
    gl.texParameteri(gl.TEXTURE_2D,gl.TEXTURE_MIN_FILTER,gl.LINEAR);
    const height = 64*Math.ceil(colors.length/(32*64*64*4));
    gl.texImage2D(gl.TEXTURE_2D,0,gl.RGBA8,2048,height,0,gl.RGBA,gl.UNSIGNED_BYTE,null);
    for (let n=0; n<colors.length/16384; ++n)
        gl.texSubImage2D(gl.TEXTURE_2D,0,(n%32)*64,Math.floor(n/32)*64,64,64,
                         gl.RGBA,gl.UNSIGNED_BYTE,colors,n*16384);
    gl.uniform1i(gl.getUniformLocation(program,'tiles'),1);
    gl.activeTexture(gl.TEXTURE0);
    gl.enable(gl.DEPTH_TEST);
    gl.clearColor(.59,.62,.62,1);
    const eye = gl.getUniformLocation(program,'eye'), angles = gl.getUniformLocation(program,'angles');
    if (gl.getError()) throw Error('The graphics device could not load this map.');
    function render() {
        const pos = wasm._SpBrowserCamera();
        const [x,y,z,yaw,pitch,t] = new Float32Array(wasm.HEAPU8.buffer,pos,6);
        gl.uniform3f(eye,x,y,z);
        gl.uniform2f(angles,yaw*Math.PI/180,pitch*Math.PI/180);
        gl.clear(gl.COLOR_BUFFER_BIT|gl.DEPTH_BUFFER_BIT);
        gl.drawElements(gl.TRIANGLES,ni,gl.UNSIGNED_INT,0);
        tick.textContent = 'Tick ' + t;
    }
    render.release = () => {
        gl.deleteTexture(texture);
        gl.deleteTexture(tiles);
        buffers.forEach(b => gl.deleteBuffer(b));
        gl.deleteProgram(program);
    };
    return render;
}

function stop(text, canResume = false) {
    active = false;
    held.clear();
    dx = dy = reply = 0;
    notice.textContent = text;
    if (document.pointerLockElement === canvas) document.exitPointerLock();
    pause.disabled = !canResume;
    pause.textContent = 'Resume';
}

function resume() {
    active = true;
    last = performance.now();
    pause.disabled = false;
    pause.textContent = 'Pause';
    notice.textContent = '';
    canvas.focus();
}

async function start() {
    stop('Opening stage…');
    if (draw) draw.release();
    draw = game = null;
    file.disabled = restart.disabled = true;
    const stage = file.files[0];
    try {
        if (!stage || stage.size > 320*1024*1024) throw Error('Choose a local stage file.');
        const bytes = new Uint8Array(await stage.arrayBuffer());
        const {wasm, name, colors, sun} = await openCampaignStage(CampaignStage,bytes);
        draw = renderer(wasm,colors,sun);
        game = wasm;
        message.textContent = name.replaceAll('_',' ') + ' · Click the view to look around.';
        resume();
        draw();
    } catch (error) {
        stop(error.message || 'This stage could not start.');
        message.textContent = 'Check the local stage file.';
    } finally {
        restart.disabled = !stage;
        file.disabled = false;
    }
}

function frame(now) {
    requestAnimationFrame(frame);
    if (!active || now-last < 50) return;
    try {
        const mask = keys.reduce((m,k,i) => held.has(k) ? m | (1 << i) : m,0);
        const yaw = 3*(held.has('ArrowLeft')-held.has('ArrowRight'));
        const pitch = 3*(held.has('ArrowDown')-held.has('ArrowUp'));
        // Bound catch-up after a stall. Always simulate whole 50 ms steps.
        last = Math.max(last,now-200);
        let state = 0;
        while (now-last >= 50 && !state) {
            state = game._SpBrowserStep(mask,yaw-dx*.1,pitch+dy*.1,reply);
            dx = dy = reply = 0;
            last += 50;
        }
        draw();
        const text = game.UTF8ToString(game._SpBrowserMessage());
        if (state) stop(({1:'Mission complete',2:'Mission failed',3:'End of stage'})[state] || text || 'Mission stopped.');
        else if (text) message.textContent = text + (text === 'moscow_difficulty' ? ' · 1–4' :
            ['invert_axis1','invert_axis2','moscow_skill'].includes(text) ? ' · Y / N' : '');
        else message.textContent = 'Click the view to look around.';
    } catch (error) { stop(error.message || 'Mission stopped.'); }
}

file.onchange = start;
restart.onclick = start;
pause.onclick = () => active ? stop('Paused',true) : resume();
window.addEventListener('blur', () => { if (active) stop('Paused',true); });
canvas.onmousedown = e => {
    if (!active || e.button !== 0) return;
    if (document.pointerLockElement !== canvas) canvas.requestPointerLock();
    else held.add('Mouse0');
};
window.addEventListener('mouseup', () => held.delete('Mouse0'));
document.addEventListener('pointerlockchange', () => {
    if (active && !document.pointerLockElement) stop('Paused',true);
});
canvas.onmousemove = e => {
    if (active && document.pointerLockElement === canvas) { dx += e.movementX; dy += e.movementY; }
};
window.addEventListener('keydown', e => {
    if (e.code === 'Escape' && !pause.disabled && !e.repeat) return pause.click();
    if (!active || e.target !== canvas || e.altKey || e.ctrlKey || e.metaKey) return;
    if (keys.includes(e.code) || e.code.startsWith('Arrow')) { e.preventDefault(); held.add(e.code); }
    if (!e.repeat) {
        const prompt = game.UTF8ToString(game._SpBrowserMessage());
        if (prompt === 'moscow_difficulty' && /^Digit[1-4]$/.test(e.code)) reply = Number(e.code[5]);
        if (['invert_axis1','invert_axis2','moscow_skill'].includes(prompt))
            reply = ({KeyY:1,KeyN:2})[e.code] || reply;
    }
});
window.addEventListener('keyup', e => held.delete(e.code));
requestAnimationFrame(frame);
