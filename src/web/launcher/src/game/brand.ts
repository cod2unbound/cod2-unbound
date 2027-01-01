// This entry is omitted from both source exports.
export const releasePage = "https://github.com/cod2unbound/cod2-unbound/releases"
export const guide = "https://cod2unbound.com/guides"
export const tooManySettings =
  "This config has too many settings for Original 1.3. Choose CoD2x on Home or use a smaller config."

interface RecordEngine {
  _cod2_set_local_identity?: unknown
  ccall(name: string, type: "string", types: [], args: []): string
  homeMounted?(): void
  gameWrote?: ((line: string) => void) | null
  gameMinute?(text: string): void
  gameStopped?(reason: unknown): void
  gameClosed?(): Promise<void>
}

// A report cannot delay the game. Collect the first lines while the script
// loads, but start writing only after the player’s storage lock is held.
export function keepRecord(
  engine: RecordEngine,
  launch: { home: string; scope: string },
  load: (url: string) => Promise<void> = async (url) => {
    await import(url)
  }
) {
  const early: Array<string> = []
  engine.gameWrote = (line) => {
    if (early.length < 5000) {
      early.push(line)
    }
  }
  const mounted = new Promise<void>((resolve) => {
    engine.homeMounted = resolve
  })
  async function connect() {
    await load(new URL("home-game-record.js", launch.home).href)
    const record = new CoD2GameRecord(launch.scope)
    for (const line of early) {
      record.line(line)
    }
    engine.gameWrote = (line) => record.line(line)
    engine.gameMinute = (text) => record.minute(text)
    engine.gameStopped = (reason) => {
      let minute = ""
      try {
        minute = engine.ccall("cod2_last_minute", "string", [], [])
      } catch {
        /* A stopped engine may no longer be able to answer. */
      }
      record.stopped(reason, !!engine._cod2_set_local_identity, minute)
    }
    engine.gameClosed = () => record.closed()
    await mounted
    record.open()
  }
  void connect().catch(() => {
    engine.gameWrote = null
  })
}

export interface Brand {
  keepRecord: typeof keepRecord
  releasePage: typeof releasePage
  guide: typeof guide
  tooManySettings: typeof tooManySettings
}
