import { IwdDirectory } from "./iwd-directory.ts"

// CoD2x's own menus and icons: the archive that CoD2x carries inside its Windows mss32.dll. CoD2x has no licence, so
// the page brings neither. The player gets the release, or chooses the mss32.dll of a Windows game folder with CoD2x.

/** The one release this version uses, never "the latest". The same as CoD2xFiles in launcher/Core.swift. */
declare const COD2_CODX_147: boolean
// Raw source tests do not run the Vite build that supplies this constant.
export const menuSet147 = typeof COD2_CODX_147 === "boolean" && COD2_CODX_147
export const cod2xRelease = menuSet147
  ? ({
      version: "1.4.7.1-test.3",
      bytes: 6_732_605,
      sha256: "25669c06b3eba20a8abdff6aa0967fc3aafdd656d0b730e2460b3baad1e600a6",
    } as const)
  : ({
      version: "1.4.6.8",
      bytes: 2_577_745,
      sha256: "c33f52037e67eaa948746a93967d27d8c70ab58623abab48d07803600a6a8555",
    } as const)

/** The archive in that release, which tells it apart from a copy of another version. */
export const cod2xArchiveSha256 = "fcb20f972cea3ed57eb2479976626fbe34bc1a58cea2d626135e379b51c2fa16"

export const dllLimit = 256 * 1024 * 1024
const archiveLimit = 64 * 1024 * 1024

/** The mss32.dll of a release that was checked against its size and SHA-256. Null when it holds none, or two. */
export async function dllFromRelease(release: Blob): Promise<Uint8Array | null> {
  const directory = await IwdDirectory.open(release)
  if (!directory) {
    return null
  }
  const [name, ...more] = directory.names.filter(
    (path) => path.split(/[/\\]/).at(-1)?.toLowerCase() === "mss32.dll"
  )
  if (name === undefined || more.length > 0) {
    return null
  }
  const dll = await directory.file(name, dllLimit)
  return dll && new Uint8Array(await dll.arrayBuffer())
}

/**
 * The engine's rule (Cod2x_IwdFromDll in cod2x_features.c): a Windows program that holds exactly one ZIP whose list
 * names CoD2x's main menu and radar arrow and expands to 64 MB at most. The game's own mss32.dll holds none.
 */
export function archiveFromDll(dll: Uint8Array): Uint8Array<ArrayBuffer> | null {
  const view = new DataView(dll.buffer, dll.byteOffset, dll.byteLength)
  const { byteLength: length } = view
  if (length < 64 || length > dllLimit || view.getUint16(0, true) !== 0x5a_4d) {
    return null
  }
  const program = view.getUint32(60, true)
  if (program > length - 4 || view.getUint32(program, true) !== 0x45_50) {
    return null
  }
  let found: Uint8Array<ArrayBuffer> | null = null
  for (let at = dll.indexOf(0x50); at >= 0 && at + 22 <= length; at = dll.indexOf(0x50, at + 1)) {
    if (view.getUint32(at, true) !== 0x06_05_4b_50) {
      continue
    }
    const count = view.getUint16(at + 10, true)
    const size = view.getUint32(at + 12, true)
    const directory = view.getUint32(at + 16, true)
    const end = at + 22 + view.getUint16(at + 20, true)
    if (
      view.getUint32(at + 4, true) !== 0 ||
      view.getUint16(at + 8, true) !== count ||
      size + directory > at ||
      end > length
    ) {
      continue
    }
    const begin = at - size - directory
    if (view.getUint32(begin, true) !== 0x04_03_4b_50 || end - begin > archiveLimit) {
      continue
    }
    if (
      !isMenuArchive(new DataView(dll.buffer, dll.byteOffset + begin, end - begin), directory, size, count)
    ) {
      continue
    }
    // Two are no release of CoD2x.
    if (found) {
      return null
    }
    found = dll.slice(begin, end)
  }
  return found
}

/** Names are compared as C compares them: in small letters, with '/', and up to a NUL. */
function isMenuArchive(archive: DataView, start: number, size: number, count: number): boolean {
  const end = start + size
  const names = new Set<string>()
  let expanded = 0
  for (let index = 0, at = start; index < count; index++) {
    if (at + 46 > end || archive.getUint32(at, true) !== 0x02_01_4b_50) {
      return false
    }
    expanded += archive.getUint32(at + 24, true)
    const length = archive.getUint16(at + 28, true)
    if (at + 46 + length > end) {
      return false
    }
    if (length < 256) {
      const letters = String.fromCharCode(
        ...new Uint8Array(archive.buffer, archive.byteOffset + at + 46, length)
      )
      names.add(
        letters
          .split("\0", 1)[0]
          .replaceAll("\\", "/")
          .replaceAll(/[A-Z]+/g, (capitals) => capitals.toLowerCase())
      )
    }
    at += 46 + length + archive.getUint16(at + 30, true) + archive.getUint16(at + 32, true)
  }
  return names.has("ui_mp/main.menu") && names.has("materials/radar_player_arrow") && expanded <= archiveLimit
}
