/* Capture the same play.cfg camera sequence used by the native replay runner.
 * Requires Node 22+, Chrome with remote debugging, and the provisioned stock site. */
import fs from "node:fs/promises";
import { basename, join } from "node:path";
import { parseArgs } from "node:util";
import { setTimeout as sleep } from "node:timers/promises";

const { values } = parseArgs({
  options: {
    site: { type: "string" },
    port: { type: "string" },
    demo: { type: "string" },
    config: { type: "string" },
    renderer: { type: "string" },
    output: { type: "string" },
    preferences: { type: "string" },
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
const site = new URL(values.site);
for (const parameter of ["setup", "relay", "hostRelay"]) site.searchParams.delete(parameter);
if (
  !["127.0.0.1", "localhost", "[::1]"].includes(site.hostname) ||
  !["http:", "https:"].includes(site.protocol)
)
  throw Error("The local replay site must be on loopback");
if (!["dx7", "dx9"].includes(values.renderer)) throw Error("Select dx7 or dx9");
const debug = new URL("http://127.0.0.1");
debug.port = values.port;
const [demo, config] = await Promise.all([
  fs.readFile(values.demo),
  fs.readFile(values.config, "utf8"),
]);
const demoName = basename(values.demo);
if (!/^[\w-]+\.dm_1$/.test(demoName)) throw Error("Expected a .dm_1 replay");
const shots = [...config.matchAll(/^\s*screenshot\s+(\w+)\s*$/gm)].map(
  (m) => m[1],
);
if (!shots.length || new Set(shots).size !== shots.length)
  throw Error("Expected uniquely named screenshot commands");
await fs.mkdir(values.output, { recursive: true });
const tab = await (
  await fetch(new URL("/json/new?about:blank", debug), { method: "PUT" })
).json();
const ws = new WebSocket(tab.webSocketDebuggerUrl);
try {
  await new Promise((resolve, reject) => {
    ws.onopen = resolve;
    ws.onerror = reject;
  });
  let sequence = 0,
    timedemoSummary,
    correctRenderer = false,
    failure;
  const calls = new Map();
  ws.onmessage = (event) => {
    const m = JSON.parse(event.data);
    if (m.id) {
      const call = calls.get(m.id);
      if (call) {
        calls.delete(m.id);
        m.error ? call.reject(Error(m.error.message)) : call.resolve(m.result);
      }
    } else if (m.method === "Runtime.exceptionThrown") {
      failure = Error("Browser exception during replay");
    } else if (m.method === "Runtime.consoleAPICalled") {
      const msg = m.params.args[0]?.value;
      if (typeof msg !== "string") return;
      if (
        msg.includes(
          "Using Direct3D " + values.renderer.slice(-1) + " code path",
        )
      )
        correctRenderer = true;
      const timing = msg.match(/\b\d+ frames, [\d.]+ seconds: [\d.]+ fps/);
      if (timing) timedemoSummary = timing[0];
    }
  };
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
  await call("Runtime.enable");
  await call("Page.enable");
  await call("Page.bringToFront");
  await call("Emulation.setFocusEmulationEnabled", { enabled: true });
  await call("Emulation.setDeviceMetricsOverride", {
    width: 1920,
    height: 1080,
    deviceScaleFactor: 1,
    mobile: false,
  });
  await call("Page.addScriptToEvaluateOnNewDocument", {
    source: `
    window.replayShots=Object.create(null);
    const original=console.log;let queued;
    console.log=function(...args){
      const line=String(args[0]);
      const name=line.match(/queued 'screenshots\\/(\\w+)\\.tga'/);
      if(name)queued=name[1];
      if(queued && line.includes('Wrote screenshots')){
        replayShots[queued]=document.querySelector('canvas').toDataURL();queued=null;
      }
      original.apply(this,args);
    };
    Object.defineProperty(window, 'Module', {configurable:true, set(module) {
      Object.defineProperty(window, 'Module', {value:module, writable:true, configurable:true});
      const initialize=module.onRuntimeInitialized;
      module.onRuntimeInitialized=function(...initArgs) {
        const originalMain=module.callMain;
        module.callMain=args=>{
          Module.FS.mkdirTree('/replayhome/main/demos');
          Module.FS.writeFile('/replayhome/main/demos/'+${JSON.stringify(demoName)},Uint8Array.from(atob(${JSON.stringify(demo.toString("base64"))}),c=>c.charCodeAt(0)));
          Module.FS.writeFile('/replayhome/main/compare.cfg',${JSON.stringify(config)});
          if (args.includes('+connect')) throw Error('Offline replay attempted to connect');
          const replayArgs=[...args];
          const home=replayArgs.indexOf('fs_homepath');
          if(home<0) throw Error('Replay requires a game home directory');
          replayArgs[home+1]='/replayhome';
          window.replayStarted = true;
          return originalMain([...replayArgs,'+set','r_rendererPreference',${JSON.stringify(values.renderer)},'+set','r_mode','1920x1080','+set','r_picmip_manual','1',
            '+set','r_picmip','0','+set','r_picmip_bump','0','+set','r_picmip_spec','0',
            '+set','r_gamma','1','+exec','compare.cfg']);
        };
        return initialize.apply(this, initArgs);
      };
    }});
    `,
  });
  await call("Page.navigate", { url: site.href });
  await until(() => evaluate("window.replayStarted === true"), 900, "offline archive preparation");
  const saved = new Set();
  await until(async () => {
    const ready = await evaluate("Object.keys(replayShots)");
    for (const shot of ready) {
      if (!shots.includes(shot) || saved.has(shot)) continue;
      const data = await evaluate("replayShots[" + JSON.stringify(shot) + "]");
      if (!data?.startsWith("data:image/png;base64,"))
        throw Error("Missing frame " + shot);
      await fs.writeFile(join(values.output, shot + ".png"), Buffer.from(data.split(",")[1], "base64"));
      saved.add(shot);
      console.log("Captured " + shot);
    }
    return timedemoSummary && saved.size === shots.length;
  }, 180, "replay completion");
  if (!correctRenderer) throw Error("Requested renderer did not start");
  console.log(
    values.renderer,
    demoName,
    shots.length + " frames captured at 1920×1080 · " + timedemoSummary,
  );
} finally {
  ws.close();
  await fetch(new URL("/json/close/" + tab.id, debug));
}
