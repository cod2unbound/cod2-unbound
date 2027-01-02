interface SizePage {
  publish(): ((width: number, height: number) => void) | undefined
  signal(): AbortSignal
}

// Browser bars change the layout viewport. A keyboard can also shrink
// and pan just the visible area. Follow both immediately, but only ask
// the game for new render targets once the layout has settled.
function watchTouchViewport(canvas: HTMLCanvasElement, signal: AbortSignal, refit: () => void) {
  const view = window.visualViewport
  let width = window.innerWidth,
    height = window.innerHeight,
    timer: ReturnType<typeof setTimeout> | undefined
  function update() {
    canvas.style.setProperty("--visible-width", String(view?.width ?? window.innerWidth) + "px")
    canvas.style.setProperty("--visible-height", String(view?.height ?? window.innerHeight) + "px")
    canvas.style.setProperty("--visible-left", String(view?.offsetLeft ?? 0) + "px")
    canvas.style.setProperty("--visible-top", String(view?.offsetTop ?? 0) + "px")
    if (width !== window.innerWidth || height !== window.innerHeight) {
      width = window.innerWidth
      height = window.innerHeight
      clearTimeout(timer)
      timer = setTimeout(refit, 200)
    }
  }
  window.addEventListener("resize", update, { capture: true, signal })
  view?.addEventListener("resize", update, { signal })
  view?.addEventListener("scroll", update, { signal })
  signal.addEventListener("abort", () => clearTimeout(timer), { once: true })
  update()
}

export function canvasSize(canvas: HTMLCanvasElement, page: SizePage) {
  let publishCanvasSize: (() => void) | undefined
  function watchCanvasSize(refit?: () => void) {
    const publish = page.publish()
    if (!publish || typeof ResizeObserver !== "function") {
      return
    }
    const signal = page.signal()
    if (refit) {
      watchTouchViewport(canvas, signal, refit)
    }
    publishCanvasSize = () => {
      const rect = canvas.getBoundingClientRect()
      publish(rect.width, rect.height)
    }
    const observer = new ResizeObserver(publishCanvasSize)
    observer.observe(canvas)
    // Publish before SDL handles resize, even before the next layout callback.
    window.addEventListener("resize", publishCanvasSize, { capture: true, signal })
    document.addEventListener("fullscreenchange", publishCanvasSize, { capture: true, signal })
    signal.addEventListener(
      "abort",
      () => {
        observer.disconnect()
        publishCanvasSize = undefined
      },
      { once: true }
    )
    publishCanvasSize()
  }
  function fitCanvas(width: number, height: number) {
    const aspect = width / Math.max(1, height)
    // Keep the original viewport lengths on desktop. Firefox rounds a
    // multiplication of 100vh differently by one layout unit.
    canvas.style.setProperty("--canvas-width", String(100 * aspect) + "vh")
    canvas.style.setProperty("--canvas-height", String(100 / aspect) + "vw")
    canvas.style.setProperty("--canvas-aspect", String(aspect))
    publishCanvasSize?.()
  }
  return { watchCanvasSize, fitCanvas }
}

// Use the page animation clock. Worker frames can be capped, delayed
// by rendering, or driven by a timer when Sync Every Frame is off.
export function watchDisplayRate(failed: () => boolean, report: (rate: number) => void) {
  let last = Number.NaN,
    elapsed = 0,
    candidate = 0,
    reported = 0,
    uncertain = 0
  const intervals: Array<number> = []
  function sample(now: number) {
    if (failed()) {
      return
    }
    requestAnimationFrame(sample)
    const dt = now - last
    last = now
    if (document.hidden || !(dt > 0)) {
      elapsed = intervals.length = candidate = uncertain = 0
      return
    }
    intervals.push(dt)
    elapsed += dt
    if (elapsed < 1000) {
      return
    }

    // Only whole-millisecond clocks need a full millisecond of tolerance.
    // On precise clocks that would blend nearby rates like 144 and 165 Hz.
    intervals.sort((a, b) => a - b)
    const median = intervals[intervals.length >> 1]
    const coarse = intervals.every((ms) => Math.abs(ms - Math.round(ms)) < 0.001)
    const tolerance = coarse ? 1.05 : 0.25
    let count = 0,
      total = 0
    for (const ms of intervals) {
      if (Math.abs(ms - median) <= tolerance) {
        total += ms
        ++count
      }
    }
    // A long gap spoils this window. Repeated gaps must still advance
    // the unstable-window count so an old reading can expire.
    const usable = (intervals.at(-1) ?? Infinity) < 100 && count >= intervals.length * 0.95
    const hz = usable ? Math.round((1000 * count) / total) : 0
    elapsed = intervals.length = 0
    // A monitor change needs two matching windows. Return to Auto if
    // the page stops receiving a stable cadence.
    const stable = hz !== 0 && hz === candidate
    candidate = hz
    if (stable) {
      uncertain = 0
    } else if (++uncertain < 3) {
      return
    }
    const rate = stable ? hz : 0
    if (rate !== reported) {
      report(rate)
      reported = rate
    }
  }
  requestAnimationFrame(sample)
}

export function frameMeter(overlay: HTMLElement) {
  if (!new URLSearchParams(location.search).has("perf")) {
    return
  }
  const label = document.getElementById("frameMeter")
  if (!label) {
    return
  }
  let last = 0,
    times: Array<number> = []
  return function (now = performance.timeOrigin + performance.now()) {
    if (document.hidden || overlay.style.display !== "none") {
      last = 0
      times = []
      label.hidden = true
      return
    }
    if (last) {
      times.push(now - last)
    }
    last = now
    if (times.length < 60) {
      return
    }
    const fps = (1000 * times.length) / times.reduce((a, b) => a + b, 0)
    const sorted = times.toSorted((a, b) => a - b)
    const p95 = sorted[Math.ceil(sorted.length * 0.95) - 1]
    label.hidden = false
    label.textContent = fps.toFixed(1) + " FPS · p95 " + p95.toFixed(1) + " ms"
    times = []
  }
}

interface GraphicsPage {
  shaderLine: HTMLElement
  progress: HTMLProgressElement
  status: HTMLElement
  fromHome(): boolean
  advance(fraction: number): void
}

// Keep diagnostics available to the renderer checks even when the player sees
// only the progress bar on Home. A retry replaces the result for that program.
export function graphicsProgress(page: GraphicsPage) {
  const stages = new Map<string, boolean>()
  let failedStages = 0
  let latestStage = ""
  let scheduled = false
  function shaderResult(name: string, profile: string, ok: boolean) {
    const key = profile + "/" + name
    if (stages.get(key) === false) {
      failedStages--
    }
    stages.set(key, ok)
    if (!ok) {
      failedStages++
    }
    latestStage = name
    if (scheduled) {
      return
    }
    scheduled = true
    requestAnimationFrame(() => {
      scheduled = false
      page.shaderLine.hidden = page.fromHome()
      page.shaderLine.textContent = `Material stages · ${stages.size - failedStages} loaded · ${failedStages} failed · ${latestStage}`
    })
  }
  const programs = new Map<string, boolean>()
  function gpuProgramResult(name: string, linked: boolean, total: number) {
    programs.set(name, linked)
    const count = [...programs.values()].filter(Boolean).length
    page.progress.max = total
    page.progress.value = count
    page.advance(0.5 + (0.45 * count) / Math.max(1, total))
    const names = [...programs].map(([program, ok]) => (ok ? program : program + " failed"))
    page.status.textContent = `${count}/${page.progress.max} linked · ${names.join(", ")}`
  }
  return { shaderResult, gpuProgramResult }
}
