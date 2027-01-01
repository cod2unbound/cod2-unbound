import { parseJson, isObject, isJsonArray } from "../core/json.ts"
import type { ProblemReport, ReportFile, ReportInput } from "../core/problem-report.ts"
import { problemReport } from "../core/problem-report.ts"
import { configNames, configPasswords } from "../core/problem-report-blanker.ts"
import type { PrivateWords } from "./crash-reports.ts"
import { pageEnv } from "./env.ts"
import { hostedSizes } from "./game-files.ts"
import { crashReports, lastLog, lastMinutes } from "./game-logs.ts"
import { loadoutChoices } from "./loadouts.ts"
import { reportLines } from "./report.ts"
import type { ReportFacts } from "./report.ts"
import type { LauncherSettings } from "./settings.ts"

// Gathers what goes into a problem report. The rules in src/core blank and pack it. The CD key is never read here; the
// report says only whether one is kept.

type Settings = Pick<LauncherSettings, "page" | "preferences">
interface GatherEnvironment {
  readonly GameLaunch: Pick<typeof GameLaunch, "scope">
  readonly Cod2Fs: typeof Cod2Fs
  readonly HostedAssets: typeof HostedAssets
  readonly HostedPasswords: typeof HostedPasswords
  readonly localStorage: Pick<Storage, "getItem">
  readonly navigator: Pick<Navigator, "storage">
  readonly document: Pick<Document, "baseURI" | "body">
}

const json = (name: string, value: unknown): ReportFile => ({
  name,
  modified: new Date(),
  data: new TextEncoder().encode(JSON.stringify(value)),
})

const read = async (file: File): Promise<ReportFile> => ({
  name: file.name,
  modified: new Date(file.lastModified),
  data: await file.arrayBuffer().then(
    (data) => new Uint8Array(data),
    () => null
  ),
})

async function loadoutConfigs(
  env: Pick<GatherEnvironment, "Cod2Fs">
): Promise<ReadonlyArray<{ readonly name: string; readonly config: ReportFile }>> {
  const choices = await loadoutChoices(env)
  if (choices.length === 0) {
    return []
  }
  let players = await env.Cod2Fs.opfsHomeDir(false)
  for (const folder of ["main", "players"]) {
    players = await players.getDirectoryHandle(folder)
  }
  return Promise.all(
    choices.map(async ({ id, name }) => ({
      name,
      config: await read(
        await (await (await players.getDirectoryHandle(id)).getFileHandle("config_mp.cfg")).getFile()
      ),
    }))
  )
}

/** The game's sixteen archives and their sizes, null for one that isn't in this browser. A folder that the game reads
 *  where it is can't be looked into without asking, so then there is no list. */
async function archives(env: GatherEnvironment): Promise<ReportInput["archives"]> {
  if (env.document.body.dataset.storage === "direct") {
    return []
  }
  const sizes = new Map<string, number>()
  const saved = await hostedSizes(env, () => true)
  for (const folder of saved.size > 0 ? ["", "stock/", "cod2x/"] : []) {
    const list = await env.HostedAssets.manifest(new URL(`${folder}game-data/`, env.document.baseURI)).catch(
      () => null
    )
    for (const { path, size, sha256 } of list?.files ?? []) {
      if (saved.get(sha256) === size) {
        sizes.set(path.toLowerCase(), size)
      }
    }
  }
  const copied = env.Cod2Fs.hasOpfs() ? await env.Cod2Fs.getCacheMeta().catch(() => null) : null
  for (const file of copied?.files ?? []) {
    const size = await env.Cod2Fs.readCached(file).then(
      (found) => found.size,
      () => null
    )
    if (size !== null) {
      sizes.set(file.path.toLowerCase(), size)
    }
  }
  return Array.from({ length: 16 }, (_, number) => `main/iw_${String(number).padStart(2, "0")}.iwd`).map(
    (name) => ({ name, bytes: sizes.get(name) ?? null })
  )
}

interface SavedServer {
  readonly id: string
  readonly name: string
}

