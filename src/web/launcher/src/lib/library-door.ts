// What the rest of the page needs to know about the Library before the Library itself is loaded.

export const libraryHash = "#library"

export const isLibraryHash = (hash: string): boolean => hash === libraryHash || hash.startsWith(`${libraryHash}/`)
