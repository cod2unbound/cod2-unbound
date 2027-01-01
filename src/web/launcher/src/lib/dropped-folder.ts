// A folder dropped on Setup. Some browsers hand over the folder itself, the others only a list to walk through.

/** Whether this browser tells a page what is inside a dropped folder. */
export const canDropFolder = (
  item: { readonly prototype: object } | undefined = globalThis.DataTransferItem
): boolean =>
  item !== undefined && ("getAsFileSystemHandle" in item.prototype || "webkitGetAsEntry" in item.prototype)

type DroppedItem = Pick<DataTransferItem, "webkitGetAsEntry"> & {
  getAsFileSystemHandle?(): Promise<FileSystemDirectoryHandle | FileSystemFileHandle | null>
}
type Dropped = { handle: FileSystemDirectoryHandle | FileSystemFileHandle | null } | { files: Array<File> }

const inside = async (folder: FileSystemDirectoryEntry): Promise<Array<FileSystemEntry>> => {
  const reader = folder.createReader()
  const found: Array<FileSystemEntry> = []
  for (;;) {
    // A long folder comes in parts, and an empty part is the end.
    const part = await new Promise<Array<FileSystemEntry>>((resolve, reject) =>
      reader.readEntries(resolve, reject)
    )
    if (part.length === 0) {
      return found
    }
    found.push(...part)
  }
}

/** Every file of the folder with its path, as a folder field gives them. */
async function listed(folder: FileSystemDirectoryEntry): Promise<Array<File>> {
  const top = await inside(folder)
  // Anything else, a whole home folder for one, isn't walked through only to be refused.
  if (
    !top.some((entry) =>
      entry.isDirectory ? entry.name.toLowerCase() === "main" : /\.iwd$/i.test(entry.name)
    )
  ) {
    return []
  }
  const files: Array<File> = []
  const walk = async (entries: ReadonlyArray<FileSystemEntry>, path: string): Promise<void> => {
    for (const entry of entries) {
      const at = `${path}/${entry.name}`
      if (entry.isDirectory) {
        await walk(await inside(entry as FileSystemDirectoryEntry), at)
      } else {
        const file = await new Promise<File>((resolve, reject) =>
          (entry as FileSystemFileEntry).file(resolve, reject)
        )
        // Only a folder field fills this in by itself.
        files.push(Object.defineProperty(file, "webkitRelativePath", { value: at }))
      }
    }
  }
  await walk(top, folder.name)
  return files
}

/** What was dropped. Call it while the drop is handled: the browser forgets the item right after. */
export function droppedFolder(item: DroppedItem | undefined): Promise<Dropped> {
  if (item?.getAsFileSystemHandle) {
    return item.getAsFileSystemHandle().then((handle) => ({ handle }))
  }
  const entry = item?.webkitGetAsEntry?.()
  return entry?.isDirectory
    ? listed(entry as FileSystemDirectoryEntry).then((files) => ({ files }))
    : Promise.resolve({ handle: null })
}
