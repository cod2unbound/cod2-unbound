import type { pageEnv } from "./env.ts"

// The archives of the player's own game, wherever this browser reads them from.

export interface ArchivesEnvironment {
  readonly document: { readonly body: { readonly dataset: DOMStringMap } }
  readonly Cod2Fs: Pick<
    typeof pageEnv.Cod2Fs,
    "hasOpfs" | "getCacheMeta" | "readCached" | "getSavedHandle" | "queryHandlePermission" | "inspectInstall"
  >
}

export interface Archive {
  readonly name: string
  open(): Promise<File>
}

/** The archives in the game's main folder, in this browser's storage or in the folder the page reads itself. */
export async function mainArchives({
  document,
  Cod2Fs,
}: ArchivesEnvironment): Promise<ReadonlyArray<Archive>> {
  const own = (path: string): string | null => /^main\/([^/]+\.iwd)$/i.exec(path)?.[1] ?? null
  if (document.body.dataset.storage === "direct") {
    const handle = await Cod2Fs.getSavedHandle()
    if (!handle || (await Cod2Fs.queryHandlePermission(handle)) !== "granted") {
      return []
    }
    const { files } = await Cod2Fs.inspectInstall(handle)
    return files.flatMap(({ path, file }) => {
      const name = own(path)
      return name === null ? [] : [{ name, open: async () => file }]
    })
  }
  const meta = Cod2Fs.hasOpfs() ? await Cod2Fs.getCacheMeta() : null
  return (meta?.files ?? []).flatMap((entry) => {
    const name = own(entry.path)
    return name === null ? [] : [{ name, open: () => Cod2Fs.readCached(entry) }]
  })
}
