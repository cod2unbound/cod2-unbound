// Only a worker has this API. Check the actual handle, since a browser
// can support ordinary file access without providing synchronous writes.
export interface Access {
  getSize(): number
  read(bytes: Uint8Array, options: { readonly at: number }): number
  write(bytes: Uint8Array, options?: { readonly at: number }): number
  truncate(size: number): void
  flush(): void
  close(): void
}

function supportsAccess(file: FileSystemFileHandle): file is FileSystemFileHandle & {
  createSyncAccessHandle(): Promise<Access>
} {
  return "createSyncAccessHandle" in file && typeof file.createSyncAccessHandle === "function"
}

export async function openAccess(directory: FileSystemDirectoryHandle, name: string) {
  const file = await directory.getFileHandle(name, { create: true })
  if (!supportsAccess(file)) {
    throw Error("Synchronous file access unavailable")
  }
  return file.createSyncAccessHandle()
}
