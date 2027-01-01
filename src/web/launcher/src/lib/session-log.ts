import { utf8Bytes } from "../core/bytes.ts"
import { filterLogLine, passwordsIn } from "../core/log-filter.ts"

// The log of the last game, in the player's saved files: one file, begun anew with each game. Lines with a key, a
// password or an address are blanked before they are written, by the rules the desktop launchers have.

export const logFolder = "logs"
export const logName = "game.log"
export const crashFiles = /^crash-(?:\d|[TZ.-]){1,30}\.txt$/
/** The game's own record of the minute before an error or a crash (src/PC/qcommon/last_minute.c). */
export const lastMinuteFiles = /^last-minute-(?:\d|[TZ.-]){1,30}\.log$/
/** How many reports of games that stopped by themselves are kept, and how many last minutes. */
export const reportsKept = 5

export const logLimit = 4 * 1024 * 1024
const longestLine = 16 * 1024
const fullMark = "[Session log reached its 4 MiB limit; later output omitted.]\n"

export class SessionLog {
  readonly #write: (bytes: Uint8Array) => void
  readonly #passwords = new Set<string>()
  #written = 0

  constructor(write: (bytes: Uint8Array) => void) {
    this.#write = write
  }

  add(output: string): void {
    for (const line of output.split("\n")) {
      if (this.#written >= logLimit) {
        return
      }
      // More than any player types; only a server's chat could ask for more.
      if (this.#passwords.size < 200) {
        for (const password of passwordsIn(line)) {
          if (password.length > 2) {
            this.#passwords.add(password)
          }
        }
      }
      const kept =
        line.length > longestLine ? "[Long output line omitted]" : filterLogLine(line, [...this.#passwords])
      const bytes = utf8Bytes(`${kept}\n`)
      const full = this.#written + bytes.length > logLimit - 64
      this.#write(full ? utf8Bytes(fullMark) : bytes)
      this.#written = full ? logLimit : this.#written + bytes.length
    }
  }
}
