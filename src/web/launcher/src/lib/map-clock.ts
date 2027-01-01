// The time of a match seen from above. While it plays, the map is drawn once for every picture of the screen and the
// lists beside it a few times a second. While it stands still, or the page isn't seen, nothing runs.

export interface ClockState {
  readonly time: number
  readonly isPlaying: boolean
  readonly speed: number
}

export interface ClockEnvironment {
  requestAnimationFrame(run: (now: number) => void): number
  cancelAnimationFrame(id: number): void
}

/** The lists follow four times a second. */
const listStep = 250
/** After a pause of the browser's own, as in a tab that wasn't seen, the match goes on where it was. */
const longestStep = 250

export class MapClock {
  readonly start: number
  readonly end: number
  readonly #env: ClockEnvironment
  readonly #listeners = new Set<() => void>()
  readonly #frames = new Set<(time: number) => void>()
  #time: number
  #frame = 0
  #last: number | null = null
  #told = 0
  state: ClockState

  constructor(start: number, end: number, time = start, env: ClockEnvironment = globalThis) {
    this.start = start
    this.end = Math.max(start, end)
    this.#env = env
    this.#time = this.#within(time)
    this.state = { time: this.#time, isPlaying: false, speed: 1 }
  }

  /** To the millisecond, while `state` follows it in steps. */
  get time(): number {
    return this.#time
  }

  subscribe(listener: () => void): () => void {
    this.#listeners.add(listener)
    return () => this.#listeners.delete(listener)
  }

  /** Hears of every picture. */
  onFrame(draw: (time: number) => void): () => void {
    this.#frames.add(draw)
    return () => this.#frames.delete(draw)
  }

  play(): void {
    if (this.state.isPlaying) {
      return
    }
    if (this.#time >= this.end) {
      this.#time = this.start
    }
    this.#last = null
    this.#set({ isPlaying: true })
    this.#frame = this.#env.requestAnimationFrame(this.#tick)
  }

  pause(): void {
    if (!this.state.isPlaying) {
      return
    }
    this.#env.cancelAnimationFrame(this.#frame)
    this.#set({ isPlaying: false })
  }

  toggle(): void {
    if (this.state.isPlaying) {
      this.pause()
    } else {
      this.play()
    }
  }

  seek(time: number): void {
    this.#time = this.#within(time)
    this.#set({})
  }

  setSpeed(speed: number): void {
    this.#set({ speed })
  }

  readonly #tick = (now: number): void => {
    const passed = Math.min(longestStep, now - (this.#last ?? now))
    this.#last = now
    this.#time = this.#within(this.#time + passed * this.state.speed)
    if (this.#time >= this.end) {
      this.#set({ isPlaying: false })
      return
    }
    this.#frame = this.#env.requestAnimationFrame(this.#tick)
    if (now - this.#told >= listStep) {
      this.#told = now
      this.#set({})
    } else {
      for (const draw of this.#frames) {
        draw(this.#time)
      }
    }
  }

  #within(time: number): number {
    return Math.min(this.end, Math.max(this.start, time))
  }

  #set(change: Partial<ClockState>): void {
    this.state = { ...this.state, ...change, time: Math.floor(this.#time) }
    for (const draw of this.#frames) {
      draw(this.#time)
    }
    for (const listener of this.#listeners) {
      listener()
    }
  }
}
