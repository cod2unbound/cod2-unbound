export { gameQuit, matchHost, multiplayer } from "./play.ts"
export { startGame, enterGame, passwordAnswer } from "./launch.ts"
export { gameFailure, serverFailure } from "./failure.ts"
export { playerProfile } from "./profile.ts"
export { clientState } from "./client.ts"
export { openGameURL } from "./link.ts"
export { downloadProgress } from "./downloads.ts"
export { gameFiles, chooseFolder } from "./files.ts"
export { canvasSize, frameMeter, watchDisplayRate, graphicsProgress } from "./display.ts"
export { LaunchCard } from "./card.ts"
export { installStatus, fmtMB, panelUpdates } from "./status.ts"
export { installHosting } from "./hosting.ts"
export { installConnection } from "./connection.ts"
export { installInput } from "./input.ts"
export { acquireHome, mountHome } from "./home.ts"

interface Engine {
  mainScriptUrlOrBlob?: string
  wasmBinary?: Uint8Array
}

export async function currentBuild(engineRecord: string) {
  const response = await HostedAssets.download("cod2-build.txt", {
    cache: "no-store",
    credentials: "omit",
    redirect: "error",
    signal: AbortSignal.timeout(10_000),
  })
  if (!response.ok) {
    throw new Error("Could not check the game build. Reload to try again.")
  }
  const record = (await response.text()).trim()
  if (!/^[a-f0-9]{64}\.[a-f0-9]{64}$/.test(record)) {
    throw new Error("The game build record is incomplete. Reload to try again.")
  }
  return record === engineRecord
}

export async function verifiedFile(name: string, expected: string) {
  const response = await HostedAssets.download(name, {
    cache: "no-cache",
    credentials: "omit",
    redirect: "error",
  })
  if (!response.ok) {
    throw new Error("Could not load " + name + ". Reload to try again.")
  }
  const bytes = await response.arrayBuffer()
  const digest = new Uint8Array(await crypto.subtle.digest("SHA-256", bytes))
  const actual = Array.from(digest, (b) => b.toString(16).padStart(2, "0")).join("")
  if (actual !== expected) {
    throw new Error(name + " does not match this build. Reload to get the current files.")
  }
  return bytes
}

function checkGraphics() {
  // A context on the game canvas would prevent transfer to the worker.
  const probe = document.createElement("canvas")
  probe.width = probe.height = 1
  let gl
  try {
    gl = probe.getContext("webgl2", { alpha: false, antialias: false, powerPreference: "high-performance" })
  } catch {
    /* A browser may throw instead of returning null. */
  }
  if (!gl || gl.isContextLost()) {
    throw new Error(
      "WebGL 2 is unavailable. Enable graphics acceleration or use a browser with WebGL 2, then reload."
    )
  }
  gl.getExtension("WEBGL_lose_context")?.loseContext()
}

function watchBuild(engineRecord: string) {
  let checked = performance.now()
  function checkBuild() {
    if (document.hidden || performance.now() - checked < 60_000) {
      return
    }
    checked = performance.now()
    void currentBuild(engineRecord)
      .then((current) => {
        if (!current) {
          const notice = document.getElementById("buildNotice")
          if (notice) {
            notice.hidden = false
          }
          document.removeEventListener("visibilitychange", checkBuild)
        }
      })
      .catch(() => {
        /* An offline check must never end a match. */
      })
  }
  document.addEventListener("visibilitychange", checkBuild)
}

export async function loadEngine(
  engineRecord: string,
  engine: Engine,
  open: (home?: string) => void,
  accept: (request: ReturnType<typeof GameLaunch.prepare>, touch: boolean) => void
) {
  // Preview without consuming the request. The page reports any storage error below.
  try {
    open(GameLaunch.prepare()?.home)
  } catch {
    /* Leave the panel visible. */
  }
  if (!globalThis.crypto?.subtle) {
    throw new Error("Game file verification requires HTTPS or localhost.")
  }
  if (!(await currentBuild(engineRecord))) {
    throw new Error("This page is out of date. Reload to get the current game.")
  }
  if (!globalThis.crossOriginIsolated && document.querySelector('meta[name="cod2-threads"]')) {
    throw new Error(
      "This build needs shared memory. The host must enable cross-origin isolation before you reload."
    )
  }
  checkGraphics()
  const [js, wasm] = engineRecord.split(".")
  const [script, binary] = await Promise.all([verifiedFile("cod2.js", js), verifiedFile("cod2.wasm", wasm)])
  const request = GameLaunch.prepare()
  const touch =
    !!request &&
    matchMedia("(pointer: coarse)").matches &&
    !matchMedia("(any-pointer: fine)").matches &&
    !matchMedia("(hover: hover)").matches &&
    sessionStorage.getItem(request.scope + "touch") === "1"
  accept(request, touch)
  // Reuse the verified script for pthreads even if the site updates mid-start.
  const source = URL.createObjectURL(new Blob([script], { type: "text/javascript" }))
  engine.mainScriptUrlOrBlob = source
  engine.wasmBinary = new Uint8Array(binary)
  const element = document.createElement("script")
  element.src = source
  document.head.append(element)
  watchBuild(engineRecord)
}
