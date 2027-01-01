// The report of a game that crashed, as the game page writes it down.

/** What is known when the game stops by itself, without a line of the game's log. Of the places in the program only
 *  their numbers are kept, so no address of a page is in it. */
export function crashText(reason: unknown, extended: boolean, time: Date): string {
  const { message, stack } =
    typeof reason === "object" && reason !== null
      ? (reason as { readonly message?: unknown; readonly stack?: unknown })
      : { message: reason, stack: "" }
  const [first = ""] = String(message ?? "").split("\n")
  const places = String(stack ?? "")
    .split("\n")
    .flatMap((line) => {
      const [inside] = /wasm-function\[\d+\]:0x[0-9a-f]+/.exec(line) ?? []
      if (inside !== undefined) {
        return [inside]
      }
      // The engine's own script runs from memory, under an address that means nothing.
      const [, file = "", place] =
        /(?:\/([\w.-]+\.(?:js|html|wasm))|blob:[^\s)]+?)(?:\?[^\s:)]*)?:(\d+(?::\d+)?)\)?$/.exec(
          line.trim()
        ) ?? []
      return place === undefined ? [] : [`${file || "cod2.js"}:${place}`]
    })
  return [
    `Reason: ${first.slice(0, 200) || "The game stopped"}`,
    `Game version: ${extended ? "CoD2x" : "Original 1.3"}`,
    `Time: ${time.toISOString()}`,
    ...(places.length > 0 ? ["Stack:", ...places.slice(0, 60)] : []),
    "",
  ].join("\n")
}

export const crashName = (time: Date): string => `crash-${time.toISOString().replaceAll(":", "-")}.txt`
