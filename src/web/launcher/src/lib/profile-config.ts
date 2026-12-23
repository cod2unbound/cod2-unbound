import { withoutGame } from "./game-tab.ts"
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

async function withPlayerHome<T>(env: ProfileEnvironment, action: () => Promise<T>): Promise<T> {
  if (!env.navigator.locks) throw Error("Profile storage is unavailable in this browser.")
  const done = await withoutGame(env.navigator.locks, async () => ({ result: await action() }), "shared")
  if (done === null) throw Error("Close the game in the other tab, then try again.")
  return done.result
}

// active.txt is shared by the two editions. Never create an empty home or
// guess a fallback profile when reading the saved config.
async function activeConfig(env: ProfileEnvironment): Promise<File> {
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
  return (await (await players.getDirectoryHandle(name)).getFileHandle("config_mp.cfg")).getFile()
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
      await env.GameConfig.read(await activeConfig(env))
      return true
    })
  } catch {
    return false
  }
}
