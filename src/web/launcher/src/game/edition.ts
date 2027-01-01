// The Original-only source export has no edition hooks.
type Warn = (message: string) => void
type Home = FileSystemDirectoryHandle | null | undefined
function detail(reason: unknown) {
  return reason instanceof Error ? reason.message : String(reason)
}
export async function place(
  home: Home,
  extended: boolean,
  files: ReadonlyArray<{ path: string }>,
  warn: Warn
) {
  if (!home) {
    return
  }
  try {
    await Cod2Fs.cod2xFiles.place(home, extended && !Cod2Fs.cod2xFiles.isIn(files))
  } catch (error) {
    warn("CoD2x menus and icons: " + detail(error))
  }
}

export async function rawMouse(home: Home, script: string | undefined, warn: Warn) {
  try {
    if (home) {
      await Cod2Fs.putRawMouseRight(home)
    }
  } catch (error) {
    warn("Raw mouse in older profiles: " + detail(error))
  }
  try {
    const mode = await Cod2Fs.rawMouse(home, script)
    return mode === null ? [] : ["+set", "m_rinput", mode]
  } catch (error) {
    warn("Raw mouse: " + detail(error))
    return []
  }
}

export function ownMenus(home: FileSystemDirectoryHandle) {
  return Cod2Fs.cod2xFiles.placed(home)
}

interface LocalRoute {
  acceptIdentity?: unknown
  routeURL?: URL
  pageHost: string
  ensureRoute(): Promise<void>
  close(): void
}
// Receive the read-only local identity before the first game packet. The
// worker needs its own socket for play even when the local relay is down.
export async function localRoute(transport: LocalRoute, warn: Warn) {
  if (!transport.acceptIdentity || !transport.routeURL || transport.pageHost !== "127.0.0.1") {
    return
  }
  try {
    await transport.ensureRoute()
  } catch {
    warn("Local CoD2x relay unavailable. Continuing offline.")
  } finally {
    transport.close()
  }
}

export function extended(engine: unknown) {
  return (
    typeof engine === "object" &&
    engine !== null &&
    "_cod2_set_local_identity" in engine &&
    !!engine._cod2_set_local_identity
  )
}

export interface Edition {
  place: typeof place
  rawMouse: typeof rawMouse
  ownMenus: typeof ownMenus
  localRoute: typeof localRoute
  extended: typeof extended
  nameForEngine: typeof nameForEngine
}

export function nameForEngine(engine: unknown) {
  return extended(engine) ? "cod2x" : "stock"
}
