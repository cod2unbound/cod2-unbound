import { pageEnv } from "./env.ts"

// What the page says when this browser refuses to keep a file or a setting. The browser's own words, such as
// "Permission denied", say nothing to a player: they go to the console and never into the page.

const noRoom =
  "This browser has no room left for CoD2 Unbound. Free some space on this computer, then try again."
const refused =
  "This browser didn’t let CoD2 Unbound save files. Close other tabs with it, or restart the browser, then try again."
// A browser that is out of room can also leave the question open.
const patience = 3000

export interface StorageEnvironment {
  readonly diagnostics?: Pick<Console, "error">
  readonly Cod2Fs: Pick<typeof Cod2Fs, "refusedStorage" | "tryStorage">
}

/** Its message is a sentence to show. */
export class StorageError extends Error {}

async function isFull({ Cod2Fs }: StorageEnvironment): Promise<boolean> {
  let timer
  const late = new Promise<null>((resolve) => {
    timer = setTimeout(resolve, patience, null)
  })
  try {
    return (await Promise.race([Cod2Fs.tryStorage(), late])) === "room"
  } catch {
    return false
  } finally {
    clearTimeout(timer)
  }
}

/** A refusal of the browser's storage as a sentence, and any other error as it is. The console gets the browser's words,
 *  or only the name of the error when it was about a secret. */
export async function storageError<Cause>(
  error: Cause,
  env: StorageEnvironment = pageEnv,
  secret = false
): Promise<Cause | StorageError> {
  if (!(error instanceof DOMException)) {
    return error
  }
  const full = error.name === "QuotaExceededError"
  if (!full && error.name !== "SecurityError" && !env.Cod2Fs.refusedStorage(error)) {
    return error
  }
  const diagnostics = env.diagnostics ?? console
  diagnostics.error("[storage]", secret ? error.name : `${error.name}: ${error.message}`)
  return new StorageError(full || (await isFull(env)) ? noRoom : refused)
}

/** Runs a change of what this browser keeps. What the browser refuses comes out as a sentence to show. */
export async function saving<Result>(
  change: () => Promise<Result>,
  env?: StorageEnvironment,
  secret?: boolean
): Promise<Result> {
  try {
    return await change()
  } catch (error) {
    throw await storageError(error, env, secret)
  }
}

/** What an error says to a player. The browser's own errors say nothing to one, so `otherwise` stands in for them. */
export const wordsOf = (error: unknown, otherwise: string): string =>
  error instanceof Error &&
  !(error instanceof DOMException || error instanceof TypeError) &&
  error.message !== ""
    ? error.message
    : otherwise

/** The same for a change of what this browser keeps. An error about a secret can hold the secret, so nothing of its
 *  own message is told. */
export async function savingWords(
  error: unknown,
  otherwise: string,
  env?: StorageEnvironment,
  secret = false
): Promise<string> {
  const told = await storageError(error, env, secret)
  return secret && !(told instanceof StorageError) ? otherwise : wordsOf(told, otherwise)
}
