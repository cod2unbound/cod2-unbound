/** The folder importer and the hosted archive loader have separate stores.
 * Only folder imports are removed by Cod2Fs.clearCache(). */
export interface FileStatus {
  text: string
  state: "ok" | "none" | "warn" | "bad"
  bytes: number
  folderBytes: number
}

interface FileEnvironment {
  document: Pick<Document, "baseURI" | "body">
  navigator: Pick<Navigator, "storage">
  Cod2Fs: Pick<
    typeof Cod2Fs,
    "hasOpfs" | "getSavedHandle" | "queryHandlePermission" | "inspectInstall" | "getCacheMeta" | "readCached"
  >
  HostedAssets: Pick<typeof HostedAssets, "diskDirectory" | "manifest">
}

export interface FileEntry {
  path: string
  size: number
}

export const bytes = (size: number) =>
  size >= 1e9 ? (size / 1e9).toFixed(2) + " GB" : Math.ceil(size / 1e6) + " MB"

// Read metadata only. Count each content hash once, even when both editions
// use it. Empty destinations and the writer's temporary files aren't archives.
export async function hostedSizes(env: FileEnvironment, current: () => boolean) {
  const sizes = new Map<string, number>()
  if (!env.HostedAssets.diskDirectory || !env.navigator.storage?.getDirectory) {
    return sizes
  }
  const root = await env.navigator.storage.getDirectory()
  let dir: FileSystemDirectoryHandle
  try {
    dir = await root.getDirectoryHandle(env.HostedAssets.diskDirectory)
  } catch (error) {
    if (error instanceof DOMException && error.name === "NotFoundError") {
      return sizes
    }
    throw error
  }
  for await (const entry of dir.values()) {
    if (!current()) {
      break
    }
    if (entry.kind !== "file" || !/^[a-f0-9]{64}$/.test(entry.name)) {
      continue
    }
    const { size } = await entry.getFile()
    if (size) {
      sizes.set(entry.name, size)
    }
  }
  return sizes
}

export async function checkFiles(
  verify: boolean,
  paired: boolean,
  isCurrent = () => true,
  env: FileEnvironment = { document, navigator, Cod2Fs, HostedAssets }
): Promise<FileStatus | null> {
  const direct = env.document.body.dataset.storage === "direct"
  let folderBytes = 0
  let total = 0
  const done = (text: string, state: FileStatus["state"] = "none"): FileStatus => ({
    text,
    state,
    bytes: total,
    folderBytes,
  })
  try {
    if (!isCurrent()) {
      return null
    }
    if (direct) {
      const handle = await env.Cod2Fs.getSavedHandle()
      if (handle) {
        if (!verify) {
          return done("A game folder is saved. The game reads it directly.", "ok")
        }
        const permission = await env.Cod2Fs.queryHandlePermission(handle)
        if (permission !== "granted") {
          return done("Choose the folder again in Set Up Again to allow access.", "warn")
        }
        if (!isCurrent()) {
          return null
        }
        const install = await env.Cod2Fs.inspectInstall(handle)
        return done(install.files.length + " game files found in the selected folder.", "ok")
      }
    }

    const cached = !direct && env.Cod2Fs.hasOpfs() ? await env.Cod2Fs.getCacheMeta() : null
    if (cached?.files.length) {
      for (const entry of cached.files) {
        if (!isCurrent()) {
          return null
        }
        if (verify && (await env.Cod2Fs.readCached(entry)).size !== entry.size) {
          return done("A saved file has changed size. Choose the folder again in Set Up Again.", "bad")
        }
        total += entry.size
      }
      folderBytes = total
    }

    if (!isCurrent()) {
      return null
    }
    const saved = await hostedSizes(env, isCurrent)
    if (!isCurrent()) {
      return null
    }
    for (const size of saved.values()) {
      total += size
    }
    const summary = bytes(total) + " saved in this browser."
    if (folderBytes && !saved.size) {
      return done(
        `${bytes(total)} in this browser’s storage on this computer, ${cached?.from === "steam" ? "fetched from Steam" : "copied from your own folder"}.` +
          (verify ? " All saved file sizes match." : ""),
        "ok"
      )
    }
    if (!verify) {
      return done(
        saved.size
          ? summary + " Check Files compares archive sizes with this site’s file list."
          : "No game files saved yet. Check Files looks for files on this site."
      )
    }

    const paths = paired ? ["stock/", "cod2x/"] : [""]
    const complete: Array<boolean> = []
    let found = 0
    for (const path of paths) {
      if (!isCurrent()) {
        return null
      }
      const list = await env.HostedAssets.manifest(new URL(path + "game-data/", env.document.baseURI))
      if (list) {
        ++found
      }
      complete.push(!!list && list.files.every((file) => saved.get(file.sha256) === file.size))
    }
    if (!isCurrent()) {
      return null
    }
    if (!found) {
      return done(
        total ? summary + " No file list is available to check." : "Choose a folder in Set Up Again."
      )
    }
    if (!saved.size) {
      if (found < paths.length) {
        return done("This site provides files for only one edition. Choose a folder for the other.", "warn")
      }
      return done("This site provides the game files. They will be checked at launch.")
    }
    if (complete.every(Boolean)) {
      return done(
        summary + (paired ? " File sizes match both editions." : " All listed file sizes match."),
        "ok"
      )
    }
    if (complete.some(Boolean)) {
      const [ready, other] = complete[0] ? ["Original 1.3", "CoD2x"] : ["CoD2x", "Original 1.3"]
      return done(
        summary +
          " File sizes match " +
          ready +
          ". " +
          other +
          (found === 1 ? " has no file list." : " needs more files at launch."),
        "warn"
      )
    }
    return done(summary + " Missing or changed files will be checked at launch.", "warn")
  } catch {
    return done("Could not verify the files. Check your installation in Set Up Again.", "bad")
  }
}
