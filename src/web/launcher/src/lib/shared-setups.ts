import { ConfigShareRecords } from "../core/share-records.ts"
import { ConfigShareSession } from "../core/share-session.ts"
import type { ConfigShareTransport } from "../core/share.ts"
import type { SavedFiles } from "../core/saved-files.ts"
import { sharePost } from "./configs-fetch.ts"
import { RecordFiles } from "./configs-files.ts"

// What was shared from this browser, for Remove Everything: with the records goes the only way to take a setup back.

/** How many setups were shared from here, or null when the records can't be read. */
export async function sharedSetups(files: SavedFiles = new RecordFiles()): Promise<number | null> {
  try {
    return (await new ConfigShareRecords(files).load()).loadouts.size
  } catch {
    return null
  }
}

/** Takes them all back, one after the other. Answers what to tell the player for each, and how many are still shared. */
export async function takeBackSetups(
  files: SavedFiles = new RecordFiles(),
  post: ConfigShareTransport = sharePost()
): Promise<{ readonly left: number | null; readonly said: ReadonlyArray<string> }> {
  const records = new ConfigShareRecords(files)
  const said: Array<string> = []
  try {
    const session = await ConfigShareSession.open(records, post)
    for (const [id, { name }] of (await records.load()).loadouts) {
      const notice = await session.stop(id, `“${name}”`)
      if (notice) {
        said.push(notice.level === "success" ? notice.title : `${notice.title}. ${notice.message}`)
      }
    }
  } catch {
    said.push("What you shared from this browser couldn’t be read.")
  }
  return { left: await sharedSetups(files), said }
}
