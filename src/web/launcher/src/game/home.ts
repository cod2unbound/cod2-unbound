interface HomeModule {
  _cod2_mount_opfs?(): number
  opfsMounted?: (status: number) => void
}

interface LegacyFS {
  filesystems: { IDBFS: unknown }
  mkdirTree(path: string): void
  mount(backend: unknown, options: { autoPersist: true }, path: string): void
  syncfs(read: boolean, done: (error: unknown) => void): void
  unmount(path: string): void
}

export function acquireHome(
  mount: () => Promise<void>,
  waiting: (detail?: string) => void,
  mounted: () => void
) {
  if (!navigator.locks) {
    return Promise.reject(new Error("This browser needs Web Locks to protect saved player profiles."))
  }
  return new Promise<void>((resolve, reject) => {
    let waited = false
    const notice = setTimeout(() => {
      waited = true
      waiting("The game is running in another tab. It starts here when you quit it there.")
    }, 500)
    // All profiles share active.txt. Keep ownership through the final game writes.
    async function hold() {
      await navigator.locks.request("cod2-player-home", async () => {
        clearTimeout(notice)
        if (waited) {
          waiting()
        }
        await mount()
        resolve()
        mounted()
        // The browser releases this lock when it destroys the document.
        await new Promise<never>(() => {})
      })
    }
    // A denied request can throw before returning a Promise.
    void hold().catch((error: unknown) => {
      clearTimeout(notice)
      reject(error)
    })
  })
}

export async function mountHome(engine: HomeModule, legacy: LegacyFS | undefined, path: string) {
  if (legacy) {
    legacy.mkdirTree(path)
    legacy.mount(legacy.filesystems.IDBFS, { autoPersist: true }, path)
    try {
      await new Promise<void>((resolve, reject) => {
        legacy.syncfs(true, (error) => {
          if (error) {
            reject(error)
          } else {
            resolve()
          }
        })
      })
    } catch (error) {
      legacy.unmount(path)
      throw error
    }
    return undefined
  }

  // Surface a storage denial before the WasmFS worker starts its mount.
  let root
  try {
    root = await navigator.storage.getDirectory()
  } catch (error) {
    if (error instanceof DOMException && error.name === "QuotaExceededError") {
      throw error
    }
    throw new Error(
      "Could not open browser storage for game files and profiles. Allow site storage in this browser, then reload.",
      { cause: error }
    )
  }
  const mount = engine._cod2_mount_opfs?.bind(engine)
  if (!mount) {
    throw new Error("Could not mount browser storage.")
  }
  let status
  try {
    status = await new Promise<number>((resolve) => {
      engine.opfsMounted = resolve
      const result = mount()
      if (result) {
        resolve(result)
      }
    })
  } finally {
    delete engine.opfsMounted
  }
  if (status !== 0) {
    throw new DOMException("Could not mount browser storage (" + status + ").", "UnknownError")
  }
  // A synchronous WasmFS call on the page can block Safari's OPFS worker.
  const home = await root.getDirectoryHandle("home", { create: true })
  await Cod2Fs.discardAbandonedProfileWrites(home)
  return home
}
