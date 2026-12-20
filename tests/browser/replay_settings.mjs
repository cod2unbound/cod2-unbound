// Exercise the replay runner with a queued screenshot and no game assets.
import assert from "node:assert/strict";
import { mkdtemp, readFile, rm, writeFile } from "node:fs/promises";
import { tmpdir } from "node:os";
import { join } from "node:path";
import { test } from "node:test";
import { runInNewContext } from "node:vm";

test("replay settings must stay stable until the renderer reads the frame", async t => {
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

  let early, script, gameArgs;
  const applied = { r_picmip_manual: "1", r_picmip_spec: "0" };
  globalThis.fetch = async () => ({ json: async () => ({ id: 1 }) });
  globalThis.WebSocket = class {
    constructor() { queueMicrotask(() => this.onopen()); }
    close() {}
    send(text) {
      const { id, method, params } = JSON.parse(text);
      let result = {};
      if (method === "Page.addScriptToEvaluateOnNewDocument") {
        const window = {}, Module = {
          FS: { mkdirTree() {}, writeFile(path, data) { if (path.endsWith(".cfg")) script = data; } },
          onRuntimeInitialized() { this.callMain(["+set", "fs_homepath", "/test"]); },
          callMain(args) { gameArgs = args; },
        };
        runInNewContext(params.source, { window, Module, atob });
        window.Module = Module;
        Module.onRuntimeInitialized();
      }
      if (method === "Page.navigate") {
        const emit = value => this.onmessage({ data: JSON.stringify({
          method: "Runtime.consoleAPICalled", params: { args: [{ value }] },
        }) });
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
      if (method === "Runtime.evaluate") result = { result: { value: "data:image/png;base64,AA==" } };
      this.onmessage({ data: JSON.stringify({ id, result }) });
    }
  };

  early = true;
  await assert.rejects(import("../../tools/web/compare_replay.mjs?early"), /f20 changed r_debugShader .*before readback/);
  const output = join(dir, "f20.settings.json");
  await assert.rejects(readFile(output), { code: "ENOENT" });
  early = false;
  await import("../../tools/web/compare_replay.mjs?late");
  const settings = JSON.parse(await readFile(output));
  assert.equal(settings.r_debugShader, "normal");
  assert.equal(settings.r_picmip_manual, "1");
  assert.equal(settings.r_picmip_spec, "0");

  process.argv.push("--graphics", "r_picmip_manual=0");
  await assert.rejects(import("../../tools/web/compare_replay.mjs?overridden"), /expected r_picmip_manual=0, got 1/);
  Object.assign(applied, { r_picmip_manual: "0", r_picmip_spec: "1" });
  await import("../../tools/web/compare_replay.mjs?automatic");
  const automatic = JSON.parse(await readFile(output));
  assert.equal(automatic.r_picmip_manual, "0");
  assert.equal(automatic.r_picmip_spec, "1");
  assert.equal(gameArgs[gameArgs.indexOf("r_picmip_manual") + 1], "0");
  for (const tier of ["r_picmip", "r_picmip_bump", "r_picmip_spec"]) {
    assert(!gameArgs.includes(tier));
    process.argv.push("--graphics", tier + "=0");
    await assert.rejects(import("../../tools/web/compare_replay.mjs?conflict-" + tier), /Automatic texture detail/);
    process.argv.splice(-2);
  }
});
