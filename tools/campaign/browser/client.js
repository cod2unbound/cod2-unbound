'use strict';
async function startCampaign({files, current, options, request, check, publish, finished, failed}) {
  const linked = new Set(), failedShaders = new Set();
  let total = 0, stages = 0;
  const canvas = document.querySelector('canvas');
  canvas.oncontextmenu = event => event.preventDefault();
  // SDL listens for pointerlockchange, but Emscripten ignores the promise.
  // A browser refusing capture must not end the mission as an unhandled
  // rejection. Keep the original result for callers that do await it.
  const capture = canvas.requestPointerLock;
  if (capture) {
    canvas.requestPointerLock = function (...args) {
      const request = capture.apply(this, args);
      request?.catch(error => console.warn('Campaign mouse capture failed', error.name));
      return request;
    };
  }
  const show = () => document.querySelector('p')?.remove();
  const output = line => {
    console.log(line);
    check?.log?.(line);
  };
  window.addEventListener('error', event => failed(event.message));
  window.addEventListener('unhandledrejection', event => failed(String(event.reason)));
  await new Promise((resolve, reject) => {
    window.Module = {
      preRun() {
        Object.assign(Module.ENV, options, {
          COD2_CAMPAIGN_HOME:'/run', SP_REQUEST:request,
          COD2X_TEST_SERVICE_URL:'http://127.0.0.1:9',
          COD2X_TEST_UPDATER_ADDRESS:'127.0.0.1:9',
          COD2X_TEST_UPDATER_URL:'http://127.0.0.1:9/api/updater/check'
        });
        if (check) {
          if (check.session) Module.ENV.COD2_CAMPAIGN_SESSION = check.session;
          if (check.triple) Module.ENV.COD2_CAMPAIGN_THREE_PICTURES = '1';
          if (check.measure) Module.ENV.SP_DRAW_EVERY_TICK = '1';
          if (check.route) Module.ENV.COD2_CAMPAIGN_ROUTE = check.route;
          let limit = check.drive;
          if (check.training) {
            Module.ENV.COD2_CAMPAIGN_TRAINING = check.training;
            // A recording without a route ends after its last input tick.
            const last = /(?:^|;)([0-9]+) [^;]+;$/.exec(check.training);
            if (last && limit == null) limit = Number(last[1]) + 1;
          }
          if (limit) {
            // The seeded drive also clocks the mixer. Pitch and channel
            // availability determine when sounds wake waiting scripts.
            Module.ENV.COD2_CAMPAIGN_DRIVE = String(limit);
            Module.ENV.COD2_CAMPAIGN_DRIVE_SEED = String(check.seed ?? 1);
          }
        }
      },
      canvas, noInitialRun:true, print:output, printErr:output, publish,
      gpuProgramResult(name, ok, count) {
        total = count;
        if (ok) linked.add(name);
        else output('Could not link ' + name);
      },
      shaderResult(kind, name, ok) {
        if (ok) ++stages;
        else failedShaders.add(kind + ' ' + name);
      },
      finished(code, next) {
        if (check) {
          output('Campaign WebGL ' + linked.size + '/' + total + ' linked, ' +
            stages + ' material stages, ' + failedShaders.size + ' failed');
          for (const name of failedShaders) output('Missing stage ' + name);
          check.observe?.(Module);
        }
        const record = fs.readdir('/run').includes('options')
          ? fs.readFile('/run/options', {encoding:'utf8'}) : null;
        finished(code, next, record);
      },
      onExit: code => failed('Campaign exited with code ' + code),
      onAbort: reason => failed(String(reason)),
      onRuntimeInitialized:resolve,
      renderFrame: check?.frame && (time => check.frame(time, Module.HEAPU8.byteLength))
    };
    const script = document.createElement('script');
    script.src = 'campaign_client.js';
    script.onerror = () => reject(Error('Could not load the campaign client.'));
    document.head.append(script);
  });
  Module.attachDisplay(document.querySelector('#display'), show);
  const fs = Module.FS;
  fs.mkdirTree('/run');
  fs.mkdirTree('/campaign/campaign-local');
  if (current) fs.writeFile('/campaign/campaign-local/current.sp', current);
  Module.mountPickedFiles('/install', files);
  canvas.focus();
  Module.callMain(check ? ['/install', '--check'] : ['/install']);
}
