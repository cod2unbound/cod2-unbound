// Exercise the replay runner with a queued screenshot and no game assets.
import assert from "node:assert/strict";
import { mkdtemp, readFile, rm, writeFile } from "node:fs/promises";
import { tmpdir } from "node:os";
import { join } from "node:path";
import { test } from "node:test";
import { runInNewContext } from "node:vm";

test("Chrome replay settings must stay stable until readback", t => checkReplay(t, "chrome"));
test("Firefox replay settings must stay stable until readback", t => checkReplay(t, "firefox"));

test("Safari replay settings must stay stable until readback", t => checkReplay(t, "safari"));

async function checkReplay(t, browser) {
  const firefox = browser === "firefox";
  const safari = browser === "safari";
  const dir = await mkdtemp(join(tmpdir(), "replay-settings-"));
  const { argv } = process;
  const { fetch, WebSocket } = globalThis;
  t.after(async () => {
    process.argv = argv;
    Object.assign(globalThis, { fetch, WebSocket });
    await rm(dir, { recursive: true, force: true });
  });

  const demo = join(dir, "test.dm_1"), config = join(dir, "test.cfg");
  await writeFile(demo, "");
  await writeFile(config, "screenshot f20\nset r_debugShader 2\n");
  process.argv = [...argv.slice(0, 2), "--site", "http://127.0.0.1/", "--port", "1234",
    "--demo", demo, "--config", config, "--renderer", "dx9", "--output", dir];

  if (firefox || safari) process.argv.push("--" + browser);
  const run = name => import(`../../tools/web/compare_replay.mjs?${browser}-${name}`);
  let early, script, gameArgs, closed = 0;
  const applied = {
    r_textureMode: "bilinear", r_anisotropy: "8",
    r_picmip_manual: "1", r_picmip_spec: "0",
    cg_thirdPerson: "1", cg_thirdPersonAngle: "90", cg_thirdPersonRange: "160",
  };
  function fakeModule() {
    return  {
      FS: { mkdirTree() {}, writeFile(path, data) { if (path.endsWith(".cfg")) script = data; } },
      onRuntimeInitialized() { this.callMain(["+set", "fs_homepath", "/test"]); },
      callMain(args) { gameArgs = args; },
    };
  }
  function emitFrames(emit) {
    const values = { qa_replayShot: "f20", r_rendererInUse: "dx9", r_debugShader: "normal", ...applied };
    const capture = "[replay-capture] screenshots/f20.tga sceneTime=10650";
    emit("Using Direct3D 9 code path");
    for (const command of script.split("\n")) {
      if (command === "screenshot f20" && !early) emit(capture);
      if (command === "set r_debugShader 2") values.r_debugShader = "basisTangent";
      if (/^\w+$/.test(command)) emit('"' + command + '" is: "' + (values[command] ?? "0") + '"');
    }
    if (early) emit(capture);
    emit("Wrote screenshots/f20.tga");
    emit("100 frames, 2 seconds: 50 fps");
  }
  let page;
  globalThis.fetch = async (url, options) => {
    if (safari) {
      const ok = value => ({ok: true, json: async () => ({value})});
      if (url.pathname === "/session") {
        assert.equal(JSON.parse(options.body).capabilities.alwaysMatch.browserName, "safari");
        return ok({sessionId: "test", capabilities: {browserVersion: "test"}});
      }
      if (options.method === "DELETE") {
        assert.equal(url.pathname, "/session/test");
        closed++;
        return ok(null);
      }
      const { script: command, args } = JSON.parse(options.body);
      if (url.pathname === "/session/test/url") {
        page = { Module: fakeModule(), location: {href: "http://127.0.0.1/"}, atob,
          console: {log() {}, warn() {}, error() {}}, addEventListener() {} };
        page.window = page;
        return ok(null);
      }
      assert.equal(url.pathname, "/session/test/execute/sync");
      if (command.includes("function readReplayFrame")) return ok("data:image/png;base64,AA==");
      const result = runInNewContext("(function() {" + command + "}).apply(window, args)", {...page, args});
      if (page.replayLogs && !page.replayStarted) {
        page.Module.onRuntimeInitialized();
        emitFrames(value => page.console.log(value));
      }
      return ok(result);
    }
    assert(!firefox);
    return { json: async () => ({ id: 1 }) };
  };
  globalThis.WebSocket = class {
    static OPEN = 1;
    readyState = 1;
    constructor(url) {
      assert(!safari);
      if (firefox) assert.equal(url, "ws://127.0.0.1:1234/session");
      queueMicrotask(() => this.onopen());
    }
    close() {}
    send(text) {
      const { id, method, params } = JSON.parse(text);
      let result = {};
      if (method === "session.new") result = { capabilities: { browserVersion: "test" } };
      if (method === "browsingContext.create") result = { context: "replay" };
      if (method === "session.subscribe") assert.deepEqual(params, {events: ["log.entryAdded"], contexts: ["replay"]});
      if (method === "browsingContext.close") {
        assert.equal(params.context, "replay");
        closed++;
      }
      if (method === (firefox ? "script.addPreloadScript" : "Page.addScriptToEvaluateOnNewDocument")) {
        const window = {}, Module = early ? {noInitialRun: true} : fakeModule();
        const source = firefox ? "(" + params.functionDeclaration + ")()" : params.source;
        runInNewContext(source, { window, Module, atob });
        window.Module = Module;
        // The game page publishes Module before it installs its callbacks.
        if (early) Object.assign(Module, fakeModule());
        Module.onRuntimeInitialized();
      }
      if (method === (firefox ? "browsingContext.navigate" : "Page.navigate")) {
        const emit = value => this.onmessage({ data: JSON.stringify({
          method: firefox ? "log.entryAdded" : "Runtime.consoleAPICalled", params: { type: "console", args: [{ value }] },
        }) });
        emitFrames(emit);
      }
      if (method === (firefox ? "script.evaluate" : "Runtime.evaluate")) {
        if (firefox) assert.equal(params.target.context, "replay");
        result = { type: "success", result: { value: "data:image/png;base64,AA==" } };
      }
      this.onmessage({ data: JSON.stringify({ id, result }) });
    }
  };

  early = true;
  await assert.rejects(run("early"), /f20 changed r_debugShader .*before readback/);
  if (firefox || safari) assert.equal(closed, 1);
  const output = join(dir, "f20.settings.json");
  await assert.rejects(readFile(output), { code: "ENOENT" });
  early = false;
  await run("late");
  if (firefox || safari) assert.equal(closed, 2);
  const settings = JSON.parse(await readFile(output));
  assert.equal(settings.r_debugShader, "normal");
  assert.equal(settings.r_textureMode, "bilinear");
  assert.equal(settings.r_anisotropy, "8");
  assert(!gameArgs.includes("r_textureMode"));
  assert(!gameArgs.includes("r_anisotropy"));
  assert.equal(settings.cg_thirdPersonAngle, "90");
  assert.equal(settings.cg_thirdPersonRange, "160");
  assert.equal(settings.r_picmip_manual, "1");
  assert.equal(settings.r_picmip_spec, "0");

  process.argv.push("--graphics", "r_picmip_manual=0");
  await assert.rejects(run("overridden"), /expected r_picmip_manual=0, got 1/);
  Object.assign(applied, { r_picmip_manual: "0", r_picmip_spec: "1" });
  await run("automatic");
  if (safari) assert.equal(closed, 4);
  const automatic = JSON.parse(await readFile(output));
  assert.equal(automatic.r_picmip_manual, "0");
  assert.equal(automatic.r_picmip_spec, "1");
  assert.equal(gameArgs[gameArgs.indexOf("r_picmip_manual") + 1], "0");
  for (const tier of ["r_picmip", "r_picmip_bump", "r_picmip_spec"]) {
    assert(!gameArgs.includes(tier));
    process.argv.push("--graphics", tier + "=0");
    await assert.rejects(run("conflict-" + tier), /Automatic texture detail/);
    process.argv.splice(-2);
  }

  process.argv.push("--graphics", "r_textureMode=anisotropic", "--graphics", "r_anisotropy=16");
  await assert.rejects(run("filter-override"), /expected r_textureMode=anisotropic, got bilinear/);
  applied.r_textureMode = "anisotropic";
  await assert.rejects(run("level-override"), /expected r_anisotropy=16, got 8/);
  applied.r_anisotropy = "16";
  await run("anisotropic");
  const filtered = JSON.parse(await readFile(output));
  for (const name of ["r_textureMode", "r_anisotropy"]) {
    assert.equal(gameArgs[gameArgs.indexOf(name) + 1], applied[name]);
    assert.equal(filtered[name], applied[name]);
  }
  process.argv.splice(-4);
  for (const invalid of ["r_textureMode=unknown", "r_anisotropy=1", "r_anisotropy=17"]) {
    process.argv.push("--graphics", invalid);
    await assert.rejects(run(invalid), /Unexpected graphics setting/);
    process.argv.splice(-2);
  }
}
