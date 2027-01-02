/* Capture the same play.cfg camera sequence used by the native replay runner.
 * Requires Node 22+, a provisioned loopback site and a fresh test browser.
 * Use Chrome remote debugging by default or --firefox for WebDriver BiDi.
 * For Firefox, start a separate disposable profile with --no-remote and
 * --remote-debugging-port PORT, then pass --port PORT to this script.
 * For Safari, run safaridriver -p PORT separately on a test Mac and use
 * --safari --port PORT. The runner opens and deletes a WebDriver session.
 * Stop the driver and clean its disposable profiles after the test. */
import fs from "node:fs/promises";
import { basename, join } from "node:path";
import { parseArgs } from "node:util";
import { setTimeout as sleep } from "node:timers/promises";

// Read the frame captured by the engine before presentation. The page canvas
// can already display a later frame when a worker's console message arrives.
function readReplayFrame(name, expectedWidth, expectedHeight) {
  const bytes = Module.FS.readFile("/replayhome/main/screenshots/" + name + ".tga");
  const header = new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength);
  const width = header.getUint16(12, true);
  const height = header.getUint16(14, true);
  if (width !== expectedWidth || height !== expectedHeight || bytes[0] !== 0 || bytes[1] !== 0 ||
      bytes[2] !== 2 || bytes[16] !== 24 || bytes[17] !== 32 ||
      bytes.length !== 18 + width * height * 3)
    throw Error("Unexpected engine screenshot format for " + name);

  const canvas = document.createElement("canvas");
  canvas.width = width;
  canvas.height = height;
  const context = canvas.getContext("2d");
  const image = context.createImageData(width, height);
  for (let src = 18, dst = 0; src < bytes.length; src += 3, dst += 4) {
    image.data[dst] = bytes[src + 2];
    image.data[dst + 1] = bytes[src + 1];
    image.data[dst + 2] = bytes[src];
    image.data[dst + 3] = 255;
  }
  context.putImageData(image, 0, 0);
  return canvas.toDataURL("image/png");
}

const { values } = parseArgs({
  options: {
    safari: { type: "boolean" },
    firefox: { type: "boolean" },
    site: { type: "string" },
    port: { type: "string" },
    demo: { type: "string" },
    config: { type: "string" },
    renderer: { type: "string" },
    graphics: { type: "string", multiple: true, default: [] },
    resolution: { type: "string", default: "1920x1080" },
    output: { type: "string" },
    preferences: { type: "string" },
    timeout: { type: "string", default: "600" },
  },
});
if (
  ![
    "site",
    "port",
    "demo",
    "config",
    "renderer",
    "output",
  ].every((k) => values[k])
)
  throw Error(
    "Supply --site --port --demo --config --renderer --output",
  );
if (values.firefox && values.safari) throw Error("Select only one browser");
const timeoutSeconds = Number(values.timeout);
if (!Number.isSafeInteger(timeoutSeconds) || timeoutSeconds <= 0)
  throw Error("Expected a positive timeout in seconds");
const site = new URL(values.site);
for (const parameter of ["setup", "relay", "hostRelay"]) site.searchParams.delete(parameter);
if (
  !["127.0.0.1", "localhost", "[::1]"].includes(site.hostname) ||
  !["http:", "https:"].includes(site.protocol)
)
  throw Error("The local replay site must be on loopback");
