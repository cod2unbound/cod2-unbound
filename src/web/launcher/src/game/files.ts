import type { ImportFile, OnCopy } from "@/lib/setup.ts"
import type { FileEntry } from "@/lib/game-files.ts"
import type { LoadingState } from "./loading.tsx"
import type { LaunchCard } from "./card.ts"
import { fmtMB } from "./status.ts"

type Cache = NonNullable<Awaited<ReturnType<typeof Cod2Fs.getCacheMeta>>>
type Hosted = NonNullable<Awaited<ReturnType<typeof HostedAssets.manifest>>>
interface MountPage {
  readonly disk: boolean
  readonly direct: boolean
  readonly base: string
  readonly home: string
  readonly fs: {
    mkdirTree(path: string): void
    symlink(target: string, path: string): void
    writeFile(path: string, bytes: Uint8Array, options: { canOwn: true }): void
  }
  setupHome(): Promise<void>
  select(files: ReadonlyArray<{ path: string }>, base?: string): void
  mountPicked(files: Array<ImportFile>): void
  setMsg(message: string, error?: boolean): void
  showBar(visible: boolean): void
  setProgress(done: number, total: number, name: string): void
  startGame(): Promise<void>
}

export function gameFiles(page: MountPage) {
  const progress: OnCopy = (info) => {
    if (info.phase === "scan") {
      page.setMsg("Checking your game folder…")
      page.showBar(false)
      return
    }
    if (info.phase === "done") {
      page.showBar(false)
      return
    }
    if (info.bytesTotal === undefined) {
      return
    }
    page.showBar(true)
    const verb = info.phase === "skip" ? "Cached" : "Copying"
    page.setMsg(
      `${verb} ${info.fileIndex}/${info.fileCount}  (${fmtMB(info.bytesDone)} / ${fmtMB(info.bytesTotal)})`
    )
    page.setProgress(info.bytesDone, info.bytesTotal, info.fileName)
  }

  async function ready() {
    page.showBar(false)
    page.setMsg("Starting…")
    await page.startGame()
  }

  // MEMFS keeps a copy of every file. Give the page a turn between batches.
  async function copy(files: Array<ImportFile> | Array<FileEntry>, verb: string) {
    page.fs.mkdirTree(page.base)
    page.fs.mkdirTree(page.home)
    let total = 0,
      done = 0,
      index = 0
    for (const entry of files) {
      total += "file" in entry ? entry.file.size : entry.size
    }
    page.showBar(true)
    for (const entry of files) {
      const path = page.base + "/" + entry.path
      page.fs.mkdirTree(path.slice(0, path.lastIndexOf("/")))
      const file = "file" in entry ? entry.file : await Cod2Fs.readCached(entry)
      page.fs.writeFile(path, new Uint8Array(await file.arrayBuffer()), { canOwn: true })
      done += "file" in entry ? entry.file.size : entry.size
      page.setMsg(`${verb} ${index + 1}/${files.length} (${fmtMB(done)})`)
      page.setProgress(done, total, entry.path)
      if (index % 8 === 0) {
        await new Promise<void>((resolve) => {
          setTimeout(resolve, 0)
        })
      }
      index++
    }
  }

  async function fromCache(meta: Cache) {
    await page.setupHome()
    page.select(meta.files, page.disk ? "/install" : undefined)
    if (page.disk) {
      // A cached archive on WasmFS is a link to the original object.
      for (const file of meta.files) {
        const path = page.base + "/" + file.path
        page.fs.mkdirTree(path.slice(0, path.lastIndexOf("/")))
        page.fs.symlink("/opfs/" + Cod2Fs.OPFS_ROOT + "/" + (file.storagePath || file.path), path)
      }
    } else {
      await copy(meta.files, "Opening")
    }
    await ready()
  }

  async function mountDirect(files: Array<ImportFile>) {
    await page.setupHome()
    page.select(files, "/install")
    page.setMsg(`Opening ${files.length} game files…`)
    page.mountPicked(files)
    await ready()
  }

  async function fromHandle(handle: FileSystemDirectoryHandle) {
    if (page.direct) {
      page.setMsg("Reading your game files…")
      page.showBar(false)
      const install = await Cod2Fs.enumerateInstall(handle)
      await mountDirect(install.files)
    } else {
      await fromCache(await Cod2Fs.ingestHandle(handle, progress))
    }
  }

  async function fromInput(files: Array<File>) {
    const wanted = Cod2Fs.folderFiles(files)
    if (!wanted.length) {
      throw new Error("We couldn’t find the game files in that folder. Choose your Call of Duty 2 folder.")
    }
    if (page.direct) {
      await mountDirect(wanted)
      return
    }
    if (page.disk) {
      await fromCache(await Cod2Fs.cacheFolderFiles(wanted, progress))
      return
    }
    await page.setupHome()
    page.select(wanted)
    await copy(wanted, "Loading")
    await ready()
  }

  async function fromSite({ files }: Hosted) {
    page.setMsg("Preparing game files…")
    page.showBar(true)
    await page.setupHome()
    page.select(files, page.disk ? "/hosted" : undefined)
    const folders = new Set(files.map((file) => file.path.slice(0, file.path.lastIndexOf("/"))))
    for (const folder of folders) {
      page.fs.mkdirTree(page.base + "/" + folder)
    }
    if (!page.disk) {
      page.fs.mkdirTree(page.home)
    }
    await HostedAssets.load(
      files,
      (file, bytes) => {
        const path = page.base + "/" + file.path
        if (page.disk) {
          page.fs.symlink("/opfs/" + HostedAssets.diskDirectory + "/" + file.sha256, path)
        } else if (bytes) {
          page.fs.writeFile(path, bytes, { canOwn: true })
        } else {
          throw new Error("The browser could not read a game file. Reload to try again.")
        }
      },
      (done, total, name) => page.setProgress(done, total, name),
      page.disk
    )
    page.showBar(false)
    await page.startGame()
  }

  return { fromCache, fromHandle, fromInput, fromSite }
}

