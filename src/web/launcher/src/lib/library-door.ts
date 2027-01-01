// What the rest of the page needs to know about the Library before the Library itself is loaded.

export const libraryHash = "#library"

const isRecording = ({ name }: File): boolean => /\.dm_1$/i.test(name)
let dropped: ReadonlyArray<File> = []

/** Sends recordings that were dropped on another page to the Library. False when there is a file of another kind. */
export function sendToLibrary(files: ReadonlyArray<File>): boolean {
  if (files.length === 0 || !files.every(isRecording)) {
    return false
  }
  dropped = files
  location.hash = `${libraryHash}/demos`
  return true
}

/** The recordings that were sent, once. */
export function takeSent(): ReadonlyArray<File> {
  const files = dropped
  dropped = []
  return files
}

export const isLibraryHash = (hash: string): boolean =>
  hash === libraryHash || hash.startsWith(`${libraryHash}/`)
