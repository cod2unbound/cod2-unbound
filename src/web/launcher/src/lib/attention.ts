import { pageEnv } from "./env.ts"
import { siteEstimate } from "./storage-estimate.ts"

// What needs a look before the next game: files that the browser cleared, and too little room.

/** Below this, a map download or a recording soon fails. */
export const littleRoom = 200e6

export interface Attention {
  readonly kind: "files" | "storage"
  readonly title: string
  readonly spoken: string
}

export interface Room {
  readonly used: number
  readonly left: number
}

interface AttentionEnvironment {
  readonly navigator: { readonly storage: Pick<StorageManager, "estimate"> }
  readonly Cod2Fs: Pick<typeof Cod2Fs, "hasOpfs" | "getCacheMeta" | "readCached">
}

interface FilesEnvironment {
  readonly Cod2Fs: Pick<typeof Cod2Fs, "hasOpfs" | "getCacheMeta">
  readonly HostedAssets: Pick<typeof HostedAssets, "manifest">
  readonly document: Pick<Document, "body" | "baseURI">
}

/** What the browser says this site uses and may still use, or null when it doesn't say. */
export async function room(env: Pick<AttentionEnvironment, "navigator"> = pageEnv): Promise<Room | null> {
  try {
    const { usage, quota } = await siteEstimate(env.navigator.storage)
    return usage === undefined || quota === undefined
      ? null
      : { used: usage, left: Math.max(0, quota - usage) }
  } catch {
    return null
  }
}

/** How many of the copied game files are gone or cut short. */
export async function missingFiles(env: Pick<AttentionEnvironment, "Cod2Fs"> = pageEnv): Promise<number> {
  const meta = env.Cod2Fs.hasOpfs() ? await env.Cod2Fs.getCacheMeta().catch(() => null) : null
  const whole = await Promise.all(
    (meta?.files ?? []).map((file) =>
      env.Cod2Fs.readCached(file).then(
        ({ size }) => size === file.size,
        () => false
      )
    )
  )
  return whole.filter((found) => !found).length
}

/** Whether the game finds its files: copied ones, or those that this site brings itself. What can't be told counts as yes. */
export async function gameFilesHere(
  folders: ReadonlyArray<string>,
  env: FilesEnvironment = pageEnv
): Promise<boolean> {
  try {
    // The browser can refuse access to the storage API itself.
    if (env.document.body.dataset.storage === "direct" || !env.Cod2Fs.hasOpfs()) {
      return true
    }
    if ((await env.Cod2Fs.getCacheMeta())?.files.length) {
      return true
    }
    const lists = await Promise.all(
      folders.map((folder) => env.HostedAssets.manifest(new URL(`${folder}game-data/`, env.document.baseURI)))
    )
    return lists.every((list) => list !== null)
  } catch {
    return true
  }
}

/** About how much, in the words of the boards: 40 MB, 38 GB. */
export const about = (bytes: number): string =>
  bytes >= 1e10
    ? `${Math.round(bytes / 1e9)} GB`
    : bytes >= 1e9
      ? `${(bytes / 1e9).toFixed(1)} GB`
      : `${bytes > 0 ? Math.max(1, Math.round(bytes / 1e6)) : 0} MB`

export async function attention(env: AttentionEnvironment = pageEnv): Promise<Attention | null> {
  const missing = await missingFiles(env)
  if (missing > 0) {
    const title = missing === 1 ? "1 game file is missing" : `${missing} game files are missing`
    return { kind: "files", title, spoken: `${title} from this browser. Open Game Data settings` }
  }
  const free = await room(env)
  if (free === null || free.left >= littleRoom) {
    return null
  }
  return {
    kind: "storage",
    title: "Storage is nearly full",
    spoken: `This browser has about ${about(free.left)} left for this site. Open Game Data settings`,
  }
}