interface FolderPage {
  readonly direct: boolean
  readonly fromHome: boolean
  files: Pick<ReturnType<typeof gameFiles>, "fromCache" | "fromInput" | "fromHandle">
  card: Pick<LaunchCard, "fail" | "close">
  controls: {
    pick: HTMLElement
    change: HTMLElement
    clear: HTMLElement
    resume: HTMLElement
    input: HTMLInputElement
  }
  showLoading(patch: Partial<LoadingState>): void
  setMsg(text: string, error?: boolean): void
  folderMessage(error: unknown, handle: FileSystemDirectoryHandle): Promise<[string, boolean]>
}

export async function chooseFolder(page: FolderPage) {
  const { controls, files } = page
  const remembers = Cod2Fs.hasFsAccess()
  const cached = page.direct || !Cod2Fs.hasOpfs() ? null : await Cod2Fs.getCacheMeta()
  // Home has already checked this copy. A direct visit still looks for changes on disk.
  if (page.fromHome && cached?.files.length) {
    await files.fromCache(cached)
    return
  }
  const saved = remembers ? await Cod2Fs.getSavedHandle() : undefined
  const permission = saved ? await Cod2Fs.queryHandlePermission(saved) : undefined
  let busy = false
  function disable(disabled: boolean) {
    busy = disabled
    page.showLoading({ disabled, setup: true })
  }
  function failed(reason: unknown) {
    disable(false)
    page.showLoading({ showProgress: false, file: "" })
    page.setMsg(reason instanceof Error && reason.message ? reason.message : String(reason), true)
  }
  function run(action: () => Promise<void>) {
    if (!busy) {
      void action().catch(failed)
    }
  }
  async function open(handle: FileSystemDirectoryHandle) {
    disable(true)
    try {
      await files.fromHandle(handle)
    } catch (error) {
      const [message, offerSetup] = await page.folderMessage(error, handle)
      failed(message)
      page.card.fail(message, offerSetup)
    }
  }
  async function pick() {
    if (!remembers) {
      page.showLoading({ picking: true })
      controls.input.click()
      return
    }
    // Keep the initiating button focused and the folder choices visible until
    // the picker returns. Only an abort from the picker means Cancel.
    busy = true
    let handle: FileSystemDirectoryHandle
    try {
      handle = await Cod2Fs.pickDirectory()
    } catch (error) {
      if (error instanceof DOMException && error.name === "AbortError") {
        return
      }
      throw error
    } finally {
      busy = false
    }
    await open(handle)
  }
  // The button component can replace its onclick property as it enables a
  // control. Keep the picker on the same DOM node with its own listener.
  let resume: (() => Promise<void>) | undefined
  controls.pick.addEventListener("click", () => run(pick))
  controls.change.addEventListener("click", () => run(pick))
  controls.resume.addEventListener("click", () => {
    if (resume) {
      run(resume)
    }
  })
  controls.input.addEventListener("change", () => {
    const chosen = Array.from(controls.input.files ?? [])
    // A player can repair that folder and choose the same files again.
    controls.input.value = ""
    if (chosen.length) {
      run(async () => {
        disable(true)
        await files.fromInput(chosen)
      })
    }
  })
  controls.clear.addEventListener("click", () =>
    run(async () => {
      disable(true)
      await Cod2Fs.clearCache()
      // Never let a retry mount the old cache if forgetting the handle fails.
      resume = undefined
      page.showLoading({ resume: "", change: false, picking: false })
      await Cod2Fs.forgetHandle()
      page.setMsg("Cache cleared. Choose your game folder.")
      page.showLoading({ clear: false })
      disable(false)
    })
  )

  if (saved && permission === "granted") {
    page.showLoading({ change: true, clear: true })
    await open(saved)
    return
  }
  if (saved && permission === "prompt") {
    // Make the permission request on the click itself. Awaiting a second handle
    // lookup here can cost the user activation needed by the browser.
    resume = async () => {
      disable(true)
      if ((await Cod2Fs.requestHandlePermission(saved)) === "granted") {
        await open(saved)
      } else if (cached) {
        await files.fromCache(cached)
      } else {
        throw new Error("Allow access to your game folder or choose another folder.")
      }
    }
    page.showLoading({ resume: "Use This Folder", change: true, clear: true })
    page.setMsg(
      "Allow access to “" +
        (saved.name || "your game folder") +
        "” again." +
        (cached ? " Without access, the game uses the copy in this browser." : "")
    )
    page.card.close()
  } else if (cached) {
    resume = async () => {
      disable(true)
      await files.fromCache(cached)
    }
    page.showLoading({ resume: "Play from Cache", change: remembers, clear: true })
    page.setMsg("Play from the copy in this browser or choose a folder to update it.")
    page.card.close()
  } else {
    page.setMsg("Install Call of Duty 2 with Steam on a PC, then choose the folder you installed it in.")
    page.card.fail("Your game files aren’t in this browser. Set up again to add them.", true)
  }
  disable(false)
}