if (!["dx7", "dx9"].includes(values.renderer)) throw Error("Select dx7 or dx9");
// Pass settings before renderer initialization, then check every captured
// frame. A fresh profile can overwrite startup values during autoconfiguration.
const allowedGraphics = new Map([
  ["sc_enable", /^[01]$/], ["sc_blur", /^[0-4]$/],
  ["r_aaSamples", /^[124]$/], ["r_zFeather", /^[01]$/],
  ["r_glow", /^[01]$/], ["r_distortion", /^[01]$/],
  ["r_textureMode", /^(nearest|linear|bilinear|trilinear|anisotropic)$/],
  ["r_anisotropy", /^([2-9]|1[0-6])$/],
  ["r_picmip_manual", /^[01]$/],
  ["r_picmip", /^[0-3]$/], ["r_picmip_bump", /^[0-3]$/], ["r_picmip_spec", /^[0-3]$/],
]);
const requestedGraphics = new Map();
for (const setting of values.graphics) {
  const [name, value, ...extra] = setting.split("=");
  if (extra.length || !allowedGraphics.get(name)?.test(value))
    throw Error("Unexpected graphics setting " + setting);
  if (requestedGraphics.has(name)) throw Error("Repeated graphics setting " + name);
  requestedGraphics.set(name, value);
}
// Keep manual full detail for lighting comparisons. With --graphics
// r_picmip_manual=0, record the engine's choices without setting the tiers.
const textureTiers = ["r_picmip", "r_picmip_bump", "r_picmip_spec"];
if (requestedGraphics.get("r_picmip_manual") === "0") {
  if (textureTiers.some(name => requestedGraphics.has(name)))
    throw Error("Automatic texture detail cannot be combined with manual mip levels");
} else {
  for (const name of textureTiers) {
    if (!requestedGraphics.has(name)) requestedGraphics.set(name, "0");
  }
  requestedGraphics.set("r_picmip_manual", "1");
}
const graphicsArgs = [...requestedGraphics].flatMap(([name, value]) => ["+set", name, value]);
const mode = /^([1-9]\d{0,4})x([1-9]\d{0,4})$/.exec(values.resolution);
if (!mode || Number(mode[1]) > 65535 || Number(mode[2]) > 65535)
  throw Error("Expected a resolution in WIDTHxHEIGHT format within the TGA dimension range");
const width = Number(mode[1]);
const height = Number(mode[2]);
const debug = new URL("http://127.0.0.1");
if (!/^\d+$/.test(values.port) || Number(values.port) < 1 || Number(values.port) > 65535)
  throw Error("Expected a loopback browser port from 1 to 65535");
debug.port = values.port;
const [demo, config] = await Promise.all([
  fs.readFile(values.demo),
  fs.readFile(values.config, "utf8"),
]);
const demoName = basename(values.demo);
if (!/^[\w-]+\.dm_1$/.test(demoName)) throw Error("Expected a .dm_1 replay");
// Query the live dvars immediately before each screenshot. A new profile can
// run hardware autoconfiguration after the launcher supplies its arguments.
const graphicsDvars = [
  "r_rendererInUse", "r_mode", "r_normalMap", "r_specularMap",
  // Playback can ignore protected camera and model commands in play.cfg.
  "cg_draw2D", "cg_drawGun", "cg_thirdPerson", "cg_drawCrosshair", "cg_crosshairAlpha",
  "cg_thirdPersonAngle", "cg_thirdPersonRange",
  "r_drawSModels", "r_drawXModels", "r_lightMap", "r_specularColorScale",
  "r_gamma", "r_debugShader", ...allowedGraphics.keys(),
  // Loading the map before a demo runs its script and can change glow strength.
  "r_glowBloomIntensity0", "r_glowBloomIntensity1", "r_glowSkyBleedIntensity0",
];
const shots = [];
// The renderer can read a queued screenshot several frames later. Re-query
// explicit changes in the script so a stale setting never labels that image.
const captureConfig = "set qa_replayCaptureTime 1\n" + config.split(/\r?\n/).map((command) => {
  const shot = /^\s*screenshot\s+(\w+)\s*$/i.exec(command)?.[1];
  if (shot) {
    shots.push(shot);
    return ["set qa_replayShot " + shot, "qa_replayShot", ...graphicsDvars, command].join("\n");
  }
  const assignment = /^\s*(?:seta?\s+)?(\w+)\s+\S/i.exec(command)?.[1];
  const name = shots.length && assignment && graphicsDvars.find(key => key.toLowerCase() === assignment.toLowerCase());
  return name ? command + "\n" + name : command;
}).join("\n");
if (!shots.length || new Set(shots).size !== shots.length)
  throw Error("Expected uniquely named screenshot commands");
await fs.mkdir(values.output, { recursive: true });

