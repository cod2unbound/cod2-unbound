/** `offerSetup` says that setup can put it right, or only another CD key. */
export type StartState = { progress: number; detail?: string; failed?: string; offerSetup?: boolean | "key" }

export type StartButton = { act: "back" | "help"; label: string; gold: boolean }

/** The starting card's buttons, from left to right. The last one has the focus. A start that failed offers the way
 * to put it right there, in gold, and leads home only where nothing helps. While the game still starts, that place
 * is Cancel's. */
export function startButtons({ failed, offerSetup }: StartState): StartButton[] {
  if (failed) {
    const help = offerSetup && (offerSetup === "key" ? "Enter CD Key…" : "Set Up Again…")
    const back = { act: "back", label: "Back to Home", gold: !help } as const
    return help ? [back, { act: "help", label: help, gold: true }] : [back]
  }
  const cancel = { act: "back", label: "Cancel", gold: false } as const
  return offerSetup === "key" ? [{ act: "help", label: "Replace CD Key…", gold: false }, cancel] : [cancel]
}