/** The servers the player set up here, each with the log of its last session. Their passwords are read only to find them in the logs. */
async function hosted(
  env: GatherEnvironment
): Promise<{ readonly records: ReadonlyArray<SavedServer>; readonly servers: ReportInput["servers"] }> {
  const list = parseJson(env.localStorage.getItem(`${env.GameLaunch.scope}hosting`) ?? "[]")
  const records = (isJsonArray(list) ? list : []).flatMap((server) =>
    isObject(server) && typeof server.id === "string" && typeof server.name === "string"
      ? [{ id: server.id, name: server.name }]
      : []
  )
  const store = new env.HostedPasswords()
  const servers = await Promise.all(
    records.map(async ({ id, name }) => {
      const [passwords, log] = await Promise.all([
        store.load(id).catch(() => null),
        env.Cod2Fs.hosted.log(id).catch(() => undefined),
      ])
      return {
        name,
        joinPassword: passwords?.join ?? "",
        adminPassword: passwords?.admin ?? "",
        config: null,
        logs: log ? [{ name: "server.log", modified: new Date(), data: new TextEncoder().encode(log) }] : [],
      }
    })
  )
  return { records, servers }
}

/** The extra options ("dvar value" or "dvar=value" on each line) and the player's name as a config has them, which is how
 *  the blanking learns what is private. */
const ownWords = ({ preferences: { name, extraOptions } }: Settings): string =>
  [
    ...extraOptions
      .split("\n")
      .map((line) =>
        line
          .trim()
          .replace(/^\+?seta?\s/i, "")
          .trim()
      )
      .filter(Boolean)
      .map((line) => `set ${line.replace(/\s*=\s*/, " ")}`),
    `set name "${name}"`,
  ].join("\n")

export async function reportInput(
  {
    facts,
    graphics,
    settings,
    keyStored,
  }: {
    readonly facts: ReportFacts
    readonly graphics: string
    readonly settings: Settings
    readonly keyStored: boolean
  },
  env: GatherEnvironment = pageEnv
): Promise<ReportInput> {
  const { name: _name, extraOptions, ...preferences } = settings.preferences
  const { configName: _config, ...page } = settings.page
  const [log, minutes, crashes, loadouts, sizes, { records, servers }, menus] = await Promise.all([
    lastLog(env),
    lastMinutes(env),
    crashReports(env),
    loadoutConfigs(env),
    archives(env),
    hosted(env),
    env.Cod2Fs.cod2xFiles.read().catch(() => null),
  ])
  return {
    release: `CoD2 Unbound ${facts.version}`,
    system: `${facts.browser} on ${facts.system}`,
    details: [
      ...reportLines(facts),
      `Render scale: ${preferences.renderScale}%`,
      `Display: ${facts.display}`,
      `Opened: ${preferences.display === "window" ? "in the tab" : "in full screen"}`,
      `What the browser says about the graphics: ${graphics}`,
      `CoD2x menus and icons installed: ${menus ? "yes" : "no"}`,
      "",
    ].join("\n"),
    keyStored,
    archives: sizes,
    launchOptions: ownWords(settings),
    logs: log ? [await read(log)] : [],
    lastMinutes: await Promise.all(minutes.map(read)),
    crashes: await Promise.all(crashes.map(read)),
    servers,
    loadouts,
    // "advanced" is what the desktop launchers call the extra launch options, and what the blanking looks for.
    settings: [
      json("launcher-settings.json", { ...preferences, advanced: extraOptions, page }),
      json("hosted-servers.json", records),
    ],
  }
}

/** The names and passwords that a crash report must not say. */
export async function privateWords(
  settings: Settings,
  env: Pick<GatherEnvironment, "Cod2Fs"> = pageEnv
): Promise<PrivateWords> {
  const texts = [
    ownWords(settings),
    ...(await loadoutConfigs(env)).map(({ config }) =>
      new TextDecoder("windows-1252").decode(config.data ?? new Uint8Array())
    ),
  ]
  return { names: texts.flatMap(configNames), passwords: texts.flatMap(configPasswords) }
}

export async function makeReport(
  source: Parameters<typeof reportInput>[0],
  options: { readonly now: Date; readonly progress: (step: number) => void; readonly signal: AbortSignal }
): Promise<ProblemReport> {
  options.progress(0)
  return problemReport(await reportInput(source), options)
}

/** The graphics as the browser names them. Some say only what kind it is. */
export function graphicsWords(document: Pick<Document, "createElement">): string {
  try {
    const context = document.createElement("canvas").getContext("webgl2")
    if (!context) {
      return "WebGL 2 is off"
    }
    const names = context.getExtension("WEBGL_debug_renderer_info")
    const words = String(context.getParameter(names?.UNMASKED_RENDERER_WEBGL ?? context.RENDERER))
    context.getExtension("WEBGL_lose_context")?.loseContext()
    return words.slice(0, 200)
  } catch {
    return "nothing"
  }
}
