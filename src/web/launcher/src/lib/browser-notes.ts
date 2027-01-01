import { browserName } from "./report.ts"

// What a player should know about this one browser, where browsers differ and nothing on the page can even it out.

interface BrowserEnvironment {
  readonly userAgent: string
  /** Absent where a browser never had it, null where one takes it away (Brave). */
  readonly keyboard?: object | null
}

/** Whether the game can have Esc for itself in full screen. Elsewhere Esc always leaves full screen. */
const holdsEscape = ({ keyboard }: BrowserEnvironment): boolean => !!keyboard && "lock" in keyboard

/** The line about Esc beside the binds. */
export const escapeNote = (env: BrowserEnvironment): string =>
  holdsEscape(env)
    ? "In this tab, Esc also frees the mouse while you play."
    : "Esc also frees the mouse while you play, and leaves full screen."

/** What full screen gives the game here. */
export const fullScreenNote = (env: BrowserEnvironment): string =>
  holdsEscape(env)
    ? "Gives the game the whole screen, and more of your keys."
    : "Gives the game the whole screen. Esc leaves it, and your next click in the game brings it back."

/** Safari removes what a site keeps when the player hasn't used the site for seven days. Whether a site it agreed to
 * keep is spared, Safari's makers don't promise, so the words are the same either way. No feature of the page tells of this rule, so it goes by the browser's name. */
export const clearsAfterWeek = (env: BrowserEnvironment): boolean => browserName(env).startsWith("Safari ")
