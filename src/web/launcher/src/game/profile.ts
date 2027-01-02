import { setRecoveryAction } from "./recovery.ts"
import { acquireHome, mountHome } from "./home.ts"
import type { LaunchCard } from "./card.ts"

type Filesystem = NonNullable<Parameters<typeof mountHome>[1]> & {
  analyzePath(path: string): { exists: boolean }
}
type Engine = Parameters<typeof mountHome>[0] & {
  importedConfig?: ReturnType<typeof GameConfig.pending>
  homeMounted?(): void
  gameClosed?(): Promise<void>
}
interface Page {
  readonly console: Pick<Console, "warn">
  readonly Module: Engine
  readonly FS: Filesystem
  readonly FS_HOMEPATH: string
  readonly gameLaunch?: { home: string } | null
  readonly leavingFor?: string
  readonly cod2HostedServer?: { running(value: boolean): void }
  readonly cod2StartCard?: Pick<LaunchCard, "send">
  isWasmfsBuild(): boolean
  setMsg(text: string, error?: boolean): void
}

// Diagnostics can finish independently of the profile. A failed report
// must not keep the player on Retry Save after the filesystem has synced.
export async function closeRecord(engine: Pick<Engine, "gameClosed">, output: Pick<Console, "warn">) {
  try {
    await engine.gameClosed?.()
  } catch {
    output.warn("Could not finish the local session report.")
  }
}

export function playerProfile(page: Page) {
  let ready: Promise<void> | undefined
  let home: FileSystemDirectoryHandle | undefined
  let saving: Promise<void> | undefined

  async function hasActiveProfile() {
    if (!home) {
      return page.FS.analyzePath(page.FS_HOMEPATH + "/main/players/active.txt").exists
    }
    try {
      const main = await home.getDirectoryHandle("main")
      const players = await main.getDirectoryHandle("players")
      await players.getFileHandle("active.txt")
      return true
    } catch (error) {
      if (error instanceof DOMException && error.name === "NotFoundError") {
        return false
      }
      throw error
    }
  }

  function setupHome() {
    ready ??= acquireHome(
      async () => {
        home = await mountHome(page.Module, page.isWasmfsBuild() ? undefined : page.FS, page.FS_HOMEPATH)
      },
      (detail) => {
        if (detail) {
          page.setMsg("Waiting for the other game tab to close…")
        }
        page.cod2StartCard?.send({ detail })
      },
      () => page.Module.homeMounted?.()
    ).catch((error: unknown) => {
      ready = undefined
      throw error
    })
    return ready
  }

  function finishConfigImport() {
    if (page.Module.importedConfig?.saved) {
      page.Module.importedConfig.applied()
      page.Module.importedConfig = null
    }
  }
  function configSaved() {
    const pending = page.Module.importedConfig
    if (!pending?.read) {
      return
    }
    pending.saved = true
    // A memory-backed home still owes its final sync.
    if (page.isWasmfsBuild()) {
      try {
        finishConfigImport()
      } catch {
        page.setMsg("Could not clear the pending config import.", true)
      }
    }
  }

  async function save() {
    if (!page.isWasmfsBuild()) {
      await new Promise<void>((resolve, reject) => {
        page.FS.syncfs(false, (error) => {
          if (error) {
            reject(error)
          } else {
            resolve()
          }
        })
      })
    }
    finishConfigImport()
    await closeRecord(page.Module, page.console)
    page.cod2HostedServer?.running(false)
    const destination = page.leavingFor || page.gameLaunch?.home
    if (destination) {
      location.replace(destination)
    }
  }
  function retrySave() {
    void returnHome()
  }
  function returnHome(): Promise<void> {
    // A double-click on Retry Save must not start a second filesystem sync.
    saving ??= save().catch(() => {
      saving = undefined
      page.setMsg("Could not save your profile. Keep this tab open and try again.", true)
      const retry = document.querySelector<HTMLButtonElement>("#retry")
      if (retry) {
        retry.textContent = "Retry Save"
        setRecoveryAction(retry, retrySave)
        retry.hidden = false
      }
    })
    return saving
  }
  return {
    get home() {
      return home
    },
    setupHome,
    hasActiveProfile,
    configSaved,
    returnHome,
  }
}
