export interface PlayerConfig {
  script: string
  settings: number
  bindings: number
  omitted: number
}

interface ProfileEnvironment {
  navigator: Pick<Navigator, "locks">
  Cod2Fs: { opfsHomeDir(create: boolean): Promise<FileSystemDirectoryHandle> }
  GameConfig: { read(file: File): Promise<PlayerConfig> }
}

// active.txt is shared by the two editions. Read it and the finished profile in
// one lock, without creating an empty home or guessing a fallback player.
export async function profileCopy(
  env: ProfileEnvironment = { navigator, Cod2Fs, GameConfig },
): Promise<PlayerConfig> {
  if (!env.navigator.locks) throw Error("Profile storage is unavailable in this browser.")
  return env.navigator.locks.request("cod2-player-home", { ifAvailable: true }, async lock => {
    if (!lock) throw Error("Close the game in the other tab, then try again.")
    try {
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
      const file = await (await profile.getFileHandle("config_mp.cfg")).getFile()
      // Never download the original file. Use the same allowlist as Choose File.
      return await env.GameConfig.read(file)
    } catch (error) {
      if (error instanceof DOMException && error.name === "NotFoundError")
        throw Error("Launch the game and quit to save a config before downloading a copy.")
      throw error
    }
  })
}
