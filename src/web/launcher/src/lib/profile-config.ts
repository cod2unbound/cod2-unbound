import type { LauncherSettings } from "./settings.ts"

export interface PlayerConfig {
  script: string
  settings: number
  bindings: number
  omitted: number
}

interface ProfileEnvironment {
  navigator: Pick<Navigator, "locks">
  Cod2Fs: Pick<typeof Cod2Fs, "opfsHomeDir">
  GameConfig: Pick<typeof GameConfig, "read">
}

interface ActiveConfig {
  name: string
  profile: FileSystemDirectoryHandle
  handle: FileSystemFileHandle
  file: File
}

async function withPlayerHome<T>(env: ProfileEnvironment, action: () => Promise<T>, mode: LockMode = "exclusive"): Promise<T> {
  if (!env.navigator.locks) throw Error("Profile storage is unavailable in this browser.")
  return env.navigator.locks.request("cod2-player-home", { ifAvailable: true, mode }, async lock => {
    if (!lock) throw Error("Close the game in the other tab, then try again.")
    return action()
  })
}

// active.txt is shared by the two editions. Never create an empty home or
// guess a fallback profile when reading or removing the saved config.
async function activeConfig(env: ProfileEnvironment): Promise<ActiveConfig> {
  const home = await env.Cod2Fs.opfsHomeDir(false)
  const main = await home.getDirectoryHandle("main")
  const players = await main.getDirectoryHandle("players")
  const active = await (await players.getFileHandle("active.txt")).getFile()
  const invalid = "Couldn’t identify the active profile. Choose a profile in the game and quit, then try again."
  if (active.size > 128) throw Error(invalid)
  const token = (await active.text()).trim()
  const name = token.startsWith('"') && token.endsWith('"') ? token.slice(1, -1) : token
  const unsafe = !name.trim() || name === "." || name === ".." || /[/\\"\x00-\x1f]/.test(name)
  if (unsafe || (name === token && /\s/.test(name))) throw Error(invalid)
  const profile = await players.getDirectoryHandle(name)
  const handle = await profile.getFileHandle("config_mp.cfg")
  return { name, profile, handle, file: await handle.getFile() }
}

async function withActiveConfig<T>(
  env: ProfileEnvironment,
  missing: string,
  action: (config: ActiveConfig) => Promise<T>,
): Promise<T> {
  return withPlayerHome(env, async () => {
    try {
      return await action(await activeConfig(env))
    } catch (error) {
      if (error instanceof DOMException && error.name === "NotFoundError") throw Error(missing)
      throw error
    }
  })
}

// A name on Home can outlive the file. Check what the next launch can
// actually use, without consuming the import or creating a player profile.
export async function configReady(
  settings: LauncherSettings,
  env: ProfileEnvironment = { navigator, Cod2Fs, GameConfig },
): Promise<boolean> {
  try {
    return await withPlayerHome(env, async () => {
      if (settings.pending()) return true
      const { file } = await activeConfig(env)
      await env.GameConfig.read(file)
      return true
    }, "shared")
  } catch {
    return false
  }
}

export function profileCopy(
  env: ProfileEnvironment = { navigator, Cod2Fs, GameConfig },
): Promise<PlayerConfig> {
  // Never download the original file. Use the same allowlist as Choose File.
  return withActiveConfig(env, "Launch the game and quit to save a config before downloading a copy.",
    ({ file }) => env.GameConfig.read(file))
}

export async function resetProfileConfig(
  settings: LauncherSettings,
  confirm: (name: string) => Promise<boolean>,
  env: ProfileEnvironment = { navigator, Cod2Fs, GameConfig },
): Promise<boolean> {
  const missing = "There’s no saved config to reset. Launch the game and quit to save one."
  const checkImport = () => {
    if (settings.pending()) throw Error("Cancel the pending import or launch the game before resetting.")
  }
  checkImport()
  const before = await withActiveConfig(env, missing, async config => config)
  // Don’t hold the game lock while the player decides. Recheck both the
  // profile and its file in case another tab played or queued an import.
  if (!await confirm(before.name)) return false
  return withActiveConfig(env, missing, async ({ name, profile, handle, file }) => {
    if (name !== before.name || file.lastModified !== before.file.lastModified ||
        file.size !== before.file.size || !await handle.isSameEntry(before.handle))
      throw Error("The saved profile changed. Review it and try again.")
    checkImport()
    await profile.removeEntry("config_mp.cfg")
    try {
      settings.recordProfileReset()
    } catch {
      throw Error("The config was reset, but the launcher couldn’t clear its saved file name.")
    }
    return true
  })
}