// Safari WebDriver has no preload command or console subscription. Use a
// fresh session and attach while the offline archives are being prepared.
async function safariRequest(path, body) {
  const response = await fetch(new URL(path, debug), {
    method: body ? "POST" : "DELETE",
    headers: {"Content-Type": "application/json"},
    body: JSON.stringify(body),
    signal: AbortSignal.timeout(60000),
  });
  const {value} = await response.json();
  if (!response.ok) throw Error("Safari WebDriver: " + value?.error);
  return value;
}
let safariSession;
const safariExecute = (script, ...args) =>
  safariRequest(safariSession + "/execute/sync", {script, args});

const tab = values.safari || values.firefox ? null : await (
  await fetch(new URL("/json/new?about:blank", debug), { method: "PUT" })
).json();
const ws = values.safari ? null : new WebSocket(tab ? tab.webSocketDebuggerUrl : "ws://127.0.0.1:" + values.port + "/session");
let context, closeContext;
try {
  if (ws) await new Promise((resolve, reject) => {
    ws.onopen = resolve;
    ws.onerror = reject;
  });
  let sequence = 0,
    timedemoSummary,
    correctRenderer = false,
    failure;
  const calls = new Map();
  if (ws) ws.onclose = () => {
    failure ??= Error("Browser disconnected during replay");
    for (const call of calls.values()) call.reject(failure);
    calls.clear();
  };
  const written = new Set();
  const sceneTimes = new Map();
  const settings = new Map();
  const rejectedSettings = new Set();
  let querying;
  if (ws) ws.onmessage = (event) => {
    const m = JSON.parse(event.data);
    if (m.id) {
      const call = calls.get(m.id);
      if (call) {
        calls.delete(m.id);
        m.error ? call.reject(Error(m.message ?? m.error.message)) : call.resolve(m.result);
      }
    } else if (m.method === "Runtime.exceptionThrown" ||
               (m.method === "log.entryAdded" && m.params.type === "javascript" && m.params.level === "error")) {
      failure = Error("Browser exception during replay");
    } else if (m.method === "Runtime.consoleAPICalled" ||
               (m.method === "log.entryAdded" && m.params.type === "console")) {
      observe(m.params.args?.[0]?.value);
    }
  };
  function observe(msg) {
    if (typeof msg !== "string") return;
    if (
      msg.includes(
        "Using Direct3D " + values.renderer.slice(-1) + " code path",
      )
    )
      correctRenderer = true;
    const line = msg.replace(/\^[0-9]/g, "").trim();
    const rejected = /^(\w+) is cheat protected\.$/.exec(line)?.[1];
    if (graphicsDvars.includes(rejected) && !rejectedSettings.has(rejected)) {
      rejectedSettings.add(rejected);
      console.warn("Replay ignored " + rejected + ". Check the saved frame settings before comparing images.");
    }
    const marker = /^"qa_replayShot" is: "(\w+)"/i.exec(line);
    if (marker && shots.includes(marker[1])) {
      querying = new Map();
      settings.set(marker[1], querying);
    }
    const dvar = /^"(\w+)" is: "([^"]*)"/.exec(line);
    if (dvar && graphicsDvars.includes(dvar[1])) {
      const [, name, value] = dvar;
      for (const [shot, recorded] of settings) {
        if (sceneTimes.has(shot) || !recorded.has(name)) continue;
        if (recorded.get(name) !== value) {
          failure ??= Error(shot + " changed " + name + " from " + recorded.get(name) +
            " to " + value + " before readback. Wait after the screenshot before changing settings.");
        }
      }
      querying?.set(name, value);
      if (querying?.size === graphicsDvars.length) querying = undefined;
    }
    const capture = /^\[replay-capture\] screenshots\/(\w+)\.tga sceneTime=(-?\d+)$/.exec(line);
    if (capture && shots.includes(capture[1])) sceneTimes.set(capture[1], Number(capture[2]));
    const screenshot = msg.match(/^Wrote screenshots\/(\w+)\.tga\s*$/);
    if (screenshot && shots.includes(screenshot[1])) written.add(screenshot[1]);
    const timing = msg.match(/\b\d+ frames, [\d.]+ seconds: [\d.]+ fps/);
    if (timing) timedemoSummary = timing[0];
  }
  const call = (method, params = {}) =>
    new Promise((resolve, reject) => {
      const id = ++sequence;
      const timeout = setTimeout(() => {
        calls.delete(id);
        reject(Error(method + " timed out"));
      }, 120000);
      calls.set(id, {
        resolve: (r) => {
          clearTimeout(timeout);
          resolve(r);
        },
        reject: (e) => {
          clearTimeout(timeout);
          reject(e);
        },
      });
      ws.send(JSON.stringify({ id, method, params }));
    });
  async function evaluate(expression, userGesture = false) {
    if (values.safari) return safariExecute("return " + expression);
    if (values.firefox) {
      const reply = await call("script.evaluate", {expression, awaitPromise: true, target: {context}});
      if (reply.type !== "success") throw Error("Replay page evaluation failed: " + reply.exceptionDetails?.text);
      return reply.result.value;
    }
    const reply = await call("Runtime.evaluate", {
      expression,
      returnByValue: true,
      userGesture,
    });
    if (reply.exceptionDetails) throw Error("Replay page evaluation failed");
    return reply.result.value;
  }
  async function until(predicate, seconds, description) {
    const deadline = Date.now() + seconds * 1000;
    while (Date.now() < deadline) {
      if (failure) throw failure;
      if (await predicate()) return;
      await sleep(200);
    }
    throw Error("Timed out waiting for " + description);
  }
  const installReplay = `
    const originalMain=module.callMain;
    module.callMain=args=>{
      Module.FS.mkdirTree('/replayhome/main/demos');
      Module.FS.writeFile('/replayhome/main/demos/'+${JSON.stringify(demoName)},Uint8Array.from(atob(${JSON.stringify(demo.toString("base64"))}),c=>c.charCodeAt(0)));
      Module.FS.writeFile('/replayhome/main/compare.cfg',${JSON.stringify(captureConfig)});
      if (args.includes('+connect')) throw Error('Offline replay attempted to connect');
      const replayArgs=[...args];
      const home=replayArgs.indexOf('fs_homepath');
      if(home<0) throw Error('Replay requires a game home directory');
      replayArgs[home+1]='/replayhome';
      window.replayStarted = true;
      return originalMain([...replayArgs,'+set','r_rendererPreference',${JSON.stringify(values.renderer)},'+set','r_mode',${JSON.stringify(values.resolution)},
        '+set','r_gamma','1',...${JSON.stringify(graphicsArgs)},'+exec','compare.cfg']);
    };
  `;
  const source = values.safari ? null : `
    Object.defineProperty(window, 'Module', {configurable:true, set(module) {
      Object.defineProperty(window, 'Module', {value:module, writable:true, configurable:true});
      // The launcher publishes Module before assigning its runtime callbacks.
      // Keep the hook when that assignment happens after this preload.
      let initialize = module.onRuntimeInitialized;
      const start = function(...initArgs) {
        ${installReplay}
        return initialize.apply(this, initArgs);
      };
      Object.defineProperty(module, "onRuntimeInitialized", {
        configurable: true, enumerable: true,
        get() { return initialize && start; },
        set(callback) { initialize = callback; },
      });
    }});
    `;
  if (values.safari) {
    const {sessionId, capabilities} = await safariRequest("/session", {
      capabilities: {alwaysMatch: {browserName: "safari"}},
    });
    safariSession = "/session/" + encodeURIComponent(sessionId);
    console.log("Safari", capabilities.browserVersion);
  } else if (values.firefox) {
    const {capabilities} = await call("session.new", {capabilities: {alwaysMatch: {}}});
    console.log("Firefox", capabilities.browserVersion);
    ({context} = await call("browsingContext.create", {type: "tab"}));
    closeContext = () => call("browsingContext.close", {context});
    await call("session.subscribe", {events: ["log.entryAdded"], contexts: [context]});
    await call("browsingContext.activate", {context});
    await call("browsingContext.setViewport", {context, viewport: {width, height}, devicePixelRatio: 1});
    await call("script.addPreloadScript", {contexts: [context], functionDeclaration: "() => {" + source + "}"});
  } else {
    await call("Runtime.enable");
    await call("Page.enable");
    await call("Page.bringToFront");
    await call("Emulation.setFocusEmulationEnabled", { enabled: true });
    await call("Emulation.setDeviceMetricsOverride", {width, height, deviceScaleFactor: 1, mobile: false});
    await call("Page.addScriptToEvaluateOnNewDocument", {source});
  }
  const saved = new Set();
  const started = performance.now();
  let replayStart;
  async function collectFrames() {
    if (values.safari) {
      const {logs, failed} = await safariExecute(
        "return {logs: window.replayLogs.splice(0), failed: !!window.replayError}");
      if (failed) throw Error("Browser exception during replay");
      for (const msg of logs) observe(msg);
      if (failure) throw failure;
    }
    for (const shot of written) {
      if (failure) throw failure;
      if (saved.has(shot)) continue;
      const captured = settings.get(shot);
      const missing = graphicsDvars.filter(name => !captured?.has(name));
      if (missing.length) throw Error("Missing graphics settings for " + shot + ": " + missing.join(", "));
      if (captured.get("r_rendererInUse") !== values.renderer)
        throw Error("Unexpected active renderer at " + shot);
      for (const [name, expected] of requestedGraphics) {
        if (captured.get(name) !== expected)
          throw Error(shot + " expected " + name + "=" + expected + ", got " + captured.get(name));
      }
      if (!sceneTimes.has(shot)) throw Error("Missing rendered scene time for " + shot);
      const data = await evaluate("(" + readReplayFrame.toString() + ")(" + [JSON.stringify(shot), width, height].join(",") + ")");
      if (!data?.startsWith("data:image/png;base64,"))
        throw Error("Missing frame " + shot);
      await fs.writeFile(join(values.output, shot + ".png"), Buffer.from(data.split(",")[1], "base64"));
      await fs.writeFile(join(values.output, shot + ".settings.json"), JSON.stringify({ ...Object.fromEntries(captured), sceneTimeMs: sceneTimes.get(shot) }, null, 2) + "\n");
      saved.add(shot);
      console.log("Captured " + shot);
    }
    return timedemoSummary && saved.size === shots.length;
  }
  try {
    if (values.safari) {
      await safariRequest(safariSession + "/url", {url: site.href});
      await until(() => safariExecute(
        "return location.href === arguments[0] && typeof window.Module?.callMain === 'function' && !!window.Module.FS",
        site.href), 30, "game runtime");
      await safariExecute(`
        if (location.href !== arguments[0]) throw Error("Unexpected replay page");
        const logs = window.replayLogs = [];
        for (const name of ["log", "warn", "error"]) {
          const original = console[name];
          console[name] = function(...args) {
            if (typeof args[0] === "string") logs.push(args[0]);
            return original.apply(this, args);
          };
        }
        window.addEventListener("error", () => { window.replayError = true; });
        const module = window.Module;
        ${installReplay}
      `, site.href);
    } else if (values.firefox) {
      await call("browsingContext.navigate", {context, url: site.href, wait: "interactive"});
    } else {
      await call("Page.navigate", { url: site.href });
    }
    await until(() => evaluate("window.replayStarted === true"), 900, "offline archive preparation");
    replayStart = performance.now();
    console.log("Archive preparation: %d ms", Math.round(replayStart - started));
    await until(collectFrames, timeoutSeconds, "replay completion");
  } finally {
    const ended = performance.now();
    if (replayStart === undefined) {
      console.log("Archive preparation incomplete after %d ms", Math.round(ended - started));
    } else {
      console.log("Replay: %d ms, saved %d/%d frames", Math.round(ended - replayStart), saved.size, shots.length);
    }
  }
  if (!correctRenderer) throw Error("Requested renderer did not start");
  console.log(
    values.renderer,
    demoName,
    shots.length + " frames captured at " + values.resolution + " · " + timedemoSummary,
  );
} finally {
  if (closeContext && ws.readyState === WebSocket.OPEN) await closeContext().catch(() => {});
  ws?.close();
  if (safariSession) await safariRequest(safariSession);
  if (tab) await fetch(new URL("/json/close/" + tab.id, debug));
}
