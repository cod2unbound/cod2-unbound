import { lookup } from "./lookup.ts"
/* What the player is told in the game's main menu after a match they shared has ended with its page. The game page
   (src/web/game_host.js) says what happened; while a match runs, the panel's bar has words of its own. */
const how = { reloaded: "this page was reloaded", away: "you left this page" } as const satisfies Record<
  string,
  string
>

/** The line about a match that is over, or null when there is none to show. */
export function overLine({ phase, notice }: { phase: string; notice: string }): string | null {
  const why = phase === "none" ? lookup(how, notice) : undefined
  return why === undefined ? null : `The match you shared ended when ${why}. Its address no longer works.`
}
