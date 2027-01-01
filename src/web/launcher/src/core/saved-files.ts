// How the rules reach saved files. The page decides where they are. A path is relative, with
// forward slashes, and always one the rules made themselves.

export interface SavedFiles {
  /** Runs one operation with the files to itself, also against other tabs of the page. */
  exclusive<Result>(run: () => Promise<Result>): Promise<Result>
  read(path: string): Promise<Uint8Array | null>
  /** All of the new contents or none of them, and the folders on the way there. */
  write(path: string, data: Uint8Array): Promise<void>
  remove(path: string): Promise<void>
}

export interface SavedFolders extends SavedFiles {
  /** The names of the folders in a folder. None when it does not exist. */
  folders(path: string): Promise<ReadonlyArray<string>>
  files(path: string): Promise<ReadonlyArray<string>>
  /** Gives a finished folder a name that does not exist yet. */
  moveFolder(from: string, to: string): Promise<void>
  removeFolder(path: string): Promise<void>
}
