import { startProblem } from "./words.ts"
import type { StartState } from "@/lib/start-card.ts"

type CheckKeys = () => Promise<"silent" | "answers" | null | undefined>

// The card over Home lives in a frame. Wait for its own script before sending
// progress, and fall back to the standalone panel if the frame cannot load.
export class LaunchCard {
  frame: HTMLIFrameElement | null = null
  target: Window["cod2Start"]
  private value = 0
  private pending: Partial<StartState> = {}
  private keyTimer?: ReturnType<typeof setTimeout>
  private generation = 0
  private keysSilent = false

  open(home?: string) {
    if (this.frame || !home) {
      return
    }
    const url = new URL(home)
    url.search = "start"
    url.hash = ""
    const frame = document.createElement("iframe")
    this.frame = frame
    frame.id = "startCard"
    frame.title = "Starting Call of Duty 2"
    frame.src = url.href
    frame.addEventListener(
      "load",
      () => {
        // The game can already have drawn, or opened another card for a server error.
        if (frame !== this.frame) {
          return
        }
        try {
          this.target = frame.contentWindow?.cod2Start
        } catch {
          this.close()
          return
        }
        if (!this.target) {
          this.close()
          return
        }
        this.send({})
      },
      { once: true }
    )
    document.documentElement.classList.add("starting")
    document.body.append(frame)
  }

  get active() {
    return !!this.frame
  }

  send(patch: Partial<StartState>) {
    Object.assign(this.pending, patch)
    if (!this.target) {
      return
    }
    try {
      this.target.update(this.pending)
    } catch {
      this.close()
      return
    }
    this.pending = {}
  }

  progress(value: number) {
    if (!this.frame || !(value > this.value)) {
      return
    }
    // The launcher rounds this number to whole percentages. Avoid re-rendering
    // the whole launcher for each chunk of an archive at the same percentage.
    const previous = Math.round(this.value * 100)
    this.value = Math.min(0.97, value)
    if (Math.round(this.value * 100) !== previous) {
      this.send({ progress: this.value })
    }
  }

  step() {
    const current = Math.max(this.value, 0.5)
    this.progress(current + (0.97 - current) * 0.15)
  }

  private cancelWait() {
    clearTimeout(this.keyTimer)
    this.generation++
  }

  waiting(detail: string, forKey = false, askKeys?: CheckKeys | null) {
    this.cancelWait()
    this.showSilence(false)
    this.send({ detail, offerSetup: false })
    if (!forKey && askKeys) {
      this.watchKeys(askKeys, this.generation, 10_000)
    }
    if (forKey) {
      this.keyTimer = setTimeout(() => {
        this.send({ detail: "The server hasn’t accepted your CD key yet.", offerSetup: "key" })
      }, 20_000)
    }
  }

  private watchKeys(ask: CheckKeys, generation: number, pause: number) {
    this.keyTimer = setTimeout(() => {
      void this.checkKeys(ask, generation)
    }, pause)
  }

  private async checkKeys(ask: CheckKeys, generation: number) {
    let answer
    try {
      answer = await ask()
    } catch {
      // A failed relay check tells us nothing about the key server.
    }
    if (generation !== this.generation) {
      return
    }
    this.showSilence(answer === "silent")
    // Null means the server is outside the directory. Do not poll it again.
    if (answer !== null) {
      this.watchKeys(ask, generation, 2000)
    }
  }

  private showSilence(keysSilent: boolean) {
    if (keysSilent !== this.keysSilent) {
      this.keysSilent = keysSilent
      this.send({ keysSilent })
    }
  }

  fail(message: string, offerSetup: StartState["offerSetup"] = false, server?: StartState["server"]) {
    if (!this.frame) {
      return
    }
    this.cancelWait()
    this.send({ failed: startProblem(message).words, offerSetup, server })
  }

  press(event: KeyboardEvent) {
    try {
      if (!this.target?.press(event)) {
        return
      }
    } catch {
      return
    }
    event.preventDefault()
    event.stopImmediatePropagation()
  }

  close() {
    if (!this.frame) {
      return
    }
    this.cancelWait()
    this.frame.remove()
    this.frame = null
    this.target = undefined
    this.value = 0
    this.pending = {}
    this.keysSilent = false
    document.documentElement.classList.remove("starting")
  }
}
