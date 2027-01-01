import { blobBytes } from "../core/bytes.ts"
import type { RecordingAnswer } from "../core/recording-facts.ts"
import { readPlan } from "../core/recording-places.ts"
import type { MapPlan } from "../core/recording-places.ts"
import { searched } from "./configs-game-keys.ts"
import { pageEnv } from "./env.ts"
import { installedArchives } from "./game-data.ts"
import { mainArchives } from "./main-archives.ts"
import type { ArchivesEnvironment } from "./main-archives.ts"

// The maps of recordings from above. Each is drawn from the player's own game files, once, and kept in this browser: a
// drawing belongs to the archives it came from, and is made again when they change. It is never part of this site.

export const planCache = "cod2-map-plans-v1"
/** A drawing takes up to half a megabyte. */
const mostKept = 40
/** As many archives as the program takes (MOST_ARCHIVES in tools/mapplan/mapplan.c). */
const mostArchives = 200

export interface PlansEnvironment extends ArchivesEnvironment {
  readonly Cod2Fs: ArchivesEnvironment["Cod2Fs"] & Pick<typeof pageEnv.Cod2Fs, "opfsHomeDir">
  readonly caches?: Pick<CacheStorage, "open"> | undefined
  readonly crypto?: Pick<Crypto, "subtle">
}

export interface PlanDrawer {
  plan(map: string, archives: ReadonlyArray<File>): Promise<RecordingAnswer | null>
}

/** The game's own archives first, so a server's download can't stand in for a map of the game; then what servers sent, the newest first. */
async function archives(env: PlansEnvironment): Promise<ReadonlyArray<File>> {
  const own = await Promise.all(searched(await mainArchives(env), "stock").map((archive) => archive.open()))
  const home = env.Cod2Fs.hasOpfs() ? await env.Cod2Fs.opfsHomeDir(false).catch(() => null) : null
  const sent = home
    ? await installedArchives(home).then(
        (list) => Promise.all(list.toReversed().map(({ handle }) => handle.getFile())),
        () => []
      )
    : []
  return [...own, ...sent].slice(0, mostArchives)
}

const mapFile = /^[a-z0-9_-]{1,56}$/i

export class MapPlans {
  readonly #env: PlansEnvironment
  readonly #drawer: PlanDrawer
  readonly #known = new Map<string, Promise<MapPlan | null>>()

  constructor(drawer: PlanDrawer, env: PlansEnvironment = pageEnv) {
    this.#drawer = drawer
    this.#env = env
  }

  /** Null when the map isn't in this browser or can't be drawn. */
  of(map: string): Promise<MapPlan | null> {
    if (!mapFile.test(map)) {
      return Promise.resolve(null)
    }
    const key = map.toLowerCase(),
      known = this.#known.get(key)
    if (known) {
      return known
    }
    const plan = this.#draw(key).catch(() => null)
    this.#known.set(key, plan)
    // One that isn't here may be here the next time: a server sends its maps.
    void plan.then((found) => {
      if (found === null) {
        this.#known.delete(key)
      }
    })
    return plan
  }

  async #draw(map: string): Promise<MapPlan | null> {
    const found = await archives(this.#env)
    if (found.length === 0) {
      return null
    }
    const cache = await this.#env.caches?.open(planCache).catch(() => null)
    const address = await this.#address(map, found)
    const kept = await cache?.match(address).catch(() => undefined)
    const plan = kept ? readPlan({ output: new Uint8Array(await kept.arrayBuffer()), status: 0 }) : null
    if (plan) {
      return plan
    }
    const answer = await this.#drawer.plan(`maps/mp/${map}.d3dbsp`, found)
    const drawn = readPlan(answer)
    if (drawn === null || answer === null || !cache) {
      return drawn
    }
    // Without room for it the map is only drawn again the next time.
    await cache.put(address, new Response(blobBytes(answer.output))).catch(() => undefined)
    const all = await cache.keys().catch(() => [])
    await Promise.all(all.slice(0, Math.max(0, all.length - mostKept)).map((old) => cache.delete(old))).catch(
      () => undefined
    )
    return drawn
  }

  /** The name a drawing is kept under: the map, and which files it was looked for in. */
  async #address(map: string, files: ReadonlyArray<File>): Promise<string> {
    const text = JSON.stringify([
      map,
      ...files.map(({ name, size, lastModified }) => [name, size, lastModified]),
    ])
    const { subtle } = this.#env.crypto ?? globalThis.crypto
    const digest = new Uint8Array(await subtle.digest("SHA-256", new TextEncoder().encode(text)))
    return `https://map-plans.invalid/${digest.reduce((hex, byte) => hex + byte.toString(16).padStart(2, "0"), "")}`
  }
}
